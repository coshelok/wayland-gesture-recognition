# Gesture specification

Proposed defaults; bindings are configurable.

| Gesture | Action | Lifecycle |
|---|---|---|
| Deliberate open-palm hold | Arm input | Discrete |
| Fist hold | Disarm and cancel | Discrete |
| Horizontal swipe | Switch workspace | Continuous when supported |
| Index pointing | Move pointer | Continuous |
| Three-finger tripod | Move floating window | Begin/update/end/cancel |
| Two-finger motion | Scroll | Continuous |
| Two-hand separation | Zoom | Experimental |

## Recognition contract

Events carry a gesture identifier, monotonic timestamp, phase, confidence and normalized displacement or scale as applicable. A candidate requires sustained confidence before activation. Use hysteresis, a dead zone and cooldown to avoid repeated triggers. Tracking loss cancels active input; disarming releases held buttons. Workspace gestures must not silently become continuous if the backend supports only discrete actions.

Thresholds, timing and gesture conflicts will be tuned using real recordings and automated landmark-sequence tests. Custom gestures and two-hand tracking are later milestones.

## Implemented in 0.0.7

Only diagnostic events, not OS actions. Open palm hold (350 ms) arms; fist hold (250 ms) disarms, and a fist immediately cancels an active pinch. Pinch starts at a thumb-index gap of at most 0.24 palm widths held for 80 ms and ends at at least 0.36 for 60 ms. Pinch update events report normalized unmirrored midpoint and displacement from the start. Loss, ambiguous multiple hands, a large wrist jump, confident handedness change or a gap over 200 ms cancels and disarms. The classifier uses four non-thumb fingers for open/fist geometry. Thresholds are provisional, not calibrated confidence estimates. Discrete arm/disarm use END (completed hold); forced disarm uses CANCEL. The preview remains unchanged.

## Implemented in 0.0.8

Explicit `--window-control` maps a pinch to relative movement of the focused floating Hyprland window. Release or cancellation stops movement, without undoing completed movement. Target changes and IPC failures stop the current drag. Tiling, resize, workspace switching and pointer injection remain unimplemented.

## Implemented in 0.0.9

Five-finger gather replaces thumb-index pinch: maximum pairwise fingertip distance <=0.55 palm widths, fingertip centroid at least 0.95 palm widths from wrist, held 100 ms. Release at spread >=0.80 for 60 ms. Cursor uses palm center relative motion while armed; on grab the focused floating window must contain the cursor. The real pointer follows window displacement. No native cursor icon override or button injection. Thresholds require live calibration.

## Implemented in 0.0.12

The three-finger tripod replaces five-finger gather. Thumb, index and middle must form a cluster (maximum pairwise spread <=0.30 palm widths), its centroid must be at least 0.95 palm widths from the wrist, and a straight ring or little finger must be at least 0.45 palm widths from the cluster. Hold 100 ms to start. While active, hold thresholds relax to spread <0.45, reach >=0.80 and separation >=0.32. Failing hold thresholds for 60 ms ends the grab; a fist (all four non-thumb fingers curled) always cancels immediately. Cursor remains palm-centered. Thresholds are preliminary and subject to live testing.
