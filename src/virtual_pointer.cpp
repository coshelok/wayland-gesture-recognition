#include <wgr/virtual_pointer.hpp>
#include <wayland-client.h>
#include "wlr-virtual-pointer-client-protocol.h"
#include <chrono>
#include <cstdint>
#include <cstring>
#include <cerrno>
#include <stdexcept>
#include <poll.h>

namespace wgr {

struct VirtualPointer::Impl {
    wl_display* display = nullptr;
    wl_registry* registry = nullptr;
    zwlr_virtual_pointer_manager_v1* manager = nullptr;
    zwlr_virtual_pointer_v1* pointer = nullptr;

    static void global(void* data, wl_registry* registry, std::uint32_t name, const char* interface,
                       std::uint32_t version) {
        auto& self = *static_cast<Impl*>(data);
        if (!self.manager && version >= 1 &&
            std::strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name) == 0) {
            self.manager = static_cast<zwlr_virtual_pointer_manager_v1*>(
                wl_registry_bind(registry, name, &zwlr_virtual_pointer_manager_v1_interface, 1));
        }
    }

    static void removed(void*, wl_registry*, std::uint32_t) {}

    ~Impl() {
        if (pointer) {
            zwlr_virtual_pointer_v1_destroy(pointer);
        }
        if (manager) {
            zwlr_virtual_pointer_manager_v1_destroy(manager);
        }
        if (registry) {
            wl_registry_destroy(registry);
        }
        if (display) {
            wl_display_flush(display);
            wl_display_disconnect(display);
        }
    }

    // Wayland calls this after the compositor has processed all requests before sync().
    static void done(void* data, wl_callback*, std::uint32_t) { *static_cast<bool*>(data) = true; }

    using Clock = std::chrono::steady_clock;
    static constexpr auto sync_timeout = std::chrono::milliseconds(250);

    // A true result tells wait_for_sync() to keep going. Only done() confirms the sync.
    bool wait_for_events(Clock::time_point deadline, bool needs_flush) {
        if (wl_display_prepare_read(display) != 0) {
            // Events are already queued. Let the caller dispatch them before waiting for more.
            return true;
        }

        const auto remaining_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                      deadline - Clock::now()).count();
        short events = POLLIN;
        if (needs_flush) {
            // The last flush hit EAGAIN. Wake up when the socket can accept more requests.
            events |= POLLOUT;
        }
        pollfd display_poll{wl_display_get_fd(display), events, 0};
        const int timeout_ms = remaining_ms > 0 ? static_cast<int>(remaining_ms) : 0;
        const int ready_count = poll(&display_poll, 1, timeout_ms);

        if (ready_count > 0 && (display_poll.revents & POLLIN)) {
            return wl_display_read_events(display) >= 0;
        }

        // Every prepared read must end in read_events() or cancel_read(), even on timeout.
        wl_display_cancel_read(display);
        if (ready_count < 0 && errno == EINTR) {
            return true;
        }
        return ready_count > 0 && !(display_poll.revents & (POLLERR | POLLHUP | POLLNVAL));
    }

    bool wait_for_sync(const bool& completed) {
        // A stalled compositor must not block the camera loop indefinitely.
        const auto deadline = Clock::now() + sync_timeout;
        while (Clock::now() < deadline) {
            // Reading queues events. Dispatching runs their callbacks and can set completed.
            if (wl_display_dispatch_pending(display) < 0) {
                return false;
            }
            if (completed) {
                return true;
            }

            const int flush_result = wl_display_flush(display);
            if (flush_result < 0 && errno != EAGAIN) {
                return false;
            }
            if (!wait_for_events(deadline, flush_result < 0)) {
                return false;
            }
        }
        return false;
    }

    bool sync() {
        bool completed = false;
        auto* callback = wl_display_sync(display);
        if (!callback) {
            return false;
        }
        static const wl_callback_listener listener{done};
        if (wl_callback_add_listener(callback, &listener, &completed) < 0) {
            wl_callback_destroy(callback);
            return false;
        }

        const bool success = wait_for_sync(completed);
        wl_callback_destroy(callback);
        return success;
    }
};

VirtualPointer::VirtualPointer() : impl_(std::make_unique<Impl>()) {
    auto& connection = *impl_;
    connection.display = wl_display_connect(nullptr);
    if (!connection.display) {
        throw std::runtime_error("Cannot connect to Wayland display");
    }
    connection.registry = wl_display_get_registry(connection.display);
    if (!connection.registry) {
        throw std::runtime_error("Cannot get Wayland registry");
    }
    static const wl_registry_listener listener{Impl::global, Impl::removed};
    if (wl_registry_add_listener(connection.registry, &listener, &connection) < 0 ||
        !connection.sync()) {
        throw std::runtime_error("Cannot enumerate Wayland protocols");
    }
    if (!connection.manager) {
        throw std::runtime_error("Wayland compositor did not expose zwlr_virtual_pointer_manager_v1");
    }
    connection.pointer =
        zwlr_virtual_pointer_manager_v1_create_virtual_pointer(connection.manager, nullptr);
    if (!connection.pointer || !connection.sync()) {
        throw std::runtime_error("Compositor refused virtual pointer creation");
    }
    wl_registry_destroy(connection.registry);
    connection.registry = nullptr;
}

VirtualPointer::~VirtualPointer() = default;

bool VirtualPointer::move(int dx, int dy) {
    auto& connection = *impl_;
    if (wl_display_get_error(connection.display) ||
        wl_display_dispatch_pending(connection.display) < 0) {
        return false;
    }
    const auto timestamp_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                  std::chrono::steady_clock::now().time_since_epoch())
                                  .count();
    zwlr_virtual_pointer_v1_motion(connection.pointer, static_cast<std::uint32_t>(timestamp_ms),
                                   wl_fixed_from_int(dx), wl_fixed_from_int(dy));
    zwlr_virtual_pointer_v1_frame(connection.pointer);
    // Fail closed on a blocked connection; never repeatedly queue motion.
    if (wl_display_flush(connection.display) < 0) {
        throw std::runtime_error("Virtual pointer connection blocked or disconnected");
    }
    return true;
}

bool VirtualPointer::sync() {
    return impl_->sync();
}
} // namespace wgr
