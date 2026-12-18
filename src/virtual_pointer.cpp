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

    // A round trip with a bounded wait, so a stalled compositor cannot
    // indefinitely block camera processing or grab initiation.
    static void done(void* data, wl_callback*, std::uint32_t) { *static_cast<bool*>(data) = true; }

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
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
        bool success = false;
        while (std::chrono::steady_clock::now() < deadline) {
            if (wl_display_dispatch_pending(display) < 0) {
                break;
            }
            if (completed) {
                success = true;
                break;
            }
            const int flush_result = wl_display_flush(display);
            if (flush_result < 0 && errno != EAGAIN) {
                break;
            }
            // Prepare/read pairs prevent dispatch from unexpectedly blocking.
            if (wl_display_prepare_read(display) != 0) {
                continue;
            }
            const auto remaining_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                          deadline - std::chrono::steady_clock::now())
                                          .count();
            pollfd display_poll{wl_display_get_fd(display),
                                static_cast<short>(POLLIN | (flush_result < 0 ? POLLOUT : 0)), 0};
            const int ready_count =
                poll(&display_poll, 1, remaining_ms > 0 ? static_cast<int>(remaining_ms) : 0);
            if (ready_count > 0 && (display_poll.revents & POLLIN)) {
                if (wl_display_read_events(display) < 0) {
                    break;
                }
            } else {
                wl_display_cancel_read(display);
                if (ready_count < 0 && errno == EINTR) {
                    continue;
                }
                if (ready_count <= 0 || (display_poll.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                    break;
                }
            }
        }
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
