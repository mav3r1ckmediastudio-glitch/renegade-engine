# Editable example preparation: post-alpha refactor

## Goal and scope

Preserve the Project Hub behaviour accepted for alpha while making copy and
reuse testable without Studio or a GPU. Start from the accepted alpha commit,
not this documentation branch. Record the exact starting SHA and compare the
live workflow before and after. Do not merge this work into the overnight alpha PR.

The review located the current implementation in
[StudioApplication.cpp](https://github.com/mav3r1ckmediastudio-glitch/renegade-engine/blob/941b4b758fb59f63e02d966d6821f4ee01e35f11/Studio/src/StudioApplication.cpp#L13994-L14106).
`PrepareHubExample` and `PollHubExample` combine project inspection,
reuse by project ID, async file staging and publishing, recents and Hub UI.

## First implementation

- Extract the non-UI workflow into a small Studio-side module with explicit stock
  and editable roots. Initially keep UI messages, pending-job ownership and
  polling, recording recents, selection and **Open Project** in Studio.
- Reuse the existing project inspection and identity rules. Keep filesystem work
  off the UI thread. Keep staging on the destination volume, cleanup after
  failure, no overwrite of an existing project and rejection of a mismatched ID.
- Do not change project format, visible defaults, example content, saved
  projects, or unrelated Studio/EngineBridge code. Record independently any
  defects found while writing regression tests rather than silently broadening scope.

## Acceptance

1. Fresh profile: a stock example creates one editable copy, registers it under
   **Available Projects**, shows the path and opens only after **Open Project**.
2. Existing project: applying a local edit and selecting the stock example again
   reuses the editable project without overwriting the edit. Verify both a recent
   match and reuse from the default destination.
3. Failure cases: rejected/mismatched project, unavailable destination and
   simulated copy failure leave stock files and existing edits untouched, clean
   up any owned staging directory, and leave no new project selected. An
   overlapping publication does not replace a valid editable copy.
4. Run filesystem regression tests in temp directories, then a Windows Studio
   smoke test using a fresh and an existing profile. Record exact commands and
   results. Preserve any source-contract coverage affected by moving code.
   Do not claim full approval without owner-visible smoke evidence.
