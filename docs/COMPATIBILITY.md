# Compatibility

No compositor or distribution has been validated yet.

| Environment | Candidate integration | Status |
|---|---|---|
| Hyprland | Native IPC; plugin for deeper integration | Planned |
| KDE Plasma / KWin | Portal/libei; KWin integration | Planned |
| GNOME / Mutter | Portal/libei; shell integration if needed | Research |
| Other Wayland compositors | Capability-dependent portal/libei | Research |
| X11 | Out of scope | Not planned |

Wayland does not provide unrestricted global input injection. Portal sessions require user authorization and capabilities depend on the compositor and versions. Do not assume that emulated swipe/pinch events drive native workspace animations. Test discrete actions, pointer events, continuous gestures and cancellation separately.

A uinput fallback is optional, requires explicit permissions and is not the default. Record exact compositor, portal, libei and distribution versions when reporting results.
