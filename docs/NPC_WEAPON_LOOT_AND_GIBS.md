# Fitting an NPC weapon and collecting it in game

## In Studio

1. Place a prepared animated character in the level. Select it and open **Character Inspector > Combat > Open Weapon Setup**.
2. Choose **Add Weapon from Library**. Choose a published player weapon with a separate world model. To use a new model, publish its player-arms setup in the FPS Weapon Editor first.
3. Inspect the fit on the full character. Adjust the attachment, grip and support hand, then scrub each available clip. Place the projectile spawn point (PSP) at the muzzle and inspect its direction. Set the ejection marker if the weapon uses one.
4. Use **Action cues** for clip-specific events. Each cue has a time in seconds relative to the start of that clip. A cue can identify a hand, weapon part or PSP for a gameplay script.
5. Choose **Save...** to keep an editable fit or publish an equipped character prefab. Place the published prefab from the project library. Each placed character owns a separate weapon instance.

## In game

The fitted SG553 uses its NPC attachment while the soldier holds it. On death the rifle detaches and lands under physics. Walk up, press **E**, open the inventory and select **Equip**. The player gets the published first-person arms, animations, effects and ammo state for that equipment item. The fit on a particular skeleton belongs to the character prefab.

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
