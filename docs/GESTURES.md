# Gesture specification

Proposed defaults; bindings are configurable.

| Gesture | Action | Lifecycle |
|---|---|---|
| Deliberate open-palm hold | Arm input | Discrete |
| Fist hold | Disarm and cancel | Discrete |
| Horizontal swipe | Switch workspace | Continuous when supported |
| Index pointing | Move pointer | Continuous |
| Thumb-index pinch | Press or drag | Begin/update/end/cancel |
| Two-finger motion | Scroll | Continuous |
| Two-hand separation | Zoom | Experimental |

## Recognition contract

Events carry a gesture identifier, monotonic timestamp, phase, confidence and normalized displacement or scale as applicable. A candidate requires sustained confidence before activation. Use hysteresis, a dead zone and cooldown to avoid repeated triggers. Tracking loss cancels active input; disarming releases held buttons. Workspace gestures must not silently become continuous if the backend supports only discrete actions.

Thresholds, timing and gesture conflicts will be tuned using real recordings and automated landmark-sequence tests. Custom gestures and two-hand tracking are later milestones.
