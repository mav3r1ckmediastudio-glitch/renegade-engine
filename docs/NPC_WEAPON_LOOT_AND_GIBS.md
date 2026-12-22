# Fitting an NPC weapon and collecting it in game

## In Studio

1. Place a prepared animated character in the level. Select it and open **Character Inspector > Combat > Open Weapon Setup**.
2. Choose **Add Weapon from Library**. Choose a published player weapon with a separate world model. To use a new model, publish its player-arms setup in the FPS Weapon Editor first.
3. Inspect the fit on the full character. Adjust the attachment, grip and support hand, then scrub each available clip. Place the projectile spawn point (PSP) at the muzzle and inspect its direction. Set the ejection marker if the weapon uses one.
4. Use **Action cues** for clip-specific events. Each cue has a time in seconds relative to the start of that clip. A cue can identify a hand, weapon part or PSP for a gameplay script.
5. Choose **Save...** to keep an editable fit or publish an equipped character prefab. Place the published prefab from the project library. Each placed character owns a separate weapon instance.

## Taking a fitted character to another machine

Publish the character prefab and save its level while its assigned textures are available. The character and its world weapon retain their native texture images in the saved data. A fitted character opens in its authored Idle pose when one is assigned. Materials assigned from the project catalogue continue to use their texture asset IDs. If a legacy level has already lost the only copy of an image, relink that map in the Character Importer and save again. Studio reports the missing texture path if it cannot preserve an assigned image.

Release verification uses the historical CombatCreature and a published SG553. The regular Windows CTest `RenegadeCharacterTextureArchiveTests` generates its own images. It covers different textures with the same filename, build dependency validation, and a failed save preserving the last good level. To run the desktop regression, build Release Studio, Runtime and `RenegadeCharacterTextureRelocationProof`. Run the command below on a Windows DX12 desktop with Python 3.11 or later. Supply the private source project and weapon locally.

```powershell
python Tests/RunNpcTextureRelocation.py --project "<original project descriptor>" --character "Content/Characters/combatcreature.rasset" --weapon "<SG553.weaponprefab>" --studio "<Release Studio folder>" --work "<new evidence directory>"
```

Studio and standalone Runtime each start in a fresh process. The test compares the character and weapon material slots with the original images and checks that the GPU textures are live. The relocated Studio and prefab checks run after the copied artist inputs have been removed. For Build Windows Game, the test briefly restores the managed model file for import provenance verification. Its loose textures stay absent. The final cold launch uses the standalone package with the authoring project moved offline. A separate check then imports the character again with its authored material relinks and verifies the new library asset.

## Guided weapon setup

In the internal alpha, open the **Weapon Editor**, then choose **Knife**, **Beretta M9** or **SG553**. Studio installs that weapon's editable setup, fitted arms and world model in the project. Assign it through **Player Start > Starting Equipment**, or drag it from **Asset Browser > Stock Assets > Weapons** onto a map. The pickup inspector offers Press E and walk-over collection. Selecting the same installed stock weapon again preserves local edits.

Drag **SG553 Rifle Soldier** from **Asset Browser > Stock Assets > Weapons** into the level. The soldier uses the project?s SG553 and launches its projectile cue 0.05 seconds into the Fire clip. Idle has no weapon cues. An unarmed player sees an empty first-person view until they equip a weapon with a presentation.

For private release staging, place the three approved portable files in `Content/WeaponEditor/Stock` beside the installed editor's other content. Their filenames are `Knife.weaponprefab`, `Beretta M9.weaponprefab` and `SG553.weaponprefab`. Stage the separately approved soldier recipe with Python 3.14 and `Tools/Stage-AlphaRifleSoldier.py --source <approved-input-folder> --output "<stock-folder>/Rifle Soldier"`. The submenu lists each available file and is hidden when the stock folder is absent.

### Try a weapon in your level

1. Open **Weapon Editor**. Choose **Import a weapon model and choose hands** for a separate FBX, GLB, glTF, OBJ or project model. If your file already contains animated arms and a weapon, choose **Import one model with arms already attached**. You can also open a ready-made weapon or a named project weapon.
2. For a separate model pick the pistol, rifle or knife hands, or choose your own animated arms. The built-in options copy just the rig into your project. Direct custom arms need the hand_l and hand_r joints. Markers placed before picking the arms carry across.
3. Click the grip where the right palm should sit. Right-drag to orbit and use the wheel to zoom. If a click misses the mesh, try again on a solid part. Choose **Next** to keep an existing grip. Click the tip of the barrel to mark the firepoint (PSP). The green arrow points along the shot. You can skip the support hand or keep a camera launch.
4. Check the fit. The included arms provide a starting pose and correct obvious differences in scale. Adjust the fit with **W** to move, **E** to rotate and **R** to scale. **F** frames the selection. Check unusual model orientations and multi-part animations carefully. For custom or assembled animations, check **Idle** and **Attack** and assign **Reload** if available.
5. Use **Test shot** in **Firing & effects** or try the melee preview. New pistol and rifle imports start with an editable instant hit and 15 or 30 rounds respectively. If an older firearm has no shot, open **Firing & effects > Primary** and choose **Instant hit (hitscan)** or a projectile.
6. Give the new weapon a library name and choose **Equip & test**. Studio saves the weapon, offers to create a missing Player Start at your current view, and asks before replacing an existing primary weapon or clearing a conflicting off hand. Stop Test Game and **save the level** to keep the starting equipment. Undo in Studio restores the previous loadout. Library saves are separate from level Undo.

**Guide me** starts the walkthrough again. **Exit guide** or Escape leaves the current edits in place. **Show player view** checks the first-person camera. **More tools** exposes hand and part adjustments, effects and copy options. **Advanced** in the inspector gives exact placement and contact controls.

Use **Save draft** for a separate editable .weapon file. Keep the source models available. **Save changes** updates an existing library weapon wherever it is used. **Save as new weapon** creates another library entry. **Export prefab** makes a portable .weaponprefab. Open a saved project weapon by name or choose **Open editable weapon** for a draft.

### Guide for a character

For a character, launch **Open Weapon Setup** from its Combat inspector and choose **Guide me**. The source picker uses the published player weapon. Preview the attachment, select a clip and scrub to the action frame. **Action cues** adds events at that time. **Save...** can publish the fitted character or keep the editable character setup. **Back** revisits a step. **Exit guide** or **Escape** returns to free editing and keeps edits already made.

### Setting up player fire

With a firearm fitted, select **Firing & effects**. **Primary** opens the shot setup. **Alt fire** has its own firepoint and projectile choice.

1. Choose **Place firepoint**. Click the barrel tip in the side view. The editor links the point to this shot and returns to the fitted view. **Move firepoint** repositions the selected point, including any other shot that uses it. Escape cancels an unfinished placement. For a second barrel, open the firepoint list and choose **Add firepoint...**. Pick **Player camera** for a camera launch.
2. Choose the **Muzzle flash** or import a PNG. This enables the effect on the selected point at the release time of the shot. An existing cue keeps its timing. **No flash** removes the cue for this firing animation. The flash style applies to the weapon. To edit aimed effects, select the aimed firing clip first.
3. Pick a WAV or OGG under **Firing sound (SFX)**. Clicking the filename changes the sound. Both triggers share the default. When the animation already has timed sounds, this field changes the first cue and keeps its timing. **Clear** removes the displayed sound. Other cues and the default can still play.
4. Choose **Instant hit (hitscan)** or a project asset under **Projectile**. **New projectile...** creates and selects a reusable asset. Undo changes the assignment and leaves the new asset in the project.
5. Click **Test shot** for the animation, sound, effects and shot path. This preview needs a firepoint for the path. Use **Equip & test** to check impacts in your level.

#### Advanced shot controls

Choose **Advanced...** for the detailed settings. **Back to shot setup** returns to the quick controls. **Flash, particles & SFX...** opens the full effect editor outside the guide. Use **More tools > Flash / SFX** for direct access to that editor.

**Flash / Fired barrels only** follows the actual firing point for each trigger, including alternating barrels and paired shots. Enable a flash on each point where you want it. **Flash / All animation cues** plays the whole animation track together. Earlier setups without a preference retain all their cues. New point placement and flash choices in shot setup start with the fired barrels unless the weapon already has multiple flash tracks. The setting only affects firing flashes. Timed sounds, particle effects and casing ejection remain independent.

1. In **Primary**, choose a single shot per press or automatic fire while held. Select **Instant hit (hitscan)** for instant hits and enter damage and range in metres. For a moving shot, select **Travelling projectile** and pick an asset or create one. Press Enter to apply each number.
2. In **Alt fire**, choose **Enable alt fire** if you want a second shot. It uses one round per press from the same magazine. You can mix shot types. For example, use hitscan for primary fire and a travelling projectile for the second shot.
3. On each shot tab, choose the barrel and set the release time in seconds inside the firing clip. Use **Test shot** to check the timing. Choose **Weapon markers > Add firepoint** for additional barrels. Select a marker and use W to move it or E to rotate it. A camera launch has no barrel path in this preview.
4. In **Magazine**, enter the capacity and minimum seconds between shots. The clip can limit the actual rate. With **Partial reload** off you have to empty the magazine before reloading.
5. Use **Save changes** to update a linked weapon in existing player loadouts. **Save draft** keeps an editable draft. **Export prefab** makes a portable copy including the selected projectile assets.

In game, press **V** for alt fire. Right mouse still aims on weapons with a sight animation. The project input map at `Content/Data/GameplayInput.renegade-input` controls the key. To use Z, edit the existing section below or add it once before `[settings]` if missing. Use an unused uppercase key. Reopen the project to reload the map.

```ini
[action.alt_fire]
keyboard = Z
mouse =
gamepad =
```

## In game

The fitted SG553 uses its NPC attachment while the soldier holds it. On death the rifle detaches and lands under physics. Walk up and press **E** to collect it. Select its numbered slot or choose **Equip** in the inventory. The player gets the published first-person arms, animations, effects and ammo state for that equipment item. The fit on a particular skeleton belongs to the character prefab.

## Placing a weapon pickup

Publish a player weapon with a separate world model in the FPS Weapon Editor. Drag **Content/Prefabs/<weapon name> Pickup** from the Asset Browser onto the map. For an existing published weapon, use **Create map pickup from a published weapon** in the weapon workspace. Each placement can be positioned independently.

Select the placement and open its pickup settings. Choose **Press E to collect** or **Collect on touch**, then apply. A collected weapon takes the lowest free slot from 1 to 9. If all slots are occupied, the prompt names the equipped weapon and its slot. **Y** exchanges the weapons in that slot and leaves the old weapon there with its remaining ammo. **N** keeps both weapons where they were. A touch pickup can offer the exchange again after the player steps away and returns.

## Authoring loot

Select the NPC, container or spawn point and open **Loot Table** from its pickup settings. Choose **Container**, **NPC** or **Spawn**. Add catalogue items and set each entry?s chance, minimum quantity and maximum quantity. Choose **Apply loot table** to save the entries on the selected entity. Catalogue key items can serve as quest items.

A container rolls when the player searches it with **E**. An NPC rolls on death. A spawn point rolls on entering its level. Successful entries appear beside the source as collectible items. A level retains its rolled sources and uncollected drops when the player leaves or saves. The backpack, numbered slots, selected weapon, ammo and health travel with the player. The title menu?s Load screen can reopen the saved Story Flow level after restarting a packaged game.

## Optional death fragments

Enable **Use gibs** in Character Inspector for each character that should break apart on death. The stock collection has 11 pieces. Scatter ranges from 0 (gravity only) to 10. Lifetime is in seconds and defaults to 20. The dropped weapon remains collectible after the fragments expire.

Use the collection menu to add a registered project model, import a local mesh, remove an entry, or save and load a named collection. A model containing several mesh objects can supply multiple pieces. Named collections reference project asset IDs. Use **Death particle** to select a project particle preset.

## Scripting

Pass a character entity to the native physics API or a character EntityRef to the governed gameplay API. Both expose the same fields. A setter changes only the supplied fields.

```lua
local physics = renegade.physics
local ok, err = physics.set_character_gibs(character, {
    enabled = true,
    scatter = 5,
    lifetime = 15,
    models = {},   -- empty selects the stock collection
    particle = ""  -- empty disables the death particle
})
if ok then
    local settings = physics.get_character_gibs(character)
    print(settings.scatter)
end
```

The optional `models` list holds distinct project model asset IDs. The optional `particle` field holds a particle preset ID. C++ callers use `ReadCharacterGibs` and `SetCharacterGibs` from `renegade/bridge/CharacterGibSettings.h`.

The gameplay event `npc.weapon_cue` carries the NPC as the sender and the fitted weapon as the receiver. Its JSON payload contains `cue`, `target`, `clip` and `seconds`. Authors can interpret named cues in scripts for their own interactions. Validate each weapon against the clips supplied with its character.
