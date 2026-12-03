# AI and Human Workflow

## Principle

The repository—not an AI conversation—is the project memory. Codex, ChatGPT,
Claude, and humans work from the same committed requirements and evidence.

## Task contract

Each task must provide:

- One bounded outcome.
- Starting branch and exact commit.
- Files or subsystem in scope.
- Acceptance criteria.
- Required build, test, visual, and documentation evidence.
- Explicit exclusions.

A normal work unit should fit approximately one to three focused days.

## Implementer workflow

1. Read `AGENTS.md` and the active `HANDOFF.md`; open architecture/ADR files or
   feature-matrix rows only for the work in scope. Follow historical evidence
   links only when they answer a question.
2. Confirm the exact starting commit and working tree.
3. Implement only the bounded outcome.
4. Add or update tests and documentation with the change.
5. Run the required checks.
6. Keep `HANDOFF.md` to one page: record the exact candidate, verified and open
   checks, risks, and the next action. Link detailed commands, changed files and
   completed evidence in the PR, a dated note, or a pinned commit.
7. Identify anything not tested rather than implying success.

## Verify claims about Wicked against the pin

Every statement about how Wicked behaves must be read in `/WickedEngine` at the
pinned SHA before it is relied on. Two Phase 3 build cycles were lost to this:

- A third-party documentation site indexed an older commit and described an
  implementation, symbols, and line numbers that do not exist in the pin. See
  `docs/UPSTREAM_SYNC.md`.
- An assumption about Wicked's frame structure — that a virtual render hook
  returns with attachments still bound — was written into a code comment as
  though it were established fact, and the feature silently rendered nowhere.

An assumption recorded confidently is more dangerous than an open question. If
a claim has not been read in the pinned source, mark it unverified in
`HANDOFF.md` rather than stating it.

## Verifier workflow

Release-gate work must be checked by a different AI or human:

1. Check out the exact implementation commit.
2. Review requirements and diff without relying on the implementer's chat.
3. Run `docs/VERIFICATION_CHECKLIST.md`.
4. Record PASS, PASS WITH LIMITATIONS, or FAIL with evidence.
5. Turn failures into bounded follow-up tasks.
6. Do not hide implementation fixes inside verification unless explicitly
   reassigned as implementer.

## Handoff requirements

`HANDOFF.md` must always state:

- Exact branch and commit.
- Phase and task outcome.
- Changed files.
- Commands and observed results.
- Unverified claims.
- Known risks.
- Next bounded task.

## Conflict prevention

- `AGENTS.md` and `CLAUDE.md` point to the same canonical documents.
- Durable decisions belong in ADRs, not tool-specific prompt files.
- Do not overwrite another agent's uncommitted work.
- Re-read upstream state before external writes.
- Never commit credentials, private tokens, personal data, or hidden reasoning.


## Documentation closeout and current-state reconciliation

At each feature integration, reconcile current README/status/roadmap, architecture,
handoff, feature rows and affected creator/API guides. Replace superseded current
claims rather than appending another candidate note. Link immutable failed/accepted
receipts with their original commit and scope; keep implementation, CI, owner
acceptance, independent review and distribution status distinct.

Use CURRENT_STATUS.md and docs/README.md to identify current guidance. Check the
actual gitlink and build-script pin before changing pin text. A historical row's
evidence pin is not automatically the current engine baseline.

For an explicitly owner-authorized CI-free documentation pass, use a separate
docs branch and a [skip ci] commit; do not modify workflows/protection or manually
dispatch CI. Run applicable local link/encoding/source/assistant checks and record
their results. Skipped checks are not green checks. Preserve the skip marker in
a later merge commit if the owner also wants that merge to avoid CI.
