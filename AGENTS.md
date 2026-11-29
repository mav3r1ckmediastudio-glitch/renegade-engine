# Renegade Repository Instructions

These rules apply to Codex and other coding agents working in this repository.

## Canonical context

Read these files before changing code:

1. `README.md`
2. `docs/PROJECT_CHARTER.md`
3. `docs/ARCHITECTURE.md`
4. `docs/ROADMAP.md`
5. `HANDOFF.md`
6. The relevant rows in `docs/FEATURE_MATRIX.csv`

The repository is project memory. Do not rely on an earlier chat as the only
source for a requirement or decision.

## Scope and architecture

- Wicked Engine is pinned at the commit recorded in `docs/UPSTREAM_SYNC.md`.
- Prefer changes in `Studio`, `EngineBridge`, `Runtime`, `Tools`, or `Tests`.
- Do not modify the `WickedEngine` submodule pointer or upstream source without
  an approved upstream-sync task or documented core-patch decision.
- UI code must call stable bridge services; it must not spread direct Wicked
  internals through panels.
- Keep work bounded to one clear outcome with acceptance criteria.
- Do not silently broaden platform scope beyond Windows x64/DX12.

## Studio wizard authoring

Guide creators on the screen where they perform the task. Use the shared control tour to dim the surrounding interface, outline the live choice or control, and attach an instruction to it. Keep the highlighted controls usable and let creators exit and replay guidance. Verify the real path from entry to completion in Studio. See docs/UI_DESIGNER_GUIDANCE_RELEASE_REQUIREMENTS.md.

## Required completion evidence

- Build or test the intended configuration when the environment supports it.
- Record exact commands and results.
- Test save/reload for serialized editor state.
- Test the standalone player for gameplay-facing changes.
- Require visual inspection for visual results.
- Compare parity claims with the original Wicked Editor.
- A visual or behavioural failure overrides nominal automated success.

## Handoff

Before handing work to another AI or human:

- Update `HANDOFF.md` with the exact commit, changed files, commands, results,
  risks, and next task.
- Update `docs/FEATURE_MATRIX.csv` for any feature exposure change.
- Update architecture decisions when a durable choice changes.
- Do not mark a release gate complete until a different AI or human verifies
  the exact commit using `docs/VERIFICATION_CHECKLIST.md`.

Never put secrets, credentials, personal access tokens, or machine-specific
absolute paths in committed files.

## Editor performance guardrails
- Point membership/visibility checks must use native component lookups or a validated index. Never enumerate all scene entities or build an entity set per marker, light or point query.
- Whole-scene discovery and derived-list rebuilds require an actual content/lifecycle change or explicit operation. Do not hide stale state with a slower update timer.
- Preserve direct native mutation, import, delete, Undo/Redo, clear and reload correctness when introducing caches. Transform or lighting-value edits do not justify rebuilding an asset inventory.
- Keep the instrumented EditorPointLookupWorkProbe and marker source contract passing. Validate performance changes in a populated owner project at matched camera, quality and VSync settings; empty-scene FPS alone is insufficient.
