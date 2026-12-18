# Aim compatibility acceptance matrix

This document records the source-to-target port status between
`lingnang/eft-dma-radar` and `lingnang/MeatyEFTRelease`. It distinguishes
code-level compatibility from runtime validation; a successful Windows build
does not prove live-game behavior.

## Compatibility matrix

| Area | Source behavior | Target behavior | Status |
|---|---|---|---|
| Execution model | Source writes predicted shot direction and weapon animation fields (silent aim) | Target `ReadOnlyAim` only moves the screen-space pointer through the input device; it does not write shot-direction or weapon-memory fields | Intentional architecture boundary; not 1:1 feature parity |
| Target filtering | Active hostile players; excludes BTR operators | Excludes local, friend, dead, exfiltrated, BTR and same-group players | Partial: hostile/friend semantics need runtime comparison |
| Target lock | Clears lock when target dies or becomes invalid; can relock | Clears stale instance and falls back to the current best candidate | Code fix applied; runtime lifecycle test pending |
| Bone selection | Source Unity transform IDs | Compact `boneListIndexes` slots | Explicit legacy mapping added for supported bones |
| Velocity | Multiple memory probes, then >=30 ms bone-position delta fallback; applies travel time plus latency and scale | Tracked world velocity plus per-instance >=30 ms bone-position delta fallback; applies migrated latency/scale and sample age | Partial: source-specific memory probes and patch-loop timing are not equivalent |
| Velocity freshness | Source uses cached/probed values and sampled fallback | World velocity accepted for at most 250 ms; sampled velocity used when direct value is stale/invalid | Code path aligned in principle; live velocity validation pending |
| Ammo selection | Source resolves the loaded ammo template through `MagazineManager.GetAmmoTemplateFromWeapon` | Target inspects chamber, magazine stacks and cylinder-style chambers to resolve an ammo template | Different retrieval implementation; chamber/reload edge cases need runtime validation |
| Muzzle velocity | Ammo initial speed multiplied by base weapon modifier plus recursively summed attachment modifiers | Same base + recursive attachment percentage model; traversal is bounded to depth 8 / 64 items and modifier refreshes every 10 s | Algorithm aligned with safer traversal bounds; attachment edge cases need runtime comparison |
| Ballistic integration | 10 ms step, 1300 iterations, gravity -9.81, 79-row G1 table and fixed 0.05-Mach index lookup | Same constants, exact 79-row table and source lookup semantics | Matched at code level |
| Ballistic interpolation | Detects radial-distance crossing, then binary-searches interpolated Z against shot distance with 0.001 tolerance | Same crossing and Z-axis binary-search contract | Matched at code level |
| BC boundary | Source accepts BC = 0 in `IsAmmoValid` although its drag scale divides by BC | Target rejects BC <= 0 and non-finite values | Target guard retained; safer, not bit-for-bit compatible |
| No ballistic solution | Source output defaults to zero drop/time | Target result marks simulation invalid | Caller now falls back to unadjusted bone position instead of dropping the target |
| Aim movement refresh | Source updates on its own loop | Camera and Fireport publish independently | Gate corrected to skip only when both versions are unchanged |
| Aimview locked target | Source uses a dedicated locked-player paint | Target now highlights active locked target in blue and adds a head ring | Code restored; visual runtime check pending |
| Aimview loot/containers | Skia-specific visibility/filtering and geometry | Target RadarStyled markers and target loot filters/distances | Functional overlap, not pixel-identical |
| Corpse owner label | Source displays corpse owner | Target now appends corpse owner name | Restored |

## Legacy configuration import

When a config has no native `aimGlobals` object but has the source project's
`dmaToolkit.aimbot` object, the loader imports these fields. A flattened
root-level `aimbot` object is also accepted for third-party converted exports:

| Source key | Target key | Conversion |
|---|---|---|
| `enabled` | `aimEnabled` | Boolean copy |
| `fov` | `aimFOV` | Clamp to 1–200 |
| `distance` | `aimDistance` | Clamp to 1–2000 |
| `targetingMode` | `targetMode` | Source FOV=1/CQB=2 becomes target FOV=0/CQB=1 |
| `bone` | `pmcBone` | Unity transform ID mapped to target compact bone slot |
| `headshotAI` | `aiBone` | Head when true; mapped source bone when false |
| `disableReLock` | `disableReLock` | Stop reacquiring after a locked target is lost until the aim key is released |
| `leadLatencyMs` | `leadLatencyMs` | Clamp to 0–250 ms and add to ballistic travel lead |
| `leadScale` | `leadScale` | Clamp to 0–3 and multiply velocity lead |
| `silentAimCfg.safeLock` | `safeLock` | Keep lock only while at least one valid target bone remains inside FOV |
| `silentAimCfg.autoBone` | `aimClosestBoneToFireport` | Closest supported target bone to the aim reference; target uses a compact 12-bone set |

Supported source bone IDs: pelvis 14, head 133, neck 132, spine 29/36/37,
left forearm 92, left palm 94, right forearm 113, right palm 115,
left thigh 16, left foot 18, right thigh 21, right foot 23. Unknown IDs fall
back to Spine rather than being cast into an unrelated target enum.

The native `aimGlobals` block takes precedence if both formats are present.
The source repository stores this object under `dmaToolkit.aimbot` (not at
the JSON root); the loader and regression fixture use that exact nesting.
The source's memory-write silent-aim execution path is intentionally not
ported into the read-only target architecture. Consequently, this branch does
not reproduce shot-direction writes or weapon-animation field changes. The
following source setting also has no equivalent target behavior and is
intentionally not copied: `randomBone` (the target has no shot-index-driven
bone switching lifecycle). Source `headshotAI` is represented by selecting Head for AI;
this does not reproduce the source's full dynamic/random bone behavior.

The import enables target prediction and target locking to match the source's
automatic prediction and persistent-target behavior. The target's 79 G1 table
rows were compared against the source and match exactly. It also migrates latency,
lead scale, SafeLock, AutoBone and DisableReLock settings. When valid ammunition data is available, lead uses travel time plus the configured
latency and sample age. If ammunition
data is missing or the trajectory solver cannot produce a result, ordinary
target selection remains available without ballistic adjustment.

## Regression coverage

`tests/run-aim-compat-tests.py` compiles the production legacy conversion
helpers and `Ballistics.h`, then checks:
- supported and unknown source bone IDs;
- source/target FOV and CQB enum conversion;
- AI headshot mapping and numeric clamps;
- zero/near-zero distance, zero BC, non-finite speed, source G1/interpolation guards, and 25/100/300/800 m trajectories;
- prediction fallback, sampled velocity wiring and Aimview lock-highlight
  integration guards.

The Windows Release workflow runs this regression test before MSBuild.

## Remaining acceptance work

- Verify source and target ammunition/attachment velocity calculations with
  representative weapon and ammo snapshots, especially chamber/magazine transitions, deeply nested attachments and cache refresh timing.
- Compare target velocity tracker output against source observed movement
  velocity and bone-delta samples in a controlled test environment.
- Compare numerical outputs over representative ammo and short/medium/long ranges; the source interpolation algorithm has now been ported, but runtime numerical parity still needs validation.
- Validate the migrated latency/scale, SafeLock and DisableReLock behavior in a live controlled test.
- Validate friend/hostile classification, lock reacquisition, Aimview markers,
  loot filtering and container visibility against runtime captures.
- Run the complete Windows Release build and the new regression job on the
  latest branch head.
