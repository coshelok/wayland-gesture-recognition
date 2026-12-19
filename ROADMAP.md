# Roadmap

For setup, see the [README](README.md). The [gesture guide](docs/GESTURES.md) describes the current controls. The [changelog](CHANGELOG.md) records the history of each version.

## Next priorities

WGR already tracks hands locally, shows an optional preview and recognizes gestures. Window control on Hyprland is experimental. Test the camera modes, gesture thresholds, pointer movement and window grabs on real hardware. Improve graceful shutdown and recovery of temporarily floating windows.

## Validation targets

These are goals for testing. Results still need to be measured.

- Aim for 30 processed frames per second on representative hardware. Report camera FPS and inference FPS separately.
- Measure the median and 95th percentile of the time from camera capture to desktop command. Aim for a median below 100 ms.
- Measure CPU and memory use. Record the hardware, camera mode, command and test procedure so others can repeat the measurements.
- Measure correct recognition and false activation rates on a documented test set.
- Check cancellation and restoration of the original window mode after tracking loss, focus changes, IPC failures and shutdown.

## Future work

- Add calibration, custom gesture bindings, at least three configurable desktop actions and tests using recorded landmark sequences.
- Check desktop capabilities and evaluate other compositor backends, portals and libei.
- Explore a session service, optional autostart, settings UI, diagnostics and profiles.
- Keep camera processing local and exclude raw video from diagnostics by default. Make activation visible and provide an immediate manual stop. Validate accessibility with users before making claims about assistive use.
- Verify supported environments, package dependencies and finalize project and asset licensing before a stable release.

Dates and future version numbers are open.
