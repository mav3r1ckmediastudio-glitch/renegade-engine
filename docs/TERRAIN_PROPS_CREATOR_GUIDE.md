# Terrain props in Renegade Studio

Use terrain props to fill a finite terrain with repeated static models. A mix can contain trees, shrubs, rocks and small ground cover. Each entry has its own density and scale range. The project keeps the placements you have authored when you save and reopen the level.

## Make a woodland

1. Open a level with finite terrain. Import static models into the project.
   In **Vegetation**, open **Terrain props** and click **Refresh** if needed.
2. Choose a model and click **Add to mix**. Repeat for other species. The count
   above the picker shows how many models are in the mix and how many props
   are already placed. Editing a mix leaves the current layout in place.
3. Set **Density / m2** for each model. A value of 0.01 gives roughly one
   candidate per 100 square metres before spacing and exclusions. Open
   **Advanced** to set spacing in metres or change the seed. Keep the same
   seed to repeat a layout with the same inputs.
4. Open **Settings** on a model to adjust its scale range, draw distance and
   collision. Try **Trunk Capsule** for a tree, **Rock / Boulder** for a solid
   rock or **None** for decorative ground cover.
5. Set **Radius** and choose **Paint** to drag a patch onto the ground.
   **Erase** creates a persistent clearing. Each completed drag is one Undo
   step. Choose **Stop brush** to finish. Use **Generate all** only when you
   want to populate the whole terrain with this recipe.
6. Open **Saved mixes**, name the mix and choose **Save mix**. Save the level.
   Use **Test Game** to check collision, draw distance and shadows.

## Fit a prop to its model

| Control | How it affects the level |
| --- | --- |
| **Trunk Capsule** | Set the local centre on the trunk. X extent is the radius. Y extent is half the straight section between the rounded ends. The canopy can overhang the player. |
| **Rock / Boulder** | Fit a box using local centre and half extents. Placement scale also scales the collision box. |
| **Focus Collision Preview** | Centres the view on a sample placement. Paint or generate a placement first. |
| **Minimum Scale / Maximum Scale** | Set the uniform scale range used when generating or painting placements. |
| **Draw Distance (m)** | Sets the maximum viewing distance at unit scale. A value of zero leaves the range unlimited. A larger placement can remain visible farther away. |
| **Apply Prop Settings** | Commits collision and draw-distance changes to existing placements. Generate applies a revised scale range to procedural placements. |

## Edit the layout

- To keep a path clear, erase its footprint. Future Generate and Paint operations respect the clearing. Undo the erase to restore that area.
- After sculpting the ground, use **Advanced > Refit to ground** to update placement heights. After expanding the terrain, use **Generate all** to populate the added area.
- To try a different mix, open **Saved mixes**, select a recipe and apply it with **Generate all** or a brush stroke. Use **Cancel** or **Stop brush** to discard a stroke or generation still in progress. Use Undo for a completed edit.

## Check the game build

Save the level. In Story Flow, connect Game Start to the woodland level and give it a route to Complete Game. For a single-level game, the level.complete outcome can lead directly to Complete Game. Build Windows Game checks that it can follow this route. Use the Release editor’s **Build Windows Game** command. Move the complete exported game folder to a separate location and launch its game executable. Walk past the trees and boulders, then turn back. For models with registered near and far versions, check the crown and the cast shadow during both passes. The supplied near and far meshes determine the two settled silhouettes.

For placement storage and authoring history, see [Terrain props P2](TERRAIN_PROP_P2.md). For collision fitting and gameplay queries, see [Terrain props P3](TERRAIN_PROP_P3.md).
