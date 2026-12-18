# Gesture specification

Proposed defaults; bindings are configurable.

| Gesture | Action | Lifecycle |
|---|---|---|
| Deliberate open-palm hold | Arm input | Discrete |
| Back of closed fist toward camera | Disarm and cancel | Discrete |
| Horizontal swipe | Switch workspace | Continuous when supported |
| Index pointing | Move pointer | Continuous |
| Closed fist | Float if tiled and move | Begin/update/end/cancel |
| Two-finger motion | Scroll | Continuous |
| Two-hand separation | Zoom | Experimental |

## Recognition contract

Events carry a gesture identifier, monotonic timestamp, phase, confidence and normalized displacement or scale as applicable. A candidate requires sustained confidence before activation. Use hysteresis, a dead zone and cooldown to avoid repeated triggers. Tracking loss cancels active input; disarming releases held buttons. Workspace gestures must not silently become continuous if the backend supports only discrete actions.

Thresholds, timing and gesture conflicts will be tuned using real recordings and automated landmark-sequence tests. Custom gestures and two-hand tracking are later milestones.

## Current controls

Hold an open palm toward the camera for 350 ms to set the reference orientation and arm. Close all four non-thumb fingers for 100 ms to start dragging. In `--window-control`, a grab over the focused non-fullscreen window enables floating mode if needed. On release or cancellation WGR restores tiling only for windows it floated. Movement follows the palm center. One uncertain finger is tolerated during a drag. Open the hand for 60 ms to release and resume pointer control.

The wrist and the bases of the index and little fingers define the palm plane. Its normal is compared with the orientation at activation. A closed fist turned edge-on pauses movement. Turn the back of the fist toward the camera for 150 ms to cancel the grab and disarm, including when no window is selected. Rotating within the image plane preserves the facing direction. Show the open palm toward the camera again to rearm.

## Previous controls

### Implemented in 0.0.7

Only diagnostic events, not OS actions. Open palm hold (350 ms) arms; fist hold (250 ms) disarms, and a fist immediately cancels an active pinch. Pinch starts at a thumb-index gap of at most 0.24 palm widths held for 80 ms and ends at at least 0.36 for 60 ms. Pinch update events report normalized unmirrored midpoint and displacement from the start. Loss, ambiguous multiple hands, a large wrist jump, confident handedness change or a gap over 200 ms cancels and disarms. The classifier uses four non-thumb fingers for open/fist geometry. Thresholds are provisional, not calibrated confidence estimates. Discrete arm/disarm use END (completed hold); forced disarm uses CANCEL. The preview remains unchanged.

### Implemented in 0.0.8

Explicit `--window-control` maps a pinch to relative movement of the focused floating Hyprland window. Release or cancellation stops movement, without undoing completed movement. Target changes and IPC failures stop the current drag. Tiling, resize, workspace switching and pointer injection remain unimplemented.

### Implemented in 0.0.9

Five-finger gather replaces thumb-index pinch: maximum pairwise fingertip distance <=0.55 palm widths, fingertip centroid at least 0.95 palm widths from wrist, held 100 ms. Release at spread >=0.80 for 60 ms. Cursor uses palm center relative motion while armed; on grab the focused floating window must contain the cursor. The real pointer follows window displacement. No native cursor icon override or button injection. Thresholds require live calibration.

### Implemented in 0.0.12

Join the thumb, index and middle fingertips for 100 ms. Keep the ring or little fingertip apart from the cluster. Both outer fingers may bend. A fist always cancels immediately.

Distances are measured in palm widths. Each of the two fingertips must be within 0.32 of the thumb. The total spread must be at most 0.42, the centroid at least 0.90 from the wrist, and at least one outer tip 0.40 or more from the centroid. Opening the palm also releases the grab after 60 ms. A hold allows spread below 0.52, reach of at least 0.80 and separation of at least 0.32.

The start and end of the 100 ms interval must meet the stricter thresholds. A brief fluctuation within the hold range is tolerated during that interval. Once active, 60 ms outside the hold range ends the grab. Cursor motion uses the palm center. Thresholds still need camera validation.
