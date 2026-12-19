#pragma once

#include <wgr/window_backend.hpp>
#include <optional>

// Record desktop actions in memory so tests never move a real window.
struct FakeWindow : wgr::WindowBackend {
    std::optional<wgr::WindowTarget> current = wgr::WindowTarget{"0x123", 123};
    int grab_requests = 0;
    int finishes = 0;

    void finish_grab() noexcept override { ++finishes; }

    int move_calls = 0;
    int window_x = 0;
    int window_y = 0;
    int cursor_x = 0;
    int cursor_y = 0;

    bool pointer(int dx, int dy) override {
        cursor_x += dx;
        cursor_y += dy;
        return true;
    }

    std::optional<wgr::WindowTarget> focused_floating() override {
        ++grab_requests;
        return current;
    }

    bool move(const wgr::WindowTarget& target, int dx, int dy) override {
        if (!current || *current != target) {
            return false;
        }
        ++move_calls;
        window_x += dx;
        window_y += dy;
        return true;
    }
};
