# Native startup handshake — V5.12

## Scope

The native Studio path is logo reveal, first-run developer name when needed, identity movie, personalized welcome, explicit Enter Hub, and a split iris over the actual Project Hub. Both movies have their own Skip button and fresh Escape key. Skipping the identity movie still stops at the welcome.

The approved V5.12 movie is 1920×1080 at 60 fps, with 600 frames over ten seconds and the original soundtrack's 50 ms lead-in. V5.11 is superseded because its collar labels overlap the ring and bolts. The presentation uses native Win32 windows, Media Foundation playback and GDI compositing of the rendered plate. The moving halves are rendered imagery, not new runtime 3D geometry. No browser, WebView or image of the Hub is used.

## Assets and packaging

Runtime names remain Content/startup/renegade_logo_reveal_v2.mp4, renegade_identity_handshake_v1.mp4 and renegade_identity_handshake_final.bmp. The final bitmap was decoded from the approved movie's final frame. The startup asset contract checks:

| Asset | SHA-256 |
|---|---|
| Identity movie | 17b3e3ca81ad95872deda50e782a382bf9579d7774a350eb6b010e0ae2b1dde6 |
| Final bitmap | 0544fd40ea95d3a30518ef0e1e9ab3ecb479c0c76a43bc1889f78b62e71bfd51 |

CMake and the Windows packaging script retain these destinations. Wicked remains pinned at 82557d439a41d104f559b0d3134d160b7bf6154e. Existing configure-time dependency patches are outside this change. Asset distribution remains governed by the existing licensing policy.

## Integration decisions

- The identity movie has no end fade to black. The welcome paints before the Media Foundation surface is released.
- Enter Hub requires a press and release inside its button or a fresh Enter after the welcome becomes ready. Outside presses, capture cancellation and repeated keys cannot accept it.
- Separate clean-iris and welcome surfaces prevent greeting letters moving with the metal. The complete welcome fades over the iris. The first transition frame preserves the accepted welcome exactly.
- Layout is fitted to the Studio client. The real Hub renders behind the transition with its actions blocked until opening completes.
- StartupInputRoute is shared by the actual message loops and tests. It handles child-targeted keyboard messages, restores focus only when Studio owns the foreground, and rejects rendering after the parent is destroyed or WM_QUIT is observed.
- Destroying a prompt, welcome or iris cancels that stage and clears native handles. It is not successful acceptance. All rendering fallbacks check the parent lifetime. A new identity reaches the Hub even if a cosmetic stage fails.
- New hover/click/mechanical sound effects are not included. The approved cinematic audio is preserved.

## Fast verification

The standalone target compiles the real production startup components and Windows system libraries without Wicked or EngineBridge. From the repository root on Windows:

~~~powershell
cmake -S Tests/StartupStandalone -B BUILD/startup-preflight -A x64
cmake --build BUILD/startup-preflight --config Debug --target RenegadeStartupHandshakeTests --parallel 1
ctest --test-dir BUILD/startup-preflight -C Debug --output-on-failure --no-tests=error
cmake --build BUILD/startup-preflight --config Release --target RenegadeStartupHandshakeTests --parallel 1
ctest --test-dir BUILD/startup-preflight -C Release --output-on-failure --no-tests=error
~~~

Both existing Studio CI configurations run this preflight before the full engine build. The same native and asset tests are in the normal aggregate test graph. No existing gate or test was removed. The standalone CI step has a five-minute ceiling; its deterministic native test has a 30-second limit.

Default coverage includes native windows, name normalization and save/reopen in an isolated profile, button gestures, capture cancellation, keyboard routing and repeat rejection, aspect-fitted resize, minimize/restore, missing assets, owner destruction, transition timing, exact initial pixels and exclusion of greeting text from moving iris pixels. The environment override is checked before preference access and restored afterwards. Window lookup is restricted to the test thread and owner.

Foreground activation and real movie/audio playback are explicit additional tests on an interactive, playback-capable desktop:

~~~powershell
BUILD/startup-preflight/Release/RenegadeStartupHandshakeTests.exe Studio/assets/startup --media
~~~

Unavailable foreground setup or playback capability fails that mode. The activation fixture can use a genuine click confined to its own test window to establish foreground; the subsequent Enter Hub regression dispatches production button/key messages. It is not a full Studio renderer test. CI runs the deterministic mode, which needs no audio endpoint. The existing startup-smoke mode constructs StudioApplication only; it is not full startup acceptance.

## Review and evidence

The 1 December 2026 audit used independent media/transition, prompt/test and CI/packaging reviews, followed by integration review. It found and corrected text in the moving iris, rendering after close, stale handles, focus restoration, minimized popups and missing CI registration.

Before those corrections, all 63 existing CMake source contracts, ProtectedImporterSourceContract, the 84-case AssistantWorkflowSuite and AssistantPackagedKnowledgeTests passed. Approved asset hashes matched. Evidence is under BUILD/startup-native-check/ci-*20261201.*. The earlier manual 38-check pass predates these corrections and does not validate them.

Final commands, results and implementation identity are recorded in HANDOFF.md. Full local engine compilation previously stopped with compiler access violations. The owner confirmed an Intel CPU fault. Do not resume a full local build or treat partial object files as a release receipt.

## Owner-review activation correction — 1 December 2026

PR #209 passed all four hosted checks and merged as `70e60791f9d7e105b45d9a134f1bfe04c17de01e`. Its CI Release package uses synthetic merge `0efbc0223bd200d577ba216abfd6cd6cc8ee00b8`; both have tree `30d5262422a9a6b1f860cf1f9f8fe25f15e72644`. The owner liked the presentation but found that Enter Hub opened the iris onto black until an additional mouse click. This observation keeps full native-interaction acceptance open despite the CI pass.

Local correction `727488de0375fa0048c632b61a1208ae8bcc1051` activates the Studio owner only on explicit welcome acceptance. A scoped rendering override supplies Hub frames before and during the iris and after the final swapchain rebind, with Hub input blocked until that last frame. The prior activity policy is restored after each call, including exceptions. This does not change the movies, permanently enable background rendering, or change the Wicked pin.

The strict activation regression failed on the old source with 92 passes and the two mouse/keyboard owner-focus failures. The correction passes 65 deterministic checks plus the asset contract in both Debug and Release (2/2 CTests each), 100 explicit interactive/media checks, and the modified Studio entry translation unit's Release syntax check. An independent source review checked the protected flag access, activation failure and final swapchain rebind. Exact commands, source hashes and limits are in `docs/evidence/startup-activation-20261201/results.json`.

This correction remains local for inclusion in the planned asset-integration PR. No separate push, PR or CI run was made. The full patched Studio binary has not been linked or visually accepted; use the combined Release package to verify one real Enter Hub click followed by no further input, including an initially inactive Studio and switching away during the iris.

## Remaining full Studio acceptance

Use the complete CI-produced Release package on supported hardware. Check saved-name and isolated first-run startup, both movie skips, welcome keyboard and mouse acceptance, original audio and 60 fps playback, no black flash or duplicate iris/text, the actual Hub and working controls after opening, resize/maximize, minimize/restore, closing during every stage and missing-asset fallback. Review Saved/Diagnostics/PR58Gate2AStartup.log through PR58Gate2DStartup.log alongside visible behavior.

Component tests do not establish full Studio visual, performance, owner acceptance or release-distribution approval. The cinematic's existing visual acceptance is retained; the native interaction needs its own final inspection.
