# Final particle starter collection

## Studio candidate (21 December 2026)

The local preview restores the eight curated presets from the 15 November
PresetLibrary archive. All 58 files listed in its SHA256.json matched before
extraction. The new source is `assets/particles/StarterEffects`. It retains
the original schema 7 drafts with duplicate image aliases consolidated.
Eight of the ten distinct images match included TextureLibrary files byte
for byte. The original flame and mist sheets differ, so the starter folder
contains those two images alongside the presets.

Studio copies both directories into `Content/Particles`. To verify a staged
copy, run `cmake -DRENEGADE_PARTICLE_ROOT=<stage>/Content/Particles -P cmake/VerifyParticleStarters.cmake`.
Run `RenegadeParticleStarterTests <stage>/Content/Particles/TextureLibrary`
to check names, layers, references, adoption and project reload. Both package
scripts check copied content. A full extracted release and independent review
are still required.

## Historical curation receipt

> **Current-main reconciliation — 10 November 2026:** This is a local QA-catalog curation receipt. The eight named QA records and local catalog changes are not proof that every fresh installation/project ships those eight presets. Use the actual installed/project catalogs; do not infer distribution of local QA files.

The eight samples are Brazier Fire, Candle Flame, Embers, Swirling Leaves, Smoke, Steam, Ground Mist and Heat Shimmer.

Brazier Fire uses the approved flame, smoke and heat shimmer plus all three approved ember layers. Its ember sizes are 35% of the standalone sample to match the fire, as requested by the owner. Its two ember air fields retain the approved settings. Flame, smoke and shimmer have zero field influence, so the added air fields only affect embers. The Ember sample retains the complete approved three-layer setup. Swirling Leaves retains the approved three-leaf composite and fields.

The active PickerQA, NativeQA and RuntimeQA catalogs contain exactly eight records. QA presets, duplicate drafts, old one-layer embers and Brazier Flame are removed from picker catalogs. Original documents are preserved outside Content/Particles in <local-evidence-checkpoint> The scene is unchanged. Existing placed effects keep their authored instances.

The native developer utility RenegadeParticleLibraryFinalize builds the eight records from the archived source catalog and validates full normalized serialized ember settings, including fields, against the approved source. Evidence: curate_stage.log, library_curation_manifest.json and curated_runtime.log in the finish checkpoint. This is a local testing checkpoint; owner sign-off remains pending.
