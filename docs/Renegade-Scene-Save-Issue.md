# exterior test scene loses all embedded textures after a Studio save

**20 December 2026 · Open · Data loss on save and reopen · Windows x64 / DX12**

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

A candidate cause is the resource mode in `EngineBridge/src/CharacterTextureArchive.cpp`. `SceneDocumentService::Save` calls `SerializeCharacterTextures`. That helper explicitly requests embedding when character images are prepared. Its empty-image path uses the current resource mode. The pinned Wicked resource manager defaults to `NO_EMBEDDING`, which writes an empty table. The live mode at save time has not been traced. No serializer, bridge or upstream code was changed in this pass.

Before clearing this issue, verify that two consecutive saves and fresh-process reopens preserve all required embedded images and audio, that external asset bindings still resolve, and that the editor and standalone player agree. Cover scenes with and without character images. Independently review the resulting build before release.
