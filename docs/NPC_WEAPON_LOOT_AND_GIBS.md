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

In the player Weapon Editor, select an arms preset or open a saved setup, then choose **Wizard** beside **Back to Studio**. Select **Firearm** for the pistol or rifle and **Melee** for the knife. Keep the fitted markers from a saved setup with **Next**, or click the model to change a grip. Fit the weapon, preview the animation and choose its firing or contact time. **Save setup** keeps an editable file. The final step publishes a new library item or updates the linked weapon. Opening **Weapon only** provides the marker and setup-file steps.

For a character, launch **Open Weapon Setup** from its Combat inspector and choose **Wizard**. The source picker uses the published player weapon. Preview the attachment, select a clip and scrub to the action frame. **Action cues** adds events at that time. **Save...** can publish the fitted character or keep the editable character setup. **Back** revisits a step. **Exit guide** or **Escape** returns to free editing and keeps edits already made.

### Setting up player fire

Open a firearm in **Weapon Editor** and choose **Firing** on the left.

1. In **Primary**, choose a single shot per press or automatic fire while held. Select **Hitscan** for instant hits and enter damage and range in metres. For a moving shot, select **Travelling projectile** and pick an asset or create one. Press Enter to apply each number.
2. In **Alt fire**, choose **Enable alt fire** if you want a second shot. It uses one round per press from the same magazine. You can mix shot types. For example, use hitscan for primary fire and a travelling projectile for the second shot.
3. On each shot tab, choose the barrel and set the release time in seconds inside the firing clip. Use **Preview shot** to check the timing. Add a projectile spawn point in **Weapon markers** to see a path. A camera launch has no barrel path in this preview.
4. In **Magazine**, enter the capacity and minimum seconds between shots. The clip can limit the actual rate. With **Partial reload** off you have to empty the magazine before reloading.
5. Use **Save changes** to update a linked weapon in existing player loadouts. **Save setup** keeps an editable draft. **Export prefab** makes a portable copy including the selected projectile assets.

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
