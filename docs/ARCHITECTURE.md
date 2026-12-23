# Architecture

## Player firearm controls (22 December 2026)

- The input service appends the optional `alt_fire` press action to the existing input map. A missing entry resolves to V in memory. Aim and off-hand bindings retain their existing semantics.
- PrimaryUse reserves the firing animation and hands for either trigger. Runtime latches the requested shot when the action begins. A later press during windup cannot change it. The alternate shot uses the AlternateUse **projectile binding** while existing AimIn actions still drive sights. A gun without AimIn can have an alternate Attack binding without gaining a sight animation. One native acceptance debits the common magazine. The existing release queue follows the actual clip and per-shot marker.
- Studio keeps unsaved shot and magazine overrides in the editable setup. Publication resolves both bindings into the equipment asset and stores the magazine in the first-person assembly. The setup retains the primary trigger mode. Unchanged poses can reuse existing models. The staged transaction includes both previous and replacement projectile dependencies so that validation of the old revision can run before replacement. Prefab installation remaps both shot dependencies to the destination project.
- Shot setup and the full inspectors share the firing drafts, launch sockets, effect resources and animation cues. Placing a point briefly shows the unfitted model, then restores the fitted view without recalculating the hand fit. The placement and its shot binding form one history entry. Effects belong to the weapon and its animations. A trigger selects its own projectile and socket. A clip with timed audio takes precedence over the default shot sound, independently of visible flashes. An optional onlyFiredBarrels flag in muzzleFlashPreview lets Runtime match Fire and ADS Fire flash cues to the launch sockets selected by the scheduler for this accepted shot. The preview resolves the barrel sequence once for the projectile and the flash. Legacy files without the flag retain all animation cues. Casings, particles, custom animation tracks and character effects keep their own playback.
- Player firearm settings do not author new NPC behaviours, additional animations or separate ammunition pools.

## Mixed stock vegetation (22 December 2026)

- Studio has a stock brush selection and a separate edit target within it.
  Only the active plant supplies or receives settings. Thumbnail previews
  use bundled sheet crops. Selection prepares the corresponding project
  atlas through the existing verified import path.
- Studio holds the selected atlases fixed for a gesture. The bridge validates
  the mix, interpolates the path once and shares each chunk footprint across
  the selected layers. One history command covers all touched layers.
  Existing per-plant profiles and masks persist without a format change.
  Custom retains its single replacement atlas. Erase clears all species.

## Dialogue and landscape authoring (22 December 2026)

- Dialogue keeps one conversation outline and the native embedded player
  preview. Search follows outline order and reveals ancestors. The example is
  a clean starting snapshot until edited. The footer compares encoded content
  once per edit revision. Close and replacement still check the live document.
- Raise and Lower apply cubic smoothstep to the radial brush before the existing
  falloff exponent. Smooth and Flatten keep the original profile. No change to
  chunk topology, existing samples, terrain streaming or the WISCENE format.
- The river inspector resolves a selected spline via its parent chain. Studio
  suggests a nominal inward bank width using the greater of four grid intervals
  and twice the depth, limited by the channel margin and 15 m editor maximum.
  It never reduces a wider authored value. Only explicit acceptance submits
  the existing linked bed command. The bridge still handles per-point taper,
  base heights, composition and history. Match the guide to any future change
  of the bridge's channel margin.
- Prop totals come from the document already read on revision changes. Opening
  Saved mixes, model settings or Advanced changes the layout only. Placement,
  collision, draw distance and generation use the existing edit service.

## Cloth, navigation and Lua authoring (22 December 2026)

- Physics Lab > Cloth uses the same Wicked soft body and vertex weights as
  Soft body. Choose an independent, unrigged mesh and an edge in mesh space.
  Creation and initial pinning share one undo step. The extreme band covers
  0.01 percent of that axis, including coincident vertices on seams. A flat
  axis has no selectable edge. Replace pins replaces the whole pin set.
  Reset simulation keeps the authored setup. This is edge selection, not
  automatic garment fitting.
- UI Designer > Compass and Minimap each hold one working copy across tabs.
  Save applies that copy as one screen edit. Sample markers and headings
  belong to the preview only. Live minimap imagery is available in game.
  The scene Pathfinding inspector separately reads the bound grid, agent and
  target. Refresh path rebakes geometry with the existing command before it
  queries the route. Navigation selection changes sync the hierarchy and gizmo.
- Edit Lua uses one Windows Rich Edit window per Studio process. The source
  belongs to the project and may be shared by multiple attachments. The Lua
  colour scanner uses independent text ranges and skips files above 65,536
  UTF-16 units. Ctrl+F finds text, F3 repeats and Shift+F3 searches backwards.
  Ctrl+G jumps to a line. Ctrl+Enter checks a temporary copy with the existing
  metadata evaluator, including the attachment role. Ctrl+S validates again,
  checks the disk copy and uses the project transaction. Only the zone entry
  point previews events using the saved source. Use Test Game to exercise
  non-zone scripts and gameplay. There are no new runtime or document fields.

## UI Designer theme packs (21 December 2026)

Open Themes in UI Library or Themes & elements under Elements. Choose Fantasy,
Cyberpunk, Military or Unknown Signal Horror. Drag artwork onto the canvas or
use Add. Dragging respects the existing grid and Alt bypass. Buttons get a
new symbolic action. Other artwork creates an image, including health bars,
prompts and inventory art. Gameplay bindings are still a separate authoring
step. Default restores the built-in button and toggle appearance. Custom
opens the existing screen inheritance settings.

Preview a selection, this screen or the project. Review affected screens with
the arrows before applying. Preview renders a copy with the shared renderer
and no live input, camera or video playback. A project preview saves pending
edits first. Bulk edits apply a button family to ordinary buttons and toggles.
A pack image follows its relative asset key when the destination has a match.
Linked components, external artwork, mixed custom states, inherited artwork
and inventory actions are left alone during bulk changes. The operation
does not create a persistent style rule for future controls.

ScreenPackLibrary imports only the selected families. The existing screen
format stores relative PNG paths. Under Content/UI/GenreUI/v1 the pack,
logical key and final folder identify the artwork and logical slice borders.
ScreenService includes both densities, selected artwork and WAV dependencies
for portability. ScreenRenderer selects density at draw time. Only declared
slices preserve corners. Toggle values use selected art. A per-button click
choice or project default takes priority over pack click sounds. Explicit
silence suppresses the pack hover cue too.

Selection and screen edits use normal history. A project change checks the
reviewed snapshot of each affected screen and writes the screens and new
files in one project transaction. Undo project theme restores the most recent
project edit in this workspace if the affected files are unchanged. Undo
leaves imported assets available for other screens. Changing projects or
restarting ends this recovery window. Cameras, videos, project graph and
scene documents are outside the theme transaction.

The distribution library stays outside Git. Stage the authorised source ZIPs
with Tools/Stage-AlphaUiPacks.py --sources <roots> --package <staging-directory>.
Point the optional RENEGADE_UI_PACK_DIR CMake cache path at the resulting
Content/UI/GenrePacks directory outside the build. The Studio asset target
copies it beside the editor. Omit the option on builds without stock art.
Run RenegadeScreenPackTests with that directory as its argument to verify
all four catalogues. Without an argument the tests use a private fixture.

## Story Flow overview and Graph connections (21 December 2026)

The supplied title and reachable levels start on Main Journey. A saved
choice of order or membership takes precedence. The title can move or
leave. Game Start and terminal outcomes stay in Branches. Any screen,
including a loading screen or HUD, can appear on the timeline. Earlier
and Later arrange the story without changing the exits that control play.

Use Add to Main Journey on a branch or choose the screen in Screen library.
A screen with no Flow node is represented by an editor-only reference to
its document ID. Remove card drops that reference. To branches moves a
Flow card off the timeline. Both keep the screen file. Add to Graph is
a separate operation for eligible standalone screens. It saves pending
flow edits, adopts the screen into Graph and transfers its position on
the timeline. Passive HUDs keep their normal HUD assignment rules.

The screen cards and Inspector share UI Designer's ScreenRenderer. Studio
renders the saved design to a small offscreen texture at the authored
aspect ratio. Hover over the Inspector preview for a larger view. Preparing
at most one new visible document per update avoids loading the whole library
at once. After the font atlas warms up, the preview retains just the texture.
Saving a screen, returning to Story Flow, refreshing the library or changing
projects invalidates the cache. Previews are non-interactive. They omit video
playback, live level cameras and gameplay state. Existing screen artwork
files remain on disk and never override the design.

Level cards retain their portrait artwork picker. Studio crops the image
to cover the frame and keeps a project copy keyed by node ID. Remove hides
it and Restore brings it back until the image is replaced. Branches show
compact labels only. Orange marks selection. Status dots show validation.

The optional story_order and artwork_hidden fields live on journey_cards
in the v2 editor layout. Zero or absent order uses the default, -1 keeps a
destination in Branches and a positive rank orders the story. The optional
journey_library_order map stores positive ranks for screen document IDs
that have no Flow node. Selection keys for these references are local to
Studio. The Graph node set and the Flow card set remain identical. Older
Studio builds with strict key checking may reset the editor layout if
they encounter unfamiliar fields. Game documents use the existing formats.

Graph accepts a drag from an output to empty canvas. The Studio destination
chooser holds the source, action and original route identity until confirmation.
Releasing an existing wire while reconnecting still cancels the rewire. The
bridge checks that a single unconditional route, if present, still has the
same ID and destination. More complex routes require explicit selection.
Changing an existing connection preserves its route ID. Connecting a new
ending adds the ending and the route as one undoable edit. Creating a screen
or level runs the existing multi-file creation transaction with the incoming
connection and pending flow edits. This operation saves files immediately.
Game document formats, runtime and upstream engine code are unchanged.

The Inspector checks the project's screen references and actions. It warns
about unreachable destinations and reachable nodes without an exit, excluding
automatic overlays and deliberate endings from the missing-exit check.
A warning about an open-ended level does not block a sandbox game.

## Particle starters (21 December 2026)

Studio installs a read-only collection beside the included texture library.
ParticleStarterEffects reads schema 7 with the collection's own owner ID.
A starter selection is an editable draft with no project preset ID. Its image
references belong to the collection until Save as Copy, Place Effect or Apply
to Effect. The picker previews these references in its private scene only.
At that boundary the bridge imports required images through AdoptParticleTexture,
reuses project records, preserves user-assigned project images and passes normal
project IDs to the existing save and placement commands. Existing project
presets and normal player loads do not depend on an installed starter collection.
No scene, runtime or file-format change is required.

## Inspector disclosure (21 December 2026)

Start the shared inspector with its section headers closed. Keep identity
and action controls accessible. The selected entity and active workspace
determine the lifetime of open sections. A selection or workspace change
resets the scroll position and disclosure before layout. Temporary asset
drawers, normal refresh and resizing preserve open sections. Explicit
actions such as dropping a material or navigating to custom faction
settings can still reveal their target.

Section buttons toggle independently. Expand all and Collapse all affect
property groups. Optional advanced controls start closed. Changing a
fold must never switch on a scene feature, apply an edit, or persist a
layout preference to the project. The registry retains its optional
preference adapter for other consumers. Studio uses a transient registry
and ignores old saved expansion preferences, including terrain and ocean.

Scene, Environment, Terrain, Vegetation, selected rivers, Render and
particle emitter groups follow the same convention. Render retains one
scroll owner and sets parent visibility without exposing hidden children.
Existing specialist workspaces keep their layouts and authoring behaviour.

## Studio inspector, environment and surface tools (21 December 2026)

Studio uses the charcoal and orange palette for shared inspector controls,
Render and the project hub. The Asset Browser retains its collapsible drawer.
Textures and Models are format groups that search across folders. Ordinary
texture cards can use the visible thumbnail queue. The material picker still
restricts selection to textures. The Materials gallery lists scene materials.

The cloud height widget represents Wicked's four normalised thresholds for
each of the small, medium and large gradients on the first volumetric layer.
Drag a point or scrub a number horizontally. Left Shift slows movement and
Escape cancels. Releasing a changed profile commits one AtmosphereCommand.
The fog override uses the native shared horizon colour. Water and extinction
use the existing ocean command. Opening or cancelling a wheel must keep the
scene unchanged. Hide infrequently used weather parameters behind Advanced.

Finish presets edit the selected material, including its other users. Use
**Make unique** before editing one object. The bridge copies material-owned
state and maps and reassigns one unambiguous static slot across compatible
LODs in one undo record. The original mesh and material remain available
for undo. Unsupported slots, camera feeds and custom shaders are excluded
from copying. Surface presets leave the maps, tint and mapping intact.

**Materials > Library** saves a named snapshot of the applied material to
the current project's `Materials/<name>.rgmat`. Existing files are protected.
Saving creates a file independently of scene undo. Use copy creates a new
instance for the target slot and is undoable. Each trusted local file is a
one-material native archive. Ordinary image data uses the existing embedded
resource writer, which can add keyed image copies to the scene. Managed
textures retain project asset IDs. Keep the project and its registry together.
This is a local preview format with no cross-project compatibility guarantee.
No material library is required to open a scene after application and save.

## Scene material drops and precision mapping (20 December 2026)

Click a gallery sphere to pin it. Drag a tile or the large preview into
the viewport to assign that complete scene material to a static object.
Hover uses a transient orange overlay. For slots above 20,000 triangles
the feedback uses the hit triangle and object bounds to cap debug drawing.
Only release on a valid surface commits. Assignment preserves the existing
UVs and binds the slot across LODs. If objects share a mesh, only the target
gets a private mesh. Undo restores the original binding and sharing. A drop
of the existing material selects the target without recording a command.

Edit Mapping starts a separate command. Keyboard steps use the drop point,
the latest grab or the centre of an unambiguous slot. W nudges by one UV0
texel using the albedo resolution or first available UV0 map. E turns by
22.5 degrees. R changes size by one percentage point from the start of the
step sequence. Shift-drag snaps to pixels, 15 degrees or whole percentages.
The tool keeps its edits local. The material definition itself remains shared.

## Object-local texture mapping (20 December 2026)

The Studio mapping tool edits a static object's first UV set for one picked
material slot across matching levels of detail. A slot can cover multiple
faces. The shared material, texture resources and remaining slots stay intact.
A mesh referenced by another object gets a private copy on the first effective
edit. Corner vertices on slot boundaries are split when their streams can be
preserved safely. Unsupported meshes fail closed. Rotation updates tangents
for normal mapping. No Wicked source or scene file format changes are needed.

EngineBridge owns the live mesh edit. Studio feeds it a transform relative to
the original UVs. Apply records the executed edit once. Cancel and Undo
restore the previous mapping and mesh sharing. The Inspector's tiling and
offset sliders apply relative adjustments to an unambiguous object slot.
For groups or repeated slots use Edit Mapping and grab the desired surface.
Direct edits of a material entity still change its shared defaults.

## Static object authoring (18 December 2026)

**Creator workflow.** The Static Object checkbox is on the Model page.
Static Model starts checked for regular model imports. Animated Model
starts unchecked. Characters, player rigs and projectiles do not opt in
by default. The optional boolean `static_object` in the canonical model
recipe records intent. Legacy recipes have no choice. Import writes a
default to payload roots. Placement copies it to the instance wrapper,
including the extra root added by drag preview or packaged instantiation.

Transform includes a per-instance checkbox and a mixed-selection state.
An explicit child decision wins over an explicit ancestor. The closest
explicit choice wins over imported or detected defaults. Undo and Redo
restore the previous choice. Collision, rigid-body mass and animation
settings stay independent. No automatic edits happen on load.

**Existing scenes.** Render > Detect Static Objects runs one undoable
command on unclassified models. Ignore runtime-only projections such as
terrain props rebuilt during load. Exclude skinned, morph, soft and dynamic
meshes, animation targets, moving rigid bodies, native scripts, terrain,
characters and other known motion sources up the parent chain. Only
mark a reusable wrapper if all its objects qualify. Skip groups with
existing decisions. Detection is conservative and cannot predict future
script actions. Marked objects keep normal live updates.

**Persistence.** ObjectComponent serializes its flags. Renegade reserves
bits 20 and 21 on the pinned component for unclassified (00), detected
(01), explicit dynamic (10) and explicit static (11). Preserve all other
flags, including terrain bit 22. Review the reservation at each upstream
sync. These flags are CPU authoring state only. Wrapper decisions and
import defaults use native boolean metadata. Adding metadata to every
loose mesh caused measurable overhead in existing level scans and was
discarded. No filesystem cache or baked world matrices ship in a level.

**Preview decision.** Keep the authoring choices for compatibility.
Native hierarchy, layer and object updates run each frame. The measured
cost of validating parent transforms exceeded the saving, and the
component lookup cache showed no consistent benefit. Static flags do
not freeze animation, transforms or bounds and imply no FPS guarantee.

## Opt-in parallel rendering (17 December 2026, development branch)

The Render panel uses the bridge and normal render commands. The optional
schema-v3 bool `renegade.render.parallel.enabled` defaults to false. A level
change updates the process request on render path apply. Keep one active
authoritative level per process. Never save processor counts in scenes.

Core patch decision. Shadow queue construction and DX12 draw submission
are private to Wicked. The bridge cannot schedule or batch them. CMake
generates private renderer, DX12 and hair translation units using
cmake/RenegadeFrameScheduling.cmake and its patch after the wireframe
overlay. Preserve the submodule pin. The target is Windows x64 DX12.
The WARP build omits the renderer overlay. Do not infer WARP parity.
The enabled path partitions directional opaque work, retains ordered
submission and transparent sorting, and batches compatible indexed draws.
Worker preparation uses the caller's packet storage. Never look up a
thread-local pool inside a worker. Source selection for rivers uses
parallel reads and ordered revision updates. Water and reflection pipeline
preparation is attempted at setup. The parallel work threshold is 1,024
objects and four workers. The request does not change VSync or quality.

Runtime worker selection is separate from the level rendering request.
Wicked creates its pools before scene loading and binds worker i to logical
processor i+1. DX12 Test Game sends --renegade-auto-workers for an opted-in
single-level snapshot. A standalone Runtime may explicitly request that
switch at launch. Story Flow preview and the Studio process keep their
existing worker pools. Changing levels never resizes a running pool.
The policy uses the fastest leading Windows CPU class minus one logical
processor, leaving index zero outside the worker selection. It requires at
least four workers. Uniform, ambiguous, interleaved, allocated, restricted
or multi-group CPU layouts fall back to Wicked defaults. The policy changes
neither Windows affinity settings nor the single streaming worker. Recheck
the binding assumptions before upgrading Wicked.

Flat river rebuilds with the option on and at least four workers sample
the immutable field in parallel once per candidate cell. Classification,
transport and normal generation share the 1024 by 256 grid. Skip points
outside every native ribbon quad's padded horizontal bounds. Include the
native barycentric tolerance and rounding margin. Fall back to the full
domain for uncertain triangle conditioning or excessive coverage work.
Retain the original per-point evaluation for differing coordinates.

The renderer retains the most recently rebuilt flat river's samples
(about 9 MiB) and at most 8 MiB of world triangle storage. Compare the
newly evaluated field, including every sample, ribbon row and direction,
before reusing any grid. A matching grid also requires the same domain
and dimensions. A terrain-only completion may keep existing GPU bindings
only for the same ready entry, unchanged fingerprint, no selected
whitewater node and identical ordered world triangles, surface groups
and terrain flags. Explicit invalidation, a new scene or revision, a
changed profile or a different source must still regenerate affected
data. An oversize snapshot disables the triangle shortcut. The cache
holds no scene pointers and is never serialised. Disabled parallel
rendering uses the original whole-grid path.

For actual changes, rasterise every affected surface from fresh geometry.
Clear obstacle intervals only on touched pixels. Precompute fluid cells
by red/black parity and neighbour mask. The two groups within a parity
read only opposite-colour neighbours. Preserve all 240 iterations and
the original float accumulation order. Compute per-cell wakes and normals
in independent jobs, then perform GPU work on the caller. Source filters,
transforms and edit invalidation stay live. Other river types retain
their existing path. The generated-waterfall metadata key is shared
read-only.

Review the backend null-count convention, device and shader reload,
MSAA and custom casters, other adapters and actual project transitions
before promotion. Short camera runs cannot establish a gameplay minimum.

### Water key membership index (18 December 2026)

**Core patch decision.** The native string field API is the common write
boundary for Lua, archive loading, C++ tools, undo and direct edits. A
key can move between entities without changing either counts or the scene
revision. Bridge-only invalidation could silently miss a water feature.
Use the bounded RenegadeWaterMembership.patch on the pinned component
header during configuration, following the existing archive overlays.
Keep the upstream gitlink unchanged. Rebuild native consumers together.
The registry is derived and has no representation in the level format.

Track only authored waterfall definitions and river connections. Each
live string collection owns its registration. Copy, assignment, movement,
compaction and destruction maintain it. Native set and erase maintain
membership. Changes to an existing value are read live. Direct writes
to the internal lookup or name arrays bypass the supported native API.
No renderer stores slot numbers between reads. Limit each ordered range
query to the current contiguous metadata array. A mutex protects the
sparse directory across independent scenes, while reading and editing
the same scene still require separate phases. Visit only matching keys,
release the lock before decoding or mutating the scene, and query again
after a waterfall update. Keep the existing search for other keys.
The render settings, normal river flow, water animation and file formats
are unchanged. Neither the index nor its maintenance is a quality option.

### Incremental terrain page uploads (18 December 2026)

Core patch decision. Terrain page ownership and the copy command are
private to Wicked. The Windows DX12 build uses the existing generated
terrain collision source as input to the scheduling overlay. Keep the
ground paint and collision changes, pinned upstream and shader layout.

The Parallel rendering option and existing scene and worker thresholds
also control page tracking. Each ground virtual texture owns a sparse
list of current pages and their last published mappings. Initialise the
full table on first use or replacement. After all allocations settle,
check old and new owners with the native predicate. Update contiguous
changed ranges from the current upload slot into the persistent GPU
buffer. An untouched range never reads an old upload slot. Keep all
queue waits, feedback processing, mip tails, tile rendering, residency
map dispatch, and terrain and river invalidation unchanged.

If the preceding pass for this texture was skipped, recheck ownership.
A skipped upload with pending changes, a new backing store or more than
64 separate copy ranges requires a complete upload. Turning off the
option uses the original full CPU loop and whole resource copy. On an
upstream change, recheck every tile assignment, reset and retirement,
the two-byte page encoding, single writer ordering and GPU copy lifetime.
The CPU table must always retain the same results as the native scan.

### Shadow visibility and job scheduling (17 December 2026)

The same Parallel rendering switch controls the following CPU work.
The shadow atlas is still drawn every frame. Preserve live object flags,
camera masks, distance, materials, alpha tests, animation and LOD.

* Use cmake/RenegadeShadowSpace.h in the private renderer overlay.
  Group world bounds into spatial cells of at most 32 entries. Refit
  dirty cells. Test the current light sphere against these cells and
  expand its selection bitset in scene order on every pass.
* Split directional shadow work and prepare independent point lights on
  the caller and a bounded number of helpers. Join before submission.
  Merge transparent directional batches in scene order and sort once
  for each sun. Sort opaque queues from current inputs each frame.
  Use native visibility group sizes.

* Each parallel point-light packet owns its six shadow cameras and
  current main-camera intersection mask. Build these during preparation,
  then read them after the job fence. They are regenerated for every light
  on every frame. No previous frame can supply visibility or shadow depth.
* Before parallel shadow work, collect the ordered emitter and hair
  indices that can actually cast shadows. Use the native material checks
  and emitter activity guard. Keep per-face tests and draw calls live.
  Recheck these guards when syncing Wicked. No added busy wait or change
  to the job system.

Concurrent views without a lease, invalid bounds, more than 131072
objects and lights beyond the smaller of 256 slots or 2097152 divided
by object count use full scans. Spotlights retain their original path.
The optimisations do not alter atlas packing or shadow resolution.

## Offline assistant knowledge (1 December 2026)

The release owns an indexed SQLite snapshot identified by its package commit and database digest. Source-checked procedures take precedence. Creator entries link to audited feature IDs, additional details, selected manual sections and stock Lua metadata. Historical documents remain searchable as labelled references. Local Qwen can reformulate a question and select evidence by ID. The bridge supplies the answer text and citations from SQLite. The companion asks the bridge about natural phrasing before falling back to ordinary conversation. The assistant needs no hosted repository connection at runtime.
## Native Studio startup (1 December 2026)

Studio owns the logo reveal, first-run identity prompt, identity movie, explicit welcome acceptance and iris opening. Media Foundation plays the approved V5.12 movie. Win32 windows and GDI surfaces present the native controls and composite the rendered iris over the actual Project Hub. The clean iris and personalized welcome have separate source surfaces so text never moves with the metal. A cosmetic media or transition failure preserves access to Studio.

StartupInputRoute is shared by the message loops and native tests. Each movie has independent skip state; a fresh Escape skips only that movie. Enter Hub needs explicit acceptance. Startup windows clear their handles and cancel when destroyed, rendering checks the parent lifetime, and focus restoration respects foreground ownership. The live Hub receives the saved identity and blocks actions while the iris covers it. Explicit Enter Hub acceptance requests activation of the Studio owner. StartupFrameActivity temporarily permits a covered Hub frame even while Studio is inactive, including after the final swapchain rebind; it restores the previous rendering activity policy after each frame and on exceptions. Passive playback and teardown retain their foreground-preserving behavior. StudioUserPreferences remains the persistence authority; this change adds no project or gameplay schema.

A standalone native target verifies these production components before the expensive Studio CI build. Deterministic window, input, persistence, composition and asset checks run in CI; real audio/video playback is a separate explicit test. Full Studio visual and performance acceptance remain distinct from component-test success. See STARTUP_V512_NATIVE_HANDOFF.md for commands, evidence and limitations.

## Campaign state and authored loot (30 November 2026)

A project save identifies its Story Flow document, current level node and flow state. Runtime transfers the player backpack, equipped numbered slot, per-instance ammunition and health across level entries. Each scene retains its own container stock, dead characters, collected placements and remaining world drops. Title and in-game Load actions read the same project-scoped save slots.

A loot source has a persistent scene identity and a catalogue-backed table. The first roll creates a scene-local inventory container. Its existence records the roll, including an empty result. A successful world spawn withdraws that stack from the container. World pickups and remaining stock are saved together. A placed weapon uses its published equipment ID for both its inventory definition and its separate world model. Numbered slot ownership uses stack identity for collected weapons. Replacing a full slot stages the inventory exchange and prepares both presentations before committing it.

## Per-element manual Screen geometry (27 November 2026)

ScreenLayoutMode::Manual gives a child explicit parent-relative geometry while preserving its identity, parent and reserved automatic-layout slot. EngineBridge's shared resolver applies it to rendering and pointer geometry; sibling allocations retain the same count/order. Creator-directed UpdateWidgetManually atomically changes the mode and rectangle only on a geometry edit. Ordinary managed-content edits remain automatic. The basic Studio Inspector and resize gestures opt into this service, and coalesced history restores both geometry and layout authority on Undo. New Title templates use a normal free Continue button. See SCREEN_MANUAL_GEOMETRY.md for verification and limits. Interactive Preview return is an explicit presentation lifecycle change: invalidate the editor viewport cache on reattachment, restore clip/layout, finish input gestures and wait for Preview input release before resuming authoring.


## Generic world navigation (27 November 2026)

EngineBridge owns optional versioned ScreenNavigation data on ordinary Image widgets, pure bearing/projection/declutter functions, atomic ScreenAuthoringSession edits, portable resource remapping and the WorldNavigationService live registry. Appearance fields remain separate from target identity, heading/filter behaviour and geometry. Neutral and the available supplied fantasy example use the same component. The four full launch-set appearances remain a content/acceptance requirement.

Studio supplies the shared native World navigation settings modal, ordinary palette/Inspector placement, owned artwork/font import and a private sample preview using the same ScreenRenderer. RuntimeScriptRuntime exposes the same service through C++ Navigation() and governed renegade.navigation Lua. Opaque EntityRef inputs resolve only against live-generation indexed native transforms; missing/deleted entities hide their markers. Registered entity IDs are cached; navigation does not discover targets by walking all scene entities every frame.

RuntimeApplication::UpdateWorldNavigation publishes camera/player observers independently of UI binding-source availability, registers theme-resolved authored view prototypes and passes snapshots to the existing ScreenRenderer. Script-created views enter only the active HUD presenter. Configuration revisions preflight resources and reuse unchanged image/font handles; position/heading updates share one coherent snapshot per presenter. Level stop resets targets, views and handles. Navigation retains ordinary authored grouping and visibility binding semantics. Appearance changes share ApplyNavigationAppearanceDraft across authoring and live C++/Lua: existing category icon assignments win by default, and replacing the icon set requires an explicit keepAssignedIcons=false policy. No additional serialized format or separate custom-icon store is introduced.

See UI_WORLD_NAVIGATION_AUTHORING.md, UI_WORLD_NAVIGATION_REQUIREMENTS.md and evidence/world-navigation-2026-11-27. Local Windows x64 DX12 Release evidence does not imply four-set completeness, exported-game acceptance or independent release validation.

## UI scripting access requirement (27 November 2026)

Every new UI capability must expose supported C++ and Lua access. Basic/Advanced controls and wizard-generated compositions use the same bridge-owned widget/layer/binding/state/effect capabilities available to scripts. Editor authoring preserves validation, project ownership and history; Runtime scripting updates live instances through documented contexts and lifecycle-safe identities/events. Scripting parity, examples and validation belong to feature acceptance. This records a requirement, not verified parity for existing or planned features. See UI_DESIGNER_GUIDANCE_RELEASE_REQUIREMENTS.md.

## Animated liquid Screen prefabs (27 November 2026)

Optional schema-3 ScreenLiquid belongs to EngineBridge's existing Screen document. The mask is a typed texture dependency and per-instance value-change cues are typed audio dependencies. Authoring changes colour, binding and effect settings in one history operation. ScreenPrefabService bakes a selected hierarchy and publishes the existing validated portable Screen package; compact resource paths keep repeated adoption bounded. Cross-project imports own their resources and expose unresolved gameplay slots rather than guessing gameplay identity.

ScreenRenderer uses a per-widget compute output, animation clock and sound instance. A masked procedural surface and bubbles in any Progress fill direction respond to resolved progress fractions; an independent ordinary Image preserves the supplied glass/frame tint. The native Studio modal auditions only renderer state and resets it on close. Generic Liquid Fill is an unbound ordinary Progress component, not a new widget type. ScreenLiquidMaskService owns Windows WIC inspection, red-times-alpha bounds and project-owned mask import through the existing texture workflow/transaction service. ConfigureProgressFill commits optional effect, direction, tint and bindings together; mask replacement and full draft audition stay in the shared modal. Runtime consumes the same data and renderer. UI-only PCM recontainerization lives in EngineBridge import and preserves samples while keeping incompatible extended WAV headers away from Wicked's unchanged loader. See UI_ANIMATED_HEALTH_PREFAB_2026-11-27.md for verification and limits.

## Gameplay zones

A zone is a named scene entity with a persistent ID, a transform and versioned local box bounds in WISCENE metadata. Studio places its origin on the picked surface. The Scene workspace owns the outline, six resize handles and inspector. Preset changes keep the bounds and identity. A zone contributes no render mesh or physics shape. In the Scene viewport its preset controls the outline colour, icon and nameplate. Nearby and selected zones take priority when labels overlap. Scale on a single zone edits its six faces. Numeric width and depth preserve the centre, and numeric height preserves the base. The review gallery stations use fixed-size local artwork at each zone origin.

Runtime tracks the player origin in each authored box using the inverse world transform. Custom Trigger sends a named event on entry and exit to the chosen persistent entity or to the project scripts by broadcast. Win Zone sends the existing Story Flow `level.complete` action once per level visit. A direct level launch presents a completion overlay and accepts Enter to finish.

The installed Studio carries thirteen independent Creator Library packages under `Content/ScriptLibrary/RenegadeZones`. A saved scene adopts the selected preset into the project through the existing script library and records its entity attachment in the normal scene `.rscripts` companion. New placements and preset switches group the box and attachment changes into one history operation. Opening Edit Lua Script on an older native zone adopts its script. Existing scenes with no zone script retain their native entry and exit behaviour.

The source window edits the project copy and validates Lua syntax and metadata before a transactional save. Enter and Exit previews dispatch the same targeted edge event through a separate governed RuntimeScriptRuntime on an isolated zone. Saving reruns the preview. Clean buffers pick up external saves and a conflicting external save preserves the local draft. Test Game uses the launch snapshot. A viewport click tests the local faces of visible zone boxes against the nearest ordinary scene hit and passes the result through standard selection.

The Scene preset catalogue covers Custom Trigger, Win Zone, Message / Tutorial, Objective, Checkpoint, Level Transition, Teleport, Damage / Healing, Kill / Out of Bounds, Encounter / Spawn, Dialogue, Audio / Ambience and Environment. The box stores its preset, configuration, activation and repeat policy. Existing Trigger and Win numeric IDs retain their original meanings. Entry or the bound Interact action activates a preset. Each successful activation receives one matching exit. A timed cooldown and once-per-level policy also apply to interaction.

Health zones use the player's combat health. Checkpoints store the respawn position and facing for the current level visit. Teleports and checkpoint returns suppress another immediate transfer at the destination. Transitions follow an authored Story Flow outcome and can look up a named arrival marker in the destination. Objectives track steps and completion within a level visit and publish gameplay events. Encounter zones activate native character controllers in a selected group and send the configured event to a spawner. Dialogue uses the normal conversation session with a speaker or a dialogue asset. Local ambience crossfades by audio bus. Local weather blends the existing fog, lighting and sky parameters and restores the prior state on exit. Overlapping zones give priority to the most recently entered local cue or environment.

## Gameplay physics adapter

The Physics Lab samples counts and timings from the native scene through EngineBridge. Diagnostic requests and queued paused steps belong to the scene's physics state and the contact sample shares the native listener. A paused step feeds back the resulting pose without interpolation. Diagnostics do not need a subscription to the gameplay event queue.

Compound colliders use named transform children of the root rigid body. A child stores its primitive type in scene metadata and the existing transform stores its size and local pose. The generated native adapter reads the root's indexed children and builds one Jolt shape with the root's body properties. Constraint marker transform commands invalidate the existing native constraint so the next physics update can use the edited frame.

Scripted VTOL uses Runtime's existing boarding, camera and gameplay input path. The host hands the governed Lua runtime a pilot frame for the selected hull before creator updates, then clears it. Creator scripts make one flight command per frame through the same EngineBridge stabilizer as native VTOL. The mode is stored alongside the existing flight metadata, and ordinary VTOL retains its native input path.

Cockpit steering stores its settings on the visual child under the Car chassis. Native archives and prefab copies preserve that ownership through the hierarchy. The generated Wicked/Jolt wrapper reads the front wheels' steering angle between steps. Runtime applies a local rotation relative to the authored rest pose while the player drives the car.

Impact destructibles reuse the scene-owned native contact listener. Only prepared play sessions track authored destructible roots. A Jolt contact callback records closing speed and direction without mutating the scene. The Runtime consumes pending impacts before its next scene update, validates every piece, then replaces the intact collider with dynamic bodies. Thresholds are entity metadata and release state belongs to the play scene. The intact-swap trial marks one descendant as the intact visual and authors the remaining mesh descendants hidden. On release, the intact visual is hidden and the pieces are shown and given convex colliders, with fitted boxes for pieces without a valid convex volume. Light impacts rattle the intact visual. Assembled pieces retain their original release behaviour. Weapon hit points use the same release queue and stay transient in the native scene. Hitscan and travelling shots consume the equipment definition damage. The accepted independent-hands swing queries reach and cover through the shared scene hit path. Existing scenes without an authored hit point rule retain their impact thresholds. Optional blast speed uses the intact collider centre and fragment geometry centres to launch debris outward, and supplies the Runtime with one presentation position on successful release. Runtime uses its shared blast effect lifecycle. The Lua break event retains its existing layout. Optional debris timing is authored on the root. Released pieces are tracked only by the play scene, fade with per-instance opacity, and have their entities and bodies removed at expiry. The intact-mesh authoring command sets the existing child role and restores prior visibility on Undo. The asset inspector blast preset checks the authored break trigger and shares fragment bounds and constraint validation with Runtime. It writes the same blast speed used by Physics Lab.
The generated Wicked/Jolt wrapper owns native bodies and contact callbacks. EngineBridge defines scene-entity sensor settings, filtered query results and opt-in contact batches for Studio, Runtime and Lua. Native contact keys stay in the wrapper, and Lua reads a bounded scene-owned queue at the normal scene safe point. Sensor settings and rigid-body collision filters persist in the existing entity metadata archive and use the shared editor command stack. The native adapter preserves Wicked's motion class in the low bits of Jolt's object layer and encodes Renegade's layer and mask above it. Broad-phase mapping uses the motion class. The Jolt pair filter requires permission from both bodies. A live filter edit reuses the existing body and invalidates cached contacts. See [Jolt gameplay coverage](JOLT_GAMEPLAY_COVERAGE.md).

## Current integrated ownership — 10 November 2026

The current source baseline is main 618b231 (PR #193), with Wicked pinned to
82557d439a41d104f559b0d3134d160b7bf6154e. See CURRENT_STATUS.md for merge and CI
provenance. Historical implementation notes below retain their original scope.

Wicked owns native scene/ECS, rendering and low-level systems. EngineBridge owns
UI-independent scene/project documents, stable identity, commands, script/asset
transactions and dependency closure. Studio owns creator interactions and private
previews; Runtime owns game lifecycle, actual gameplay and governed creator Lua.
Both consume the same native data/services. Neither editor panels nor plugins
should invent a parallel scene, selection, history or asset registry.

Recent durable additions are recorded under “Selection and scene-assembly
authoring”, “Light and particle authoring” and “General scene prefabs” below.
Prefab recipe schema 2 carries governed script templates; normal native
serialization retains other components and resources. Runtime validates packages
while preserving authored assembly copies/identities. Library scripts become
project-owned through the existing adoption transaction.

Core patches are reproducible configure-time overlays, separate from the
unchanged Wicked gitlink. See UPSTREAM_SYNC.md and the named core decisions.
Performance-sensitive point queries use native lookups; derived inventories
rebuild on actual content/lifecycle changes, not every frame or a hidden timer.

A general plugin ABI, custom shader-editor integration and commercial marketplace
are proposals. Existing C++ services and script Library support do not establish
a supported native third-party SDK.

## Historical and subsystem detail

The sections below are retained implementation/specification records. A section
describing a former candidate or failed experiment is not current release status.
Use CURRENT_STATUS.md and the current feature ledger to resolve status conflicts.

## Dependency direction

```text
Wicked Engine
      |
      v
EngineBridge services
   |            |
   v            v
Studio       Runtime
   \            /
    v          v
 Projects, assets, WISCENE
```

Dependencies flow downward. `WickedEngine` must not depend on Renegade layers.
Studio panels must depend on bridge interfaces rather than reaching arbitrarily
into Wicked internals.

## Layers

### WickedEngine

Pinned upstream dependency containing rendering, ECS/scene, physics, animation,
resource management, audio, input, jobs, importers, serialization, shaders, and
the original editor used as a parity oracle.

### EngineBridge

UI-independent adapters and services that translate product workflows into
Wicked operations. Initial service boundaries:

- `ProjectService`
- `ScreenService`
- `SceneService`
- `SceneDocumentService`
- `SelectionService`
- `CommandService`
- `AssetService`
- `ImportService`
- `BuildService`
- `PlaySessionService`
- `SettingsService`
- `DiagnosticsService`

### Studio

Renegade's editor shell, panels, layout, project hub, content browser, hierarchy,
inspectors, viewport tooling, preferences, and visual language.

The Phase 3 shell uses the accepted native `wiGUI` integration as a canvas,
update scheduler, and low-level input host. It does not use Wicked's stock
widget rendering as Renegade's visual language. `RenegadeStudioChrome`
overrides `Widget::Render` and draws the Studio shell from Renegade-owned
primitives and design tokens. Interactive components will migrate onto that
visual foundation one accepted vertical slice at a time.

The first functional slice uses `RenegadeTextInputField`, `RenegadeButton`,
`RenegadeCheckBox`, and `RenegadeComboBox`. They inherit wiGUI's proven focus,
keyboard and pointer mechanics but override rendering completely. This is the
standard migration seam: reuse low-level interaction machinery when it is
useful, while Renegade owns all visible pixels and all workflow composition.

`ProjectService` owns `.renegade` descriptor validation and recent-project
state. Studio calls that service rather than parsing project files in widgets.

`SceneDocumentService` is the UI-free scene-document operation boundary.
WISCENE preparation uses Wicked's archive and scene serialization on Wicked's
job system without mutating the active document. Studio commits the prepared
scene, document path, selection reset and command-history reset together at a
Wicked thread-safe point. `SceneService::LoadScene` is reserved for Runtime
startup and shares the same archive preparation operation; Studio must not use
it as a second editor lifecycle.

Save and Save As cross the same boundary. A save serializes the active Wicked
scene into a same-directory temporary WISCENE, deserializes it as validation,
protects the existing destination, replaces the destination atomically and
validates the final file before marking the command history saved. The previous
valid version remains as an openable `*.bak.wiscene`, while successful saves
also maintain the newest ten WISCENE files under
`Saved/Backups/Scenes/<scene-name>`. A backup warning never disguises a
successful primary save, and a primary failure never changes the document path
or clears dirty state.

Native scene saves scope Wicked resource embedding to serialization. Character
image remapping is optional and never decides whether the archive includes
ordinary textures and audio. Project-managed slots keep their stable asset IDs.
On open, Studio and Runtime retain resolved grass and terrain images. They
relocate missing stock maps individually without resetting authored tint or
UVs. See [the exterior test scene save regression](Renegade-Scene-Save-Issue.md).

`CommandService` owns persistent Studio scene mutations. Full local transforms
use a toolkit-independent `TransformState`; duplicate and delete commands use
recursive in-memory Wicked entity archives so Undo/Redo can restore the same
entity IDs. Studio may preview a live gizmo transform, but it restores the
before-state before committing the completed command.

The generated Proving Ground is described by a renderer-independent blueprint
and instantiated as uniquely named, creator-facing scene entities. The reserved
`__renegade_internal_` prefix remains available for legacy/internal scene
helpers and `SceneService` excludes such entities from creator-facing lists.
The editor grid is not a scene helper: Studio draws it in an explicit
renderer-owned colour/depth pass, so it is never selectable or serialized.

Component authoring follows one shape, established by `SetTransformCommand` and
extended by `SetWeatherCommand`. A toolkit-independent state struct captures the
curated subset of a Wicked component that Renegade exposes; the command stores
a before and an after state; applying a state writes only the fields the struct
covers and leaves every other value on the component untouched. `WeatherState`
therefore authors sky mode, exposure, ambient, fog, and the primary cloud layer
while the second cloud layer, wind, rain, ocean, weather maps, and advanced
scattering parameters survive an edit unmodified. Light and material authoring
must follow the same pattern.

Creator-facing entity creation follows the same command boundary. The first
implementation, `CreateLightCommand`, calls Wicked's native
`Scene::Entity_CreateLight` and snapshots the complete resulting entity through
Wicked's `Entity_Serialize`. Undo removes it and Redo restores the same entity
identity without reconstructing a parallel Renegade light. Studio owns the Add
menu, surface-raycast placement, selection, and Inspector transition; the
bridge owns native creation and history. Point, Spot, and Rectangle use a
modal click-to-place tool; Directional creates camera-relative because its
position is only an editor anchor. Light discoverability uses distinct
screen-space Studio markers rendered and hit-tested from every native light
transform. They are not scene entities, components, meshes, serialized light
visualizers, or Runtime features. The custom hierarchy groups visible entities
by their native component role, keeps those groups collapsible, reveals a new
selection automatically, and retains wheel scrolling for large groups.

Dedicated state services extend that curated model without widening
`WeatherState`: `PrecipitationState`, `SunState` and `OceanState` own their
respective native fields and commands. `OceanState` is intentionally complete
for the pinned `OceanParameters`, including FFT resolution and spectral wind.
`ApplyOcean` invalidates Wicked's lazy FFT runtime only when an authored change
requires recreation, while always synchronizing the serialized primary Weather
component into `Scene::weather`.

### Model import boundary

**Rebuild state (1 October 2026):** The legacy guided creator importer and model import transaction were removed on the no-import baseline. The paragraphs below record historical V1/v3 design, not a current Studio capability. The new `ModelImportCandidateService` begins with isolated GLB conversion and truthful scene evidence. An experimental native ADD > IMPORT STATIC GLB entry now converts and commits static embedded GLBs; its preview extension renders a private scene clone with an independently framed camera and neutral lighting. Native rotation changes only that camera; Studio captures a 512 by 320 PNG and supplies it to the commit service, which validates it and includes it plus its managed projection path in the same journaled transaction. Headless callers may omit a thumbnail. The image bypasses GUI theme tint and retains its ready render until rotation. Release graphics proofs pass nonblank pixels, changed rotated pixels, candidate isolation and persisted thumbnail decode; the corrected native Bow preview was visually inspected. Owner preview/rotation acceptance and independent fd8b247 native cancel, thumbnail commit/card, placement Undo/Redo/save and fresh-process project reopen checks passed on 1 October; evidence and bounded limitations are in HANDOFF.md. The static GLB transaction and placement/Undo/Redo/save/reopen graphics proof pass in Windows VS18 Release on disposable projects. Studio's asset drag preview update runs after GUI callbacks and before chrome pointer-consumption returns, so a queued release is processed in the same frame. The owner confirmed native Bow 05 drag/drop in the repaired executable on 1 October 2026. It targets the retained `.rasset` reader, catalogue, stable registry and placement loader; see `docs/MODEL_IMPORTER_REBUILD.md` for its acceptance contract.

`ImportService` is the UI-independent boundary for Model Import V1. Renegade
compiles Wicked's standalone `ModelImporter_GLTF.cpp` conversion unit into
EngineBridge without enabling or linking the stock Wicked Editor application.
The service uses a two-stage operation. `PrepareGltfAsset` imports GLB/GLTF into
an isolated heap-backed `Scene` and summarizes its native components on
Wicked's job system. `CompleteGltfAsset` receives that move-only prepared scene
at `EVENT_THREAD_SAFE_POINT`, writes the reusable WISCENE, reloads it, and
rejects a round trip whose component structure changed. This follows the
upstream Editor boundary: model conversion is asynchronous, while WISCENE save
runs at the engine-safe point. Neither stage merges into the active Studio
scene.

The pinned Wicked converter is editor-independent but not renderer-independent:
it calls native mesh/material render-data creation and `Scene::Update()` during
conversion. `ImportService` therefore requires an initialized Wicked graphics
device and returns a clear error without one. A genuinely GPU-free importer
would require an approved Wicked core patch or a maintained Renegade fork of
the conversion code; Model Import V1 takes neither path.

The creator importer is a dedicated Studio mode rather than ordinary editor
chrome plus a popup. Temporary preview geometry remains isolated at a remote
stage and is removed back to a captured command-history baseline. Preview-only
lighting, ambient state and the 1.82 m male scale reference never serialize.
Model bounds are measured from Wicked's updated world-space object AABBs, with
raw mesh bounds retained as a headless fallback; real-dimension scale presets
therefore target measured height rather than arbitrary multipliers.
The accepted creator position, rotation and scale are serialized in the model
recipe and applied as a marked root inside the governed WISCENE payload. New
`.rasset` placement preserves that authored root at unit wrapper scale; legacy
products without the marker retain automatic placement normalization.

Importer v3's local Model completion gate is stricter than transaction success:
`ReusableAssetService` reopens the committed `.rasset` and checks its identity
and payload hash; `CreatorAssetWorkflowService` checks the current catalogue
entry and reopens the embedded scene through the normal stable-ID placement
loader. Studio separately requires Asset Browser reveal before showing READY.
A failure after commit leaves the retained source in place and reports that a
product was committed so the creator does not blindly retry the same name.
The v3 preview defaults to literal source scale; conversion is an explicit
creator choice. These changes are local WIP until build and owner acceptance.

The native v3 inspector now uses six Renegade-owned heading buttons as its
stage selector. Only the active stage's controls are visible; Model skips Rig
and Animations, while Character exposes current source rig evidence without
claiming verified mapping or external retarget playback. The stage layout
remains a Studio presentation concern over the existing bridge commit path.

`CreatorModelMaterialPreparationService` is the authoritative material seam for
both temporary preview and governed commit. It resolves the same declared,
suffix-detected and creator-overridden sources, normalizes supplied/generated
Surface data to Wicked's R=AO/G=roughness/B=metalness/A=reflectance layout, and
persists material scalar values in the reusable-model recipe. No-Surface
materials default to a neutral dielectric (roughness 0.75, metalness 0.0,
reflectance 0.04). This prevents preview and final placement from drifting.

Gate 5 package promotion remains an atomic same-volume directory transaction.
On Windows, only access-denied, sharing-violation and lock-violation rename
results receive a bounded retry window (50 attempts at 100 ms) to allow Runtime
descendants or scanners to release package handles. Permanent locks still fail
closed with candidate evidence retained and any previous valid build restored;
all non-transient rename errors fail immediately.

Terrain sculpting treats Wicked's streamed chunks as views into one canonical
integer height grid. Neighbouring 67x67 chunk meshes deliberately duplicate
their shared edge and corner vertices; a sculpt edit is therefore calculated
once per global grid coordinate, copied to every duplicate, and followed by a
cross-chunk normal/tangent rebuild. Smooth samples the same global grid. The
native per-chunk 16-bit height data remains the serialized authority and a
whole multi-chunk stroke remains one `SculptTerrainCommand`.

Until material importing exists, new terrain uses a bundled grass PBR default.
The accepted source maps remain 4096-pixel RLE TGAs. The
`RenegadeTerrainSurfacePacker` tiles base colour and normal data and packs
Wicked's surface layout (R=AO, G=roughness, B=metalness, A=reflectance) into
three complete RGBA TGAs beside both executables. The rejected Gate 5 DDS
replacement was truncated and was shared by new-Terrain creation and
old-project rebinding. Scene load rebinds only filenames identifying the
bundled TGA default, so later creator-assigned terrain materials are never
overwritten.

Renegade finite terrain uses a fixed authored centre and retains native chunk
height/blend data as the WISCENE authority. The standard extent is radius 9:
19x19 chunks at 66 metres per chunk and one-metre vertex spacing, producing a
1.254 km square. Expansion increments the radius without calling Wicked's
`Generation_Restart()`; the generator fills only missing outer coordinates.
Undo cancels active generation and removes only chunks beyond the former
radius. Wicked's stock camera-following removal is deliberately disabled for
authored terrain because it erases the authoritative chunk entry, not merely
its render/physics residency. A future residency layer must preserve authored
height/blend data separately before enabling that removal path.

### Renegade-owned shaders

Renegade may own shaders without forking Wicked. `Studio/shaders` holds
standalone HLSL with an inline `[RootSignature]` and its own constant buffer,
deliberately free of `globals.hlsli` and `ShaderInterop` so that Wicked's shader
source tree does not have to ship beside the executable. The build copies them
to `Content/shaders/`, which the Windows packaging script already collects, and
Studio compiles them at load by pointing `wi::renderer::SetShaderSourcePath` at
that directory just long enough to resolve them. Wicked's own `Example_ImGui`
sample uses the same approach. A shader that fails to load must degrade to a
missing feature and a logged warning, never a failed startup.

### Editor preferences

`ProjectService` owns editor preferences, stored in an `editor` section of the
same `wi::config` state file that holds the recent-project registry. Preferences
describe how the creator likes Studio to behave rather than what a project
contains, so they must never reach a WISCENE or a `.renegade` descriptor. A
read-only settings location degrades to a session-only preference rather than
an error. Grid visibility is the first; camera speed and editor layout are still
session-only and should adopt this route rather than inventing a second one.

### Story Flow project-home lifecycle

Project format v1 supports two backward-compatible launch-root shapes. A
scene-first project declares a safe project-relative `startup_scene`. A Story
Flow-native project leaves `startup_scene` empty and declares a complete stable
`startup_flow_id` plus safe project-relative `startup_flow` pair. A descriptor
with neither root, or with an incomplete Flow pair, fails closed.

`ProjectService::CreateStoryFlowProject` creates the canonical Flow containing
exactly one permanent Game Start before committing the descriptor. Studio stages
that candidate through `StudioProjectService`, resolves and reads its Flow, and
only then adopts project identity. The Flow-only adoption boundary clears the
neutral in-memory Scene after commit so content from the previous project cannot
leak across the switch. Scene-first projects retain the existing prepared-Scene
adoption boundary and `StoryFlowProjectHomeService` remains their transactional
migration seam.

Runtime prefers the configured Flow and does not synthesize a startup Scene.
It can enter Game Start with no loaded Scene and resolves/loads WISCENE content
only when traversal reaches a Level. Dependency extraction likewise omits an
empty Scene root and follows the startup Flow.

### Story Flow authoring projections

`StoryFlowAuthoringSession` and `StoryFlowAuthoringModel` remain the one
authoritative semantic editor boundary. Graph View and Journey View consume that
same model, selection and history. Neither view owns a second node/route format.

`StoryFlowJourneyModel` is a deterministic read-only projection. It follows the
first ordered exit from Game Start for the main reel, emits additional ordered
exits as subordinate tracks, represents semantic nodes exactly once across
merges/loops and keeps unreachable content visible on detached tracks. The
separate `StoryFlowLayoutDocument` stores Graph positions plus Journey pan/zoom,
active view and card offsets. Schema-v1 Graph layouts migrate to schema v2 with
Journey as the default; editor layout data never changes Runtime traversal.

Level/Screen activation reuses their governed lifecycle boundaries. The
workspace recognizes a bounded second click on the same card/node and the
Studio integration dispatches it to the existing Level Editor or Screen Editor
handoff. Game Start and terminal destinations are not editor-activatable.

### Runtime screen and action boundary

`ScreenService` owns the serialized Renegade `runtime-screen` document above
Wicked. Screen schema v2 carries a stable document envelope, explicit design
size and fit/fill/stretch canvas policy, bounded widget records, parent/anchor
layout, stable action IDs and deterministic focus order. It also serializes the
complete editable appearance contract for the current Image/Text/Button slice:
normal, hover, pressed, focused and disabled colours/state images, opacity,
border/corner data, typography, wrapping and alignment. A font is never selected
implicitly: every text-bearing widget identifies either the explicit
`builtin:liberation-sans` resource or a project-contained `Content/.../*.ttf`.
Schema-v1 runtime-proof Screens migrate in memory to schema v2 with their
accepted appearance made explicit; subsequent writes are deterministic v2.

Image, state-image and project-font resources must be safe paths inside the
owning project's `Content` tree and are projected into dependency extraction.
Malformed documents, duplicate IDs, cyclic/missing parents, unsafe paths,
invalid anchors or appearance, missing required controls, unknown actions and
ambiguous stable-ID resolution fail closed.

Runtime presents the document on its existing `RenderPath3D`/`RenderPath2D`
seam; it does not create a second application window or embed the stock Wicked
Editor. Renegade owns focus, navigation, hidden/disabled skipping, pointer focus,
confirm/debounce and the `RuntimeActionRequest` evidence shape. Mouse, keyboard
and gamepad-labelled requests enter the same `RuntimeActionDispatcher`.
The stable `play` action enters the existing LP02 project flow loader, while
`quit` requests normal application-owned Win32 shutdown.

Gate 8B places the sole Wicked-backed implementation in
`Renegade::ScreenRenderer`. It emits Renegade-owned pixels while retaining
Wicked's proven GUI scheduling and button input mechanics. Runtime delegates all
Screen presentation to this renderer; Gate 8C preview must instantiate the same
class rather than reproduce its drawing rules. The renderer consumes authored
state colours/images, governed font identity and metrics, shadow, alignment,
wrapping, opacity, corner radius and exact inset border geometry. Canvas,
border, corner, font and shadow metrics use the same resolved transform, so the
default 1280x720 design maps exactly to 1920x1080 at 1.5x.

Visual-state precedence is deterministic: disabled, pointer pressed, pointer
hover, keyboard/gamepad focus, then normal. Non-interactive Image/Text widgets
remain in their authored normal state instead of inheriting Wicked's disabled
fade. The custom draw path does not call the stock Button/Label/Image renderer,
so Wicked cannot introduce a second colour, font, corner or opacity policy.
`BuildScreenRenderItems` is the renderer-independent frame evidence seam used
to test exact ordering, state choice and scaled metrics without a GPU.

Gate 8C adds `ScreenAuthoringSession` as the sole mutable Screen Editor document
boundary. It keeps complete validated Screen snapshots in bounded history,
commits through `WriteScreenDocument`, and converts edits to anchored widgets'
resolved rectangles back into parent-relative offsets without replacing their
anchor contract. The native `RenegadeScreenEditorRenderPath` consumes the
accepted stable Story Flow handoff and owns the active Studio frame while a
Screen is open. Its hierarchy, selection and Inspector are editor presentation;
the central canvas is a viewport-confined instance of the exact shared
`Renegade::ScreenRenderer` used by Runtime. The renderer-independent
`BuildScreenRenderItemsInViewport` seam proves that confinement is only a
translation of the same scaled frame contract.

Wicked `wiGUI` stores widgets in insertion order but renders that storage in
reverse. The shared renderer therefore inserts the authored back-to-front widget
document in reverse so the full-screen background renders first and
title/buttons remain visible above it. This is an integration detail; authored
document order remains back-to-front and independent of Wicked's storage order.

A project descriptor may pair `startup_screen_id` with `startup_screen`.
The stable ID is reference authority; the project-relative path is a mutable
diagnostic and discovery hint. Projects without this optional pair retain the
legacy LP01/LP02 immediate startup route.

### Player foundation

Phase 6 uses one authored Player Start and one Runtime-only player. The Player
Start is an ordinary WISCENE Transform/Name/Metadata entity identified by a
Renegade-owned metadata key in addition to Wicked's broader `Player` preset.
`PlacePlayerPrefabCommand` creates and assigns a start from the Content/Player
Asset Browser through command-backed creation and Undo/Redo. New levels do not
contain an automatic start, and Add no longer exposes Player Start. The same
native Metadata
stores the curated `PlayerControllerSettings`; `SetPlayerControllerSettingsCommand`
is the sole persistent editing path and Runtime consumes those authored values.

The Player Start uses an always-visible Studio-only capsule, cyan normally and
orange when selected. Picking uses its upright bounds, including the interior.
The capsule overlay is composed after temporal postprocessing. A solid camera
housing/lens at authored eye height and an extruded ground-facing arrow share
Runtime spawn yaw (+Z rotated about Y). They render as opaque, depth-tested
triangle geometry in the Studio scene pass, independently of grid visibility.
These editor guides do not serialize and cannot enter Runtime or packages.

`PlayerService` resolves the marker deterministically and creates a native
Wicked `RigidBodyPhysicsComponent` in character mode only inside Runtime. The
live capsule is never serialized and no second Jolt world, transform authority
or player registry exists. A `PlayerInputFrame` carries named movement, look,
jump and sprint values into the service, so gameplay code does not poll raw
keyboard/mouse state and Gate 2 can add persistent bindings without replacing
player movement. Runtime owns possession and the first-person camera. Studio
continues to launch the separate Runtime process for Test Level/Preview rather
than hosting gameplay simulation in the editor render path.

### Runtime

Standalone player without editor code. It loads project settings, startup scene,
assets, input configuration, and scripts, then runs the packaged game.

### Native audio authoring and playback

Phase 6 Gate 3 keeps Wicked's `SoundComponent`, `Sound`, `SoundInstance`, four
serialized submix types and global reverb as the sole audio backend. Renegade's
`AudioService` adds only stable authoring semantics, metadata for Play On Start
and Scene Mix, command-backed mutations and Runtime activation/pause boundaries.

Studio exposes global 2D sources and movable positional 3D sources as two
explicit command-backed creation paths. A 3D source is created in front of the
editor camera, selected immediately and then uses the ordinary transform gizmo;
global sources deliberately have no TransformComponent.

The Audio authoring surface is an independent top-level Studio widget rendered
above the existing Inspector. It never hides or re-shows the Inspector
`Window`: pinned Wicked propagates `Window::SetVisible(true)` to every child,
which destroys the Inspector's established per-section visibility state.

The Audio dock lists only Renegade sound sources, including transform-free
global sounds. Selection uses entity IDs. The native file dialog delivers a path
to the Studio update thread. Closing the dock or changing the selected source
or scene discards pending results. The bridge derives a bounded waveform from
the decoded resource for the selected clip. The waveform, playhead and section
visibility are editor state and do not change the scene format.

Studio Preview owns a separate transient 2D `SoundInstance` backed by the
selected source resource. It never changes the authored source's spatial,
looping or Play On Start state and is stopped on selection, Scene, project or
workspace lifecycle changes. Authored 3D playback remains a Runtime concern.

The pinned Wicked WAV loader assumes a bounded standard `WAVEFORMATEX` chunk
and copies the declared `fmt` size directly. `ValidateAudioAssetForWicked`
therefore rejects malformed, extended-header and over-limit WAV/OGG inputs
before they reach that loader. `ApplySoundSource` creates a replacement native
resource/instance once and commits it only after validation succeeds; it does
not build a parallel audio object or mixer.

Audio-specific trigger zones are not part of Gate 3. Reusable spatial volumes
must be introduced through one shared ZoneService with common viewport
placement, transform/shape authoring and Runtime entry/exit state so audio,
weather, objectives and later systems do not grow incompatible zone models.

### Dependency extraction boundary

`DependencyCollector` owns UI-free graph admission and provider dispatch.
Providers emit both typed dependency candidates and structured non-fatal
diagnostics into temporary per-provider buffers; neither output is committed to
the graph when that provider fails. This keeps negative evidence transactional
alongside ordinary edges.

Lua dependency discovery is policy-driven rather than source-text inference.
`LuaDependencyPolicyProvider` consumes explicit typed nested-script
declarations and explicit records of computed references that cannot be
resolved statically. Declared targets become Script edges; undeclared computed
targets become `UndeclaredComputedReference` diagnostics. Extraction never
executes Lua and never treats arbitrary string literals as paths.

Gate 7 completes the graph-production boundary. The collector traverses every
newly admitted existing node once per supporting provider and terminates across
cycles without discarding the typed cycle edge. Missing nodes remain graph
evidence but are not opened or dispatched. Existing files carry an explicitly
named `fnv1a64` content hash; missing nodes use the stable `missing` marker.
The serializer validates root and edge references, then emits versioned UTF-8
JSON with independently sorted roots, nodes, edges and diagnostics. This is a
read-only interchange format for LC01; it performs no copying or cooking.

Gate 8 proves that boundary from the assembled Studio package rather than only
from the build tree. A console-only proof executable and fixed representative
mini-project ship under `Tools` and `Proof/LP05` in the evidence package. The
Windows build invokes the packaged executable twice as separate processes,
compares the graph files byte-for-byte and verifies SHA-256 records for every
fixture input before and after. Outputs are written outside the project fixture.
This is packaging of the proof harness, not asset cooking or game packaging.

### Asset identity and source tracking

`AssetRegistryService` is LC01's UI-independent consumer of the accepted LP05
graph. A canonical project path locates the current source; a UUID-v4
`assetId` is the durable identity authority. Refresh retains an existing ID
for the same canonical path, updates source hashes and provider metadata,
projects dependency edges onto asset IDs, and reports added, changed and
removed records. Missing graph nodes remain explicit unavailable records.
Runtime-support nodes are not admitted into the project asset registry.

The versioned `renegade-asset-registry` JSON format is deterministic and
validates project ownership, unique IDs and paths, complete source metadata
and referential integrity.

LC01 Gate 2 fixes the authoritative document at project-root
`AssetRegistry.renegade-assets`. `WriteAssetRegistry` serializes canonical
bytes and commits them through `ProjectDocumentTransaction` with the project
root as its containment boundary and `Intermediate/Transactions` as its
journal directory. The staged validator reparses the file, confirms project
ownership and requires both canonical and exact-requested bytes. Unchanged
writes use the transaction's validated no-op path.

`ReadAssetRegistry` rejects missing, cross-project and non-canonical documents.
An interrupted registry write leaves the normal project transaction journal;
`ProjectService::OpenProject` already recovers all such journals before it
reads or activates the project, so registry persistence does not introduce a
second recovery system.

Transaction containment compares filesystem-resolved canonical identities,
not only lexical path strings. This is required on Windows because one real
directory can appear through both an 8.3 short name and its long name; recovery
must accept those aliases without accepting a genuine escape or reparse-point
redirect outside the project root.

LC01 Gate 3 adds versioned imported-product provenance keyed entirely by
durable asset IDs. It records the importer and settings schema versions,
canonical settings JSON, and source/product hashes from the last successful
import without invoking an importer during registry refresh.

LC01 Gate 4 retains a compact tombstone when a previously available asset
disappears. Recovery compares content hash, dependency class, requirement,
applicability, provider and provider version. An ID is reclaimed only when the
candidate-to-tombstone and tombstone-to-candidate relationship is unique in
both directions; ambiguous candidates receive new IDs and leave all possible
tombstones intact. Provenance remains keyed to the retained ID, so a unique
move changes location without retargeting the import recipe. Refresh remains
metadata-only and never moves, edits or imports creator files.

LC01 Gate 5 packages a console proof beside a fixed mini-project. The Windows
build copies that project into artifact-only working state and launches the
proof as four independent processes around a controlled content update and
move. Each invocation enters Project Open and uses the production dependency,
registry and transaction services. Canonical registry evidence and immutable
fixture hashes make the process boundary and non-mutation claim auditable; this
is lifecycle proof packaging, not asset cooking or standalone-game packaging.

### Tools

Import, shader, packaging, migration, feature-inventory, and validation tools.
Native Windows build commands are logged without placing the process inside a
PowerShell output pipeline. The exit status is captured before output replay,
and CI executes a deliberate non-zero child-process probe so test failures
cannot be represented as successful build evidence.

### Frame-loop lifecycle boundary

Studio and Runtime frame updates may perform constant-time revision/state checks,
but project adoption, Scene replacement, governed-resource rehydration, LUT path
validation, whole-terrain vegetation initialization and persistent diagnostics are
not frame work.

`SceneService::Revision()` is the shared complete-Scene replacement signal.
Studio and Runtime apply authored render settings when that revision changes;
creator commands continue to apply their own committed state directly, including
Undo/Redo callbacks. A failed LUT resolution is therefore attempted once for the
current Scene revision rather than once per video frame.

Governed material texture restoration remains an explicit project/Scene adoption
operation. PR58 lifecycle timing may post one operation result to the in-memory
Wicked backlog, but normal product code does not open or append a timing file.
Gate 9 Diagnostics is the sole owner of native Wicked environment-probe debug
rendering.

WD01 vegetation initialization follows the native terrain chunk lifecycle. The
frame loop compares terrain identity and chunk count, and calls the full native
synchronization pass only when that lifecycle changes. Grass painting retains
the existing Wicked `HairParticleSystem` instances and completed-stroke rebuild
contract.

The Vegetation workspace paints each selected grass mix into its own native
hair mask on the affected terrain chunk. Studio packs the selected cutouts
into a content-addressed atlas under the project's `Content/Vegetation/Mixes`.
Each native hair material references that atlas, so the existing scene texture
dependency walker can discover it. Wicked serializes the strand masks, atlas
rectangles, emitter mesh references and materials. Repainting replaces the
mix only at vertices inside the stroke. Stock grass retains its original mask
and material. The brush indexes painted layers once per stroke.

Stock foliage includes Meadow Open, Full, Very Full, short grass, dry grass, seedhead grass, low clover and small wildflowers. The earlier thirty grass/weed, freshwater, marine and alien cutouts are retired from the bundled palette. Compatibility enum values remain but return no stock entries, even when stale files remain in an old install. Packaging removes only the known retired bundled filenames. Custom thumbnails read loose PNGs and imported sprite cells from `Content/Vegetation/Palette/Custom` and recognises earlier imports directly under `Content/Vegetation/Palette`. PNG sheet imports publish all occupied cells in one project document transaction.
Wicked supports up to 64 atlas rectangles per mix. Atlas generation preserves
cutout proportions and places the base at the bottom of its cell. Imported
sources keep their original resolution. Render atlases use cells up to 1024
pixels and a sheet up to 4096 pixels square. The editor cursor uses a
transient point force. The Runtime player carries a GPU capsule sized to its
controller, while Jolt handles player movement and gameplay collisions.

## Core rules

1. Prefer adapters over Wicked source changes.
2. Isolate unavoidable Wicked changes in a dedicated fork commit and core-patch
   ledger before changing the submodule pointer.
3. Do not change WISCENE semantics without an ADR and migration tests.
4. Commands own editor mutations that require undo/redo.
5. Creator-facing state must survive save, close, reopen, and standalone play.
6. Editor services must remain independent of the chosen UI toolkit.
7. Headless bridge commands mutate scene data but do not advance the rendered
   scene. The render-capable application loop owns `Scene::Update()`.
8. Studio-owned renderer extensions must begin and end their own valid render
   passes unless they are invoked from inside a documented active Wicked pass.
   Do not assume a Wicked virtual render hook returns with attachments bound.

## Standalone build authoring and bundled-resource boundary

Build Windows Game consumes saved project documents. Studio owns one save-first
handoff for every entry point: dirty Scene state is committed first, dirty Story
Flow state second, and only then may the synchronous build controller inspect
the project. A save cancellation or error is a build failure, never permission
to package stale disk state.

The live Story Flow `Runtime Ready` indicator and standalone preparation share
one deterministic route authority. The editor validates the in-memory document;
the builder validates the saved document. Both require a bounded route from
Game Start to Complete Game under the default Runtime state before Screen
outcome parity and packaging can succeed.

Creator project dependencies remain project-relative and fail closed when they
escape the root. Renegade-owned Runtime resources that are generated or copied
beside Studio are a separate exact-file boundary: a Scene outside-project
diagnostic may be admitted only when its canonical filesystem identity matches
a controller declaration that is also hashed and staged as Runtime support at
the declared package-root `Content/...` destination. The declaration is not a
directory allowlist. Unrelated external files remain fatal, and existing build
plan, manifest, integrity and safe-promotion services govern the staged bytes.

## UI foundation

### Shared Studio modal and numeric boundaries (16 November 2026)

Light, Particle, Texture Library and Dialogue derive from StudioModalWindow.
The outer canvas-bounded native Window retains its title and pinned footer;
a native scroll-body owns content drawing and input clipping. Pixel geometry
is established before attaching widgets to the scaled native parent transform.
An Escape press is claimed once across enabled modal instances; existing
document dirty guards remain authoritative. Embedded ScreenInstanceRoot hosts
inherit their parent scissor and reject pointer input outside that host.
Parentless Runtime Screens retain their existing behavior.

StudioNumericControl supplies shared rail/label states and bounded wrapped help
while retaining native text-entry parsing. Physics uses a matching content
drawing/input clip and responsive tab rows. Hub commands use the shared release
gesture. Inspector selection/view changes reset disclosure and scroll state;
primary component controls precede optional generic conversion and collapsed
layers/metadata. Private picker previews temporarily render shaded and restore
the scene view mode. Authored Screen styling remains document-owned.
See UI_USABILITY_COMPLETION_20261116.md for validation and explicit limits.


ADR 0002 accepts Wicked's native `wiGUI` as Renegade's production integration
and rendering foundation after the Phase 2 HDR-source, DPI, input, persistence,
DX12, and Vulkan gate.

This does not select Wicked's stock Editor, widget presentation, or styling.
The accepted boundary allows Renegade widgets to inherit `wi::gui::Widget` for
canvas scheduling and input while completely overriding their rendering.
Renegade owns every visible shell primitive, information architecture, visual
language, component, docking/layout layer, project hub, and workflow.
EngineBridge remains UI-toolkit independent.

The accepted Studio visual proof is the workspace UX authority. The supplied
Renegade brand guideline is narrower: it governs only the official mark,
wordmark lockup and logo type treatment. Its palette, layouts and general
typography do not override the accepted editor direction. The official lockup
is packaged as a Studio-owned UI asset rather than reconstructed with Wicked
widgets.

Owned continuous controls use a preview/commit transaction: capture component
state at drag start, apply temporary direct preview while moving, restore the
captured state on release, then execute one before/after command. This keeps
the viewport responsive without turning every rendered frame into an Undo
entry. Workspace splitters are shell state, persisted through ProjectService
editor preferences rather than scene serialization.

The Environment workspace resolves `SceneService::WeatherEntity()` directly.
Every governed new Level WISCENE is seeded with one dedicated serialized
`Environment` entity and named directional `Sun` before its archive is written.
A legacy blank Level that has no Weather component captures the complete live
resolved atmosphere and creates the Environment/Sun pair through
`CreateEnvironmentCommand` when Environment is first opened. Existing authored
directional lighting is never replaced. Terrain creation establishes the same
command-backed precondition before it calls Wicked terrain generation. The
bridge-level `CreateTerrain` boundary rejects a blank scene so Wicked cannot
silently attach its fallback Weather component to the Terrain entity and
collapse the two workspace owners.

The dedicated Weather carrier is deliberately omitted from hierarchy rows.
For compatibility with a scene saved by the rejected Gate 5 candidate, an
entity carrying both Weather and Terrain remains visible, and Inspector
resolution filters Weather out of Terrain mode and Terrain out of Environment
mode. This is recovery behavior only; newly created Levels keep the two
components on separate entities.
Native precipitation is isolated behind `PrecipitationService`: rain maps to
Wicked's GPU rain emitter and snow is a distinct Renegade-authored visual
profile over that emitter. This preserves an upgrade path to a snow-specific
renderer without coupling Studio widgets to Wicked's raw rain fields.

Sun authoring is isolated behind `SunService`. One command updates the
serialized Weather sun direction and the primary directional-light transform
together, keeping atmosphere, illumination, shadows and Undo/Redo in lockstep.
Its deterministic editor clock is also the contract for the future Lua runtime
day/night system.

## Project metadata

ADR 0003 defines the v1 `.renegade` descriptor. It is a versioned,
project-relative identity above WISCENE. Project metadata does not replace or
alter Wicked scene serialization.

LF01 adds a Renegade-owned stable-identity layer without changing Wicked's ECS
or WISCENE format. Projects and Renegade documents use canonical UUID-v4 IDs.
Authored Wicked entities carry a persistent UUID-v4 in serialized
`MetadataComponent` data; runtime code resolves that stable ID to the current
process-local Wicked entity after load. File paths remain mutable diagnostic
hints rather than reference authority. Normal duplication regenerates IDs for
all newly created entities, while Undo/Redo restores the assigned identities.
The LF01 document-envelope writer is deliberately non-transactional; backup,
rollback, migration chains and project-wide commit remain LF02.


## Local live diagnostics (candidate)

DiagnosticService is the shared read-only evidence store for Studio and Runtime.
Dedicated StudioLiveDiagnostics/RuntimeLiveDiagnostics units copy bounded state
on the application thread; DiagnosticEndpoint only reads those copies. Local
HTTP binds exclusively to loopback, supports no commands, and never reads ECS
from a network thread. Runtime evidence is polled/cached off the render thread;
the previous shared temporary diagnostic file is no longer an authority.
The existing Diagnostics tab projects bounded summaries from these same stores.
No upstream changes, project serialization, API key or cloud service is involved.
A local coding agent must run on the machine hosting the executable: this does
not connect cloud sessions to an owner's localhost. See LIVE_DIAGNOSTIC_ACCESS.md
for schema, limits, reader and outstanding acceptance proof.


## Static model importer rebuild: FBX sources

ModelImportCandidateService owns isolated GLB/FBX conversion and FBX dependency
snapshots. Studio uses PrepareStaticModel and CommitStaticModel through the
bridge; strict GLB entry points remain for compatibility. FBX textures receive
unique preview resource keys so a previous filename cache cannot conceal changed
bytes. External texture references are limited to the source folder tree;
embedded textures require usable filenames.

ModelImportCommitService clones the candidate before relocating material paths.
FBX source bundles retain original filenames and source-relative texture layout
under SourceAssets/Models/<asset name>. Texture bytes and EditorOnly source
records join the existing governed product/projection/thumbnail/registry/metadata
transaction without extending the canonical creator recipe schema. Payload
serialization embeds resource bytes with a scoped resource-mode restoration and
uses the retained-source directory as its path base, matching placement staging.
Empty-directory cleanup never removes files or nonempty recovery directories.
This is a static Windows x64/DX12 candidate; Character/animation remains separate.


## Rigged importer preview and paused placement

The rebuild now classifies native skinned-mesh/armature candidates through the
canonical Character recipe. ModelAnimationPreviewService is a transient bridge
controller over a cloned native scene; Studio owns its native widgets and camera.
It restores source transforms for Reference Pose, evaluates only the selected
AnimationComponent and forces paused scrub evaluation through last_update_time.
ComputeVisibleModelBounds uses native CPU SkinVertex after Scene::Update to fit
deformed geometry without relying on joint helper bounds. No second animation
runtime or authored action inference is introduced.

CommitModel serializes source pose with native clips paused and a scoped
renegade.model_import.starts_paused metadata marker. Reusable placement and
Studio drag preview respect that marker, preserving legacy auto-idle behavior
for earlier assets. Rig/animation evidence populates existing managed metadata;
canonical options.asset_kind=character drives the existing Character promotion.
Preview time, speed and selection are deliberately transient. External retarget
and semantic action assignment remain a later bounded slice.


## Runtime Character collision startup

RuntimeCharacterCollision.h prepares the native collision scene once per Level
synchronization before activating authored Character controllers. Rigid-body
render geometry is admitted to native Character surface queries even when no
Navigation Grid exists. A zero-time Scene update creates the query bounds and
object matrices; previous object matrices are then seeded from current matrices.
This prevents initial world translation being interpreted as moving-platform
inertia. Normal per-frame advancement remains owned by the existing RenderPath.
The preparation does not advance gameplay time or alter the pinned Wicked source.

## External Character clips and action labels

ModelImportCandidateService appends animation FBXs through the existing native
Humanoid retarget command on a private candidate clone. Existing valid destination
mappings are reused; named armatures are auto-mapped only when required. Multiple
valid destination rigs and incomplete source conversion fail before replacing the
candidate. The source animation count guards durable numeric take indices against
partial retarget results. Preview remains a separate clone.

External source bytes are snapshotted as non-texture dependencies and retained
beneath the existing SourceAssets/Animations/Snapshots tree. The existing governed transaction registers
those files as editor-only source assets alongside the model and textures.
No external source mesh or materials are merged into the Character payload.

The canonical external_animations recipe accepts optional auto_map_source, action
and speed fields. Omitted fields retain legacy defaults and serialization shape.
New Character commits assign every native clip an explicit action, defaulting to
Unassigned. Embedded and external recipe entries reproduce those labels during
retained-source reimport. Native animation-entity metadata remains the runtime
contract; existing action variants and missing-slot semantics remain unchanged.
Studio owns one native per-clip action selector and an external FBX picker.
Preview playback speed and scrub position remain transient.

## Runtime Character crossfades

RuntimeCharacterAnimation owns transient logical weights and transition time
alongside the existing semantic action record. AI decisions and explicit native
clip metadata remain the action authority. Wicked's native AnimationComponent
evaluates translation, rotation and scale; no second skeleton evaluator or
movement controller is introduced.

The pinned Scene applies animations sequentially in component order. Runtime
sorts only its contributing clips by native component index and converts their
logical weights into cumulative amounts. The first contribution establishes a
full base pose; later contributions overlay their share of cumulative weight.
Rapid interruptions capture existing weights and preserve the phase of an
already contributing loop. Completed outgoing one-shots contribute their final
pose until their weight reaches zero, then stop.

Crossfades require matching target/path channel coverage and no event channels.
Transform coverage is completed below; events retain guarded fallback. Layered and additive
animation require a separate design. Locomotion fades take 0.20 seconds; other
actions take 0.08 seconds, Attack 0.18 seconds and Death 0.05 seconds. Runtime simulation time drives
the fade, and paused gameplay does not advance it. Native root motion is disabled
for AI-owned clips because the existing Character controller owns movement.
Hit retains priority until its final 0.08 seconds; Death is terminal. Unassigned
Idle or Death stops owned playback without substituting a bind pose.

### Runtime Character crossfades with differing transform coverage

Assigned Character clips use the union of their target/path transform tracks.
At Runtime animation initialization, missing translation, rotation or scale
tracks receive a constant native AnimationDataComponent using that target's
initial authored local transform. These additions occur only in the transient
Runtime scene; importer products and saved editor Levels are unchanged.
Coverage completion is idempotent and scoped to the Character's assigned clips.
Event or non-transform tracks retain the guarded immediate-switch fallback.
Native cumulative animation amounts still own pose blending; the native
Character controller owns movement. Diagnostics expose crossfade and fallback
counts so owner gameplay reports can distinguish a short fade from no fade.

### Continuous action tails and quiet idle

Melee attacks wait for the current attack to reach its final 0.18 seconds before
issuing the next attack. The outgoing clip continues through the transition.
Repeating a single attack preserves its outgoing timer in a transient native
animation component while the incoming instance restarts. Damage still occurs
at the existing combat event; animation-authored contact markers are deferred.
Hit and action-to-locomotion transitions also begin before the one-shot stops.

Among explicitly assigned Idle clips, Runtime selects the lowest rotational
travel per second as the base loop. Other assigned Idle clips play once after
12 seconds of quiet time, then crossfade back to the base. This is a heuristic,
not an authored base-idle setting. With only a stretch assigned, that stretch
remains the base. Motionless or unusual retargeted clips may need authoring UI
in a later change. Existing importer assignments and saved Levels are unchanged.

Dead subjects cannot be actionable memories or retain stale search continuation.
Dead players emit no new visual or footstep observations. Self-generated attack sounds cannot create search memories. Normal role decisions
resume: Patrol requires an assigned route; Guard returns to its initial post;
a character with no patrol route uses its configured fallback role.

## Player Arms & Combat architecture — Alpha Playability authority

The next programme extends the accepted Player rather than replacing it.
World-space Player movement, collision, camera ownership and lifecycle remain
authoritative. A first-person View Rig is presentation-only and may not become a
second Player controller or physics body.

After Scene::Update, Runtime samples the Player's rendered scene transform for
both camera position and the attached View Rig. Wicked may interpolate that
transform between fixed physics steps. Raw Jolt position remains the simulation
sample and is only a camera fallback when the scene transform is unavailable;
mixing raw physics camera position with an interpolated rig causes movement jitter.

The Player combat boundary is divided into four responsibilities:

- world Player/controller: movement, position, health/damage receiver and interaction;
- first-person View Rig: primary/off-hand/two-hand presentation and procedural layers;
- combat/action controller: aim solution, hand reservation and action state;
- item/ability definitions: rules, projectiles, animation, audio and VFX bindings.

Both hands are first-class. Items declare hand usage instead of assuming that the
right hand owns gameplay. Two-handed/support actions reserve or assist the other
hand through the same action model.
Combat families share one semantic action framework. Firearms, melee, bows,
crossbows and spells may use Prepare/Wind-up/Hold/Charge/Active/Release/Recovery
phases without embedding family-specific state in the Player controller.

Projectiles and damage remain world simulation. First-person recoil, muzzle
flash, hand motion, particles, camera impulse and sound are presentation/effect
layers driven from deterministic gameplay trigger points.

Directional melee is explicitly not a centre-camera raycast. During active
strike windows, relevant weapon sockets/regions are swept between frames through
the accepted Wicked physics/query authority. Attack direction, guard direction,
weapon region, reach, relative motion, surface and defensive state can therefore
participate in contact resolution.

Directional guards, shields, parries, feints, counters/chambers and stamina are
extensions of that same action/contact model. Sword + shield is the required
reference proof for independent hand ownership.

Bows use a real draw value and the shared projectile framework. Crossbows use
generic staged actions for cock/load/fire. Magic uses the same hand/action/effect
boundary without being represented as a fake weapon.
Animation remains semantic and native-Wicked-backed. The Arms Rig requests
actions such as Equip, Aim, Fire, Reload, Charge, Release, Block, Parry and Cast;
it does not request asset-specific filenames from gameplay code. Authored clips
may be layered with procedural sway, breathing, aim offsets, recoil and impact
deflection without introducing a second skeleton evaluator.

The detailed product contract, reference combat families and acceptance gates are
defined in PLAYER_ARMS_COMBAT_FRAMEWORK.md. That document is the canonical
authority for the Alpha Playability combat programme.

Combat acceptance includes direct owner play. Automated tests can prove action
state, collision, damage and persistence, but cannot prove recoil, melee timing,
audio/particle response or overall combat feel. A dedicated owner feel session
is therefore an explicit programme gate.


### P1 native semantic hand anchors

Runtime Player View Rig sockets can attach to explicitly tagged native bones or
child grip transforms inside the governed view-model hierarchy. Optional boolean
roles are documented in P1_HAND_SOCKET_BINDINGS.md; they survive WISCENE entity-ID
remapping. Duplicate/non-skeletal/cyclic anchors fail validation before mutation;
missing roles use the original independent fixed offsets. Socket bindings are
transient native Component_Attach relationships, evaluated by Wicked after native
animation. This preserves one Player controller and the accepted interpolated
camera/rig contract. The Studio Hand Grips panel uses a private EngineBridge
asset working copy and command history. Save journals the native product, managed
projection and registry together, retaining hierarchy-path bindings in the import
recipe. See P1_HAND_GRIP_EDITOR.md. There is no name-inferred hand mapping or
separate skeleton evaluator.

### Matching-rig animation and explicit FBX relinks

MatchingRigAnimationService validates one named skeleton, parent topology and
inverse binds before copying native channels/keyframe data without retargeting.
ModelImportCandidateService tries this route before the existing humanoid route.
Explicit material-slot relinks snapshot selected texture bytes and retain their
project-relative paths in the import recipe and journaled model transaction.
These are shared bridge boundaries; Studio does not implement another converter.
See P1_ASSEMBLY_IMPORT_FOUNDATION.md for real-pack evidence and creator UI limits.

### First-person assembly authoring

FirstPersonAssemblyService composes private retained native arms and weapon scenes.
An explicit hierarchy path and local transform attach the weapon to the authored
arms bone; paired native action tracks preserve both skeletons. Studio controls
call the bridge service and evaluate the preview on one clock. The assembled
WISCENE embeds resources; its versioned recipe, product, projection, registry and
catalogue cross the existing project document transaction. Player Start assignment
uses the existing settings command. Save changes retains product/recipe IDs and
paths, rejects stale product hashes and updates documents through the same
transaction. Save as new creates a separate product. Draft snapshots use an
independent CommandService, including incomplete clip selections. Opening the
panel refreshes authoring assets after dependency-only build scans. Unrelated
stale import provenance is preserved during an assembly rebuild.
See P1_ASSEMBLY_AUTHORING.md for the contract and limitations.

### Runtime assembly movement pairs

The existing RuntimePlayerViewAnimation controller recognizes the authored assembly
marker and explicit arms/weapon track metadata after native instantiation/remapping.
Each movement action has exactly one native track per role; Runtime requires Idle.
A shared elapsed clock sets both paused native timers before Wicked's normal Scene
update. Shorter tracks hold their final pose until the whole pair wraps. Movement
fallbacks retain the same pair clock; unused Reload/Attack/Equip tracks stay inactive.
Legacy single-rig variants/crossfades retain their existing path. Pair-to-pair
movement transitions currently switch immediately; paired crossfades are deferred.
No new input, camera, physics actor, skeleton evaluator or gameplay reload is added.


### Full-library assembly preview and refresh

FirstPersonAssemblyActions is the shared bridge/Studio whitelist for 14 action
pairs; the version-1 recipe remains backward compatible. Studio pages the paired
selectors in six-row groups and reapplies page visibility after the native
Window propagates child visibility. Draft changes debounce for 150 ms, rebuild
at the existing thread-safe point, and retain the previous rendered texture
until the new preview has completed rendering. Stale/invalid drafts cannot save.
Preview reconstruction preserves selected action, scrub time and play state.
This does not add an equipment controller or Runtime action-input routing.


### Paired Runtime action input

GameplayInputService appends Fire and Reload to the version-1 action map and
polls discrete presses through the existing input seam. The existing Player View
animation state owns explicit Attack/Reload pairs for one shared non-looping
duration; shorter tracks hold their final pose. Busy actions reject repeated
presses and completion returns to current movement. Reload has simultaneous-input
priority. Runtime pause passes zero time and no action presses. This is bounded
animation routing, with no parallel controller or combat simulation.


### Two-shell shotgun Runtime prototype

The current paired shotgun starts with two loaded shells. Each accepted fire
press consumes one shell; empty fire presses do not play Attack. R after one
shot selects ReloadPartial, and R after two selects Reload. Reload at capacity
is ignored. The shell count returns to two only when the paired reload finishes,
including its weapon track. Busy actions and pause do not consume/refill shells.
An absent partial pair uses an explicitly assigned full reload if available.
Reset/reinitialization restores two shells. This is a bounded two-barrel prototype;
creator-configurable weapon definitions, reserve ammunition, HUD, damage and
reload interruption remain later work.


### Right-mouse aiming

Hold right mouse to play the assigned AimIn pair once and hold its final sight
pose; release plays AimOut then returns to movement. Left mouse while aimed uses
AimAttack and consumes the same two-shell ammunition. Reload lowers the sights,
uses partial/full reload as appropriate, and resumes aim-in if right mouse is
still held. Transitions finish before queued hold/release changes are reconciled;
pause freezes them. This uses authored native animation only, with no zoom/FOV
change or new camera/controller.


### Equipment and jump animation routing

Q toggles holster/equip using the assigned Unequip/Equip pairs. Holstered arms
hold the final out-of-view pose; fire, aim and reload are blocked, with shells
preserved. Existing Space jump physics drives grounded-to-airborne JumpStart,
airborne JumpLoop and grounded-contact JumpLand. Busy actions finish before
pending jump transitions. Jump animation ownership blocks fire/aim/reload until
landing; movement physics remains authoritative. Pause freezes action clocks.
Initial airborne spawn does not pretend a jump occurred. A collidable floor is
required to exercise takeoff and landing; the empty preview fixture is not a
complete gameplay level. No new controller or root-motion locomotion is added.

First-person view-model sanitization disables imported humanoid ragdolls and removes soft-body physics as well as character, rigid-body and collider components. Presentation bones must never push the authoritative player capsule.

### Editable firearm settings

ASSEMBLY > WEAPON SETTINGS exposes loaded capacity, minimum seconds between shots
and permission for partial reload. Assembly draft Undo/Redo and governed SAVE
CHANGES / SAVE AS NEW persist these fields in the version-1 recipe and native
payload. Player Start's existing assembly reference carries settings through
Test Level snapshots and package loading. Old recipes retain the accepted two-shot
defaults. Runtime reload fills configured capacity only at animation completion;
shot cooldown advances only during gameplay. These are discrete shots, with no
reserve ammunition or automatic firing yet. Gameplay capacity does not change the
number of shells visible in authored clips. Independent equipment definitions
remain a next stage; player prefabs are implemented. See PLAYER_AUTHORING_CONTINUATION.md.

Player Start displays an always-visible editor-only wireframe collision capsule,
cyan normally and orange when selected.
It reads the runtime controller radius and total height each frame, follows the
spawn feet position, and updates after inspector edits and Undo/Redo. It stays
upright and unscaled like the runtime character, and is absent during Test Level.

Capsule display repair: connected 3D capsule edges are projected and drawn in
Studio Compose after scene temporal postprocessing, beside the transform gizmo.
This avoids the motion trails from temporal accumulation of debug-world lines.
The overlay is clipped to the scene viewport and camera planes; it is not a
serialized asset, does not enter Runtime, and is hidden behind assembly/grip workspaces.

Studio window canvas and swapchain must refresh on background WM_SIZE / DPI
changes and on focus recovery. Minimized windows are excluded. Skipping these
updates stretches the displayed scene/UI while input retains current client
coordinates, causing offset hierarchy hitboxes and viewport marker selection.

Player Start capsule guides remain visible in the level editor regardless of selection (cyan normally, orange when selected), using resolved controller dimensions and hierarchy visibility. Prefab-backed starts retain this editor representation. Compose owns the single connected capsule after temporal postprocessing; it is not serialized as a Runtime mesh.

Player Start selection uses a camera pick ray against the same upright capsule bounds as its wireframe, including the open interior. The selectable capsule retains an eye-height camera body/lens marker and ground-facing arrow; both use Runtime spawn yaw and render as solid depth-tested geometry in the Studio scene pass. Other scene marker icons retain their existing workflow.

Player prefab assets are immutable version-1 project Data documents with stable
identity and a controller/camera settings snapshot plus arms StableId. Disk save
and registry registration share ProjectDocumentTransaction. Player Start retains
level spawn transform, applied prefab identity and baseline; resolved controller
settings remain the Runtime authority. Local overrides are explicit, with
command-backed reset/assignment. Prefab selection never creates a second player
controller or multiple starts. Dependency closure includes prefab defaults and
local arms assignments; Test Level snapshots retain prefab data and identity.


### Player placement from Content/Player
New levels have no automatic Player Start. Project browsing ensures a registered Basic
Player Start preset under Content/Player without creating a scene entity. Saved player
prefabs appear by authored name in the Asset Browser and support drag-and-drop surface
placement (ground-plane fallback) and the existing Place control. One command creates
the governed start and assigns resolved prefab defaults; Undo/Redo and WISCENE preserve
identity, transform and baseline. The always-visible selectable capsule represents the
placed player. Add no longer exposes Player Start. A second placement is refused: use
the existing Inspector to change prefab, or delete the old start before placing another.
Immutable saves refresh the browser. PR #178 functionality is owner-accepted; the UI/UX
follow-up remains open.

### Player authoring UX and project adoption follow-up

PR #178 is merged and owner-accepted. The current Assembly pickers enumerate
imported model products without arms/weapon role filtering. Dedicated folders or
collections and explicit role eligibility are a future UX contract, not an
existing asset schema. Project identity, canonical registry/provenance and complete
asset closure must be handled by a bridge adoption workflow; copying a prefab alone
does not create a valid cross-project player. Keep this logic out of UI panels.
See PLAYER_AUTHORING_UX_FOLLOWUP.md for requirements and acceptance criteria.

## P2 equipment persistence boundary

EquipmentAssetService owns immutable project-scoped .requipment definitions and
journaled asset/registry writes. Equipment definitions reference existing governed
presentation assets; the staged action state remains independent of skeleton
evaluation. Player settings store primary/off-hand equipment identities through
the existing WISCENE metadata/command boundary. Player prefab schema v2 copies
those slots into defaults and overrides, while reading schema v1 with empty slots.

Studio's equipment panel calls bridge preparation, save and hand-admission
services. Assembly adoption copies semantic bindings and native paired duration
without editing the assembly. ReusableAssetDependencyProvider discovers level,
prefab and equipment presentation edges in the existing dependency graph.
Runtime ownership, inventory/ability integration and semantic routing remain
pending; this persistence slice does not create another movement or animation
controller.


## Runtime equipment ownership and immediate action checkpoint — 2026-10-05

Runtime resolves primary/off-hand equipment atomically on player scene synchronization.
Authored primary equipment owns the effective presentation; empty or invalid authored
loadouts do not inherit a legacy gun. Original WISCENE authoring settings remain intact.
Legacy players with no equipment assignment retain their accepted animation path.

The adapter admits matching immediate PrimaryUse/Attack, Reload/Reload,
AlternateUse/AimIn and Equip/Unequip definitions. Missing, mismatched, staged or held
definitions block their input. Active duration and ammo remain native paired-animation
authority. This does not integrate the staged EquipmentActionState clock, charge/release,
independent off-hand presentation, inventory, or packaged gameplay acceptance.

Windows Release Runtime build passed. Release CTest snapshot, prefab, EquipmentActionState
and EquipmentAsset passed 4/4. The DX12 equipment snapshot proof cold-loads the real
paired shotgun, routes PrimaryUse to Attack and verifies one shell consumed.
Standalone Runtime PID 40508 loaded the generated snapshot: equipment authored/ready,
no equipment error, presentation loaded, paired animation initialized, two active tracks.
Screenshot BUILD/p2-route-runtime.png retains the fixture's existing washed-out lighting.
Diagnostics: BUILD/p2-route-runtime-diagnostics.json. No owner or independent acceptance.


Next: staged action routing, independent off-hand presentation and package verification.


### Staged discrete Runtime equipment checkpoint (2026-10-05)

Primary fire/reload/equip/unequip now use EquipmentActionState preparation, windup,
native-completed Active and authored recovery. Pause/reset and hand reservations
are retained; native animation remains the skeleton and ammo authority.
Release Runtime build, focused CTest 4/4, staged DX12 paired Attack/ammo/completion
proof and standalone immediate-definition routing passed. Held actions/cancellation
input, off-hand presentation and packaged acceptance remain pending.
See P2_EQUIPMENT_ACTION_IMPLEMENTATION.md and HANDOFF.md for exact evidence.


### Held primary input and cancellation (2026-10-05)

Authored PrimaryUse/Attack can wait in Hold until release of its Fire binding.
Cancel (default C; remappable) respects pre-active cancellation and leaves native
Active/recovery untouched. Old version-1 input documents adopt Cancel in memory
without rewriting custom controls. Release bridge/Runtime builds, focused CTest
5/5, DX12 held-shotgun proof and standalone hold/release/cancel check passed.
Separate Charge/Release clips, charge-power mechanics and off-hand presentation
remain pending. See P2_EQUIPMENT_ACTION_IMPLEMENTATION.md for limits and evidence.


### Explicit Charge/Release presentation checkpoint (2026-10-05)

Assemblies optionally map Charge and Release as native arms/weapon pairs.
CREATE FROM ASSEMBLY derives those definitions; an unassigned Attack selects the
Charge/Release primary path. Runtime plays Charge to its held endpoint and
retargets ownership to Release on mouse-up, preserving reservations into recovery.
Aim reconciliation cannot steal Charge; pre-active cancellation clears its pose.
Release bridge/Runtime/Studio builds, six focused CTests, DX12 cold-load/pose/hand
proof and standalone release/cancel check passed. Charge strength/projectiles and
off-hand presentation remain pending. See P2_EQUIPMENT_ACTION_IMPLEMENTATION.md.


### Frozen Player Camera Preview
The selected Player Start exposes a small bottom-right scene inset. A bridge-owned
PlayerCameraPreviewService prepares a private WISCENE copy, retains material
resources, removes gameplay actors/physics/scripts/audio and uses paused native
Idle presentation. PlayerViewRig, PlayerViewAsset and PlayerViewAnimation now
live in EngineBridge; Runtime headers remain compatibility includes. Both
consumers use the same attachment, asset-loading and native animation functions.

The camera matches Runtime spawn yaw, upright eye height and current default
60-degree perspective. Player settings currently have no separately authored FOV.
Explicit equipment resolves the primary presentation and never inherits a legacy
gun from an empty or invalid authored loadout. Independent off-hand rendering
remains pending. Preview helpers never enter the authoring scene or its saves.

Wicked requires positive scene update time for GPU mesh/instance preparation.
The isolated preview uses a minimal render preparation tick and then supplies
zero scene time to GPU effects; native clips remain paused. Eight prepared frames
are cached until player/scene/history changes; edits settle for 0.2 seconds
before rebuilding. Re-selecting the player refreshes the copy after asset edits.
Assembly/import/grip workspaces and Test Level suppress the inset. Pointer
selection/navigation ignores its rectangle. Large-world clone cost and complete
render-settings parity still require profiling and acceptance.

## P2 native hand mask candidate

PlayerViewAnimationMask.h is a bridge-owned transient native-clip preparation seam.
Explicit subtree-root entities partition one armature into disjoint primary,
off-hand and base bones. Generated transform-only AnimationComponents share
retained native keyframe data; Wicked evaluates them. The caller owns generated
clip cleanup and source-data lifetime. This checkpoint is exercised by a private
sword/shield graphics proof; authored layer identity, procedural sanitation and
live equipment integration remain pending. See P2_HAND_ANIMATION_MASKS.md.


# Sword/shield playable checkpoint - 2026-10-05
Implemented schema-v2 shared arms with static primary/off-hand attachments,
explicit clavicle partitions, transient native per-hand clips and independent clocks.
Runtime routes LMB Attack and RMB held Block only for a matching shared presentation.
Fixed missing MOUSE_RIGHT press support in GameplayInputService.
Owner requested camera-local 90-degree right yaw and sword 2cm lower in grip.
Saved project: <USER_HOME>/OneDrive/Desktop/renegade tests/SwordShieldTest.
Launcher: Play Sword Shield Test.cmd. All 35 source clips retained; only Idle,
Walk, Sprint, AttackLeft and BlockStart/Loop/End wired for tonight.
Release bridge and Runtime builds pass. Alternate Studio build passes at
BUILD/sword-studio (owner Studio untouched). Five focused CTests pass:
PlayerViewRig, source contract, FirstPersonAssemblySettings (v1/v2/undo),
EquipmentActionState, EquipmentAsset.
Native input evidence: BUILD/sword-native-events.json: equipment ready,
independent hands enabled; held block phase2 concurrent primary attack;
release phase3 then phase0. Fixture save/reopen and TestLevel closure checked
by --sword-playable in Tests/SwordShieldPlayableProof.h (final output proof6).
No gate closure. Remaining: sword/shield clipping is visible and unsolved;
no collision, hit damage, directional selection, parry, charge or equip wiring.
Hard animation transitions currently; blends and compatible combined poses need work.
Generic v2 assembly editor controls not yet exposed; fixture authored through service.
Native TestLevel snapshot smoke is required before claiming editor-button parity.
Files: FirstPersonAssemblyService.h/.cpp, FirstPersonHandAssemblyPreparation.h,
PlayerViewHandAnimation.h, PlayerViewAnimation.h, GameplayInputService.cpp,
RuntimeApplication.cpp, RuntimeLiveDiagnostics.cpp, RuntimeEquipmentLoadout.h,
FirstPersonAssemblyGraphicsProof.cpp, FirstPersonAssemblySettingsTests.cpp,
SwordShieldPlayableProof.h.
Reproduce: BUILD/sword_bridge_runtime_build.ps1, sword_playable_build.ps1,
sword_tests.ps1; manual native input BUILD/sword_native.py.
Next: correct clipping with compatible block/attack poses, meaningful per-hand
controller edge-case tests and v2 authoring controls; do not declare P2 complete.

Independent assembly v2 permits ordered distinct Attack bindings. Native attack_order metadata preserves authored order when transient hand masks are rebuilt. Legacy paired schema-v1 actions remain unique.

Directional melee presentation uses explicit Melee{Left,Right,Down,Stab}{Charge,Hold,Release} semantic bindings. The staged primary equipment Charge/Release events remain gameplay authority; directional right-arm playback selects the corresponding native clips independently of shield state. Charge seconds and release strength are transient; damage remains unimplemented.

## Independent first-person hand fades
For explicitly partitioned shared-arm assemblies, Runtime restores a frozen
outgoing local pose per hand before the native destination mask is evaluated.
Wicked AnimationComponent.amount owns T/R/S interpolation. Fades restart from
the last displayed pose when interrupted; bones remain disjoint and shared-base
ownership does not move into either hand. Blend state is transient, not serialized.
Presentation fades never delay gameplay phases or implement weapon collision.
Paired assemblies retain their existing native action crossfade path.


## First-person blade/shield pose avoidance
Independent-hand assemblies can opt into schema-v2 authored blade endpoints/radius,
shield centre/half-extents and a maximum correction target distance. Static part
roots carry explicit proxy roles; Runtime derives the primary IK chain from the
validated partition, without importing filename or bone-name assumptions.
Wicked evaluates the generated masked clips once in a private CPU pose scene.
Native CCD corrects the primary arm; authored world wrist orientation is restored.
Native IK rotations retain authored bone translations and scale. A near-contact
fallback permits at most 4cm of shoulder-root translation within the total bound.
Solved local poses are committed before ordinary world hierarchy/skinning updates;
world animation and the shield arm retain their existing authority. Native world-only
IK output is converted back through its solved temporary locals.
Collision tests use a full blade segment against a radius-expanded shield box.
Entry separates immediately; return eases over 0.10 seconds. Six candidate faces
and bounded refinements handle reachability. Invalid native IK poses are rejected;
unresolved contacts restore the authored pose and increment live diagnostics.
The solver uses four native iterations per refinement: longer convergence exposed
a native singularity in the supplied pack. No upstream changes were made.
This is presentation correction, not weapon rigid-body physics, damage or NPC contact.
Conservative corners, frame-discrete contact, absent joint/pole constraints and
unreachable targets remain limitations. Generic avoidance authoring UI is deferred.


## Directional melee input chaining
RuntimeEquipmentLoadout owns one transient follow-up Charge request for explicitly
directional shared-arm presentations with compatible Charge/Release equipment.
The last 0.30 seconds of native Release playback and authored equipment recovery
accept a fresh primary press. Direction gestures and held charge accumulate in the
queue without interrupting the active strike or stealing off-hand reservations.
Existing gameplay Ready/Prepare/Windup/Hold/Active/Recovery phases remain authority.
The queue starts only after native completion and authored recovery free the primary
hand. Its direction and charge seed the hand controller; native fades retain the
last displayed pose. A released queued request preserves its charge through any
new preparation/windup. A held queued request continues charging and still needs
button release. No automatic repeating strike is introduced.
Released requests expire after 0.75 gameplay seconds; held requests remain deliberate
input. Pause/nonfinite dt freezes queue data. Cancel, reload, equip/unequip, changed
equipment identity and load reset clear queued intent. One accepted request cannot
dispatch twice. Ordinary firearms and other non-directional presentations retain
their existing routing. Runtime prompt exposes PREPARE NEXT and queued direction.
Damage, stamina, hit windows and configurable combo authoring remain later work.

### Assembly hand authoring and compatible recipe extensions

FirstPersonAssemblySettings owns uniform primary/off-hand mesh scale and melee
full-charge/tail-input/released-queue times. Optional authoring members extend
strict schema-v1/v2 parsing; absent values preserve accepted defaults. Validation
bounds finite scales/timings and requires all twelve directional slots or none.
Generated independent native metadata carries timings into hand animation and
the staged equipment router. Charge strength is normalized by authored duration.
Primary-only part replacement preserves the retained hand setup; changing arms
resets paths/indices rather than guessing a new rig. Off-hand product hashes join
the preview-to-save stale-part guard. Journaled asset identity remains unchanged.

The hand setup window edits the same command-backed assembly draft. Independent
preview uses Runtime's native masks and avoidance in its private scene, including
shield-held comparison and each Attack variant. Paired firearm preview retains
its two-track clock. Preview state and generated masked clips never enter the
saved product. Gameplay equipment phase timings remain separate authority.

### Model destinations and identity-preserving product moves

ModelImportCommitRequest adds a project-relative Content folder, creator tags and
an explicit player role. The bridge validates containment before writing products;
retained sources remain under SourceAssets/Models. Catalogue metadata stores role
tags keyed by existing StableIds, with reserved prefixes excluded from free-text
import tags. Assembly joins this metadata with legacy folders and saved recipes.

CreatorAssetWorkflowService::MoveModelAsset keeps product bytes/hash/identity and
dependency edges unchanged, updates managed projection paths and registry path,
and moves thumbnails. ProjectDocumentWrite::remove extends the existing journaled
transaction with protected deletions. Recovery needs only previous-existence and
backup bytes: interrupted operations roll back, committed operations clean their
artifacts. The existing journal format is unchanged. Sources and textures are
retained in their original governed locations; no scene mutation or reimport occurs.


## P3 transient projectile simulation boundary

ProjectileSimulation is a bridge-owned transient record service. Gameplay
supplies launch/source data and advances it with simulation time. A Runtime
adapter must supply nearest eligible native world contacts; typed impact records
then feed existing damage/event and presentation services. The simulator owns
neither world physics nor health, audio, rendering or another Player controller.
Its initial point-projectile segment queries do not establish finite-radius
sweeps, throwables or directional melee. Native adapter and Runtime lifecycle
integration remain pending. See P3_PROJECTILE_IMPACT_IMPLEMENTATION.md.

P3 native boundary checkpoint: RuntimeProjectileWorld resolves nearest eligible
Scene contacts after explicit shooter-hierarchy exclusion, maps Character
children to the governed root and preserves material subset identity. Origin
overlaps stop at time zero; coincident sphere-centre normals use an incoming-
facing fallback. Character contacts delegate to ApplyAttributedCombatDamage
for existing health/perception/events. This tested adapter is not yet live in
Runtime's action/update loop. Scene cache construction and physics-only Jolt
coverage still require proof before general gameplay integration.

P3 authoring now persists registered .rprojectile flight definitions and semantic-action
equipment bindings with governed dependency edges. Native Weapon Projectiles exposes
named project choices, presets and safe local immutable equipment assignment. Shotgun
primary-fire assignment, unchanged held presentation and saved level reopen are verified.
Live launches and packaged projectile proof remain pending. Usable Player/NPC health is
not implemented; existing damage seams are not a gameplay health claim.
See P3_PROJECTILE_AUTHORING_UX.md.


## P3 live shotgun checkpoint - 2026-10-06

Accepted shotgun shots now launch cached projectile definitions in Runtime, with
native scene contacts and bounded flight/contact feedback. Test Level snapshots
include projectile dependencies. Release targeted tests and native Test Level /
standalone source firing pass. Initial camera-eye origin is explicit; authored
muzzles, pellet spread, effects, Jolt-only coverage, packaged firing and independent
verification remain open. Health is not required. See
[P3 live shotgun evidence](P3_LIVE_SHOTGUN_PROJECTILES.md) for commands and limits.
This checkpoint supersedes earlier statements that live Runtime firing is pending.

## P3 projectile model/editor checkpoint — 2026-10-06

Add → Projectile now creates model-backed projectile definitions without a Player
selection. Imported model identity, scale and rotation persist in projectile schema
v2 with v1 compatibility and required model/texture dependencies. Runtime render
instances follow transient flight and retire on contact, expiry and reset; visual
hierarchies are excluded from projectile collision queries. The supplied arrow was
imported and assigned to the shotgun in the disposable native fixture, saved and
cold-loaded. Model snapshot closure and source standalone firing were exercised.
Evidence and limits: [Projectile model checkpoint](P3_PROJECTILE_MESH_CHECKPOINT.md).
Target workflow: [Projectile editor design](P3_PROJECTILE_EDITOR_DESIGN.md).

Next: dedicated model preview, explicit weapon/palm launch sockets, then first-class
Hitscan/Beam authoring and surface impact profiles. Camera-eye launch remains the
current policy. Packaged firing and Jolt-only coverage are open. Health is not a
prerequisite; no P3 gate closure or automatic P2 merge is authorized.

## P3 projectile preview checkpoint — 2026-10-06

The projectile editor now includes an automatically refreshed isolated model
preview with camera orbit, elevation, side/rear views, zoom and fit. Authored
scale/rotation use the Runtime convention and are validated before rendering;
camera inspection does not change those values. Physical model size is shown.
Private preview resources are released when hidden/project changes. Level
markers, gizmo, selection outline and player-camera inset do not cover this
editor. Saved copies display Custom / saved projectile rather than a misleading
preset. See [Projectile preview evidence](P3_PROJECTILE_PREVIEW.md).

Next: explicit weapon/palm sockets, placement and runtime launch/aim timing.
Camera-eye launch remains current; Hitscan/Beam, effects, Jolt-only coverage,
packaged firing and independent P3 verification remain open.

### Projectile preview mouse navigation - 2026-10-06

Projectile inspection now uses left-drag orbit, right-drag pan and wheel zoom.
FIT / RESET VIEW recentres and returns to the tip-right side view. Drag starts
inside the image and remains owned until release, including outside the image.
View state is transient; saved appearance and Runtime launch rules are unchanged.
Other importer controls and the Wicked pin are unchanged. See
[P3 preview evidence](P3_PROJECTILE_PREVIEW.md). Native verification is recorded
there; weapon/palm launch sockets remain the next gameplay increment.

## P3 launch socket candidate - 2026-10-06

LaunchSocketService owns validated named native transform attachments and
parent-local surface placement. First-person assembly recipes carry optional
launch_sockets; equipment action bindings carry optional launch_socket names.
Studio edits sockets on a private mouse-controlled model preview, applies an
undoable assembly draft, and persists through existing assembly Save/Update.
Weapon Projectiles selects the saved launch socket independently of projectile
appearance. Runtime resolves its post-animation world pose under the player
view rig; camera aim chooses a target, muzzle cover queries own the obstruction.
Empty names retain legacy camera-origin launch. Shared projectile simulation,
attribution and native scene contact adapter remain unchanged. See
[P3 launch socket evidence and limits](P3_LAUNCH_SOCKETS.md).

### P3 mesh projectile visibility repair - 2026-10-06

Runtime flight feedback now distinguishes model-backed projectiles from meshless
ones. Model-backed shots draw their native scene appearance without the temporary
sphere/trail overlay. Meshless definitions retain bounded basic flight feedback;
confirmed impact feedback is unchanged. The flag is transient per launch and per
trace, cleaned on retirement/reset; projectile asset serialization is unchanged.
Native slowed-copy arrow inspection and owner visibility confirmation supersede
the earlier assignment-only visual claim. No effects/tracer authoring is implied.

## Authored projectile gate candidate (2026-10-07)

Equipment v2 bindings carry animation release seconds and first/alternate/both
named PSP policy. Runtime schedules only accepted actions, reads the native paired
animation clock, and resolves sockets after animation update. One accepted action
consumes ammunition once even when two PSPs launch.

Projectile v3 definitions retain v1/v2 compatibility and save bounded flight effect
layers plus impact/stick policy. Shared ProjectileEffectRuntime configures native
Wicked emitters for preview and Runtime. Impact emitters defer burst activation
until the next native update so indirect GPU buffers exist before drawing.
Retained arrows attach to the contacted native object's transform; transient
instances, scheduled releases and particles clear on scene/reset transitions.
See [the grouped gate evidence](P3_AUTHORED_PROJECTILES_GATE.md) for proof and limits.

## Projectile progressive disclosure

Studio owns transient Basic/Advanced state; hidden controls retain their draft
values and use existing ProjectileAssetService and equipment transactions.
Layout positions change only when the disclosure state changes: repeatedly
setting native widget positions after GUI update invalidates cached dropdown
geometry. Child visibility is reapplied after Window visibility propagation.
New one-PSP bindings select that authored point; saved camera-origin choices,
named points and multi-point policies remain explicit. Immediate/delayed release
maps to existing releaseSeconds without a schema or Runtime change.

## Visual release timing candidate
Adds SET RELEASE IN ANIMATION to Weapon projectiles. Uses saved equipment action animation and production FirstPersonAssemblyService in a private ModelImportPreview. Preview cursor scrubs the synchronized assembly; release marker scrubs to its pose; Mark current pose copies playhead time. Use release time transfers marker seconds to the existing draft releaseSeconds control. Cancel discards marker changes; Apply to this player and Save level remain the persistence path. No assembly edits or new schema. Missing assembly/action reports a message and keeps numeric timing available. Marker must be finite, nonnegative, before clip end and at most five seconds.
Changed: Studio/src/PlayerProjectileEditor.cpp, Studio/src/StudioApplication.h, Studio/src/StudioApplication.cpp, Studio/src/ModelImportPreview.h. Based on cf04bd38434dbc3e84c90ce22ee628e3c3953a80. Build/visual verification pending; no release-gate closure. This is projectile release authoring; a general multi-event persisted timeline remains future work.

## P3 first-class Hitscan checkpoint — 2026-10-08

Weapon firing now supports an explicit Physical projectile or Hitscan / instant
ray mode per semantic action. Hitscan is not represented by fake projectile
speed/gravity values. Equipment schema v3 persists fire_mode, range and damage,
while schema v1/v2 physical-projectile equipment remains readable and unchanged.
A Hitscan binding has no projectile asset dependency.

Studio's Weapon firing panel exposes Fire mode, Range and Damage for Hitscan and
retains the same named PSP, first/alternate/both policy and animation fire marker
used by travelling projectiles. Projectile search/New/Edit Copy are hidden in
Hitscan mode. Hitscan authoring does not depend on the projectile asset catalogue.

Runtime resolves Hitscan without loading a projectile asset, preserves accepted
weapon action/ammunition/animation timing, applies the existing muzzle-to-camera
aim and cover rules, then performs one bounded nearest-contact scene query.
Character contacts use the existing attributed combat-damage seam and display a
brief centre hit confirmation; static world contacts do not require a usable
health system. hitscan.fired and hitscan.impact use the governed gameplay event
boundary. Beam/continuous casts and pellet spread remain separate work.
The shared surface presentation checkpoint below supersedes the earlier
decal-profile limitation; governed per-surface audio asset binding remains open.

Validation: Release EngineBridge, Runtime and normal Studio compile passed; the
normal Studio link was blocked only because the owner's existing Studio process
held RenegadeStudio.exe. A separate BUILD/hitscan-studio/RenegadeStudio.exe
linked successfully without closing that session. EquipmentAsset, LaunchSocket
and RuntimeProjectileSession focused executables pass. Tests cover schema-v3
roundtrip/invalid values, Runtime resolution without a projectile asset, authored
ray range, blocked-query failure, and unchanged projectile simulation behavior.
git diff --check passes. Native owner visual/gameplay acceptance, package parity,
Jolt-only blockers and independent exact-head review remain open; no P3 gate
closure, commit, push or merge is claimed.

## P3 shared impact-surface contract — 2026-10-08

Impact surface meaning is explicit authoring metadata, not a renderer heuristic.
`ImpactSurfaceType` is the shared semantic enum. Ordinary editable materials
store `renegade.impact_surface`; MaterialImpactSurfaceService owns capture,
sanitised application and command-backed Undo. Character is a runtime-only
semantic type. Terrain creation writes explicit Dirt / Stone metadata.

RuntimeProjectileWorld remains contact authority. It resolves the stable material
ID into `ProjectileContact.surfaceId` and the semantic response into
`ProjectileContact.surfaceType`. Character ownership wins over material
classification. Missing / invalid material metadata fails safely to Default.
Hitscan and ProjectileSimulation therefore feed the same downstream contact
contract.

RuntimeProjectileVisuals owns presentation only. `PresentSurfaceImpact` consumes
the shared contact contract and creates bounded native emitter feedback plus
short-lived Wicked decals for eligible world surfaces. It does not affect hit
authority, health, attribution, projectile movement or scene-query policy.
Impact decals attach to the contacted transform when available, are capped at 64
and expire after 18 seconds; emitter lifetime/cap cleanup remains transient.
Water, Glass and Character omit the generic persistent mark. Existing authored
projectile impact effects are additive and remain projectile-definition owned.

Both `hitscan.impact` and `projectile.impact` expose the stable material ID and
semantic `surface_type` token through the existing GameplayEvent boundary.
That is the current integration seam for scripting and future sound cues.
AudioService currently governs scene SoundSources by filename and does not expose
a one-shot asset-ID operation, so impact presentation must not create unmanaged
filename-backed sounds. A governed one-shot audio cue API/profile can extend this
contract later without changing contact classification.

## P3 object Surface Type continuation - 2026-10-08

Supersedes the material-first creator workflow in the preceding checkpoint.
Creator steps: select an object; choose Surface Type directly in its Inspector.
The field stays visible independently of collapsed Transform/Rendering/Materials
sections. Choices: Default, Metal, Wood, Concrete, Stone, Dirt / Ground, Glass,
Water. No creator-facing impact profile or override chain is introduced.

EngineBridge ObjectImpactSurfaceService stores the classification on the
selected Object/Collider entity's native MetadataComponent. No mesh subset
binding or shared MaterialComponent is changed. Runtime checks governed Character
first, then explicit object metadata, then existing material classification for
untouched objects. Explicit Default means generic response. Older material
tags and terrain defaults remain compatible. Both firing modes already share
the same classification and impact presentation/event path. Audio binding
remains future work; surface_type is the event seam, not a claim of finished SFX.

The command restores both prior value and prior absence on Undo; Redo reapplies.
ProjectileWorldTests adds shared-mesh instance isolation, untouched material and
subset assertions, explicit Default, subset-free object response, automatic
Character precedence, invalid authoring rejection and native WISCENE archive
save/reload. This does not claim packaged gameplay or owner visual acceptance.

Visual material assignment is a separate visual property. Material Target still
selects an already-bound material to edit; it is not relabelled as assignment.
A future assignment command must create a private mesh derivative for the selected
instance before altering subset bindings, preserve skinning/LOD/resource identity,
and restore the original mesh on Undo. Surface Type needs none of those changes.

Imported asset roots are supported: a selected transform parent with Object/Collider descendants can carry Surface Type. Runtime uses the nearest authored object/ancestor, then legacy material metadata. This changes only the selected asset instance hierarchy; automatic Character classification remains first. Shared-mesh sibling and imported-root precedence/Undo are regression checked.

## P3 governed impact audio - 2026-10-08

ImpactAudioService adds a project-owned schema-v1 bank at
Content/Audio/Impacts/ImpactAudio.renegade-impact-audio. It maps explicit semantic
surface tokens to bounded lists of governed LP08 Audio .rasset stable IDs.
No filenames or renderer material names classify contacts. Ordinary creation stays
select object -> Surface Type -> done; there is no per-object sound setup.
Default and Character have no supplied cues and remain silent unless an explicit
Default/Character bank entry is provided.

Both Hitscan and travelling-projectile contacts dispatch the same transient native
3D audio player. It resolves and validates all bank assets once per scene revision
before activation, uses the SoundEffect bus, avoids consecutive variant repeats,
caps voices at 32, updates listener spatialization, removes ended voices with a
ten-second safety lifetime, pauses/resumes existing voices and stops them on reset,
screen transitions, scene replacement and shutdown. It never serializes playback
voices into the scene. Legacy projects without a bank remain compatible/silent.

Audio products live in Content/Audio/Impacts/<Surface>/Impact_1.rasset and
Impact_2.rasset. Byte-identical supplied WAVs are retained in SourceAssets/Audio/Impacts
for governed reimport. Test Level snapshots include bank, registry and required
products; Build Game discovery adds the bank and all required audio products to
the normal dependency graph. Packaged Runtime resolves audio stable IDs through
content-manifest.json and never needs retained SourceAssets.

Tests/ImpactAudioTests.cpp covers bank identity/save-reload, duplicate rejection,
bounded PCM WAV validation, governed import/resolution, snapshot closure, package
lookup without sources/registry, native voice playback/variant isolation, cap,
pause lifetime and reset. Its --install helper imports the explicitly mapped
supplied packs; --verify and --tag-metal run graphics-enabled real-scene Build Game
discovery plus supplied WAV decode checks. --tag-metal is for the disposable Bow
Playground only. New-project automatic starter-bank installation and bank editing
UI are not added by this checkpoint.


### P3 impact VFX first three surfaces (local candidate, 2026-10-08)
Metal, Wood and Concrete now have separate generated 64x64 masks and bounded presets:
Metal narrow short sparks and a dent/scuff mask; Wood pointed splinters, a small tan dust puff and a split mask; Concrete irregular chips, a broader grey dust puff and a chipped mask. GetImpactTexture shares seven built-in GPU textures; no external texture paths, imports, profiles or new inspector controls. Other categories retain their earlier presets. Hit normals direct bursts outward; random velocity spread uses native normal_factor with random_factor=1 to avoid negative starting sizes. Dust expands and fades, fragments shrink/fall. Embedding projectile definitions use reduced particle counts and decal size; this is an internal stick-on-impact heuristic, not a dedicated weapon-class system.
Native effect cleanup remains capped at 128 emitters, each polished burst capped at 64 particles; decals remain capped at 64 and expire after 18 seconds or reset. Both Hitscan and physical projectile presentation use this common function. Contact diagnostic records remain, but orange debug contact spheres are removed from normal gameplay rendering.
No change to select-object -> Surface Type -> done workflow. No authored custom flipbook UI, mesh debris physics, or final remaining-surface art added.
Changed files: Runtime/src/RuntimeImpactTextures.h (new), Runtime/src/RuntimeProjectileVisuals.h, Runtime/src/RuntimeProjectileSession.h, Runtime/CMakeLists.txt; Tests/ImpactAudioTests.cpp adds disposable --tag-wood/--tag-concrete and governed --quiet-projectile <descriptor> <asset-id> validation helpers.
Bow Playground original flaming-arrow definition retained at BUILD/p3-audio-before/FlamingArrow-before-vfx.rprojectile. Quiet-arrow test clears only its flight layers and explicit projectile impact overlay through SaveProjectileAsset, to make surface response visible. Test wall surface is set using the normal scene-document authoring service.
First visual captures failed acceptance: flaming-arrow overlay obscured surface bursts; debug spheres persisted; native spread was disabled and fragments were too small. Corrected emitter spread and size before accepting later visual evidence. Runtime link initially failed because the test game locked the binary; test game closed and rebuilt. Quiet-projectile helper initially lacked ProjectileAssetService include; fixed before use.
Verification results and any remaining visual limits follow in HANDOFF. No commit/push/merge; existing broad working-tree provenance remains under review.

### Built-in impact powder resource (P3 candidate, 2026-10-08)
Runtime embeds the source RGBA ConcreteDust.png in Windows RCDATA 7301 and lazily decodes it with Wicked ResourceManager from memory. Native resource lifetime is cached; exported Runtime needs no loose sprite file. Concrete powder and smaller Wood powder share this neutral texture with separate tint/scale/count/lifetime presets; Metal has no dust. Small spark/splinter/chip/decal masks remain procedural, with chips using an angular polygon. Object Surface Type remains the sole creator classification. Tests embed the same source independently of the Runtime CMake target. Generated asset prompt/hash are in Runtime/Content/Effects/Impacts/PROVENANCE.md. In-motion owner acceptance pending after rejection of the first procedural look.

### Glass / Water impact behaviour prototype (2026-10-09)
RuntimeImpactGeometry owns bounded transient mesh entities (Glass prism shards; Water crown/rings), each with private same-entity mesh/material, analytic presentation motion/fade, reset/expiry cleanup and projectile-query exclusion through RuntimeProjectileVisuals roots. No rigid bodies, scene-object destruction or fluid simulation. Glass adds a crack decal; Water adds droplets without bullet holes and retires sticky-arrow appearance. The Surface Type UX is unchanged. Owner accepts behaviour as a test but explicitly rejects ALL current impact art as low-quality generic/stylised; realistic authored assets and an approved visual reference remain required. Native rendering is used, but no visual parity or production-quality claim is made.

### Earlier generated Character blood candidate (2026-10-09; owner rejected)
Character surface presentation now uses an embedded 4x4 16-frame liquid spray atlas played once over lifetime with native frame blending with native SOFT_LIGHTING and zero emission, plus RuntimeBloodEffects droplets sharing a private per-scene mesh/material. Droplet presentation integrates gravity and traces one bounded short scene segment per update, excluding Characters and transient visuals; a confirmed world contact produces an attached blood decal, with native Water excluded. Caps: 96 droplets and 128 stains with oldest eviction; droplets 1.6s, stains 600s of gameplay with final 30s fade. Stains darken and increase material roughness while reducing reflectance over 90s; pause freezes ageing, reset retires shared resources. Enlarged spray and 0.15-0.20m collision-derived stain radius are internal presets. RCDATA 7304/7303 and BLOOD_PROVENANCE.md govern packaged artwork. Arrows/non-sticky projectile or Hitscan strength differs internally. Stain attachment preserves the world contact when parenting to scaled/translated receivers; the previous local-space flag hid stains beneath the playground floor. Native decal drying binds shared bounded surface textures because material roughness scalars alone do not drive decals; dielectric reflectance is .04 fresh and .02 dry. This is a generated-frame projectile candidate; dedicated melee contacts, skinned wounds and fluid animation remain open. Owner rejected this generated version: behind-dummy appearance, rushed timing, unrealistic spray and furry floor stains. Creator Character classification stays automatic.

### KNIFE authored blood experiment (2026-10-09)

The private-project replacement uses governed scene material bindings and two bounded native PBR liquid-sheet objects with a 64-frame mask/normal atlas adapted from the supplied KNIFE pack. Existing tracked droplets and native attached stains remain. Floor masks are compact procedural wet-footprint fallbacks; proper authored floor art is still missing. No SPH, renderer fork, custom serializer, new normal-user profile chain or quality acceptance. See [candidate design and limits](P3_KNIFE_BLOOD_CANDIDATE.md).

### Projectile visual update ordering

Runtime must create/update/remove transient projectile presentation before
Wicked's Scene update builds GPU instance data. Component-array deletion after
that upload can mismatch CPU render selection and uploaded instance transforms;
blood-sheet expiration reproduced a one-frame metre-scale droplet. Runtime aims
against the currently completed scene and refreshes its displayed player camera
after the subsequent native physics step. No second native Scene update is added.

### Rigid retained projectile presentation
Retained projectile roots track receiver contact and rotation explicitly during
pre-upload Sync. They do not inherit nonuniform receiver scale through native
TRS parenting, which can introduce shear and distort an oblique arrow. Contact
position follows receiver geometry; authored projectile proportions remain fixed.
This is transient presentation state and does not alter scene serialization.

### Native water impact ripple presentation
Water semantic contacts create transient transmissive crown/drop geometry.
Horizontal contacts also call Wicked Scene::PutWaterRipple with its built-in
normal texture; this path requires an actual native WATER shader receiver for
surface distortion. Surface Type classification never silently changes visual
materials. Impact-owned native ripples are capped and selectively reset; native
Character ripples remain independent. No renderer fork or fluid simulation.


### Governed impact debris artwork

Optional scene materials tagged renegade.impact.glass_shards, rock_shards or
wood_shards provide governed 2x2 static alpha atlases. RuntimeImpactGeometry
uses four independent native lit cards with bounded ballistic motion and expiry;
metadata-backed texture dependencies follow normal Save/Reload and Build Game
resource discovery. Missing donors retain procedural fallbacks. This is an
internal candidate path, with no authoring UI or custom picker exposed.


### Governed surface impact marks

Optional scene material keys renegade.impact.mark.<surface> own colour/normal/
surface atlas ResourceAssets. Native projected decals use one static 2x2 quarter
with per-hit roll/size; asset discovery follows existing material metadata.
Character marks require a resolved contact triangle and follow its barycentric
centre/basis through native GetPositionOnSurface. This tracks a local projection,
not UV paint, and lacks skin-versus-clothing authoring or live animation parity
acceptance. Donor absence retains prior world-mark/no-Character-mark fallback.

Governed world impact marks also use triangle anchors, so their dimensions avoid
nonuniform receiver-parent scale. Existing procedural fallback marks retain
legacy attachment. Projector depth tolerance is .035 world-space half-depth.


### Local wound trickle presentation

Embedded projectile Character wounds can add one short gravity-aligned projected
blood trail at the tracked triangle. Transient mark age drives four-second growth
and later drying; after flow stops the stain retains its orientation relative to
the receiver triangle. It shares bounded impact mark lifetime/reset ownership.
No cross-triangle runoff simulation or live animated attachment parity is claimed.


### Impact mark completed-pose refresh

Runtime projectile entity lifecycle stays before native scene upload. After native skinning completes, a transform-only mark anchor refresh and public native RunDecalUpdateSystem refresh render-facing decal matrices and bounds before PreRender visibility/upload. No second full Scene update and no post-upload entity mutation. See P3_ANIMATED_WOUND_VERIFICATION.md for same-pose and loop-transition evidence.


### Retained projectile skin frame

Character retained projectiles can capture a contacted mesh triangle and retain a rigid impact pose relative to its orthonormal barycentric frame. Completed native skinning supplies the current frame. Post-update refresh changes only retained arrow world transforms and existing render-slot pose/bounds/TLAS data while preserving local hierarchy, previous-frame history and allocation. Entity lifecycle remains in pre-upload Sync. Unresolved contacts keep the object-relative fallback; invalid captured receivers retire on pre-upload cleanup. See P3_ANIMATED_WOUND_VERIFICATION.md.

## Project-owned impact defaults

Studio Surface Type selection calls EngineBridge PrepareImpactDefaults against
an optional private library beside Studio. The service copies only tagged material
donors and their governed texture bindings, importing payloads through the existing
ResourceAssetService into the target project's canonical Textures/Audio folders.
Stable source library IDs identify default import paths; target products have
target project identity and stable IDs. Existing matching donor tags and audio
banks win; imports do not overwrite different payloads. Native material settings
are preserved, all source texture handles cleared, then target bindings restored.
The scene command adds missing donors with Undo/Redo; asset imports/audio bank are
durable project resources and remain after Undo. Save, Test Level and Build Game
reuse existing material/audio dependency closure; no new package lookup policy.
A persisted impact-defaults donor flag selects accepted directional blood without
a process diagnostic switch. Reset prevents cross-scene profile leakage.
Private art is an optional distributor input RENEGADE_IMPACT_DEFAULTS_DIRECTORY,
copied beside Studio after build; it is not committed. Missing kit keeps existing
baseline presentation. Partial preparation failure may leave unused imported
resources, but scene donors are not committed and custom resources are preserved.


## Environment night authoring recovery (2026-10-16 candidate)

Environment is the single authoring pane for weather, sun, native stars, night
atmosphere and aurora. There is no separate Night Sky workspace or navigation
state. Session-owned disclosure controls hide children and lay out every section
and the following history/save actions in flow order; they do not create scene
commands. Existing Weather/Sun/Ocean/Precipitation services retain their mutation
boundaries. NightSkyService retains versioned Environment metadata and runtime
hydration; zero extension intensities preserve the original shader path.
The UI recovery does not change the pinned Wicked pointer or Weather GPU ABI.
See [recovery evidence](NIGHT_SKY_ENVIRONMENT_RECOVERY.md) and
[current curtain visual checks and limits](NIGHT_SKY_CURTAIN_VISUAL_CHECK.md).
The modular aurora integrates folded emissive sheets into the existing realistic
sky, with green lower folds and pink upper wisps. Optional GPU proof mode captures
real DX12/Vulkan RenderPath3D frames without desktop input; it is not a substitute
for native editor interaction or complex-scene performance acceptance.

The optional procedural Milky Way is independently authored under Environment >
Stars and shares the versioned NightSkyService command/metadata path. Its scalar
uses reserved night_zenith.w without changing the shared GPU ABI. Old schema-v1
scenes without the optional key remain off. Both DX12 and Vulkan were rendered;
see [Milky Way validation and remaining limits](MILKY_WAY_VISUAL_CHECK.md).


### Environment probe authoring frame boundary

Queue new probe components at EVENT_THREAD_SAFE_POINT before native Scene::Update prepares the parallel probe-bounds array. RefreshEnvProbes requires matching component and bounds counts. Studio diagnostics owns captured-sphere authoring visibility; the GUI overlay supplies selectable markers. New editor probes use native live capture, while saved static/live choices remain authoritative.

## Optional gameplay inventory service (INV-G0/G1, October 2026)

`InventoryService` is a UI-independent, opt-in EngineBridge component.
`InventoryItemDefinition` is reusable item data; `InventoryItemStack` has
durable instance identity and quantity; `InventoryContainer` has independent
slot and weight policies. Add/remove/transfer operations validate prior to
commit and are all-or-nothing. Versioned snapshots are portable but are **not**
yet integrated with the governed game-save authority.

Existing `.requipment` semantic actions and animation retain their ownership;
inventory definitions may only reference that asset through its stable ID.
StoryFlow owns optional Screen lifecycle; the shared UI Designer owns artwork
and binding authoring; Lua/C++ overlays must also be possible without a Screen.
The upcoming Runtime/Lua adapter must consume the same gameplay authority, not
a second item store. No default Player inventory or hotbar is created.
See `docs/INVENTORY_CORE_G0_G1.md` for scope, limitations and gates.

### Scoped inventory gameplay and Lua provider (G2, October 2026)

`InventoryService` has one authoritative item/container store and a bounded
change journal with independent cursors and overflow detection. The
`InventoryGameplayGateway` is a **capability view** over that store, never a
replacement owner. Trusted Runtime may grant container read/deposit/withdraw,
optionally permitting scoped container creation and item-definition authoring;
ungranted scripts cannot observe or modify private container contents.

`InventoryLuaBridge` exposes the optional `renegade.inventory` namespace
inside the existing governed Lua 5.4 environment. The native Runtime script
instance holds an invalidatable context token and only installs the namespace
when a trusted per-script gateway resolver is provided before `StartScene`.
The namespace is absent when inventory is disabled. Lua list results are
paginated. This is an **API integration seam**, not an active-world Player
inventory: no Runtime inventory owner, entity capability grants, project
data adoption, game-save integration or packaged Test Game proof is yet in
place. See `docs/INVENTORY_CORE_G2.md`.

### Level opt-in inventory Runtime owner (G3-A, October 2026)

`RuntimeInventorySession` is a level-scoped, opt-in Runtime owner. A normal
level has no inventory authority, script bindings or performance work. A
project may explicitly supply a scene-adjacent, versioned
`.wiscene.rinventory` snapshot and an optional script access companion
`.wiscene.rinventory-access`; the latter grants exact script-instance /
owner-scoped read/deposit/withdraw, item-definition and container-creation
capabilities. Companions are checked for project-root containment and parsed
before any partial state is committed. Creator scripts stop before Runtime
destroys bound gateways. The first functional Player-to-chest transaction is
verified in the standalone Lua host fixture. The companion format is
**provisional** and not yet governed project asset/save/packaging authoring.
See `docs/INVENTORY_CORE_G3A.md`.

### Optional inventory Test Level projection (G3-B partial, October 2026)

`InventoryTestLevelSnapshot` projects validated authored
`<scene>.rinventory` and access companions into disposable Test Level scenes.
It is opt-in and does not register items for games without inventory. The
reference `Examples/Inventory/InteractTransfer.lua` reads existing Player/
Entity position, Interact input and the single authoritative inventory gateway
to perform a validated transfer. Its script properties and container grants
must be deliberately authored; no Inventory Designer exists. Test Level
projection and Lua host interaction passed isolated tests but complete
Test Game and packaging were not exercised. A production authoring/asset
schema, Build Game typed dependency closure, game-save authority and world
visual interaction polish remain open. See
`docs/INVENTORY_CORE_G3B_CHECKPOINT.md`.

### G3-C optional inventory Build Game closure and save payload (October 2026)

`InventoryDependencyProvider` is now registered by the existing
`WindowsGameBuildProjectService` for reachable Scene nodes. Inventory
snapshots and optional access-policy sidecars are declared typed required
`Data` dependencies only when present, subject to project containment,
bounds and schema validation. The existing collector/registry/package plan
remains the dependency authority; ordinary inventory-free games are unaffected.

`RuntimeInventorySession::CaptureRuntimeState` and `RestoreRuntimeState`
supply a bounded in-memory payload to a future save-game module; neither
method writes authored Scene files, implements save slots or asserts player
profile/saveDataId identity. See `docs/INVENTORY_G3C_PACKAGING_PERSISTENCE.md`.
Full standalone Build Game and persistent slot acceptance are not yet proven.

### G3-D shared inventory script-grant validation (October 2026)

`InventoryAccessPolicy` is the single bounded and versioned authority for
parsing inventory creator-script grants. Runtime, Build Game dependency
discovery and Test Level snapshot projection all use the same parser.
It validates actual referenced container identities, read/deposit/withdraw,
DEFINE and CREATE capabilities, script/owner IDs and duplicate grants before
a live gateway is configured or a companion is packaged. No default
inventories, UI screens, equipment changes or save slots are introduced.
See `docs/INVENTORY_G3D_ACCESS_POLICY.md`.

### G3-E inventory production build / optional package-plan proof (26 October 2026)

The production Windows Runtime now links against the pinned Wicked Lua 5.4
headers via `Runtime/S3GovernedLuaRuntime.cmake`; EngineBridge,
ScreenRenderer and Runtime link in the full VS2022 Release build.
`Tests/WindowsGameBuildProjectTests.cpp` now exercises the actual StoryFlow
collector and Build Game plan with/without optional Scene inventory
companions; malformed access fails during build preparation. Existing DX12
StoryFlow project and a disposable inventory-enabled copy both pass the
linked Runtime smoke launch, but full packaged staging and visual
pickup/chest gameplay remain pending. See
`docs/INVENTORY_G3E_FULL_BUILD_PROOF.md`.

### G3-F governed Lua interactive inventory proof (26 October 2026)

A safe, explicitly invoked fixture-authoring utility
`RenegadeInventoryRuntimeProofAuthor` uses the same
`ScriptDocumentService`/Global Script validation as the editor to attach
a level-scoped inventory observer to the disposable inventory project in
`BUILD`. It binds exact per-instance container permissions, queries
the one authoritative Player/chest state, shows existing UI prompt and
routes an E/Interact transfer through the G2 Lua gateway. Real DX12
Runtime boot passes, but human visual Interact acceptance is not yet
verified. See `docs/INVENTORY_G3F_INTERACTIVE_PROOF.md`.

### G4-A optional inventory overview (26 October 2026)

`InventoryOverlayView` is an EngineBridge read-only, revisioned projection of
the existing authoritative Player/chest containers. Runtime caches and
renders a bounded two-column overview through its existing
`RuntimeRenderPath` only for inventory-enabled levels. Press `I` to
show/hide and use the owner-accepted Lua `E` transfer to update the live
quantities. There is no second item authority, UI Designer replacement,
equipping logic or mandatory inventory. The temporary native overview is
**not** the final authorable inventory UI: G4-B will connect item slots and
validated transfer commands to shared Screen/UI Designer capabilities.
See `docs/INVENTORY_G4A_LIVE_VIEW.md`.

### G4-B1 scoped selection and item transfer (26 October 2026)

`InventorySelectionController` is an EngineBridge presentation/controller
seam independent of Wicked and UI Designer. It retains stable selected
container/stack identities, reconciles external Lua changes, and delegates
one-item transfers only to a trusted `InventoryGameplayGateway`. Runtime
creates its private, per-scene gateway for existing Player/Chest containers
and renders a selected row within the opt-in G4-A preview. Keyboard
navigation uses Up/Down, Tab and Enter; while open, movement/fire input is
suppressed, but the accepted E/Interact Lua fixture and Esc/Pause remain.
The first G4-B1 step is **not** a new Inventory Designer, finished icons,
drag-and-drop, mouse focus, save slots, or an authorable gameplay screen;
those remain G4-B2. See `docs/INVENTORY_G4B1_SELECTION_TRANSFER.md`.

### G4-B2A inventory through an editable standard Screen (26 October 2026)

`InventoryScreenAdapter` provides a normal schema-v3 Overlay Screen with
regular editable Image/Text/Button widgets and explicit per-slot action IDs.
A read-only view projection fills only transient widget text/enabled states;
mouse and keyboard activations route into the existing
`InventorySelectionController` and scoped `InventoryGameplayGateway`.
The authored Screen stays immutable, optional and disabled by default.
Runtime can load its enabled **transient copy** through the sole shared
`RuntimeScreenPresenter` implementation when the inventory module
explicitly opts in. G4-B2's BUILD-only prototype opt-in marker and fixed
filename are provisional, not a shipping project authoring or package API.
A globally enabled Screen caused a startup regression; the disabled Screen
with explicit runtime-module opt-in passes the DX12 Smoke. See
`docs/INVENTORY_G4B2_EDITABLE_SCREEN_PREVIEW.md`. Screen click/pointer
behaviour, original artwork, general Inspector wiring and owner acceptance
remain pending.

### G4-B2B Screen click and Lua Interact input regression (26 October 2026)

The creator-reported G4-B2A slot click and E-key paths failed live
acceptance despite visual rendering and smoke. Runtime now treats an
open enabled Inventory Screen as its own input owner: the gameplay
action-map still captures authorised E/Pause while its pure input policy
suppresses world movement/combat. Wicked's release-click extra guard is
exempted for inventory.slot.* actions only; all Screen activations still
use the regular RuntimeScreenController and permission-scoped gameplay
gateway. The existing native Screen gains transient status messages
and rejection diagnostics. A separate BUILD-only editable ActionFix
Screen and launcher support owner verification. All 12 isolated inventory
tests, 3 linked UI/input tests and three sequential DX12 StoryFlow smokes
pass, but physical E/mouse actions still require owner acceptance.
See `docs/INVENTORY_G4B2B_INPUT_TRANSFER_FIX.md`.

### G4-B2C transient screen text and binding-frame stability (26 October 2026)

Owner screenshot exposed a Screen cache bug: live InventoryService/Lua
state changed while the UI Designer-authored Screen labels reverted to
their initial 3/2 values. Runtime's `SetWidgetState` rebuilds a full
binding frame, overwriting texts set for previous slot widgets.
`RuntimeScreenController` now stores unbound runtime-projected
Text/Button labels as per-instance transient overrides, reapplying
them after full binding/state resolution and clearing them on Screen
initialisation. Authored Screen assets, item authority and styling remain
unchanged. A production-linked regression replays the exact repeated
slot update order through live transfers and verifies 2/1, 0/3,
1/2, transfer-status preservation and reset isolation. See
`docs/INVENTORY_G4B2C_LIVE_SCREEN_REFRESH.md`.

### G4-B3A stable scoped drag transfer (26 October 2026)

`InventoryDragTransfer` is a UI-independent, revisioned pointer-gesture
model that tracks the stable stack identity/quantity but never owns item
state. Ordinary clickable Screen slot buttons still move one item; optional
shared ScreenRenderer pointer callbacks allow native Runtime screens to
recognise drag onto another resolved slot rectangle and request a full
stack transfer through the existing permission-scoped gateway.
Late Lua mutations invalidate in-flight drags, and outside/cancelled
gestures never change inventory. No source edits in Wicked or new
Inventory Designer. The BUILD-only authored drag preview is separate
from the accepted G4-B2C Screen; owner pointer acceptance pending.
See `docs/INVENTORY_G4B3A_DRAG_TRANSFER.md`.

### G4-B3A2 quantity modifier and default one-item drag (26 October 2026)

Live G4-B3A pointer dragging was confirmed working by the owner, but
the previous default moved a full stack. The revised editable inventory
Screen moves one item on an ordinary drag. Holding Shift at mouse-down
captures the full stack quantity for that gesture. The quantity is
validated with the same stable item instance/revision and scoped atomic
`InventoryGameplayGateway`, so UI preference changes introduce no second
item ownership or unchecked transfer path. Clicking and governed Lua E
still move one item. See
`docs/INVENTORY_G4B3A2_SINGLE_DRAG_MODIFIER.md`.

### G4-B3B1 standard Screen graphical item icons and hover details (26 October 2026)

Inventory starter art is a **project-owned UI presentation concern**, not
a new gameplay item definition authority. The existing `InventoryService`
definition ID is projected read-only, safely mapped through a whitelist
to a project-contained PNG resource. The normal Screen v3 authoring system
provides 4x2 Button tile grids per container and additional noninteractive
icon Image widgets; the linked shared Wicked ScreenRenderer can switch
icon resources at Runtime after path validation. A fixed hover details
Text widget uses the existing resolved slot hit geometry, with no new
input routing. Source original PNG assets and generator are shipped
only in the isolated inventory branch; the BUILD fixture copies icons
without overwriting them. This is a new optional Screen template and
does not alter accepted G4-B3A2 click/drag transactions. General
Inspector Screen-ID authoring and standalone packaging are open.
See `docs/INVENTORY_G4B3B1_ICON_GRID.md`.

### G4-B3B2 semantic buttons with separate graphical quantity labels (27 October 2026)

The G4-B3B1 owner screenshot showed gameplay quantities and Lua proof
synchronised but the wrong icon and clipped captions. Item definitions
from Lua use `health-potion`, so the presentation-only whitelist
explicitly maps it to the original `potion.png`; no untrusted asset
paths are constructed. Standard ScreenService requires Buttons and
Text to carry valid nonempty semantic/caption fields. G4-B3B2 retains
interactive Button labels for validation/focus but hides their visual
glyphs, while 16 noninteractive Text widgets in the ordinary editable
Screen show the right-aligned `xN` badges. Empty badges are hidden.
Runtime projects both text and visibility from the existing authoritative
revision. This avoids altering the engine's general Text positioning
rules or the already owner-accepted click/drag/E actions. See
`docs/INVENTORY_G4B3B2_ICON_LABEL_FIX.md`.

### G4-B3C0 creator-controlled inventory presentation contract (27 October 2026)

Owner permits a ready-to-use inventory Grid **only with unrestricted
creator control over appearance and editable/replacable action logic**.
The default widget, all its theme/style properties, icon scaling,
geometry, focus/hover/scroll decoration and asset references must be
authorable in the existing Screen UI Designer. Full Lua/C++ custom UI
remains independent; default use/transfer/drop rules are replaceable
through explicit, validated gameplay policies and scripts. No shadow
item storage and no untrusted mutation of permission grants.

The pure `InventoryGridViewport` service computes visible absolute
slot ranges from the authorised container's capacity, not from
presently populated stacks or the existing G4-B two-panel preview
rows (which are capped to 24). It validates square/free cell geometry,
padding/gaps and icon fit plus scroll position/wheel mapping,
without owning any presentation widget or gameplay state. This
G4-B3C0 slice is **not a working scrollbar**. Later G4-B3C1+ binds
the viewport to a governed paginated read-only item projection and
the editable Screen renderer, followed by Inspector controls,
governed creator actions, packaged Runtime and owner acceptance.
See `docs/INVENTORY_G4B3C_CREATOR_CONTROL_SPEC.md`.

### G4-B3B3 inventory pointer lifecycle independent of visual widget drag focus (27 October 2026)

The owner rejected repeated drag and Shift/LMB behaviour in the G4-B3B2
graphical inventory, though its artwork/quantity layout is accepted.
Per-widget Wicked OnDragStart/OnDragEnd is no longer used for the
inventory transaction path. Runtime now polls the existing governed
pointer state while an authorised overlay is open, hit-tests the
resolved regular Screen slot geometry, and uses a pure
`InventoryPointerGesture` policy for repeated presses, Shift at
mouse-down, movement threshold, release and native redundant-click
suppression. It still invokes the pre-existing atomic
`InventoryDragTransfer` via scoped InventoryGameplayGateway;
keyboard/controller/Lua and other Screen controls are unchanged.
Tests exercise repeated gestures and whole-stack reverse against
a real InventoryService. This is a candidate pending live owner
pointer approval. See `docs/INVENTORY_G4B3B3_REPEAT_DRAG_FIX.md`.

### G4-B3C1A governed paged inventory projection (27 October 2026)

Inventories are authoritative in one `InventoryService`; the
UI-independent `InventoryGridPage` service reads a permission-scoped
`InventoryGameplayGateway` snapshot and projects a bounded visible
window of absolute positions and stable stack identity via the
creator-configurable `InventoryGridViewport`. Unlike the old
two-container WIP Screen's 24-row limit, pages can represent
arbitrary positions beyond row 24 without inventing new item
storage. `inventory.grid.cell.N` is a *visible index*, not item
authority. Drag/click commands must resolve that index through
the captured page and verify unchanged inventory revision,
identical current absolute stack identity, source read grant and
atomic scoped `InventoryGameplayGateway::Transfer`. A drop
selects the destination CONTAINER, not a promised physical position
inside a packed-stack list. Runtime render, persisted Screen grid
widgets, scroll wheel and scrollbar Inspector binding remain open;
G4-B3B3 owner-accepted overlay is unchanged. See
`docs/INVENTORY_G4B3C1A_PAGED_BINDING.md`.

### G4-B3C1B editable paged Screen and row-scroll Runtime (27 October 2026)

The creator UI is an ordinary Screen v3 document with 132 normal
widgets and 44 button actions over two independent 5x4 paged
inventory views. It is a disposable opt-in template, not a separate
inventory authority. `InventoryPagedScreenAdapter` binds each
authored Button's `inventory.paged.<panel>.slot.<visibleIndex>` and
decorative Image/Text widgets to a transient G4-B3C1A
`InventoryGridPage`, including absolute slot range labels and
up/down arrows. Runtime also uses Wicked's native pointer-wheel
delta when a visible slot is hovered. The existing B3B3 owner
accepted pointer lifecycle captures Shift at pointer-down; the
page model rechecks captured stable item identity and revisions
before a gateway transaction. Destination drops mean selection
of the destination container, not precise positions in the
compact-stack inventory service. A dedicated paged marker in a
cloned BUILD-only project prevents change to the accepted legacy
4x2 screen. A draggable Slider thumb, creator Inspector/asset
mapping and custom Lua/C++ behaviour hooks are not yet wired.
See `docs/INVENTORY_G4B3C1B_SCREEN_PAGING.md`.


## Inventory Screen authoring facade and local dispatch — 27 October 2026
G4-B3C4 uses the ordinary ScreenAuthoringSession as the sole persistent UI authority. A normal Inventory Inspector derives its draft from paired native widgets and applies atomic resize/style commands; there is no separate inventory layout asset or item store. Runtime item authority remains InventoryService behind its scoped gateway. Strict inventory action parsing distinguishes local gameplay controls from Story Flow navigation even in old Screens without local_only flags. Only the dedicated inventory presenter admits these local requests.

Screen v3 has optional per-widget image_fit (0 Stretch, 1 Contain, 2 Cover), rendered identically by the shared ScreenRenderer. Missing legacy fields preserve Stretch. Runtime renderer instances synchronize transient visible/enabled state into their own layout document so a layout pass cannot restore stale initial control eligibility. This state is never written back to the creator's Screen.

See docs/INVENTORY_G4B3C4_CREATOR_WORKFLOW.md for final verification and explicit remaining release/module boundaries.

G4-B3C4b: shared ScreenDocument::MaximumActions=128 replaces the previous 64-action guard without schema changes. Paired inventory grids permit 40 visible cells/panel within 256 native widgets. FitInventoryPagedGridSlots computes constrained native geometry; Inspector explicitly offers fit-and-apply after a size rejection. Errors render in red, weighted wrapped 14 px text directly under Apply. See INVENTORY_G4B3C4_CREATOR_WORKFLOW.md for verification.

## Terrain initialization and Player Start preview isolation (November 2026 candidate)

CreateTerrain replaces root-height compensation with a native serialized constant
HeightmapModifier. The standard root remains at zero; initial samples represent
zero within -20..120 metres. The pinned generator applies the same modifier to
every initial and expansion chunk. Existing terrain deserialization is unchanged.
No WISCENE schema, upstream source, core overlay or dependency pin changes.

SculptTerrain clamps the canonical edited height before updating duplicated mesh
samples and R16 encoding, keeping the mesh, saved data and refreshed native
heightfield within the same envelope. New terrain starts bare; the existing
manual vegetation initializer enables native grass on first painting.
WD01's identity/count gate now caches only after generated chunk meshes have
merged and all manual masks are ready; incomplete synchronization retries.

PlayerCameraPreviewService must isolate generated terrain chunk texture resources.
A copied wi::Resource shares mutable internal state: native preview generation's
SetTexture/SetTextureVirtual would otherwise replace the editor's atlas through
that shared wrapper. The private WISCENE copy receives fresh resource wrappers
for internal chunk materials before native updates. Ordinary authored material
resources retain the established sharing behavior. Preview creation, repeated
rendering and destruction must preserve source texture bindings and authored
terrain data. Reopening only clears the old symptom; resource isolation repairs
its reproduced cause. See TERRAIN_INITIALIZATION_RECOVERY_2026-11-02.md for
verification status.


## Riverbed locality and progress candidate (5 November 2026)

Terrain snapshot application compares exact heights and rebuilds only changed chunks; its canonical normal lookup includes their one-ring neighbours. Optional scoped thread-local bridge progress reports real stages and chunk counts. The Windows Studio progress overlay has an independent UI message loop; live scene/GPU mutation remains at the existing atomic scene-safe point, with editing locked. It does not provide cancellation or asynchronous scene authoring. See RIVERBED_PERFORMANCE_2026-11-05.md for engineering evidence and open acceptance.

## Application VSync presentation

Render settings optionally persist renegade.render.vsync.enabled (default true) on the existing scene carrier. Studio and Runtime apply it through ApplyVerticalSync and Wicked EVENT_SET_VSYNC on first settings application and actual VSync changes. RenderSettingsMatchPath remains a RenderPath-only comparison; application callers separately compare the last applied presentation preference. Normal render commands retain Undo/Redo, dirty state and snapshot persistence. No Wicked core or shader change is required.

## Editor point queries and post-TAA overlays
SceneService point membership asks registered native component managers directly, without whole-scene enumeration or a persistent cache. Editor GUI markers and capsule edges cancel the render camera's clip-space TAA jitter after resolve; the scene rendering projection retains it. See GOBLIN_EDITOR_VISIBILITY_2026-11-06.md.


## Entity lookup work budget
The native component managers already own authoritative membership indexes. Per-entity editor visibility/picking must query them without enumerating entity arrays or rebuilding an asset inventory. EditorPointLookupWorkProbe wraps every registered manager, checks the legacy scanner trips its counters, and requires zero enumeration or mutation across repeated queries in a5500-entity scene. This is a deterministic work check, independent of machine speed. The marker source contract rejects direct whole-scene scans in its visitor. Future derived caches require content/lifecycle invalidation and existing direct-mutation correctness.


## Test Level launch preparation (local candidate, 7 November 2026)

Studio captures the authoring scene and project dependency closure on the UI thread,
then transfers an owned, uncompressed, embedded-asset archive buffer to the launch
worker. The worker writes and fully validates that independent snapshot before
requesting the assistant GPU lease and starting Runtime. It never reads the live
scene. Ordinary save and Build Game serialization remain unchanged. Existing
synchronous snapshot/process entry points retain their behavior for other callers.

On Windows, the worker may stage its complete temporary shadow project under
LOCALAPPDATA/Renegade/TestLevelStorage when that location is on a different volume
and has the payload, companion files and a 4 GiB reserve available. An exact source
ownership marker and fresh session directory govern reuse. Otherwise it writes to
the project snapshot location in the background. The descriptor argument follows
the staged path; embedded data and governed companion files preserve isolation.
Successful exit, failed launch and cancellation clean the owned temporary session.

Launch polling is nonblocking and reports preparation stages. Cancellation during
preparation is cooperative, with native validation allowed to complete before
cleanup. A short UI capture pause remains; the native live scene is not serialized
concurrently. Stage timings append to Intermediate/TestLevelLaunchTimings.tsv.
See HANDOFF for measured local evidence and remaining validation limits.

Native snapshot serialization must retain embedded resource file data before emitting
uncompressed bytes. Native streaming containers are rebound during serialization;
clearing their retained data would leave the live editor dependent on a disposable
snapshot after cleanup. The bridge preserves the native compressed-write retention
policy during Serialize, then switches only the emitted archive to uncompressed.

The transient Test Game progress painter has its own Windows message thread and
owned shared presentation state. It animates a double-buffered indeterminate bar
through synchronous scene capture and asynchronous launch preparation without
reading the live scene or waiting on the Studio thread. Stage captions follow
launch polling. The window does not activate or take input, hides when another
process has focus, and closes on readiness, failure, Stop or owner-window teardown.
No percentage, renderer resources, authored state or launch scheduling changes.

## Selection and scene-assembly authoring

SceneAssemblyService owns shared-pivot numeric selection transforms and grouping
history. Studio supplies the ordered selection and explicit operation (world pivot
position, rotation delta in degrees, or scale factor). Command preparation validates
every selected root before any mutation; a non-representable parent transform
rejects the entire edit. Existing native Translator manipulation remains the
viewport gizmo path, with one atomic batch for its completed drag.

BoxSelectionHits consumes projected object bounds only on a completed selection
gesture. Full containment aggregates all visible component bounds per assembly;
crossing requires intersection with at least one real component. The operation
uses a local lookup index and keeps deterministic discovery order. It adds no
whole-scene discovery to idle frames or point-marker queries.

Edit Pieces and Unpack have one explicit assembly target. Multi-selection keeps
set operations (transform, duplicate, delete, group, save as a new prefab).
Source-independent scene prefabs retain their governed assembly importer identity
in the catalogue; their JSON authoring recipe is not the browser's asset type.

Native scene-duplicate companion hooks first determine whether the source has
script attachments. Fresh unsaved geometry with no attachments needs no saved
identity; scripted duplication retains strict persistent-ID validation and rollback.
The native graphics proof installs the real Studio hook to cover this boundary.

## Light and particle authoring
LightPresetService owns reusable setups, six governed scripts and undoable changes. Pickers call bridge commands.
ParticleEffectService owns composite layers, four local fields, lifetime curves, shapes and shared timing. RuntimeParticleLua exposes governed instance-safe commands. Runtime closure includes presets and texture products. Marker/hierarchy selection resolve complete effect roots.
A bounded configure overlay reproduces particle changes on the pinned Wicked tree. The shared allocator overlay keeps preview Scene lifetimes consistent across translation units. Neither changes the upstream pin.
Size edits queue a selected-emitter update before GPU preparation. Selection does not restart the effect. Percentages use per-layer loaded references; whole-effect scaling is separate.


## General scene prefabs: component and behaviour preservation (2026-11-10)

Scene assembly assets reuse the governed .rasset pipeline and native component
serialization. Geometry, lights, layered particle effects, their material shader
selections, curves, fields and project-owned texture bindings travel together.
Component-only assets retain a known zero mesh count; model-import placement still
requires geometry. Scripted scene-assembly recipes use schema 2 so older readers
reject unsupported behaviour instead of silently dropping it.

SceneAssemblyScriptService copies the shared ScriptDocument attachment codec into
a typed root template. Save validates source modules/dependencies and rejects
entity references outside the selected hierarchy. Placement assigns fresh object
and script-instance identities, remaps internal references, and applies scene plus
companion changes through the existing command transaction. Ordinary hierarchy
duplication preserves explicit external references; prefab export requires a
self-contained entity graph. Delete removes all hierarchy-owned script attachments
with symmetric Undo/Redo. Unknown typed attachment fields remain round-trippable.

Unpack removes structural wrappers and retains an authored root carrying native
components or behaviours as a named individual object. Undo restores the boundary.
Packaged reusable-asset validation preserves authored scene-assembly copies and
unpacked contents instead of replacing them with the source product, so instance
edits and script owners survive startup. This is independent-copy placement;
source-update propagation and a custom shader-authoring system are separate work.


## Dialogue candidate (15 November 2026; unmerged)

DialogueService is a UI-independent, versioned conversation and memory authority.
Studio outline and Advanced controls edit one document with a bounded local history;
NPC assignment uses the normal scene command boundary. Transactional .rdialogue
assets live in project Content/Dialogue and explicit package roots. Runtime caches
bindings on SceneService revision changes, then queries only bound transforms.
Preview and gameplay share DialogueSession and ScreenRenderer/DialoguePanel.
The dialogue workspace uses Studio's opaque dark palette and orange accent,
with its native default font family and readable script rows. Decorative section
fills render before native controls and never participate in focus ordering.
Dialogue modal composition draws an opaque 2D backdrop rather than reading 3D
render targets while scene updates are suspended. Canvas/DPI changes refit its
layout. A completed preview remains a visible terminal card; Runtime still closes
completed conversations. The NPC picker refreshes on scene lifecycle revision,
not on every frame; binding checks use native component lookup. Save-and-attach
uses the existing assignment command and StudioSession scene-save boundary, and
Test in game queues the normal Studio Test Level launch on the following update.
Local voice import validates audio and adopts it with a project document transaction.
Fixed workspace controls retain Wicked's native unit-scale content parent; only
the window's outer scrollbars are removed. Preview replacement input waits for
the preceding pointer gesture to clear. Revision-driven preview document refresh
preserves progress/memory/voice keys, executes no outcomes, and rejects incomplete
documents transactionally. The basic example is literal; Advanced rules remain
general. The Runtime prompt takes its key from the configured Interact binding.
File-dialog completion checks lifetime, open generation and document/line identity.
Dialogue format 2 adds optional project-relative WAV/OGG voice references while
retaining format-1 reads. DialoguePanel uses the existing Voice mixer bus, stops
clips on line transitions/close, and preserves a visit key across pagination.
Save registers audio package roots; Test Game stages validated project clips. It uses a separate native GUI
while the ordinary Studio GUI and scene input are suspended. Preview Screen roots
attach to the dialogue window so modal layering and teardown remain explicit.
Event actions enter the existing gameplay event queue before memory/advance commits.
Test Game scene identity staging is independent of script attachments, so saved
script-free Levels retain the identity needed by Runtime saves. Unknown identities
are never synthesized for unsaved Levels.
Quick-save v2 appends bounded dialogue memory while retaining v1 reads. No Wicked
source or submodule pin change is part of this candidate. See DIALOGUE_EDITOR.md
for outstanding presentation and native acceptance limits.


### Governed dialogue scripting (16 November 2026; local candidate)

RuntimeDialogueScriptApi supplies host callbacks to the existing governed creator
Lua VM. RuntimeScriptRuntime validates opaque EntityRef ownership, generation and
live identity before passing a native NPC to the host. The dialogue namespace
controls the same RuntimeDialogue session and memory used by ordinary interaction;
no Wicked global Lua access or independent conversation state is introduced.
PrepareScene runs before creator on_start so its first start survives the next
Update. Entity bindings refresh on scene revision; script-only assets are resolved
from a lazy per-scene catalogue, never discovered per frame. Exact asset IDs take
precedence over names; duplicate names are rejected.

Memory mutations use existing bounded keys/int values and refresh the Screen on
the following Runtime update. Existing voice visit identity prevents refresh from
replaying a clip. New lifecycle events share the governed GameplayEvent FIFO and
its dispatch phase, with no reentrant callbacks. Lua capabilities are configured
only while stopped and released after on_stop, before replacing scene authority.
DialogueScriptingTests drives real saved assets and RuntimeDialogue through the
governed Lua runtime, including both conditional paths and deleted NPC references.
See DIALOGUE_SCRIPTING.md for creator calls and event semantics.


### Editable dialogue displays (16 November 2026; local candidate)

DialogueDisplayService owns the project-wide Screen assignment and the pure
authoring-template-to-conversation-view adapter. Screen v3 adds an optional
dialogue_role per widget. Roles remain separate from names, text, geometry,
styles and focus order, so ordinary UI authoring does not disconnect content.
The existing Screen authoring history, transactions and resource pipeline remain
authoritative. Required roles are validated before assignment/save; dialogue-role
controls do not also execute unrelated local actions or attribute bindings.

DialoguePanel resolves the template once per scene lifecycle, populates a copy
when dialogue changes, then uses the existing ScreenRenderer, gesture gating
and Voice mixer. Runtime uses the full authored artboard; the conversation
editor shows a readable close-up while the UI editor retains full positioning.
Missing resources or a renderer rejection fall back to the built-in display with
a diagnostic. Test Game staging rejects incomplete custom displays instead.

Dialogue Editor opens the existing standalone Screen handoff on the following
frame and returns through the normal workspace activation boundary. In-progress
conversation history stays resident. A standalone Screen saves independently of
Story Flow routes; the coordinated save path remains for explicit Flow contexts.
Project display selection registers the setting plus the typed Screen dependency
root. The existing Screen provider follows artwork, fonts and theme/component
Screens. Test Level snapshots copy the same explicit dependency closure.
See DIALOGUE_DISPLAYS.md for the creator workflow and supported roles.


### Studio UI composition and shared button presentation (16 November 2026; first pass)

StudioUiPolicy owns the pure visibility and release-gesture rules. The active
level workspace is the only surface allowed to show scene editor markers;
loading, Physics Lab and modal tools suppress them. MarkerIconOverlay keeps
its native GUI input registration but emits pixels only from Studio's clipped
world-overlay pass. Studio composes the pinned upstream scene image and debug
image, then world overlays, then the native 2D GUI. Loading covers or chrome
popups compose last, independent of GUI widget activation order. Physics Lab
routes through this composition path while retaining its native scene Render.

StudioButtonVisual and StudioTheme own shared action-button drawing and opaque
palette tokens. Native Wicked button update/callback semantics remain intact;
custom menu rows use ReleaseAction for matching-release invocation. All twelve
Add options belong to the base menu model, including particle and navigation
commands routed through the specialist chrome callback. No new authoritative
scene, project UI asset or gameplay presentation format is introduced. The
runtime authored Screen remains separate. See UI_COHESION_PASS1.md for scope
and acceptance status.

Popup exclusivity pauses ordinary GUI input and specialist manual controls,
without calling Activate on the entire chrome backdrop. This preserves native
Inspector drawing order. Viewport selection uses the same Environment/Terrain/
Render workspace exit as hierarchy selection, so a newly selected asset owns
its Inspector even when a different property tab was previously active. Shared
InspectorContentWidth reserves Window::GetControlSize for the scrollbar before
it appears, and narrow layer masks wrap to four columns with measured row space.


### Approved Studio icon catalogue and toolbar input (16 November 2026)

Studio owns the 65-icon SVG catalogue, title manifest and one padded 48 px atlas.
The existing Wicked Canvas supplies logical/physical scaling; StudioIcons draws
atlas source rectangles and shared opaque button faces. Loading happens once
per texture rather than per button/frame. The editor logo and creator-authored
runtime Screen resources remain separate.

Custom Studio and Story Flow chrome use common control descriptors for pixels,
bounds, enablement and action identity. Interaction owns one matching-release
gesture and transient tooltip state; native buttons reuse their existing
callback authority. Keyboard focus is separate from hover/held/selected states.
An exclusive GUI owner cancels held input and tips while temporarily retaining
keyboard focus; clicking elsewhere releases it. No new scene inventory,
authoritative selection, graph model, history or serialization format is added.
See UI_ICON_INTEGRATION.md and its scoped native evidence.

JourneyWorkspaceHeaderHeight now keeps the Story Flow shell, native workspace,
canvas hit region and scissor boundary in agreement. The 192 logical px header
reserves clear row spacing around Fit. Persistent viewport controls such as Audio
continue to render during popups; exclusive input and the foreground popup pass
provide ownership instead of hiding the control.

Selected-object prefab toolbar presentation and pointer hit targets share the
specialist-context exclusion: Audio (including particle/navigation ownership)
and Physics do not expose scene assembly controls. Scene viewport selection
feedback remains independent, so suppressing this contextual toolbar does not
remove box-selection feedback.

Explicit viewport and hierarchy selection events reconcile specialist inspector
ownership after changing StudioSession selection. OnSceneSelectionChanged
releases Audio/legacy particle/navigation, chooses the selected entity's typed
specialist if appropriate, and otherwise restores the Scene inspector. This is
event driven: opening the global Audio mix with a retained ordinary selection
does not immediately close it. Physics Lab retains its authoring target flow.

### Suspended-scene preview composition (16 November 2026)

Light, Particle and Dialogue share one opaque 2D modal composition boundary.
Only their private preview may render while the main scene is suspended; the
main 3D render result must not be sampled because resizing can replace it before
another scene frame writes it. The close frame retains that ownership until the
next normal scene Update. See evidence/ui-modal-resize for the native regression.

Light creation reconciles hierarchy and inspector immediately when clearing
selection. Native resize queues a one-time inspector refresh, including after
the modal's 2D Window update; background layout cannot retain controls for an old
selection or fixed legacy geometry. No second selection or render graph is added.

Dialogue display-editor resume follows native Window visibility semantics:
fit, show the parent, then restore the selected row's basic/Advanced field
visibility and NPC targets. Showing the parent after hiding individual fields
would re-enable every child. The normal Open and resume paths must preserve this
ordering. See evidence/ui-dialogue-resume for the full native round trip.

## Whole-scene viewport view modes — 16 November 2026

SHOW uses the existing native renderer through one Studio setter shared with
Render diagnostics. View mode is a ProjectService editor preference, separate
from authored render settings and Runtime. Native diagnostic lifecycle resets
restore that preference; path tracing temporarily suspends it. Dedicated
coplanar overlay PSOs are compiled through a bounded generated-source overlay,
with the original renderer and submodule pin preserved. See WIREFRAME_VIEW_MODE.md.

## Reusable vehicle starter projects

The standalone vehicle project creator copies a complete authored starter into a new directory. It retains scene and entity identifiers, assigns a fresh project identifier, updates owned sidecar references and refreshes asset registry hashes. Each starter opens as an ordinary editable Studio project with the same main level and input setup as its authored demo.

Merlin and Oriole use two additional modes of the native pre-step force controller. Merlin applies rotor lift at the authored hub, uses an altitude-hold and yaw-rate controller, and drives its display pivots separately from the rigid body. Oriole resolves its authored nozzles once per registration and mixes local translation and rotation into forces at those nozzle positions. Gravity compensation applies only to the registered craft so the pilot can board from a normal-gravity deck. With neutral input and zero damping the craft conserves momentum. The standard vehicle boarding and camera services own the player lifecycle, while C++ and governed Lua can command each controller independently.

The Scene Inspector's Cockpit Camera section stores an optional chassis-local position and pitch/yaw/roll with a vertical field of view in native vehicle metadata. Studio and Runtime use the same camera transform and default marker rules. Set From View converts the perspective viewport into chassis space. The temporary editor preview leaves authored visibility unchanged and restores the viewport when it ends. Runtime applies the optional projection during the cockpit view and restores the preceding projection before the next camera owner runs.

The original Workshop Van starter is exported from a procedural Blender source and assembled into a scene by the native author tool. A dedicated BrakeLights mesh below the active chassis uses M_VehicleBrakeLights for emissive braking. Existing local atlas-based projects still use the legacy brake mask.

The tracked Player Controls mode registers a native tracked constraint on a dynamic rigid body with native Vehicle Type left at None. The tracked tuning fields live in chassis metadata. The native registration reads layout, suspension, grip, brakes and drivetrain parameters from the same typed bridge header used by Studio. Tracked uses the shared Ray, Sphere and Cylinder contact selection. With no named suspension anchors, the runtime supplies nine contact stations per side. Authored shoe loops remain a presentation binding.


## Bastion tracked-vehicle trial

A serialized tracked tag and 18 descendant suspension anchors enable the Bastion driving trial. The TrackedVehicleService attaches a Jolt tracked constraint to each registered chassis and removes it with the native rigid body. It exposes differential steering and track, wheel and contact state to the Runtime. The track shoe meshes follow independent fixed visual loops driven by Jolt's track speeds. Wheel meshes follow live suspension. The shoe loops keep their authored shape over terrain.

The Bastion turret trial uses local transforms for traverse and elevation while the hull remains a Jolt tracked vehicle. Aim holds a world point at a fixed reference distance. The Runtime exposes that point and the actual barrel direction as separate HUD marks. Turret shots use the existing projectile session with per-shot chassis exclusion. Bastion muzzle bursts and scaled impact blasts use the shared Runtime projectile presentation and its transient cleanup. Aim and Fire come from the existing gameplay input map.

## Physical VTOL

Physical VTOL is an opt-in player-vehicle mode for a regular dynamic Jolt body. FlightVehicleService owns the authored mode and the C++ command surface. Lua and Runtime pass normalized commands to the scene's per-aircraft controller state. The generated Wicked Jolt override runs the controller before each Jolt step. It reads the body orientation, gravity and velocity, then adds body-axis lift, drag and attitude torque. A filtered ray and the chassis lower bounds identify the landing surface. On touchdown the surface bears the craft's weight while the player can disembark after stopping.

## Fixed-wing physics

Runtime resolves named aircraft rig nodes at scene activation. The serialized player-vehicle mode opts the dynamic chassis in. Each native physics scene owns its registered aircraft inputs and telemetry. The generated Wicked adapter samples the Jolt body immediately before each fixed step, computes Renegade-owned aerodynamic loads from relative airflow and applies those loads at their local centres. The same step evaluates sprung wheel contacts. Optional chassis metadata stores authoring coefficients. Part-role tags on descendants survive archive reload and prefab cloning without storing scene-local entity IDs. Visual control surfaces and cockpit cameras use the authored aircraft hierarchy.

## Terrain prop placement authority

The P0/P1 bridge owns immutable placement revisions and a shared native projection. The archive boundary, wire formats, restore path and proposed P2/streaming interfaces are specified in [Terrain props P0/P1](TERRAIN_PROP_P1.md).


### Terrain prop P2 authoring authority

TerrainPropAuthoring owns deterministic world-lattice candidates, distance-sampled
strokes, saved recipes/mixes, clearings/tombstones and stable override identities.
TerrainPropTerrain captures finite native terrain grids once per explicit operation;
workers sample copied data and do not access live scene components.
TerrainPropEditService publishes one authoring command at the existing scene-safe
point and updates changed projection pages with rollback. Undo/Redo retain the
placement allocation high-water mark; content comparison permits ordinary chained
history without accepting divergent authored state.

Digest-addressed manifests/pages use schema 2 and retain v1 reads. The normal
WISCENE layer reference remains the selected revision authority. Runtime restores
that same persisted population; transient native resources remain excluded from
authored scene archives. Collision, asset and texture streaming interfaces remain
proposals for later stages. See [P2 authoring](TERRAIN_PROP_P2.md) and the latest
HANDOFF.md receipts for validation and limits.

### Transaction recovery artifact paths

Project document journals write schema version 2. Same-directory staging, backup and restore basenames use the transaction token and the sorted changed-document index, rather than appending those tokens to an authored filename. This keeps digest-named terrain revision products from exceeding Windows path limits solely because of transaction suffixes. Atomic replacement, protected prior bytes and project-root containment are unchanged. Recovery accepts version 1 journals with their original filenames and preserves that version if recovery is itself interrupted; version 2 recovery validates the exact indexed sibling paths. This is bounded artifact naming, not unrestricted long-path support for arbitrary project roots.

### Terrain prop P3 collision authority

TerrainPropCollisionWorld belongs to SceneService and its owner thread. Its
immutable all-map BVH derives from authored collision profiles and placements;
native residency is a bounded projection of that authority. Worker queries use
captured immutable indexes. Scene replacement detaches native ownership before
Clear. Equivalent collision revisions retain shapes and native IDs while actual
document commits reconcile visual hit anchors.

Capsules and boxes share opaque immutable Jolt shapes between indexed segment /
swept-sphere queries and resident static bodies. Cold eviction destroys native
IDs. Admission checks actual native capacity and live bodies, preserves an
ordinary-body reserve and holds simulation while required collision is missing.
Player, NPC, vehicle, sleeping support, scripted and pending-destination interests
are independent of the rendering camera. Teleport retains source support until
target terrain and props are ready.

Build-tree generated physics, Scene and terrain adapters compose with the existing
accepted native overlays. They reuse the pinned body lifecycle, native Character
queries and existing terrain generation queue. The terrain pump may prepare
requested chunks at zero simulation time; its owner-stage publication and final
pre-physics readiness check prevent a gap from admitting movement. No second
scene update, physics world/step or terrain generator is added. Guarded native
anchors and opaque Renegade headers contain the upstream integration seam; neither
gitlink nor preexisting Wicked overlay bytes change.

Gameplay rays, projectiles and perception merge nearest authored prop and ordinary
world hits, carrying stable placement/profile/layer and impact surface identity.
Unknown state blocks. Navigation uses authored geometry with a canonical digest,
independent of camera/residency; real geometry edits require explicit rebake.
Yawed rock boxes use conservative AABB voxel occupancy while physical queries use
their exact oriented shape.

Manifest schema 3 adds friction and surface; v1/v2 readers retain defaults and
placement pages remain schema 2. Collision edits participate in the existing
publication/projection/history transaction. Asset, geometry and texture streaming
remain later stages. See [P3 collision and queries](TERRAIN_PROP_P3.md) for native
seams, bounds, creator workflow, Lua additions and acceptance limits.

The weak scene registry and terrain-request bookkeeping have process lifetime.
A global Runtime SceneService is destroyed after function-local statics created
during initialization; ordinary static maps would therefore be dead when its
controller detaches. Only the small registry storage and mutex survive process
teardown. Detach still erases scene entries, destroys native bodies and releases
shared shapes deterministically. A late-global native scene regression checks
the executable exit as well as ordinary scene-unload assertions.

### T1 material texture backing and reimport

The material importer records the slot semantic and cook recipe alongside the
original source in the governed texture product. The project/package resolver
checks the DDS span against the manifest, then loads it through Wicked's resource
manager. Native resolution feedback, mip scheduling, transfers and eviction keep
their existing owner. Critical textures and products with an unsupported layout
continue through the resident loader.

An asynchronous mip request can outlive reimport. The pinned resource manager
reopens the resource pathname for later reads, and an atomic replacement can
put a different generation at that name. The generated resource-manager overlay
accepts a shared read-only backing for governed loads. A Windows handle opened
with delete sharing identifies one file generation. Reads stay within its DDS
span, including when an archive embeds it. The native resource and queued work
keep that handle alive. Project and package paths, product identity, semantic
and content digest distinguish cache entries across relocation and reimport.
The overlay checks its upstream anchors during configuration.

### Terrain prop detail and shadow coverage

The Windows player blends separately registered coarse and fine products over 0.55 seconds when a residency cell changes target. The active cell and profile keep the current transition weight. A reversal resumes from that weight. One model stays fully covered while the other fills or recedes, and the last outgoing fine page releases its shared mesh lease at the far endpoint. Native object and page lookups restrict each transition update to its projected parts. Render coverage belongs to the live projection and uses the application's elapsed frame time.

The pinned renderer already converts object opacity to dithered visible coverage, including for opaque materials. Its alpha-tested shadow pass only considers material textures and alpha thresholds. Core-patch decision: the configure-time overlay in `cmake/RenegadeTerrainPropDetailFade.cmake` copies bit 22 from the projected native object flags to the existing shader instance flags, then uses object opacity for shadow-map dithering only when that bit is present. The bridge sets the bit only on fractional terrain detail coverage. Both languages consume `TerrainPropDetailFade.h`. This retains the native material cutout at every step and leaves fully visible objects on their ordinary shader path. On a Wicked update, check the bit against both native flag layouts, recheck the instance upload and shadow-pass anchors, rebuild embedded shaders and repeat the ground and elevated capture.

### Reusable model placement from a read-only installation

A governed model product already contains its native WISCENE payload. Placement now reads that span directly. Its logical resource directory is the retained source folder when available and the existing project-relative fallback otherwise. Both embedded names and loose sidecar lookups keep the same base. Embedded resources retain their bytes after placement.

Core-patch decision: the pinned Wicked memory archive has no way to supply a logical source directory or suppress version dialogs. The configure-time overlay in `EngineBridge/patches/ReusableModelMemoryArchive.patch` adds an overload for those two inputs. The archive has no backing filename and placement creates no temporary file. When updating Wicked, check the native header and thumbnail layout, resource-name joining and retained-data behavior. Reopen both compressed and uncompressed products, then launch an exported game from a write-protected installation.

## Terrain material painting

The Vegetation workspace calls GroundPaint in EngineBridge. Each paint layer keeps its native Wicked chunk blend mask. Strokes change the selected coverage and retain underlying material masks. Front-to-back compositing reveals the previous ground as paint is erased. Material tiling is expressed in world metres. The native material, masks and automatic rock settings travel with the WISCENE. The project owns the textures under Content/Terrain/Materials.

Paint coverage controls the visibility of existing Wicked hair grass. Authored placements survive suppression and are restored deterministically as the surface changes. Sculpt updates the slope/height mask below hand paint. The CMake overlay in cmake/GroundPaintOverlay.cmake adapts native terrain rendering for world-aligned texture scale and compositing while retaining the pinned upstream commit. Each tile update uploads the current width and height of the source texture for every layer and PBR channel alongside its material index. The tile shader uses these dimensions for mip and UV calculations. This avoids a bindless texture-size query that caused DX12 device removal on the Microsoft Basic Render Driver during mixed-material painting. GroundPaintProof exercises seam continuity, ground and grass restoration and save/reopen using a real DX12 scene.

## Stock vegetation styles

The Vegetation bridge owns eight reviewed stock plant choices from seven shipped RGBA sheets. Each uses six independently cropped native hair rectangles rather than the generic square-cell atlas layout. Adoption verifies the bundled source SHA-256 and writes a project-owned versioned texture through ProjectDocumentTransaction. The versioned meadow filename identifies its immutable crop and colour definition when CreateLayer reconstructs a layer during Undo/Redo. Existing generic GrassAtlas and VegetationStrokeState layouts are unchanged.

Choosing a stock preset changes only the brush. New versioned stock layers have independent native dimensions and layer-density metadata. Command-backed sliders edit the selected stock choice across the terrain and save its profile on the terrain metadata; global Custom controls skip those independent layers. Stock planting adds a species alongside existing vegetation; Custom retains replacement painting, and erasing applies to all species under the brush. Ground coverage uses each layer's saved density, preserving species ratios when grass is hidden and restored. Legacy layers keep shared settings without automatic migration. Density accepts up to 20 so the reviewed 25/50-tuft-per-square-metre starting settings are representable. Existing scenes are not migrated or restyled automatically. Native WISCENE stores final rectangles, colours, material, masks and emitter references; no external style metadata is required by the standalone player. The existing build content-directory copy includes the Presets subdirectory for Studio and Runtime. See MEADOW_GRASS_PRESETS.md for controls, validation and limits.


## Location Zone / announcement integration, 27 November 2026

Location (stable preset 13) extends the existing zone metadata and command/history model. WorldLocationService owns bounded per-Level targets and a serial announcement queue. Native locations are seeded before governed Lua starts, then refreshed through cached zone contacts and direct component lookup. WorldNavigationService projects these targets with per-target icon overrides independent of type and indexed target mutation. Location-name Text roles persist in screen schema 3 and use ScreenRenderer, including its fallback HUD layer. LocationProfile settings are exposed through C++ and renegade.locations. DependencyService includes location.icon metadata in explicit scene resource walks. Discovery is per-Level only; gameplay minimap and persistent discovery remain separate.


### Location announcement font and rendering correction

LocationAnnouncementSettings carries an optional project-owned TrueType font path; empty inherits the authored HUD Text family. Zone metadata uses location.font and the explicit scene dependency walk reports it as a Font resource. Native font choices reuse the governed UI font catalogue/import service; Lua register/configure/get exposes the same font value. Font styles are cached per announcement surface and leave the Text layer's size/colour/alignment authoritative.

Wrapped location text applies motion to the aligned line origins. Glitch uses bounded short horizontal cuts with colour separation, sharing the same font/wrap layout as clean text; fade opacity uses smooth easing. Reduced motion removes spatial distortion and retains the fade. Captured native Runtime and native picker evidence is in evidence/location-text-effects-2026-11-27.
### Unified Studio model importer

The source opens into an isolated viewport before the creator chooses Static Model, Animated Model, Character or Player Arms / Weapon. Character has Model, Materials and Actions pages. Additional clips are transferred in source space before the preview and library publication apply the same creator transform recipe to scene clones. The asset retains the recipe for reimport.

The approved Edit Pose / IK design includes chain selection, target, pole, influence, original-pose comparison and reset/apply. Retargeting pairs the animation source with the imported character. Each rig has an independently editable reference pose. Suggested bone matches have visible status and manual overrides. Unmatched wings and tails require an explicit preserve-local/follow-parent choice before baking. The Character importer edits target reference poses in its private preview scene. Two-bone IK applies local joint rotations with world-space target and pole points and adjustable influence. A versioned .rpose file stores the stable bone hierarchy and edited local rotations separately from gameplay clips. The paired-rig Retargeting workspace remains pending.

### Player weapon setup and level ownership

The first-person workspace reuses the existing model importer, marker and pose editors, shot bindings and publication transaction. Starter hands come from the installed weapon packages. Choosing a rig stages its animated arms and preset in Content/Player/WeaponArms without installing the stock equipment. A private transfer carries the marker edit across a render-path swap. Unit and grip estimates apply to new starter fits. An authored transform is authoritative on reopen.

Equip & test queues one project and equipment identity for Studio after the preview releases its render path. The level editor checks project identity and loadout compatibility, asks before replacement or creation and uses the regular Player Start commands. Test Game sees the in-memory level snapshot. The level stays under normal save and Undo control. The weapon remains a project asset even if the user cancels assignment. No runtime-only equipment override or new level schema is needed.

### Equipped-weapon ammo counter

ScreenAmmoCounter constructs ordinary editable layers through ScreenAuthoringSession history, explicitly binding the possessed player's active firearm. RuntimeUiGameplaySnapshot and the host-backed Lua player.weapon_ammo query share CapturePlayerWeaponAmmo / PlayerWeaponAmmo. Existing 1–9 weapon-slot storage remains the ammunition authority. No new reserve or inventory owner exists. The stock parent is transparent, and native ammo availability hides the hierarchy for melee, spells and holstered presentations. Portable package adoption keeps its existing explicit gameplay reassignment policy. See UI_AMMO_COUNTER.md.


## Minimap and illustrated-map extension (28 November 2026)

ScreenNavigation optionally contains ScreenMinimap, preserving the old compass representation. WorldNavigationService remains the single owner of views, observers and target identity. BuildMinimapFrame projects world XZ using north-up or observer heading, filters nearby role categories and bounds marker count. Runtime samples known hostile Character records, sorts the closest 128 and follows registered entity targets through the existing ID index. Location Zone discovery/icon policy feeds both map and compass.

MinimapCameraService owns up to four transient native orthographic CameraComponents. Their render_to_texture targets participate in Wicked's existing scene render pass; no cloned Scene, extra simulation or vendor changes are introduced. The shared ScreenRenderer projects artwork or native feed with an embedded DX12 compute shader and overlays interchangeable icon resources. Hidden views retire their owned cameras. Normal views default to 256 pixels/20Hz; the separate illustrated-map presentation uses 2048 pixels and caches unchanged artwork projections.

Runtime's M overlay is a heap-stable RuntimeHudSession using the ordinary Screen controller/presenter and shared navigation snapshot. It fits calibrated artwork bounds, owns pointer/keyboard input while open, pauses gameplay and hides the normal HUD. Close restores the previous manual pause request. Pan/zoom are transient presentation state. The normal Screen schema owns settings and resource dependencies; portable remapping includes both artwork images and player/category icons. C++ model/service authoring and governed renegade.minimap / renegade.map share validation and ownership. See UI_MINIMAP_AUTHORING.md and the dated native receipts for scoped verification and release limits.

## Player hurt feedback (28 November 2026)

ScreenWidget optionally owns ScreenHurtFeedback in schema 3. Shared descriptors define validated flags, numeric fields and project resource keys for serialization, the native modal and governed Lua. ScreenAuthoringSession applies settings atomically through ordinary Screen history; portable publishing and adoption walk all six dependencies. Stock creation remains an ordinary transparent Image layer.

PlayerHurtFeedbackSession receives accepted native combat damage, including legitimate NPC source bearings. Zone damage shares that accepted path without a bearing. HP sampling only supplies alive/low-health state; it never infers a hit from a value difference. Player/load/respawn lifecycles reset the bounded transient session. HurtFeedbackService shares authored and transient script-created views with the ScreenRenderer; resource/layout refresh is revision driven and per-frame state only advances presentation.

ScreenHurtDrawing is shared by private Studio preview and Runtime. Procedural smooth edges and directional chevrons are replaceable with project artwork. Two bounded non-spatial sound voices provide rate-limited custom pain/heartbeat clips; no stock human audio is assigned. Pause/visibility/lifecycle clear the voices. Reduced motion disables flash/pulse/shake. Optional camera translation is applied in RuntimeRenderPath::PreRender after the final post-physics player/vehicle camera, before native visibility. The original pose is restored before subsequent gameplay/aim queries.

The governed renegade.hurt contract exposes creation, atomic configuration, state, removal and explicit presentation-only hit/clear. It never uses hurt.hit to mutate health. Sixteen views/eight hits bound the service. No vendor source/gitlink change is part of this feature. See UI_PLAYER_HURT_FEEDBACK.md.

Hurt viewport correction: shared render-item layout maps hurt rectangles to actual output dimensions independently of the ordinary HUD canvas transform. Full-design overlays cover mismatched-aspect viewport edges; partial rectangles retain proportional placement. Embedded previews add their viewport origin normally. See evidence/player-hurt-bounds-2026-11-28.


## UI button audio export closure (28 November 2026)

MakeProjectDependencyReader treats an existing ButtonSounds.rui-audio sidecar as required project Data and its configured default/per-button clips as required Audio. The sidecar is resolved inside the project before reading. Missing clips and malformed settings remain explicit dependency failures; an absent optional sidecar preserves prior projects. Studio, Test Game and Build Game therefore consume the same authored sound settings rather than relying on editor-only file discovery. ProjectUiScaffoldTests exercises the production collector.

## NPC equipment identity and loot

A fitted character prefab owns its skeletal attachment and clip cues. The fitted weapon references the same published equipment asset used by first-person arms. Each placement gets an independent world entity. On death the world pickup transfers that equipment identity to the inventory stack. The runtime binds the player presentation and saves ammo against the stack instance. Death fragments and their optional particle effect have a separate lifetime. See docs/NPC_WEAPON_LOOT_AND_GIBS.md.

Character imports, equipped character prefabs, authored levels and Test Level snapshots preserve native NPC material images inside Wicked's existing scene archive. Each image key contains a SHA-256 digest of the encoded file and its format extension. Identical images can share a key across materials. Saving restores the live editor's material names. Project-catalogue texture bindings retain their existing stable IDs. The standalone dependency reader verifies the retained image bytes before classifying a reserved character image key as embedded. Ordinary texture paths still go through the project dependency checks.
