#include <wgr/hyprland_ipc.hpp>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <unistd.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <stdexcept>

namespace wgr {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto request_timeout = std::chrono::milliseconds(45);
constexpr std::size_t reply_limit = 65536;

struct Fd {
    int value = -1;

    ~Fd() {
        if (value >= 0) {
            close(value);
        }
    }
};

// Connect, send and receive share one deadline. If a signal interrupts poll(),
// recompute the remaining time so each retry uses only what is left.
bool ready(int fd, short events, Clock::time_point deadline) {
    for (;;) {
        const auto ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (ms <= 0) {
            return false;
        }
        pollfd socket_poll{fd, events, 0};
        const int ready_count = poll(&socket_poll, 1, static_cast<int>(ms));
        if (ready_count < 0 && errno == EINTR) {
            continue;
        }
        // Let the caller check errors and hangups. A closed peer can leave unread reply bytes.
        return ready_count > 0 && (socket_poll.revents & (events | POLLERR | POLLHUP));
    }
}

bool connect_socket(int fd, sockaddr_un& addr, const std::string& path, Clock::time_point deadline) {
    if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
        return true;
    }
    if (errno != EINPROGRESS) {
        if (errno == EACCES || errno == EPERM) {
            throw std::runtime_error(
                "Hyprland IPC permission denied: " + path +
                ". Run as the logged-in user; check socket ownership and compositor permissions.");
        }
        return false;
    }
    if (!ready(fd, POLLOUT, deadline)) {
        return false;
    }
    // After EINPROGRESS, poll() wakes up on both success and failure.
    // SO_ERROR gives the result of the connection attempt.
    int err = 0;
    socklen_t len = sizeof(err);
    return getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0;
}

bool send_command(int fd, const std::string& command, Clock::time_point deadline) {
    std::size_t sent = 0;
    while (sent < command.size()) {
        if (!ready(fd, POLLOUT, deadline)) {
            return false;
        }
        // A send can write only part of the command. Resume at the first unsent byte.
        // MSG_NOSIGNAL lets us handle a broken connection here without a SIGPIPE signal.
        const auto bytes_sent = send(fd, command.data() + sent, command.size() - sent, MSG_NOSIGNAL);
        if (bytes_sent < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
            continue;
        }
        if (bytes_sent < 0 && (errno == EACCES || errno == EPERM)) {
            throw std::runtime_error("Hyprland IPC write denied: " + std::string(std::strerror(errno)));
        }
        if (bytes_sent <= 0) {
            return false;
        }
        sent += static_cast<std::size_t>(bytes_sent);
    }
    return true;
}

std::optional<std::string> read_reply(int fd, Clock::time_point deadline) {
    // Hyprland closes the socket after replying. More data may follow a short read,
    // so keep reading until recv() returns zero.
    std::string result;
    char buffer[4096];
    while (result.size() < reply_limit) {
        if (!ready(fd, POLLIN, deadline)) {
            return {};
        }
        const auto bytes_read = recv(fd, buffer, sizeof(buffer), 0);
        if (bytes_read < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
            continue;
        }
        if (bytes_read < 0) {
            return {};
        }
        if (bytes_read == 0) {
            return result;
        }
        result.append(buffer, static_cast<std::size_t>(bytes_read));
    }
    // Reject oversized replies rather than returning an incomplete window list.
    return {};
}
} // namespace

std::optional<std::string> hyprland_request(const std::string& path, const std::string& command) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
        return {};
    }
    std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    Fd fd{socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)};
    if (fd.value < 0) {
        return {};
    }

    const auto deadline = Clock::now() + request_timeout;
    if (!connect_socket(fd.value, addr, path, deadline)) {
        return {};
    }
    if (!send_command(fd.value, command, deadline)) {
        return {};
    }
    return read_reply(fd.value, deadline);
}
} // namespace wgr
