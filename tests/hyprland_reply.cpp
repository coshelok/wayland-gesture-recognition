#include <wgr/hyprland_reply.hpp>
#include <unistd.h>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace wgr::hyprland_reply;

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void test_dispatch_replies() {
    require(parse_dispatch_reply(" ok\n") == DispatchReply::success, "accept a complete ok reply");
    for (const char* error : {"Invalid dispatch", "Invalid dispatcher", "invalid dispatcher",
                              "Unknown dispatcher", "unknown dispatcher"}) {
        require(parse_dispatch_reply(error) == DispatchReply::unknown_dispatcher,
                "recognize an unsupported dispatcher");
    }
    require(parse_dispatch_reply("Permission denied: unknown dispatcher") ==
                DispatchReply::permission_denied,
            "permission errors take priority over unsupported commands");
    require(parse_dispatch_reply("IPC permission denied") == DispatchReply::permission_denied,
            "recognize lowercase permission errors");
    require(parse_dispatch_reply("ok but failed") == DispatchReply::rejected &&
                parse_dispatch_reply("unknown request") == DispatchReply::rejected &&
                parse_dispatch_reply("") == DispatchReply::rejected,
            "unrelated replies cannot trigger a legacy retry");
}

std::string window(const std::string& address = "abc123", const std::string& fields =
                       "\tat: -10,20\n\tsize: 640,480\n\tfloating: 0\n\tfullscreen: 0\n") {
    const int pid = getpid() == 1 ? 2 : 1;
    return "Window " + address + " -> Example:\n" + fields + "\tpid: " + std::to_string(pid) + "\n";
}
} // namespace

int main() {
    try {
        test_dispatch_replies();
        require(trim(" \t ok\r\n") == "ok", "trim response");
        require(trim(" \t\r\n").empty(), "trim whitespace");
        const auto xy = parse_xy(" -120, 45 \n");
        require(xy && xy->x == -120 && xy->y == 45, "signed cursor coordinates");
        require(!parse_xy("1 2") && !parse_xy("1,2junk") && !parse_xy("999999999999,2"),
                "reject malformed coordinates");

        XY cursor;
        const auto batch = parse_cursor_and_window("\t-50, 120 \r\n\n\n" + window(), cursor);
        require(batch && batch->target.address == "0xabc123" && cursor.x == -50 && cursor.y == 120,
                "batched cursor and window with whitespace around the coordinates");
        require(!parse_cursor_and_window("1,2\n" + window(), cursor) &&
                    !parse_cursor_and_window("bad\n\n\n" + window(), cursor) &&
                    !parse_cursor_and_window("1,2\n\n\nInvalid window", cursor),
                "reject incomplete or malformed batch replies");

        const auto tiled = parse_window(window());
        require(tiled && tiled->target.address == "0xabc123" && !tiled->floating &&
                    tiled->at.x == -10 && tiled->size.x == 640 && tiled->size.y == 480,
                "valid tiled window");
        const auto floating = parse_window(window("0xABC123",
            "at: 0,0\nsize: 10,20\nfloating: 1\nfullscreen: 0\n"));
        require(floating && floating->floating && floating->target.address == "0xABC123",
                "valid floating window with prefixed address");
        require(!parse_window(window("0")) && !parse_window(window("abc;bad")) &&
                    !parse_window(window("12345678901234567")), "invalid window address");
        require(!parse_window(window("abc", "at: 0,0\nsize: 1,1\nfloating: 0\nfullscreen: 1\n")),
                "fullscreen window");
        require(!parse_window(window("abc", "at: 0,0\nsize: 1,1\nfullscreen: 0\n")),
                "missing floating state");
        require(!parse_window(window("abc", "at: 0,0\nsize: 1,1\nfloating: 0\nfloating: 1\nfullscreen: 0\n")),
                "duplicate floating state");
        require(!parse_window(window("abc", "at: 0,0\nsize: 0,1\nfloating: 0\nfullscreen: 0\n")),
                "zero window size");
        require(!parse_window(window() + "pid: " + std::to_string(getpid()) + "\n"),
                "never select own process");
        require(!parse_window(window() + "pid: 123junk\n"), "invalid PID");
        require(!parse_window("Invalid window"), "invalid window record");
        std::cout << "Hyprland reply tests passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
