cmake_minimum_required(VERSION 3.19)

# CMP0141 controls how MSVC debug information format is set. It must be
# resolved before project() so CMAKE_MSVC_DEBUG_INFORMATION_FORMAT below takes
# effect via the generator instead of the legacy /Zi-in-flags path.
if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
endif()
set(CMAKE_POLICY_DEFAULT_CMP0141 NEW)

project(RenegadeEngine LANGUAGES C CXX)

# Release /O2 CL.exe has a reproducible access-violation crash
# (-1073741819) inside CloseTypeServerPDB when using the default
# ProgramDatabase (/Zi) debug format under this toolchain. Embedded (/Z7)
# avoids the PDB type-server interaction that triggers it. Debug and
# RelWithDebInfo keep ProgramDatabase since they do not crash and benefit
# from separate .pdb files.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
    "$<IF:$<CONFIG:Release>,Embedded,ProgramDatabase>")

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(
    RENEGADE_EMBED_SHADERS
    "Embed Wicked shader binaries in Renegade application targets"
    ON
)

# Renegade owns the application targets. Keep upstream sample/editor targets out
# of this build graph so Wicked remains a pinned rendering/runtime dependency.
set(WICKED_EDITOR OFF CACHE BOOL "" FORCE)
set(WICKED_TESTS OFF CACHE BOOL "" FORCE)
set(WICKED_IMGUI_EXAMPLE OFF CACHE BOOL "" FORCE)
set(WICKED_WINDOWS_TEMPLATE OFF CACHE BOOL "" FORCE)
set(WICKED_LINUX_TEMPLATE OFF CACHE BOOL "" FORCE)
set(WICKED_ENABLE_SYMLINKS OFF CACHE BOOL "" FORCE)
set(WICKED_EMBED_SHADERS ${RENEGADE_EMBED_SHADERS} CACHE BOOL "" FORCE)

# Isolated Night Sky branch: apply Renegade shader overlay before Wicked config.
include(cmake/WickedSharedAllocatorFix.cmake)
include(cmake/TerrainPropArchive.cmake)
include(cmake/ParticleCoreOverlay.cmake)
include(cmake/RenegadeNightSkyOverlay.cmake)
include(cmake/RenegadeTerrainPropDetailFade.cmake)
include(cmake/GroundPaintOverlay.cmake)
add_subdirectory(WickedEngine)
include(cmake/RenegadeOfflineShaderCompiler.cmake)
include(cmake/WickedBacklogShutdownFix.cmake)
if(WIN32)
    include(cmake/RenegadeTextureBacking.cmake)
endif()
include(cmake/WickedAudioEndpointFix.cmake)
include(cmake/WickedUmaUploadFix.cmake)
include(cmake/WickedWireframeOverlayFix.cmake)
option(RENEGADE_TEST_FORCE_WARP
    "Use real WARP in native regression-test builds only" OFF)
if(RENEGADE_TEST_FORCE_WARP)
    include(cmake/RenegadeWarpTestDevice.cmake)
endif()
include(cmake/RenegadePhysicsTempAllocator.cmake)
include(cmake/RenegadeTerrainPropSceneQueries.cmake)
include(cmake/RenegadeTerrainPropTerrainQueries.cmake)
add_subdirectory(EngineBridge)
include(cmake/RenegadeFrameScheduling.cmake)

if(WIN32)
    add_executable(RenegadeAuthorFlightVehicleTemplate EXCLUDE_FROM_ALL
        Tools/AuthorFlightVehicleTemplate.cpp)
    target_link_libraries(RenegadeAuthorFlightVehicleTemplate PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeAuthorVesperVtol EXCLUDE_FROM_ALL
        Tools/AuthorVesperVtol.cpp)
    target_include_directories(RenegadeAuthorVesperVtol PRIVATE WickedEngine/Editor)
    target_link_libraries(RenegadeAuthorVesperVtol PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeAuthorBastionTank EXCLUDE_FROM_ALL Tools/AuthorBastionTank.cpp)
    target_include_directories(RenegadeAuthorBastionTank PRIVATE WickedEngine/Editor)
    target_link_libraries(RenegadeAuthorBastionTank PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeAuthorWorkshopVan EXCLUDE_FROM_ALL Tools/AuthorWorkshopVan.cpp)
    target_include_directories(RenegadeAuthorWorkshopVan PRIVATE WickedEngine/Editor)
    target_link_libraries(RenegadeAuthorWorkshopVan PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeAuthorAdditionalFlight EXCLUDE_FROM_ALL Tools/AuthorAdditionalFlight.cpp)
    target_include_directories(RenegadeAuthorAdditionalFlight PRIVATE WickedEngine/Editor)
    target_link_libraries(RenegadeAuthorAdditionalFlight PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeVerifyClothPins EXCLUDE_FROM_ALL
        Tools/VerifyClothPins.cpp)
    target_link_libraries(RenegadeVerifyClothPins PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeVerifyGameplayPhysics EXCLUDE_FROM_ALL
        Tools/VerifyGameplayPhysics.cpp)
    target_link_libraries(RenegadeVerifyGameplayPhysics PRIVATE Renegade::EngineBridge)
    add_executable(RenegadeVerifyDestructibles EXCLUDE_FROM_ALL Tools/VerifyDestructibles.cpp)
    target_link_libraries(RenegadeVerifyDestructibles PRIVATE Renegade::EngineBridge)
endif()
include(cmake/ParticleMovementFields.cmake)
include(EngineBridge/JP01PhysicsLua.cmake)
include(EngineBridge/S2ScriptDocument.cmake)
include(EngineBridge/S4AScriptMetadata.cmake)
include(EngineBridge/S4BScriptAuthoring.cmake)
include(EngineBridge/S4CScriptPropertyAuthoring.cmake)
include(EngineBridge/S4DScriptReferenceAuthoring.cmake)
include(EngineBridge/S6ScriptLibrary.cmake)
include(EngineBridge/Phase5Gate5.cmake)
include(EngineBridge/Phase5Gate8.cmake)

target_sources(RenegadeEngineBridge PRIVATE
    EngineBridge/include/renegade/bridge/CharacterService.h
    EngineBridge/src/CharacterService.cpp
    EngineBridge/include/renegade/bridge/CharacterAnimationControlService.h
    EngineBridge/src/CharacterAnimationControlService.cpp
    EngineBridge/include/renegade/bridge/AnimationTimelineService.h
    EngineBridge/src/AnimationTimelineService.cpp
    EngineBridge/include/renegade/bridge/SpecialistComponentService.h
    EngineBridge/src/SpecialistComponentService.cpp
    EngineBridge/include/renegade/bridge/TerrainCreatorGapService.h
    EngineBridge/src/TerrainCreatorGapService.cpp
    EngineBridge/src/GroundPaint.cpp
)

if(WIN32)
    add_subdirectory(ScreenRenderer)
    add_subdirectory(Studio)
    set_source_files_properties(
        "${CMAKE_SOURCE_DIR}/Studio/src/Phase7Gate7AAnimationInspector.cpp"
        TARGET_DIRECTORY RenegadeStudio
        PROPERTIES COMPILE_DEFINITIONS "RENEGADE_PHASE7A_IMPLEMENTATION=1"
    )
    # CW-05 wraps the accepted AI Character inspector with one bounded prefab
    # section. Rename only the two exported registration functions in the old
    # translation unit; the wrapper forwards to them and adds prefab controls.
    set_source_files_properties(
        "${CMAKE_SOURCE_DIR}/Studio/src/AICharacterInspector.cpp"
        TARGET_DIRECTORY RenegadeStudio
        PROPERTIES COMPILE_DEFINITIONS
            "RegisterAICharacterInspector=RegisterAICharacterInspectorLegacy;PrepareAICharacterInspector=PrepareAICharacterInspectorLegacy"
    )
    target_sources(RenegadeStudio PRIVATE
        Studio/src/AICharacterInspector.cpp
        Studio/src/AICharacterInspector.h
        Studio/src/AICombatInspector.cpp
        Studio/src/AICombatInspector.h
        Studio/src/AIPatrolRouteInspector.cpp
        Studio/src/AIPatrolRouteInspector.h
        Studio/src/CharacterPrefabInspectorExtension.cpp
        Studio/src/CharacterPrefabStudioIntegration.cpp
        Studio/src/CharacterPrefabStudioIntegration.h
        Studio/src/Phase7Gate7BHumanoidRetargetInspector.cpp
        Studio/src/Phase7Gate7BHumanoidRetargetInspector.h
        Studio/src/Phase7Gate7CCharacterControlsInspector.cpp
        Studio/src/Phase7Gate7CCharacterControlsInspector.h
        Studio/src/Phase7Gate7DNativeTimelineInspector.cpp
        Studio/src/Phase7Gate7DNativeTimelineInspector.h
        Studio/src/Phase7Gate7ESpecialistInspector.cpp
        Studio/src/Phase7Gate7ESpecialistInspector.h
        Studio/src/Phase7HairMaterialInspector.cpp
        Studio/src/Phase7HairMaterialInspector.h
        Studio/src/Phase7Gate7FMeshBlendInspector.cpp
        Studio/src/Phase7Gate7FMeshBlendInspector.h
    )
    include(Studio/MarkerIcons.cmake)

    # S7 stock Actions are Studio-owned immutable library content. Emit the
    # exact package beneath Content so Build-Studio-Windows.ps1 automatically
    # carries it into downloaded Studio artifacts without changing Runtime
    # packaging. The destination is replaced each build so removed stock files
    # cannot linger as stale library content.
    set(RENEGADE_S7_STOCK_LIBRARY_OUTPUT
        "${CMAKE_BINARY_DIR}/Studio/$<CONFIG>/Content/ScriptLibrary/RenegadeStockActions")
    add_custom_target(RenegadeS7StockActionLibrary
        COMMAND ${CMAKE_COMMAND} -E remove_directory
            "${RENEGADE_S7_STOCK_LIBRARY_OUTPUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${CMAKE_BINARY_DIR}/Studio/$<CONFIG>/Content/ScriptLibrary"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/Library/Scripts/RenegadeStockActions"
            "${RENEGADE_S7_STOCK_LIBRARY_OUTPUT}"
        VERBATIM
    )
    add_dependencies(RenegadeStudio RenegadeS7StockActionLibrary)
    set_target_properties(RenegadeS7StockActionLibrary PROPERTIES
        FOLDER "Renegade/Packaging"
    )

    # Phase 6 objective vertical slice ships as a separate immutable Creator
    # Library package. Keep S7's six-Action contract frozen and add reusable
    # objective logic beside it rather than mutating the accepted stock wave.
    set(RENEGADE_PHASE6_OBJECTIVE_LIBRARY_OUTPUT
        "${CMAKE_BINARY_DIR}/Studio/$<CONFIG>/Content/ScriptLibrary/RenegadeObjectiveActions")
    add_custom_target(RenegadePhase6ObjectiveLibrary
        COMMAND ${CMAKE_COMMAND} -E remove_directory
            "${RENEGADE_PHASE6_OBJECTIVE_LIBRARY_OUTPUT}"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${CMAKE_BINARY_DIR}/Studio/$<CONFIG>/Content/ScriptLibrary"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/Library/Scripts/RenegadeObjectiveActions"
            "${RENEGADE_PHASE6_OBJECTIVE_LIBRARY_OUTPUT}"
        VERBATIM
    )
    add_dependencies(RenegadeStudio RenegadePhase6ObjectiveLibrary)
    set_target_properties(RenegadePhase6ObjectiveLibrary PROPERTIES
        FOLDER "Renegade/Packaging"
    )

    set(alpha_actions_output "${CMAKE_BINARY_DIR}/Studio/$<CONFIG>/Content/ScriptLibrary/RenegadeAlphaActions")
    add_custom_target(RenegadeAlphaActionLibrary
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${alpha_actions_output}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/Library/Scripts/RenegadeAlphaActions" "${alpha_actions_output}"
        VERBATIM
    )
    add_dependencies(RenegadeStudio RenegadeAlphaActionLibrary)

    include(Studio/S1AInspectorSectionFramework.cmake)
    include(Studio/S1BInspectorMigration.cmake)
    include(Studio/S4BScriptAttachmentInspector.cmake)
    include(Studio/S4CScriptPropertyControls.cmake)
    include(Studio/S4DGlobalScriptInspector.cmake)
    include(Studio/Phase5Gate8.cmake)
    include(Studio/Phase5Gate9.cmake)
    include(Studio/Phase6Gate3.cmake)
    add_subdirectory(Runtime)
    foreach(footstep_target RenegadeRuntime RenegadeStudio)
        add_custom_target(${footstep_target}FootstepAudio
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_SOURCE_DIR}/Library/Audio/Footsteps"
                "$<TARGET_FILE_DIR:${footstep_target}>/Content/Audio/Footsteps"
            VERBATIM)
        add_dependencies(${footstep_target} ${footstep_target}FootstepAudio)
    endforeach()
    foreach(meteor_target RenegadeRuntime RenegadeStudio)
        add_custom_target(${meteor_target}MeteorTextures
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${meteor_target}>/Content/Particles/Meteor"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/assets/particles/TextureLibrary/01_fire_1.png"
                "${CMAKE_SOURCE_DIR}/assets/particles/TextureLibrary/07_smoke_14.png"
                "$<TARGET_FILE_DIR:${meteor_target}>/Content/Particles/Meteor"
            VERBATIM)
        add_dependencies(${meteor_target} ${meteor_target}MeteorTextures)
    endforeach()
    include(Runtime/S3GovernedLuaRuntime.cmake)
    add_custom_target(RenegadeZoneScriptLibrary
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/Library/Scripts/RenegadeZones"
            "${CMAKE_BINARY_DIR}/Studio/$<CONFIG>/Content/ScriptLibrary/RenegadeZones"
        VERBATIM)
    add_dependencies(RenegadeStudio RenegadeZoneScriptLibrary)
    include(Runtime/S5CoreGameplayApi.cmake)
    include(Runtime/LP06Gate3.cmake)
    add_subdirectory(Tests)
    include(Tests/JP01Constraints.cmake)
    include(Tests/JP01CharacterPhysics.cmake)
    include(Tests/JP01VehiclePhysics.cmake)
    include(Tests/JP01RagdollPhysics.cmake)
    include(Tests/JP01SoftBodyPhysics.cmake)
    include(Tests/JP01PhysicsLua.cmake)
    include(Tests/JP01WickedCollider.cmake)
    include(Tests/JP01ReusableAssetPhysics.cmake)
    add_test(
        NAME RenegadeJP01HardeningSourceContract
        COMMAND ${CMAKE_COMMAND}
            -DRENEGADE_SOURCE_DIR=${CMAKE_SOURCE_DIR}
            -P ${CMAKE_SOURCE_DIR}/Tests/JP01HardeningSourceContract.cmake
    )
    include(Tests/Phase5Gate1.cmake)
    include(Tests/Phase5Gate2.cmake)
    include(Tests/Phase5Gate3.cmake)
    include(Tests/Phase5Gate4.cmake)
    include(Tests/Phase5Gate5.cmake)
    include(Tests/Phase5Gate6.cmake)
    include(Tests/Phase5Gate7.cmake)
    include(Tests/Phase5Gate8.cmake)
    include(Tests/Phase5Gate9.cmake)
    include(Tests/WD01Vegetation.cmake)
    include(Tests/EditorFrameLoopRecovery.cmake)
    include(Tests/Phase6Gate1.cmake)
    include(Tests/Phase6Gate2.cmake)
    include(Tests/Phase6Gate3.cmake)
    include(Tests/Phase7Gate7B.cmake)
    include(Tests/Phase7Gate7C.cmake)
    include(Tests/Phase7Gate7D.cmake)
    include(Tests/Phase7Gate7E.cmake)
    include(Tests/Phase7Gate7F.cmake)
    include(Tests/CharacterAiFoundation.cmake)
    include(Tests/ProjectileSimulation.cmake)
    include(Tests/S1AInspectorSectionFramework.cmake)
    include(Tests/S1BInspectorMigration.cmake)
    include(Tests/S2ScriptDocument.cmake)
    include(Tests/S3GovernedLuaRuntime.cmake)
    include(Tests/S4AScriptMetadata.cmake)
    include(Tests/S4BScriptAuthoring.cmake)
    include(Tests/S4CScriptPropertyAuthoring.cmake)
    include(Tests/S4DScriptReferenceAuthoring.cmake)
    include(Tests/S5CoreGameplayApi.cmake)
    include(Tests/S6ScriptLibrary.cmake)
    include(Tests/S7StockActions.cmake)
    include(Tests/Phase6ObjectiveSlice.cmake)
    add_test(
        NAME RenegadeStudioDisclosurePolicySourceContract
        COMMAND ${CMAKE_COMMAND}
            -DRENEGADE_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/Tests/StudioDisclosurePolicySourceContract.cmake
    )
    add_test(
        NAME RenegadeTestLevelRuntimeHandoffSourceContract
        COMMAND ${CMAKE_COMMAND}
            -DRENEGADE_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/Tests/TestLevelRuntimeHandoffSourceContract.cmake
    )
    add_test(
        NAME RenegadeCharacterWorkflowSourceContract
        COMMAND ${CMAKE_COMMAND}
            -DRENEGADE_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/Tests/CharacterWorkflowSourceContract.cmake
    )
    include(Tests/CW04CharacterPlacement.cmake)
    include(Tests/CW05CharacterPrefab.cmake)
    include(Tests/SceneUiGate2.cmake)
    include(Tests/SceneUiGate3.cmake)
    include(Tests/SceneUiGate4.cmake)
    include(Tests/AssetBrowserTombstoneRecovery.cmake)
    include(Tests/SceneUiGate5.cmake)
    include(Tests/SceneUiGate6.cmake)
    include(Tests/StoryFlowGate2.cmake)
    include(Tests/StoryFlowGate3.cmake)
    include(Tests/StoryFlowGate4A.cmake)
    include(Tests/StoryFlowGate4B.cmake)
    include(Tests/StoryFlowGate4C.cmake)
    include(Tests/StoryFlowGate4D.cmake)
    include(Tests/StoryFlowGate5A.cmake)
    include(Tests/StoryFlowGate5B.cmake)
    include(Tests/StoryFlowGate5C.cmake)
    include(Tests/StoryFlowGate5Recovery.cmake)
    include(Tests/StoryFlowGate8E.cmake)
    include(Tests/StoryFlowGate9B.cmake)
    include(Tests/StoryFlowGate9C.cmake)
    include(Tests/StoryFlowGate9D.cmake)
    include(Tests/StoryFlowGate9E.cmake)
    include(Tests/StoryFlowJourneyRecovery9A.cmake)
    include(Tests/LP06Gate1.cmake)
    include(Tests/LP06Gate2.cmake)
    include(Tests/LP06Gate3.cmake)
    include(Tests/LP06Gate4.cmake)
    include(Tests/LP06Gate5.cmake)
    include(Tests/LP07Gate2.cmake)
    include(Tests/LP07Gate3.cmake)
    include(Tests/ModelImporterRebuild.cmake)
    include(Tests/LP07Gate6.cmake)
    include(Tests/LP08Gate1.cmake)
    include(Tests/LP08Gate2.cmake)
    include(Tests/LP08Gate3.cmake)
    include(Tests/LP08Gate4.cmake)
    include(Tests/LP08Gate5.cmake)
else()
    message(STATUS "Renegade Studio is currently enabled for the Windows-first Phase 2 proof.")
endif()

# CI builds these products in one MSBuild dependency graph. Passing separate
# --target arguments to the Visual Studio generator starts repeated MSBuild
# invocations; on GitHub-hosted Windows the Release job exhausted its 90-minute
# deadline before the CTest stage. Keep every existing product/test dependency.
if(WIN32)
    add_custom_target(RenegadeStudioCI)
    add_dependencies(RenegadeStudioCI
        RenegadeStudio
        RenegadeRuntime
        RenegadeBridgeTests
        RenegadePlayerPrefabTests
        RenegadeDiagnosticServiceTests
        RenegadeNightSkyTests
        RenegadeMoonTests
        RenegadeShootingStarsTests
        RenegadeCloudFormationTests
        RenegadeWeatherTransitionTests
        RenegadeWeatherEffectsTransitionTests
        RenegadeSheetLightningTests
        RenegadeForkLightningTests
        RenegadeWeatherLuaRuntimeTests
        RenegadePrecipitationTests
        RenegadeStudioPlayerStartCacheTests
        RenegadeDependencyProcessFixture
        RenegadeAssetRegistryProcessFixture
        # UI and HUD tests are registered in CTest and must also be built by CI.
        RenegadeScreenEditorCanvasCameraTests
        RenegadeScreenUsageTests
        RenegadeGameplayAttributeProfileTests
        RenegadeScreenBindingTests
        RenegadeScreenProgressTests
        RenegadeScreenBindingFrameTests
        RenegadeRuntimeUiGameplaySnapshotTests
        RenegadeRuntimeScreenBindingTests
        RenegadeScreenCompositionTests
        RenegadeRuntimeUiCompositionTests
        RenegadeScreenCompositionPersistenceTests
        RenegadeHudSelectionTests
        RenegadeScreenBindingTargetTests
        RenegadeHudReferencePersistenceTests
        RenegadeScreenLibraryTests
        RenegadeGameplayAttributeDocumentTests
        RenegadeScreenAuthoringCompletionTests
    )
    set_target_properties(RenegadeStudioCI PROPERTIES FOLDER "Renegade/CI")
endif()

# Registered native tests must be compiled before unfiltered CTest.
# Preserve coverage, never hide failing/missing tests with exclusions.
if(TARGET RenegadeStudioCI)
    add_dependencies(RenegadeStudioCI
        RenegadeRiverUnderwaterTests
        RenegadeRiverTerrainFollowProof
        RenegadeRiverSplineTests
        RenegadeRiverFoamTests
        RenegadeRiverFlowFieldTests
        RenegadeRiverWaterlineTests
        RenegadeRiverFoamTransportTests
        RenegadeRiverFlowProfileTests
        RenegadeRiverFlowSourceSelectionTests
        RenegadeRiverFlowNetworkTests
        RenegadeRiverJunctionSurfaceTests
        RenegadeRiverJunctionFoamTransportTests
        RenegadeRiverWaterwayTests
        RenegadeRiverWaterwayTransportTests
        RenegadeRiverRapidsTests
        RenegadeRiverSurfaceMotionTests
        RenegadeRiverGradedTests
        RenegadeRiverCascadeTests
        RenegadeRiverSmoothDropTests
        RenegadeRiverCourseTests
        RenegadeGameplayZoneTests
        RenegadePlaceableWaterfallAuthoringTests
        RenegadePlaceableWaterfallTests
        RenegadeRiverWaterfallFlightTests
    )
endif()

# Inventory tests accompany the retained river and UI CI dependency graph.
if(TARGET RenegadeStudioCI)
    add_dependencies(RenegadeStudioCI
        RenegadeInventoryAccessPolicyTests
        RenegadeInventoryCoreTests
        RenegadeInventoryDependencyProviderTests
        RenegadeInventoryDragTransferTests
        RenegadeInventoryGatewayTests
        RenegadeInventoryGridAuthoringTests
        RenegadeInventoryGridPageTests
        RenegadeInventoryGridViewportTests
        RenegadeInventoryItemCatalogueTests
        RenegadeInventoryItemContextActionsTests
        RenegadeInventoryOverlayViewTests
        RenegadeInventoryPagedScreenAdapterTests
        RenegadeInventoryPickupAuthoringTests
        RenegadeInventoryPointerGestureTests
        RenegadeInventoryScreenAdapterTests
        RenegadeInventoryScreenAssignmentTests
        RenegadeInventorySelectionControllerTests
        RenegadeInventoryTestLevelProjectionTests
        RenegadeInventoryUiInputPolicyTests
        RenegadeRuntimeGameSaveSlotTests
        RenegadeRuntimeInventoryItemUseTests
        RenegadeRuntimeInventorySessionTests
        RenegadeWorldPickupControllerTests
    )
endif()

if(TARGET RenegadeStudioCI AND TARGET RenegadeRuntimeSceneTransitionTests)
    add_dependencies(RenegadeStudioCI RenegadeRuntimeSceneTransitionTests)
endif()

if(TARGET RenegadeStudioCI AND TARGET RenegadeGpuUploadBufferTests)
    add_dependencies(RenegadeStudioCI RenegadeGpuUploadBufferTests)
endif()

# CTest registration alone does not build a test in the explicit CI aggregate.
if(TARGET RenegadeStudioCI AND TARGET RenegadeNativeWindowSurfaceTests)
    add_dependencies(RenegadeStudioCI RenegadeNativeWindowSurfaceTests)
endif()

# Dialogue tests must be built by the explicit Studio CI aggregate before CTest.
if(TARGET RenegadeStudioCI)
    add_dependencies(RenegadeStudioCI
        RenegadeDialogueTests RenegadeDialogueAssetTests
        RenegadeDialogueSavePolicyTests RenegadeDialogueScriptingTests
        RenegadeDialogueDisplayTests)
endif()

# One graph for local dialogue authoring, native save and gameplay review.
if(WIN32)
    add_custom_target(RenegadeDialogueReview)
    add_dependencies(RenegadeDialogueReview
        RenegadeStudio RenegadeRuntime RenegadeDialogueTests
        RenegadeDialogueAssetTests RenegadeRuntimeGameSaveSlotTests
        RenegadeDialogueSavePolicyTests RenegadeDialogueReviewAuthor
        RenegadeDialogueScriptingTests RenegadeDialogueDisplayTests
        RenegadeTestLevelSnapshotRuntimeTests RenegadeTestLevelSnapshotTests)
    set_target_properties(RenegadeDialogueReview PROPERTIES FOLDER "Renegade/Tests")
endif()
