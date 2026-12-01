# Studio assistant coverage for the internal alpha

1 December 2026. This baseline asks one creator question for each feature in the readiness matrix. The 103 questions span 43 subsystems. An on-topic response here establishes coverage of that question only. It does not establish coverage of a whole feature, related questions or the installed Studio dock.

## Current offline creator coverage

The December creator index contains one authored entry for each of the 103 audit IDs in 43 subsystems. It includes additional details, selected creator-manual passages and the declared controls of all 68 stock Lua scripts. The tracked reference library can be searched offline, including earlier PR documents.

On DESIGN, a fresh Git-free staging directory ran the normal companion chat function, packaged Python bridge, bundled Node, llama.cpp, Qwen 4B and its character adapter. The initial 103 feature questions and 15 additional creator questions returned cited answers containing an expected term at eaf32ed7. The suite also probes carrying items into another level and giving a guard a gun, for 120 questions in total. The weapon, NPC, roughness, pickup, garage door, trunk collision and rendering answers were also inspected for relevance. This test exercises chat services. Clicking through the procedures in Studio and independent clean-machine acceptance are separate tests.

Use a local approved AssistantRuntime directory with free companion ports.

~~~powershell
python Tools/assistant_knowledge/knowledge.py build
python Tests/AssistantOfflineCreatorAcceptance.py --database BUILD/assistant_knowledge.sqlite --runtime <AssistantRuntime-directory> --output BUILD/creator-offline-acceptance
~~~

The receipt records each question, complete answer, sources and latency. The normal assistant workflow CTest also exercises the 103 topics with the model disabled.

The extended acceptance suite retains the dialogue for follow-up questions and requires both parts of a compound task. A case asking how to provide a starting rifle and place a second rifle expects both starting equipment and a pickup. Separate checks cover the local runtime log path and stock zone events. Generated search terms guide retrieval only. Answers and file references come from the verified local entries.

## Historical baseline

## Results

17 questions received an on-topic sourced answer. Six received a source-backed answer about a different task, 36 received no cited answer, and 44 missed the engine-help route. The four previous misses for meteor strikes, grass, the minimap and footstep sounds now have source-pinned walkthroughs and Git-free package regression cases.

## Database checkpoint

The offline knowledge build now indexes every matrix row by feature ID and subsystem, alongside the authored walkthroughs in their routing order. The local chat can list subsystems, list features in a subsystem and retrieve an audit entry by ID. Audit entries carry recorded scope and limitations. Each procedural answer still requires its own source and verification evidence. A changed workflow registry or matrix invalidates the corresponding answer until the index is rebuilt.

The same 103 questions after the database and relevance changes returned 17 cited answers, 42 without a cited answer and 44 that missed the engine route. All six earlier wrong-topic responses are now withheld. Those six features still need usable answers. The table below preserves the earlier baseline.

## Alpha acceptance

Every matrix row needs an accurate description of availability. For creator-facing features, verify common setup questions, prerequisites, the expected result, troubleshooting and follow-ups under natural wording. For internal, deferred or platform-limited features, verify the assistant accurately explains that boundary. Include off-topic and ambiguous questions. Exercise the answers from the installed Studio assistant in a fresh project. A citation to a neighbouring feature is a failure.

## Reproduce

Run the assistant workflow suite to build its database on the current revision. Run the following from the checkout. The probe disables the conversational fallback and records the actual reply from the local bridge. Review cited replies for relevance.

```powershell
python Tests/AssistantReadinessCoverage.py --database BUILD/release/Tests/assistant-workflow-suite/assistant-workflow-suite.sqlite --output BUILD/assistant-readiness-answers.json
```

| Feature | Subsystem | Creator question | Result |
| --- | --- | --- | --- |
| REN-FLW-001 | Story Flow | How do I connect a menu to the next level in Story Flow? | Missed engine question |
| REN-CORE-001 | Core | Which app do I open to edit my game and which app plays it? | Missed engine question |
| REN-GFX-001 | Graphics | Does the Windows alpha use DirectX 12? | Missed engine question |
| REN-GFX-002 | Graphics | Can I distribute my alpha game with Vulkan? | Missed engine question |
| REN-GFX-003 | Graphics | Can I export my game for a Mac using Metal? | Missed engine question |
| REN-SCN-001 | Scene | How do I add a component to an object in my scene? | No cited answer |
| REN-SCN-002 | Scene | How do I move a child object without moving its parent? | Missed engine question |
| REN-REN-001 | Rendering | Where do I change roughness on an imported material? | Missed engine question |
| REN-REN-002 | Rendering | How do I add a light that casts shadows in my level? | Missed engine question |
| REN-REN-003 | Rendering | Can I turn on path tracing in the alpha editor? | Wrong topic |
| REN-REN-004 | Rendering | How do I show the grid in the viewport? | Missed engine question |
| REN-PRJ-002 | Projects | Will Studio remember my window layout when I reopen it? | No cited answer |
| REN-PHY-001 | Physics | How do I make a crate break when it gets hit? | Missed engine question |
| REN-ANI-001 | Animation | How do I use animations from another rig on my character? | No cited answer |
| REN-WLD-001 | World | How do I make a river in my terrain? | On topic |
| REN-FX-001 | Effects | How do I add a particle effect to a scene object? | No cited answer |
| REN-AUD-001 | Audio | How do I make a sound come from one point in the level? | No cited answer |
| REN-INP-001 | Input | Where do I change the player's key bindings? | Wrong topic |
| REN-SCR-001 | Scripting | How do I add a meteor strike to my level? | On topic |
| REN-SER-001 | Serialization | How do I save the scene and reopen it in Studio? | No cited answer |
| REN-IMP-001 | Import | How do I import an OBJ model? | On topic |
| REN-EDT-001 | Reference editor | Are all the original Wicked Editor tools available in Renegade? | Wrong topic |
| REN-PRJ-001 | Projects | How do I create a project and open it again from the Hub? | Missed engine question |
| REN-ID-001 | Identity | What happens to object IDs when I use Save As? | Missed engine question |
| REN-UI-001 | Studio UI | Where can I find the Inspector in Studio? | Wrong topic |
| REN-RUN-003 | Runtime | How do I wire a menu button to an action in the built game? | No cited answer |
| REN-ID-002 | Identity | What happens if Studio cannot finish saving a project document? | No cited answer |
| REN-DEP-001 | Build | How can I tell which assets my standalone game needs? | No cited answer |
| REN-AST-001 | Assets | Where do I find the assets registered in my project? | No cited answer |
| REN-AST-002 | Assets | How does Studio protect the asset catalogue if a save fails? | No cited answer |
| REN-AST-003 | Assets | How do I find the original source of an imported model? | No cited answer |
| REN-AST-004 | Assets | How do I relink an asset after moving my project? | No cited answer |
| REN-AST-005 | Assets | How do I update an imported model and check it in the built game? | No cited answer |
| REN-BLD-001 | Build | How do I build a Windows game for someone else to play? | No cited answer |
| REN-AST-006 | Assets | How do I place two copies of the same library model? | No cited answer |
| REN-REN-005 | Rendering | Where do I turn global illumination on for a level? | Missed engine question |
| REN-PLY-001 | Gameplay | How do I add a Player Start? | On topic |
| REN-DIAG-001 | Diagnostics | Where can I find the Runtime logs after my game closes? | Missed engine question |
| REN-NAV-001 | Navigation | How do I create a navigation grid for an NPC? | Wrong topic |
| REN-MED-001 | Media | How do I use a video on an object in the scene? | No cited answer |
| REN-REN-006 | Rendering | How do I blend one mesh into another surface? | No cited answer |
| REN-AI-001 | Character AI | How do I make an existing NPC wander? | On topic |
| REN-AI-006 | Character AI | How do I assign gameplay actions to character clips? | On topic |
| REN-AI-007 | Character AI | Can I blend the transition between walk and idle? | Missed engine question |
| REN-PLY-002 | Gameplay | How do I choose first-person arms for the player? | No cited answer |
| REN-EQP-001 | Gameplay | How do I assign starting equipment? | On topic |
| REN-PRJTL-001 | Gameplay | How do I set up hitscan on my weapon? | On topic |
| REN-REN-007 | Rendering | How do I add the Milky Way to a night sky? | Missed engine question |
| REN-EDITOR-PROBE-20261023 | Editor | How do I add a reflection probe? | Missed engine question |
| REN-REN-010 | Rendering | How do I add a separate cloud formation? | Missed engine question |
| REN-REN-011 | Rendering | How do I transition from clear weather to a storm? | Missed engine question |
| REN-REN-012 | Rendering | How do I add lightning and thunder? | Missed engine question |
| REN-INV-001 | Gameplay | How do I make a chest that the player can store items in? | No cited answer |
| REN-REN-VSYNC-001 | Rendering | Where can I enable VSync? | Missed engine question |
| REN-UX-TEST-001 | Studio UX | What does the preparation indicator mean when I start Test Game? | Missed engine question |
| REN-EDIT-SEL-001 | Editor | How do I select several objects and save them as one prefab? | Missed engine question |
| REN-REN-014 | Rendering | How do I save a light colour preset? | Missed engine question |
| REN-PFX-PICKER-001 | Particles | How do I place a looping fire effect? | Missed engine question |
| REN-PFX-FIELDS-001 | Particles | How do I add a vector field to a particle layer? | Missed engine question |
| REN-PFX-TEXTURES-001 | Particles | How do I choose a stock particle texture? | Missed engine question |
| REN-PFX-LUA-001 | Particles | Can a Lua script start and stop a particle effect? | No cited answer |
| REN-PFX-LIFE-001 | Particles | How do I fade a particle as it ages? | Missed engine question |
| REN-PFX-SHAPE-TIME-001 | Particles | How do I change the shape and timing of a particle emitter? | No cited answer |
| REN-PREFAB-FUNCTIONAL-001 | Editor assemblies | How do I make a prefab that keeps its behaviour scripts? | No cited answer |
| REN-DIALOGUE-001 | Gameplay | How do I give an NPC a conversation the player can start with E? | No cited answer |
| REN-UI-COHESION-001 | Studio UI | Where do I add objects to the level in Studio? | Wrong topic |
| REN-UI-ICON-001 | Studio UI | What do the icons on the Studio toolbar do? | No cited answer |
| REN-UI-WIREFRAME-001 | Studio | How do I see the wireframe over the shaded level? | Missed engine question |
| REN-TER-PROP-001 | Terrain | How do I scatter boulders over terrain? | No cited answer |
| REN-TER-PROP-P3-001 | Terrain | How do I give tree trunks collision without colliding with leaves? | Missed engine question |
| REN-TEX-T1-001 | Rendering | How do I check texture residency on repeated props? | Missed engine question |
| REN-TER-PROP-P4-001 | Terrain | How do I change the draw distance for terrain props? | No cited answer |
| REN-VEG-001 | Vegetation | How do I paint grass on terrain? | On topic |
| REN-TRN-GROUND-001 | Terrain / Vegetation | How do I paint a rock material onto steep terrain? | No cited answer |
| REN-VEG-002 | Vegetation | Which meadow grass preset should I start with? | Missed engine question |
| REN-VEG-003 | Vegetation | Can I mix clover and wildflowers without replacing existing grass? | Missed engine question |
| REN-UI-BASIC-PAUSE-001 | Studio UI | How do I change the appearance of a pause menu button? | Missed engine question |
| REN-UI-PALETTE-001 | Studio UI | How do I save a custom colour in UI Designer? | Missed engine question |
| REN-UI-BUTTON-AUDIO-001 | Studio UI | Can I set a default click sound for every button? | Missed engine question |
| REN-UI-BACKGROUND-001 | Studio UI | How do I change the background across all my menus? | Missed engine question |
| REN-UI-PREVIEW-001 | Studio UI | Can I try my menu buttons without launching Test Game? | Missed engine question |
| REN-UI-CAMERA-001 | Studio UI | How do I use a live camera behind my main menu? | Missed engine question |
| REN-UI-LOADING-MEDIA | UI Designer | How do I show rotating hints while the next level loads? | Missed engine question |
| REN-UI-CAROUSEL-001 | UI Designer | How do I keep a loading tip paired with its picture? | Missed engine question |
| REN-UI-LIQUID-001 | UI Designer | How do I make a health vial that drains as I take damage? | No cited answer |
| REN-UI-GEOMETRY-001 | UI Designer | How do I resize a widget inside an automatic layout? | Missed engine question |
| REN-UI-GUIDANCE-001 | UI Designer | Where do I start the UI Designer wizard? | Missed engine question |
| REN-UI-NAV-001 | UI Designer | How do I add a compass bar across the top of the screen? | Missed engine question |
| REN-UI-LOCATION-ZONE-001 | Gameplay Zones / Navigation | How do I show a town name when a player reaches it? | No cited answer |
| REN-ZON-001 | Gameplay | How do I set up a player trigger zone? | On topic |
| REN-WPN-001 | Studio | How do I set the muzzle point on a first-person weapon? | No cited answer |
| REN-UI-AMMO-001 | UI Designer | How do I add an ammo counter for the equipped weapon? | No cited answer |
| REN-UI-MINIMAP-001 | UI Designer / World Navigation | How do I add a minimap to my HUD? | On topic |
| REN-UI-HURT-001 | UI Designer / Player feedback | How do I change the overlay when my player takes damage? | No cited answer |
| REN-AUD-FOOTSTEPS | Audio | How do I change footsteps for a metal floor? | On topic |
| REN-NPC-WPN-001 | Studio | How do I fit a rifle to an NPC? | On topic |
| REN-NPC-LOOT-001 | Runtime | How does the player collect the rifle an NPC drops? | No cited answer |
| REN-NPC-GIB-001 | Studio/Runtime | How do I add custom gib meshes to a character? | No cited answer |
| REN-CAMPAIGN-SAVE-001 | Runtime / Story Flow | How do I resume a saved campaign? | On topic |
| REN-LOOT-002 | Studio/Runtime | How do I set up container loot? | On topic |
| REN-WPN-STOCK-001 | Weapon Editor | How do I add the stock pistol? | On topic |
| REN-WPN-WIZ-001 | Weapons and NPCs | How do I start the player weapon setup wizard? | No cited answer |
| REN-VEH-WIZ-001 | Vehicles | How do I rig a custom vehicle? | On topic |
