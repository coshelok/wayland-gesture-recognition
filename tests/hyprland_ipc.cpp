#include <wgr/hyprland_ipc.hpp>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

struct TestDirectory {
    char path[32] = "/tmp/wgr-ipc-XXXXXX";
    TestDirectory() { require(mkdtemp(path) != nullptr, "create test directory"); }
    ~TestDirectory() { rmdir(path); }
};

bool send_all(int fd, std::string_view reply) {
    while (!reply.empty()) {
        const auto count = send(fd, reply.data(), reply.size(), MSG_NOSIGNAL);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            return false;
        }
        reply.remove_prefix(static_cast<std::size_t>(count));
    }
    return true;
}

// Read the actual command, then send a reply over a real local Unix socket.
void serve(int listener, std::string_view command, std::string_view reply, bool stall) {
    const int client = accept(listener, nullptr, nullptr);
    if (client < 0) {
        _exit(1);
    }
    close(listener);
    std::string received(command.size(), '\0');
    const auto count = recv(client, received.data(), received.size(), MSG_WAITALL);
    if (count != static_cast<ssize_t>(command.size()) || received != command) {
        _exit(2);
    }
    if (stall) {
        // Send a partial reply but do not close before the client's deadline.
        send_all(client, "partial");
        usleep(120000);
    } else if (!send_all(client, reply)) {
        _exit(3);
    }
    close(client);
    _exit(0);
}

std::optional<std::string> exchange(const std::string& path, const std::string& reply,
                                    bool stall = false) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    require(path.size() < sizeof(addr.sun_path), "test socket path length");
    std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    const int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    require(listener >= 0, "create test socket");
    require(bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "bind test socket");
    require(listen(listener, 1) == 0, "listen on test socket");

    const std::string command = "/activewindow";
    const pid_t child = fork();
    require(child >= 0, "fork test server");
    if (child == 0) {
        alarm(2); // A broken client must not leave the server waiting indefinitely.
        serve(listener, command, reply, stall);
    }
    close(listener);
    const auto result = wgr::hyprland_request(path, command);
    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited < 0 && errno == EINTR);
    unlink(path.c_str());
    require(waited == child && WIFEXITED(status) && WEXITSTATUS(status) == 0, "test server failed");
    return result;
}
} // namespace

int main() {
    try {
        TestDirectory directory;
        const std::string path = std::string(directory.path) + "/ipc.sock";
        require(!wgr::hyprland_request(path, "/version"), "missing socket");
        require(!wgr::hyprland_request(std::string(200, 'x'), "/version"), "long socket path");
        require(exchange(path, "ok") == "ok", "ordinary reply");
        require(exchange(path, "") == "", "empty reply is distinct from failure");
        const std::string long_reply(65535, 'a');
        require(exchange(path, long_reply) == long_reply, "complete multi-buffer reply");
        require(!exchange(path, std::string(65536, 'a')), "reply at size limit must fail");
        require(!exchange(path, "", true), "partial reply must time out");
        std::cout << "Hyprland IPC tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
