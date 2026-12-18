# Compatibility

WGR 0.0.12 targets Linux on Wayland. Camera capture and the optional preview use SDL3; desktop control is a separate, opt-in feature.

| Environment | Current status |
|---|---|
| Hyprland | Experimental pointer and window control implemented; live validation of the current revision is pending. |
| KDE Plasma / KWin | No desktop-control backend yet. |
| GNOME / Mutter | No desktop-control backend yet. |
| Sway and other Wayland compositors | No desktop-control backend yet, even if virtual pointer support is present. |
| X11 | Desktop control is out of scope. |

The supplied MediaPipe bootstrap supports Linux x86_64 with a glibc 2.28+ native SDK. Additional system shared-library dependencies may be needed. No comprehensive distribution, camera or compositor-version compatibility matrix has been validated.

## Hyprland requirements

Run WGR as the logged-in desktop user, within a Hyprland session. It needs access to the Wayland virtual pointer manager and the Hyprland IPC socket at `$XDG_RUNTIME_DIR/hypr/$HYPRLAND_INSTANCE_SIGNATURE/.socket.sock`.

Free cursor movement uses `zwlr_virtual_pointer_v1`. The backend uses Hyprland IPC for window movement, temporary floating and cursor positioning during a grab. It attempts Lua dispatch with a fallback on explicit unsupported-dispatch errors. Window focus is controlled by Hyprland; `input:follow_mouse = 1` is useful if focus should follow the pointer. WGR does not change that setting.

To diagnose problems, run:

```sh
hyprctl version
hyprctl cursorpos
./build/wgr --headless --stats --frames 300
```

Do not run WGR as root or loosen socket permissions. For window grabs, the cursor must be inside a focused non-fullscreen window. No mouse buttons are injected.

## Reporting compatibility

Include distribution, compositor and SDL3 versions, CPU, camera model, requested and negotiated frame dimensions and FPS, exact launch command and relevant terminal output. Avoid sharing private camera footage.

Test capture, recognition, pointer movement, tiled/floating grabs, focus changes, tracking loss and cancellation separately. Window restoration after IPC failure or abrupt termination is not guaranteed.

Portal/libei, additional native backends and service integration are future work. Wayland input capabilities vary by compositor; do not assume that one backend's behavior transfers to another.
