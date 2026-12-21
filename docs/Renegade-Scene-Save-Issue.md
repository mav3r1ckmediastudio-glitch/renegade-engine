# Embedded resources on Studio scene save

**21 December 2026 · Fixed in the local preview · Windows x64 / DX12**

This change prevents losses on future saves. To recover a previously stripped scene, first protect the current project and its backups. Open a copy of a known good original or backup. A scene with an empty resource table cannot supply the missing bytes on its own.

## Original failure on 20 December 2026

Saving and reopening a copy of the exterior test scene removed every embedded image from the scene archive. The result affects the scene as a whole. It also occurred without changing any materials. Keep the original and any good backups separate. Use disposable copies for testing. A second save can rotate a damaged scene into the backup slot.

## Evidence

The source project was *the exterior regression fixture*, with startup scene `Content/Scenes/Main.wiscene`. All files below are version 93 compressed WISCENE archives. The figures come from reading the resource table in each decompressed archive.

| Scene | File size in bytes | Embedded images | Embedded WAVs |
| --- | ---: | ---: | ---: |
| Original from 17 December | 725,250,135 | 316 | 3 |
| Existing Studio save from 17 December | 66,877,617 | 0 | 0 |
| 20 December test, tint and Normal assignment | 66,883,032 | 0 | 0 |
| 20 December control, no material edits | 66,864,504 | 0 | 0 |

The original held 190 PNGs, 122 JPGs, three TGAs and one DDS. The 319 embedded files totalled 901,610,689 bytes. All three smaller archives contained zero resource records. Audio playback was not tested. Linked project files can still load independently.

The two test projects' adjacent `Main.bak.wiscene` files and the untouched preview source matched the original scene byte for byte by SHA-256.

```text
B229D994BC755DC296EF3B9D17E72618B01F9FFE24B13054D9769225D333D938
```

The recent backups in the test projects' `Saved/Backups` directories were already small. The existing 17 December Studio save also had a small adjacent backup. Check the contents of any candidate before attempting recovery. No original project or backup was overwritten during this investigation.

## Reproduction on copies

1. Duplicate the complete project twice. Leave the source untouched. Record the resource table and verify the original textured exterior in a fresh process.
2. In the first copy, open the Materials panel, change the tint and assign a project image to Normal. In the second copy, leave all material values unchanged.
3. Save each copy once with the normal Studio scene save operation. Close Studio. Start a new process for each reopen so cached GPU resources cannot mask a missing payload.
4. Compare the whole scene and the resource tables. For a specific check, inspect the gate tower's hewn grey sandstone material on Base weathering.001.

In the edited copy, the new tint and the project-managed Normal binding survived. The two other maps were missing on the sampled material. In the control, all three original maps were missing. The archive counts above establish the full extent of embedded-resource loss independently of the sampled material. The older save predates this Inspector work.

## Investigation notes

For the read-only count, verify archive version and compression, retain the 16-byte header and decompress the following Zstandard frame. For this version with no thumbnail, skip the reserved 64-bit field and follow the two absolute resource-table offsets. Read the 64-bit count and each name, flags, data length and payload. Check that the cursor ends at the recorded table boundary. See `EngineBridge/src/WisceneEmbeddedResources.h` for the format.

## Cause and repair

The same Studio save path runs with or without edits. The old version of `SerializeCharacterTextures` requested embedding only when preparing character images. The pinned Wicked writer emits zero resource records under its default `NO_EMBEDDING` mode. A trace of the exterior test scene save confirmed zero prepared character images and that default mode on entry. The bridge now enables `EMBED_FILE_DATA` for the whole serialization and restores the prior mode on exit. Character path remapping stays limited to the applicable materials.

Changing the mode alone preserved 315 of 316 images and the three WAVs. During open, the terrain and vegetation helpers had replaced nine references to `grass-coverage.dds` with the stock particle image and added three stock terrain paths. They now preserve resolved maps and authored material settings. Relocation handles missing stock slots individually.

## Verification on disposable projects

The Windows Release preview ran the normal Studio Save command on two independent project copies. Each reopen started a fresh process. For each output, compare the decoded table by filename, byte length and SHA-256 of each payload with the original. Whole scene hashes can differ when data outside that table changes.

| Save | Scene bytes | Matched original images | Matched original WAVs | Extra records |
| --- | ---: | ---: | ---: | ---: |
| A, no edits | 729,002,999 | 316 | 3 | 0 |
| A, reopen and tint a tower | 729,004,491 | 316 | 3 | 0 |
| B, tint and replace Normal with a project image | 728,935,656 | 316 | 3 | 0 |

All three adjacent backups matched their own input archive by SHA-256. The last reopen of A had 873 named texture slots with GPU resources and a red tint channel of 0.7125. In B, 872 named slots resolved plus the project-managed Normal. Its asset ID survived, and the original Albedo and Surface were present. The Inspector and exterior were checked visually. Runtime entered Main Level and recorded 180 frames per edited project after warm-up. The project has no Complete Game route, so the separate flow completion test cannot pass on this fixture.

The no-character archive regression failed against the old bridge and passed against the repaired one. The same target covers NPC images, attached weapons and preserving the last good save on a missing character texture. Terrain and material tests cover fallback maps, stable asset IDs, Undo/Redo and GPU reload. Audio bytes were verified, playback was not. Full CI and independent release verification remain outstanding.
