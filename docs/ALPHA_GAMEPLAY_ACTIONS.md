# Renegade alpha gameplay scripts

The stock scripts ship with Studio. Open the script library in any project, select a behaviour, and adopt it into that project. Attach the project copy to its intended owner and configure the exposed properties. Editing that copy affects only the current project. Save the scene to persist attachments and property values. The Windows build follows the saved scene's attachments when collecting Lua sources for export.

## Meteor range

Attach **Meteor Strike** to an entity at the intended impact point. Enable **Strike On Start** for a quick preview, or send the behaviour the event `strike` during play. The approach offset and flight time control the incoming path. Shake strength and radius control the response near the impact. The default flight effect carries a tumbling rock with a glowing fissure, followed by embers and a widening smoke trail. The stock impact throws embers and dust outwards as fire and smoke rise above the landing point. A project can supply its own effects and impact sound source.

The review fixture creates a playable project with an automatic first strike and an Interact prompt to repeat it. Build the `RenegadeMeteorReviewFixture` target and run it with a new output directory and the path to Library/Scripts/RenegadeAlphaActions/renegade-script-package.json. Open the generated project in Studio.

## Alpha additions

The 46 entries below join the existing sliding door, wall switch, triggered sound, checkpoint and win trigger.

| Category | Behaviour | What it does |
|---|---|---|
| Access | Airlock Controller | Routes requests to two doors. Requires a closed acknowledgement from each door before releasing its opposite. |
| Access | Hinged Door | Rotates a door around its authored hinge pivot. Choose a signed opening angle. |
| Access | Key or Keycard Lock | Checks the player inventory on interaction and sends open to its target. Can consume a key. |
| Access | One-Way Door Control | Use from the permitted world-space side to send open to the door. |
| Access | Rising Garage Door | Vertical shutter with direct interaction, switch events and optional safety-beam endpoints. Mount a beam across the opening clear of the shutter. |
| Audio | Random Ambient Sound | Plays one of three authored sound sources at random intervals. |
| Destruction | Damageable Object | Receives targeted damage from projectiles or a damage event. Sends stage events and optionally breaks its destructible body. |
| Effects | Meteor Strike | Send strike to the landing marker to launch a meteor towards it. |
| Effects | Triggered Camera Shake | Send shake to produce a distance-scaled camera movement. Reduced Motion is respected. |
| Effects | Triggered Particle Effect | Send play to spawn the selected effect at the owner. Send stop to remove it. |
| Hazards | Electrical Hazard | Cycles on and off. Damages a nearby player only during the powered phase. |
| Hazards | Toxic Zone | Deals periodic damage while the player is inside its radius. |
| Horror | Jump Scare | Reveals its authored model briefly and plays the configured sound. Trigger by event or nearby player. |
| Horror | Proximity-Triggered Apparition | Reveals its authored model briefly and plays the configured sound. Trigger by event or nearby player. |
| Interaction | Readable Document | Interact nearby to show the document. Interact again or walk away to close it. |
| Inventory | Dispenser | Adds the configured item to an authorised container when used; observes its cooldown. |
| Inventory | Inventory Pickup | Transfers a stack from its world inventory into the player container when used. |
| Inventory | Searchable Container | Interact to transfer stock from an authored container. Inventory permissions are required. |
| Items | Ammo Pickup | Adds rounds to the currently equipped firearm up to its magazine capacity. Remains available when full. |
| Items | Health Pickup | Restores player health once per scene session when used nearby. |
| Lighting | Alarm Beacon | Attach to a light. Use on and off events to start or stop its lighting pattern. |
| Lighting | Flickering Light | Attach to a light. Use on and off events to start or stop its lighting pattern. |
| Lighting | Switchable Light | Attach to a light. Accepts on, off and toggle events and preserves its authored intensity. |
| Movement | Conveyor | Moves nearby player and a selected physics load along an authored belt velocity. |
| Movement | Ladder | Climb while holding Interact within the column from the ladder base to the top. |
| Movement | Moving Platform | Moves a platform to an authored offset or back on open and close. Use a kinematic collider for riders. |
| Movement | Rotating Machinery | Rotates an object continuously while enabled. Rates are degrees per second. |
| Movement | Two-Stop Lift | Call buttons send open for the upper landing and close for the lower landing; use a kinematic lift body. |
| Objectives | Collect-a-Set Objective | Counts distinct event senders and sends completion to a target. Send reset for a new round. |
| Objectives | Countdown | Send start, restart or cancel. Fires a targeted event when time runs out. |
| Objectives | Destroy Targets Objective | Counts distinct event senders and sends completion to a target. Send reset for a new round. |
| Objectives | Secret Area | Entering the radius announces the secret and fires its discovery event once per level session. |
| Puzzles | Combination Lock | Each keypad button sends digit with its number in the payload. Reset clears a partial entry. |
| Puzzles | Fuse and Fusebox | Consumes the configured fuse from inventory and powers its target. Use an Inventory Pickup for the loose fuse. |
| Puzzles | Multi-Switch Puzzle | Switches send on/off with a unique name as payload. Activates while enough distinct switches are on. |
| Puzzles | Pressure Plate | Detects a player in the plate area or a physics body breaking an optional beam above it. Sends one event per state change. |
| Puzzles | Switch Sequence | Send step events with the switch names as payloads in the specified order. Send reset to rearm. |
| Puzzles | Timed Switch | Activation opens a timed window. Using the switch again extends it. |
| Traps | Arrow Trap | Attach to the moving trap mesh. An activate event starts warning, travel, hold and return; the hit radius follows the mesh. |
| Traps | Collapsing Floor | Warns then breaks the owning destructible floor. Trigger by proximity or a collapse event. |
| Traps | Crusher | Attach to the moving trap mesh. An activate event starts warning, travel, hold and return; the hit radius follows the mesh. |
| Traps | Proximity Mine | Arms on level start. Warns on entry and triggers a burst and distance-scaled player damage at detonation. |
| Traps | Rockfall | Send release to break an overhead destructible cluster after its warning delay. |
| Traps | Spike Trap | Attach to the moving trap mesh. An activate event starts warning, travel, hold and return; the hit radius follows the mesh. |
| Traps | Trapdoor | Releases a hinged floor around its local X pivot. Use an open event from a pressure plate. |
| Traps | Trip Alarm | A physics body crossing the line between two markers activates the target. Clearing the line rearms the alarm. |
