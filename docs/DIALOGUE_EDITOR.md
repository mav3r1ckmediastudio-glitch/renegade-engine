# Dialogue Editor

The 22 December Studio update keeps conversation data, display assignments and
the in-game renderer compatible. For the original November review, see the
[native review receipt](evidence/dialogue-editor/README.md).

## Creator workflow

Open **Add > Dialogue Editor**. The outline and the selected line share the top
of the editor. The player preview sits below them. Save and NPC assignment stay
in the footer.

1. **Write a conversation.** In an empty project try the Gate Guard example or
   press **New** for a blank conversation. You can replace the untouched example
   immediately. Save or discard your own changes before switching. Choose a
   spoken line and add a player reply. Select the reply and use **Add response**
   to create the next NPC line, or pick an existing line in **Continue to**.
2. **Find a line.** Enter a speaker name or part of a line or reply in **Find**.
   Enter or **Next** moves to a match, opening any folded parents. Repeat to
   cycle through the outline. Open Advanced to search the extra rule rows.
3. **Try the replies.** Choose a reply in **Live preview**. When a branch ends,
   choose **Restart** to take a different route. The voice controls belong to
   the selected NPC line. Leave a line unvoiced for text-only dialogue.
4. **Attach to an NPC.** Pick an NPC or scene object beside **Save**.
   **Save & attach** saves the conversation, assigns it and saves this level.
   **Test in game** performs the same saves and launches Test Game. Save the
   level once to enable this action. Approach within three metres of the NPC
   and press Interact (E by default).

Tools and fields provide hover tooltips. Buttons have distinct hover, pressed
and disabled appearance; activation follows one mouse-release gesture. No script
is needed for ordinary lines and replies. Assignment uses normal scene Undo/Redo.
Conversation edits use their own bounded Undo/Redo and explicit Save/Discard.

**Advanced** starts closed on each fresh visit. It reveals outcomes, conditions, actions and one-time replies in the
same script workspace. Enabling it expands the reply branches and, when an NPC
line with replies is selected, selects its first reply so the actual rule controls
appear immediately. Select an outcome to edit its actions. A line with no replies
shows guidance to add/select a player reply. Turning Advanced off preserves the
data; conditional replies retain a quiet summary and a Show in Advanced button.
Conditions support flag equality, minimum values and player inventory item counts.
An outcome can match all or any conditions. The final unconditional Otherwise is
mandatory. Outcomes are evaluated in order. Add Outcome inserts before Otherwise.
Flags and values are project-session dialogue memory; flags use integer 0/1.
An event action sends `dialogue.action` with a `key:value` payload through the
existing governed creator event queue. Creator Lua can also start/stop authored
conversations and read/write this same memory; see [Dialogue scripting](DIALOGUE_SCRIPTING.md).
There is no claim of built-in quest, gate, item-giving or reputation services.
Runtime accepts one event per outcome to preserve atomic queue admission.

Preview uses the same conversation evaluator and **ScreenRenderer** as Runtime.
The optional permit checkbox appears for authored has_permit rules and changes only isolated preview memory. Preview
events are simulated without changing the live scene. Preview starts when
the editor opens. Valid edits refresh the preview without Save, preserving the
current line, test memory and voice visit. Unfinished fields retain the last
valid preview and show a hint; deleting the displayed line returns to the opening.
Restart explicitly resets test progress. Saving and Test in game persist assets;
an already running Test Game uses its isolated launch snapshot.

The owner rejected the original turquoise outline UI. The revised workspace
uses Studio's opaque dark palette and orange accent, native default font family,
16-point headings, 14-point controls and 18-point script rows. The Advanced button
adds rules in place. Row drawing, picking and scrolling share one geometry;
section backgrounds are painted before controls. New in-game panels default to
opaque with orange accents. Presentation font size and optional in-game opacity
are under Advanced; neither changes the editor shell.

Select an NPC line and use **Add voice clip...** to browse local WAV/OGG recordings.
The recording is validated, copied into Content/Audio/Dialogue without overwriting
other clips and attached to that line. **Open voice folder** exposes the project's
recordings; after adding files externally, **Refresh clips** updates the list.
Choose **No voice (text only)** for silent lines. New lines are text-only, and
editing text does not generate or replace audio. **Play this line** auditions the
selected section; Restart returns to the opening. The same clip plays
in the editor and Runtime through the existing Voice mixer bus. Changing line or
closing the conversation stops the previous clip; pagination does not restart it.
Silent lines remain valid. Missing clips/audio devices leave text usable and log
the audio problem. Save registers clip dependencies for packaging; Test Game
copies them into its project snapshot. Dialogue format 2 adds optional voice paths
and retains format-1 reading. Voice references cannot leave project Content.

## In-game behaviour

An assigned NPC/object within three metres offers a prompt naming the project's
actual Interact key, for example **Press E to talk to Gate Guard**. Player Start
markers are excluded from NPC selection and Runtime dialogue targets. Interact
uses the project's existing binding. The dialogue owns movement/look/combat input
until it closes; Escape closes it without also opening Pause. Mouse replies,
arrow/D-pad navigation and Enter/controller activation use shared native Screen
surfaces. Four replies appear per page, with Previous/Next for longer lists.
The current implementation uses proximity, not a line-of-sight raycast.

`.rdialogue` assets are project-owned, versioned and transactionally written in
`Content/Dialogue`. Save registers each asset in the project's existing explicit
packaging roots. Test Game stages validated conversation assets into its shadow
project. Bindings live in WISCENE metadata and survive native save/reopen.

Dialogue memory is an additional bounded payload in quick-save format 2; format-1
quick saves remain readable. Inventory-free direct-scene and simple single-level games can quick-save
using an empty native inventory snapshot. Scene identity remains mandatory. The only supported Flow shape is an
unconditional Game Start -> one Level -> Complete Game route, with no startup
menu. Branched or multi-level Story Flow resume still requires a separate journal. Quick load closes the conversation and restores remembered choices;
resuming in the middle of a spoken line is not implemented.

## Current limits and acceptance

Portraits, cinematic camera tracks, gestures, timed replies, a graph view and
automatic conditional NPC continuation remain future work. Project-wide custom dialogue displays use editable Screen assets in the existing
UI editor; see [Custom dialogue displays](DIALOGUE_DISPLAYS.md). The built-in
display remains available. No unsupported controls are advertised as working.

Required native evidence: editor visual/layout and interaction; Save/Discard and
Undo/Redo; assignment save/reopen; both permit paths; input/cursor restoration;
Test Game; dependency-closed standalone package; quick-save/quick-load with and
without inventory. Automated checks alone do not establish these acceptances.

Test Game now stages saved scene identity independently of script attachments.
The script-free native F5/F9 dialogue-memory check passed at `63cc73d`. Unsaved
Levels without a scene identity remain playable, but cannot quick-save. Packaged
single-level save/load also passed; see the receipt for the tested revisions.

For local Windows review, configure with the normal embedded-shader setting and
build `RenegadeDialogueReview` in Release. This aggregate builds Studio, Runtime,
the four focused tests and the disposable project author in one MSBuild graph.
The author accepts only a fresh directory named `dialogue-proof-20261115`.
