# Renegade active handoff

## Baselines

- Merged baseline at review: `5089bb51dea15be47fcb809d5c125c4179e8e150`.
- Open alpha candidate: [PR #212](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/pull/212), reviewed at
  `941b4b758fb59f63e02d966d6821f4ee01e35f11`; locally tested implementation `bb3d4bffa877ab2dbe0cfd3bc1c8e31922e1f462`.
- This cleanup is documentation only. It does not change the tested implementation.

## Active alpha work

PR #212 covers editable Hub examples, Render styling, stock example collision
and Canopy placement, terrain and mesh footsteps, Test Game pointer bounds, and
Assistant guidance. Use [the exact candidate diff](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/compare/5089bb51dea15be47fcb809d5c125c4179e8e150...941b4b758fb59f63e02d966d6821f4ee01e35f11)
for its changed files. Local candidate evidence is in the [pinned handoff](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/blob/941b4b758fb59f63e02d966d6821f4ee01e35f11/HANDOFF.md#alpha-example-and-test-game-ci-preflight):
61 CMake source contracts, 108 Assistant knowledge tests, and Release example
repair/reload, collision and lookout walk checks passed on the implementation above.

## Before testing or shipping this candidate

1. Recheck the current PR head. Verify hosted Studio and Runtime Debug and
   Release evidence against that exact candidate. The [Windows baseline](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/actions/runs/46997045780)
   and [Studio workflow](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/actions/runs/46997045758) are separate evidence.
   An earlier green build does not clear this gate.
2. With optimised binaries, regenerate the example projects and Assistant index.
   Check a clean profile and reuse of an edited example without overwriting it.
3. Still needs live acceptance: Hub and Render visuals, Test Game caption clicks,
   footstep playback and Canopy ladder climbing. Do not infer these from a source check.

Merging or releasing tester builds is a separate decision.

## After alpha

Start with the [editable-example refactor brief](docs/HUB_EXAMPLE_REFACTOR.md).
Keep new entries here short and move closed evidence to dated notes or PRs.
[Historical handoff through PR #212](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/blob/941b4b758fb59f63e02d966d6821f4ee01e35f11/HANDOFF.md) is retained in Git at its
original path, with the original evidence and anchors unchanged.
