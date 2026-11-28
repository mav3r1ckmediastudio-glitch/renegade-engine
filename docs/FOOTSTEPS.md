# Player footsteps

In Studio, select a floor object and open **Surface** in the Inspector. Choose **Footsteps** to set grass, dirt, gravel, sand, mud, shallow water, snow, wood planks, stone and concrete, metal, carpet and interior, or leaves and forest floor. A selection on a parent applies to its children unless a nearer object has its own selection.

**Automatic** uses the existing impact surface where available, then checks the material and object names. An unrecognised surface sounds like stone and concrete. A shallow-water assignment describes the floor in a puddle or wading area. For a blended terrain, the runtime samples the hit object and material. It does not sample terrain paint weights or water depth.

The player advances the step rhythm with horizontal distance travelled relative to its support. Walking and sprinting draw from separate pools. Each contact selects the surface under the player and avoids the previous variant for that surface and gait. Jump takeoff and landing have separate clips. A drop from height can trigger a heavy landing. Pausing or entering a vehicle suspends the on-foot cadence.

## Project audio

The engine installs its defaults under `Content/Audio/Footsteps`. To replace a clip in one project, place a WAV at the matching path inside the project. For example, `Content/Audio/Footsteps/08 Wood Planks/wood-planks-walk-2.wav` overrides one walking variation. Trim leading silence to the contact when preparing a replacement. Test Game snapshots and Windows exports carry project replacements with them.

The shared library contains 222 recordings. Crouch steps, loops, scuffs, stops, footwear, stairs and ladder recordings are available for authored use. The player currently selects walk, run, jump-off and landing actions automatically. The eight shallow-water walk and run variations include a layer from the owner-created splash recordings in `Runtime/Content/Audio/Impacts/Original`.

## Verification

Build the `RenegadeFootstepLibraryTests` target and run `ctest -R RenegadeFootstepLibraryTests --output-on-failure` in the configured build tree. The test checks each shared file, all surface selections, undo, scene save/reload and project override discovery. For live testing, setting `RENEGADE_FOOTSTEP_TRACE` to an output file records the selected clip after each successful playback submission.
