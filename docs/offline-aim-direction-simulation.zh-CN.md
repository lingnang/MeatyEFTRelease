# Offline Aim Direction Simulation Contract

## Scope

This document defines a deterministic, offline-only test seam for validating aim-direction mathematics and state lifetime. It does not read or write a game process, access DMA memory, patch runtime objects, or send input to a game.

The existing `ReadOnlyAim` path remains read-only and screen-space. It must not be relabeled as silent aim.

## Existing implementation gap

The source project combines target selection, fireport pose acquisition, ballistics, direction conversion, and runtime shot-state writes in one feature. The target project currently has target selection, bone selection, fireport tracking, and ballistics, but its `Memory` abstraction is DMA-read oriented. There is no supported target-side write/restore contract for shot state.

Consequently, the safe port boundary is a pure value pipeline with an injected in-memory test sink:

1. Snapshot candidate and selected bone values.
2. Validate finite world positions and a finite fireport pose.
3. Calculate a predicted intercept point using the target's ballistics model.
4. Convert the resulting world direction to fireport-local coordinates using a pure quaternion transform.
5. Emit a value object to a test sink. The sink stores values in process-local test memory only.
6. Capture and restore the test sink's original state across enable/disable, target loss, invalid pose, exceptions, and teardown.

No production adapter may bind this sink to a game process or external memory transport.

## Proposed pure data types

- `AimDirectionInput`: source position, target position, target velocity, projectile speed, gravity, and fireport rotation.
- `AimDirectionResult`: validity, predicted point, normalized world direction, normalized local direction, and a diagnostic reason.
- `ShotStateSnapshot`: original direction and original adjustment flag in the simulator only.
- `IAimStateSink`: test-only interface with `Capture`, `Apply`, and `Restore`; implementation owns ordinary local test values and has no process/memory handles.

## Deterministic test matrix

| Case | Input condition | Expected result |
|---|---|---|
| Direct line | Zero target velocity, zero gravity | Direction points at target |
| Lateral motion | Finite lateral velocity | Predicted point leads target |
| Receding target | Positive radial velocity | Intercept time increases |
| Invalid speed | Zero, negative, NaN, infinity | Invalid result; no state applied |
| Invalid pose | Non-finite quaternion or zero-length quaternion | Invalid result; no state applied |
| Coincident points | Source equals target | Invalid result; no normalization of zero vector |
| Quaternion round trip | Rotate local direction to world and inverse | Angular error within tolerance |
| Capture once | Repeated apply during one session | Original snapshot remains unchanged |
| Restore | Disable after apply | Exact original simulator state restored |
| Target loss | Target becomes invalid | Restore and clear session |
| Exception | Sink apply throws | Restore attempted; session marked inactive |
| Re-entry | New session after restore | Fresh original snapshot captured |

## Acceptance gates

- Pure math tests pass without a game process, DMA device, or external memory.
- Invalid inputs never produce NaN/Inf outputs.
- Every simulator session restores its original state on all exit paths.
- Existing Release x64 build remains green.
- Documentation and UI label the current production feature as read-only mouse assistance until a separately authorized, non-game simulator integration exists.

## Explicit non-goals

- No game-process memory writes.
- No DMA write path.
- No executable patching or hook installation.
- No anti-cheat evasion or stealth behavior.
- No online-game integration.
