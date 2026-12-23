add_library(RenegadeTestLevelRuntimeProcess STATIC
    src/TestLevelRuntimeProcess.cpp
    src/TestLevelRuntimeProcess.h
)

add_library(
    Renegade::TestLevelRuntimeProcess
    ALIAS RenegadeTestLevelRuntimeProcess
)

target_include_directories(RenegadeTestLevelRuntimeProcess
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(RenegadeTestLevelRuntimeProcess
    PUBLIC
        Renegade::EngineBridge
)

target_compile_definitions(RenegadeTestLevelRuntimeProcess
    PRIVATE
        UNICODE
        _UNICODE
)

target_compile_options(RenegadeTestLevelRuntimeProcess
    PRIVATE
        "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
)

find_package(Git REQUIRED)
execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    RESULT_VARIABLE RENEGADE_REVISION_RESULT
    OUTPUT_VARIABLE RENEGADE_SOURCE_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/WickedEngine"
    RESULT_VARIABLE RENEGADE_WICKED_REVISION_RESULT
    OUTPUT_VARIABLE RENEGADE_WICKED_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/ThirdParty/imnodes"
    RESULT_VARIABLE RENEGADE_IMNODES_REVISION_RESULT
    OUTPUT_VARIABLE RENEGADE_IMNODES_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
string(LENGTH "${RENEGADE_SOURCE_REVISION}" RENEGADE_SOURCE_REVISION_LENGTH)
string(LENGTH "${RENEGADE_WICKED_REVISION}" RENEGADE_WICKED_REVISION_LENGTH)
string(LENGTH "${RENEGADE_IMNODES_REVISION}" RENEGADE_IMNODES_REVISION_LENGTH)
if(NOT RENEGADE_REVISION_RESULT EQUAL 0 OR
   NOT RENEGADE_SOURCE_REVISION_LENGTH EQUAL 40 OR
   NOT RENEGADE_SOURCE_REVISION MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "Renegade Studio requires an exact Git source revision for LP06 builds.")
endif()
if(NOT RENEGADE_WICKED_REVISION_RESULT EQUAL 0 OR
   NOT RENEGADE_WICKED_REVISION_LENGTH EQUAL 40 OR
   NOT RENEGADE_WICKED_REVISION MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "Renegade Studio requires the exact pinned Wicked revision for LP06 builds.")
endif()
if(NOT RENEGADE_IMNODES_REVISION_RESULT EQUAL 0 OR
   NOT RENEGADE_IMNODES_REVISION_LENGTH EQUAL 40 OR
   NOT RENEGADE_IMNODES_REVISION MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "Renegade Studio requires the exact pinned ImNodes revision for Graph Flow.")
endif()

add_executable(RenegadeStudio WIN32
    src/DialogueEditorWindow.cpp
    src/ZoneStudio.cpp
    src/WaterfallStudioIntegration.cpp
    src/WaterfallTransparentStudio.cpp
    src/RiverFlowStudioIntegration.cpp
    "${CMAKE_SOURCE_DIR}/WickedEngine/Editor/DummyVisualizer.cpp"
    "${CMAKE_SOURCE_DIR}/WickedEngine/Editor/Translator.cpp"
    "${CMAKE_SOURCE_DIR}/WickedEngine/Samples/Example_ImGui/ImGui/imgui.cpp"
    "${CMAKE_SOURCE_DIR}/WickedEngine/Samples/Example_ImGui/ImGui/imgui_draw.cpp"
    "${CMAKE_SOURCE_DIR}/WickedEngine/Samples/Example_ImGui/ImGui/imgui_tables.cpp"
    "${CMAKE_SOURCE_DIR}/WickedEngine/Samples/Example_ImGui/ImGui/imgui_widgets.cpp"
    "${CMAKE_SOURCE_DIR}/ThirdParty/imnodes/imnodes.cpp"
    src/CreatorAssetDragPreview.cpp
    src/LaunchSocketEditor.cpp
    src/ModelImportPreview.cpp
    src/ModelImportPreview.h
    src/RenegadeImGuiBridge.cpp
    src/RenegadeImGuiBridge.h
    src/RenegadeStudioChrome.cpp
    src/RenegadeAssistantDock.cpp
    src/RenegadeAssistantDock.h
    src/RenegadeStudioChromeAssets.cpp
    src/RenegadeStudioAssetBrowserReadability.cpp
    src/RenegadeStudioChrome.h
    src/RenegadePhysicsLabWorkspace.cpp
    src/RenegadePhysicsLabWorkspace.h
    src/RenegadePhysicsLabStudioChrome.cpp
    src/RenegadePhysicsLabStudioChrome.h
    src/RenegadeStoryFlowGraphEditor.cpp
    src/RenegadeStoryFlowGraphEditor.h
    src/RenegadeStoryFlowGate9COwnerRecovery.cpp
    src/RenegadeStoryFlowWorkspace.cpp
    src/RenegadeStoryFlowWorkspace.h
    src/RenegadeScreenEditorWorkspace.cpp
    src/RenegadeScreenEditorWorkspace.h
    src/RenegadeScreenEditorRenderPath.h
    src/RenegadeProjectHub.cpp
    src/RenegadeProjectHub.h
    src/EditableExamplePreparation.cpp
    src/EditableExamplePreparation.h
    src/RenegadeProjectLoadingOverlay.cpp
    src/RenegadeProjectLoadingOverlay.h
    src/StartupIdentityHandshake.h
    src/StartupPresentation.h
    src/StartupInputRoute.h
    src/StartupIrisTransition.h
    src/StartupIdentityPrompt.cpp
    src/StartupIdentityPrompt.h
    src/StartupMediaFoundationPlayer.cpp
    src/StartupMediaFoundationPlayer.h
    src/Phase5Gate4MaterialInspector.cpp
    src/Phase5Gate5RenderWorkspace.cpp
    src/Phase5Gate7RayPathTracing.cpp
    src/Phase7Gate7AAnimationInspector.cpp
    src/Phase7Gate7AAnimationInspector.h
    src/WD01Vegetation.cpp
    src/GroundPaintPanel.cpp
    src/NightSkyStudioIntegration.cpp
    src/TerrainInspectorSections.cpp
    src/MoonStudioIntegration.cpp
    src/ShootingStarsStudioIntegration.cpp
    src/StudioApplication.cpp
    src/StudioProjectLoading.cpp
    src/StudioProjectLoading.h
    src/StudioTestGame.cpp
    src/RenegadePickupEditor.cpp
    src/FirstPersonAssemblyEditor.cpp
    src/PlayerPrefabEditor.cpp
    src/PlayerEquipmentEditor.cpp
    src/LightPickerWindow.cpp
    src/ParticlePickerWindow.cpp
    src/ParticleTextureBrowser.cpp
    src/PlayerProjectileEditor.cpp
    src/StudioLiveDiagnostics.cpp
    src/StudioApplication.h
    src/StudioUserPreferences.cpp
    src/StudioUserPreferences.h
    src/WindowsGameBuildController.cpp
    src/WindowsGameBuildController.h
    src/ScreenHintEditor.rc
    src/main_Windows.cpp
)

add_executable(RenegadeTerrainSurfacePacker
    "${CMAKE_SOURCE_DIR}/Tools/TerrainSurfacePacker.cpp"
)
set_target_properties(RenegadeTerrainSurfacePacker PROPERTIES
    FOLDER "Renegade/Tools"
)
# Stage the same verified stock products for direct, incremental and CI builds.
function(renegade_stage_default_grass target)
    set(stock_maps)
    foreach(id base ground ground2 low_altitude slope rock darkrock high_altitude pavingstone bricks)
        list(APPEND stock_maps "${CMAKE_SOURCE_DIR}/WickedEngine/Content/terrain/${id}.jpg" "${CMAKE_SOURCE_DIR}/WickedEngine/Content/terrain/${id}_nor.jpg")
    endforeach()
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}>/Content/terrain/ground"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${stock_maps} "$<TARGET_FILE_DIR:${target}>/Content/terrain/ground"
        VERBATIM)
    add_custom_target(${target}DefaultGrass
        COMMAND "${CMAKE_COMMAND}"
            "-DPACKER=$<TARGET_FILE:RenegadeTerrainSurfacePacker>"
            "-DSOURCE_DIR=${CMAKE_SOURCE_DIR}"
            "-DCACHE_DIR=${CMAKE_BINARY_DIR}/cooked/default_grass"
            "-DDESTINATION=$<TARGET_FILE_DIR:${target}>/Content/terrain/default_grass"
            -P "${CMAKE_SOURCE_DIR}/Tools/CookDefaultGrass.cmake"
        VERBATIM)
    add_dependencies(${target}DefaultGrass RenegadeTerrainSurfacePacker)
    add_dependencies(${target} ${target}DefaultGrass)
endfunction()

renegade_stage_default_grass(RenegadeStudio)

# Pure interaction policy runs without a GPU or editor window.
add_executable(RenegadeStudioUiPolicyTests ../Tests/StudioUiPolicyTests.cpp)
target_compile_features(RenegadeStudioUiPolicyTests PRIVATE cxx_std_17)
add_dependencies(RenegadeStudio RenegadeStudioUiPolicyTests)
add_test(NAME StudioUiPolicy COMMAND RenegadeStudioUiPolicyTests)

if(BUILD_TESTING)
    add_executable(RenegadeEditableExamplePreparationTests
        ../Tests/EditableExamplePreparationTests.cpp
        src/EditableExamplePreparation.cpp)
    target_compile_features(RenegadeEditableExamplePreparationTests PRIVATE cxx_std_17)
    add_dependencies(RenegadeStudio RenegadeEditableExamplePreparationTests)
    add_test(NAME RenegadeEditableExamplePreparation COMMAND RenegadeEditableExamplePreparationTests)
    add_test(NAME RenegadeStudioProjectLoadingBoundary
        COMMAND "${CMAKE_COMMAND}" "-DRENEGADE_SOURCE_DIR=${CMAKE_SOURCE_DIR}"
            -P "${CMAKE_SOURCE_DIR}/Tests/StudioProjectLoadingSourceContract.cmake")
endif()

# Use the canonical RenegadeStudio.exe output required by Studio/Runtime CI.
# The separately built V4 inventory review candidate remains in BUILD for QA.

target_include_directories(RenegadeStudio
    PRIVATE
        "${CMAKE_SOURCE_DIR}/WickedEngine/Editor"
        "${CMAKE_SOURCE_DIR}/WickedEngine/Samples/Example_ImGui/ImGui"
        "${CMAKE_SOURCE_DIR}/ThirdParty/imnodes"
)

target_sources(RenegadeStudio PRIVATE
    src/WeaponEditor/WeaponWorkspace.cpp
    src/WeaponEditor/Translator.cpp)
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/Content/WeaponEditor" "$<TARGET_FILE_DIR:RenegadeStudio>/Content/WeaponEditor"
    VERBATIM)
target_link_libraries(RenegadeStudio
    PRIVATE
        Renegade::EngineBridge
        Renegade::ScreenRenderer
        Renegade::RuntimeBootstrap
        Renegade::TestLevelRuntimeProcess
        mfplat
        winhttp
        mf
        mfuuid
        evr
        strmiids
        ole32
)

target_compile_definitions(RenegadeStudio
    PRIVATE
        UNICODE
        _UNICODE
)

# Preserve exact provenance without invalidating every editor object on commit.
set_property(SOURCE src/RenegadeProjectHub.cpp src/WindowsGameBuildController.cpp
    APPEND PROPERTY COMPILE_DEFINITIONS
        RENEGADE_SOURCE_REVISION="${RENEGADE_SOURCE_REVISION}"
        RENEGADE_WICKED_REVISION="${RENEGADE_WICKED_REVISION}"
        RENEGADE_IMNODES_REVISION="${RENEGADE_IMNODES_REVISION}")

target_compile_options(RenegadeStudio
    PRIVATE
        "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
        "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>"
)

set_target_properties(RenegadeStudio PROPERTIES
    FOLDER "Renegade"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeStudio>"
)

# RA-02 native assistant shell: fast non-rendering source contract.
# Actual rendered layout and interactive UX still require owner acceptance.
add_test(
    NAME RenegadeRA02AssistantSourceContract
    COMMAND ${CMAKE_COMMAND}
        -DRENEGADE_SOURCE_DIR=${CMAKE_SOURCE_DIR}
        -P ${CMAKE_SOURCE_DIR}/Tests/RA02AssistantSourceContract.cmake
)

# JP01 Physics Lab source contract. This is intentionally cheap and runs as
# part of the normal CTest suite before owner validation. It proves the Studio
# integration boundary and Wicked-editor parity surface without requiring an
# extra manual build.
add_test(
    NAME RenegadeJP01PhysicsLabSourceContract
    COMMAND ${CMAKE_COMMAND}
        -DRENEGADE_SOURCE_DIR=${CMAKE_SOURCE_DIR}
        -P ${CMAKE_SOURCE_DIR}/Tests/JP01PhysicsLabSourceContract.cmake
)

# Renegade-owned shaders are compiled at runtime from source shipped beside the
# executable, so they must land under Content/ where Build-Studio-Windows.ps1
# already packages the whole directory. They are deliberately NOT added to
# Wicked's shader dump: they belong to Studio, not to the engine.
add_custom_command(
    TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/shaders"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ui"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/terrain/default_grass"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/weather"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/river"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/waterNormalMap.jpg"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/river/waterNormalMap.jpg"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeStudio>/BuildInputs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/WickedEngine/dxcompiler.dll"
        "$<TARGET_FILE_DIR:RenegadeStudio>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/cube.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/RenegadeMaterialSphere.hlsl"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/shaders/RenegadeMaterialSphere.hlsl"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/RenegadeGridVS.hlsl"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/shaders/RenegadeGridVS.hlsl"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/RenegadeGridPS.hlsl"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/shaders/RenegadeGridPS.hlsl"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/RenegadeImGuiVS.hlsl"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/shaders/RenegadeImGuiVS.hlsl"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/shaders/RenegadeImGuiPS.hlsl"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/shaders/RenegadeImGuiPS.hlsl"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/renegade-engine-fractured-crest-logo.png"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ui/renegade-engine-fractured-crest-logo.png"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/creator-human-reference.png"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ui/creator-human-reference.png"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/package/BuildInputs"
        "$<TARGET_FILE_DIR:RenegadeStudio>/BuildInputs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/LICENSE.txt"
        "$<TARGET_FILE_DIR:RenegadeStudio>/BuildInputs/WickedEngine-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/third_party_software.txt"
        "$<TARGET_FILE_DIR:RenegadeStudio>/BuildInputs/WickedEngine-third_party_software.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/ThirdParty/imnodes/LICENSE.md"
        "$<TARGET_FILE_DIR:RenegadeStudio>/BuildInputs/ImNodes-LICENSE.md"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/terrain/grass.wiscene"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/terrain/grass.wiscene"
    COMMAND ${CMAKE_COMMAND}
        "-DFOLIAGE_SOURCE=${CMAKE_SOURCE_DIR}/Content/terrain/foliage"
        "-DFOLIAGE_DESTINATION=$<TARGET_FILE_DIR:RenegadeStudio>/Content/terrain/foliage"
        -P "${CMAKE_SOURCE_DIR}/Tools/PackageStockFoliage.cmake"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/terrain/grassparticle.png"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/terrain/grassparticle.png"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/weather/snowflake.dds"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/weather/snowflake.dds"
    VERBATIM
)

set(RENEGADE_BUILTIN_LUT_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/luts")
foreach(RENEGADE_LUT_INDEX IN ITEMS 1 2 3)
    if(NOT EXISTS "${RENEGADE_BUILTIN_LUT_DIR}/${RENEGADE_LUT_INDEX}.png")
        message(FATAL_ERROR "Gate 5 built-in LUT ${RENEGADE_LUT_INDEX}.png is missing")
    endif()
endforeach()
add_custom_target(RenegadeStockLutLibrary
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${RENEGADE_BUILTIN_LUT_DIR}"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/luts"
    VERBATIM
)
add_dependencies(RenegadeStudio RenegadeStockLutLibrary)

# Gate 3 concept plate is owner media. CI can omit it; owner packaging injects it.
set(RENEGADE_PROJECT_HUB_CONCEPT
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/renegade-project-hub-concept.jpg")
if(EXISTS "${RENEGADE_PROJECT_HUB_CONCEPT}")
    add_custom_command(TARGET RenegadeStudio POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ui"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${RENEGADE_PROJECT_HUB_CONCEPT}"
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ui/renegade-project-hub-concept.jpg"
        VERBATIM)
endif()

# Gate 2A plays the owner's original MP4 directly through Windows Media
# Foundation. There is no companion WAV and no Wicked video-decoder dependency.
set(RENEGADE_STARTUP_REVEAL_VIDEO
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/startup/renegade_logo_reveal_v2.mp4")
if(EXISTS "${RENEGADE_STARTUP_REVEAL_VIDEO}")
    add_custom_command(
        TARGET RenegadeStudio POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/startup"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${RENEGADE_STARTUP_REVEAL_VIDEO}"
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/startup/renegade_logo_reveal_v2.mp4"
        VERBATIM
    )
else()
    message(STATUS
        "Gate 2A startup MP4 is not present in this checkout; runtime will fail open and owner test packaging must inject the approved MP4 under Content/startup/.")
endif()

# Gate 2C owns both the generated motion plate and an exact final-frame bitmap.
# The motion plate supplies machinery/head/scan animation only. Renegade draws
# the dynamic developer identity, accepted state and ENTER HUB interaction
# natively over the final bitmap so generated pseudo-text is never authoritative.
set(RENEGADE_IDENTITY_HANDSHAKE_VIDEO
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/startup/renegade_identity_handshake_v1.mp4")
set(RENEGADE_IDENTITY_HANDSHAKE_FINAL_FRAME
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/startup/renegade_identity_handshake_final.bmp")
if(EXISTS "${RENEGADE_IDENTITY_HANDSHAKE_VIDEO}" AND
   EXISTS "${RENEGADE_IDENTITY_HANDSHAKE_FINAL_FRAME}")
    add_custom_command(
        TARGET RenegadeStudio POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/startup"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${RENEGADE_IDENTITY_HANDSHAKE_VIDEO}"
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/startup/renegade_identity_handshake_v1.mp4"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${RENEGADE_IDENTITY_HANDSHAKE_FINAL_FRAME}"
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/startup/renegade_identity_handshake_final.bmp"
        VERBATIM
    )
else()
    message(STATUS
        "Gate 2C identity-handshake media is not present in this checkout; runtime will fail soft and owner test packaging must inject both accepted assets under Content/startup/.")
endif()

# Optional private supplied impact library. Governed resources are adopted into
# each creator project; licensed art is supplied by the distributor, not Git.
set(RENEGADE_IMPACT_DEFAULTS_DIRECTORY "" CACHE PATH
    "Folder containing the private ImpactDefaults.renegade library")
if(RENEGADE_IMPACT_DEFAULTS_DIRECTORY)
    if(NOT EXISTS "${RENEGADE_IMPACT_DEFAULTS_DIRECTORY}/ImpactDefaults.renegade")
        message(FATAL_ERROR "Impact defaults directory has no ImpactDefaults.renegade descriptor")
    endif()
    add_custom_command(TARGET RenegadeStudio POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${RENEGADE_IMPACT_DEFAULTS_DIRECTORY}"
            "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ImpactDefaults"
        VERBATIM)
endif()

renegade_deploy_river_underwater_shader(RenegadeStudio)

renegade_deploy_river_flow_shaders(RenegadeStudio)
renegade_deploy_river_course_shaders(RenegadeStudio)

renegade_deploy_waterfall_resources(RenegadeStudio)
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/ThirdParty/DirectXTex/LICENSE"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Licenses/DirectXTex-MIT.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/EngineBridge/assets/moon/README.md"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Licenses/MoonTexture-Credit.txt"
    VERBATIM)


# G4 nine owner-authored thunder WAV files and mono positional variants.
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_SOURCE_DIR}/Runtime/Content/weather/thunder"
      "$<TARGET_FILE_DIR:RenegadeStudio>/Content/weather/thunder"
    COMMENT "Install nine Renegade thunder SFX with 3D variants in Studio")


add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Models/Gibs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/Library/Models/Gibs/Stock.glb"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Models/Gibs/Stock.glb"
    COMMENT "Install default character gib collection")
# Native rocky riverbed material must hydrate without a source checkout.
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
        "-DRENEGADE_ROCKY_SOURCE=${CMAKE_SOURCE_DIR}/Content/terrain/riverbed/rocky_rugged"
        "-DRENEGADE_ROCKY_OUTPUT=$<TARGET_FILE_DIR:RenegadeStudio>/Content/terrain/riverbed/rocky_rugged"
        -P "${CMAKE_SOURCE_DIR}/cmake/StageRockyRiverbed.cmake"
    VERBATIM)

renegade_deploy_particle_fields(RenegadeStudio)

# Studio-only catalogue; chosen textures are adopted into governed project assets.
add_custom_target(RenegadeParticleTextureLibraryAssets
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Particles/TextureLibrary"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets/particles/TextureLibrary"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Particles/TextureLibrary"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets/particles/StarterEffects"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/Particles/StarterEffects"
)
add_dependencies(RenegadeStudio RenegadeParticleTextureLibraryAssets)

# Renegade-owned approved icon artwork. Studio-only; never adopted into projects.
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/ui/icons"
    VERBATIM)

# Shared readable modal viewport and pinned action footer.
target_sources(RenegadeStudio PRIVATE src/StudioModalWindow.cpp src/StudioModalWindow.h src/StudioNumericControl.h src/StudioNumericControl.cpp)

target_sources(RenegadeStudio PRIVATE src/TerrainPropPalette.cpp src/StockUiGraphicPicker.cpp
    src/ScreenPackBrowser.h src/ScreenPackBrowser.inl)

# Optional owner-supplied library, outside the public source tree. Use an explicit
# target so a missing local install can also be restored without relinking Studio.
set(RENEGADE_UI_PACK_DIR "" CACHE PATH "Staged GenrePacks directory for Studio")
if(RENEGADE_UI_PACK_DIR)
    foreach(pack IN ITEMS "Fantasy" "Cyberpunk" "Military" "Unknown Signal Horror")
        foreach(asset IN ITEMS "1x/Button_States/button_styles.json" "2x/Button_States/button_styles.json" "SFX/cues.json")
            if(NOT EXISTS "${RENEGADE_UI_PACK_DIR}/${pack}/${asset}")
                message(FATAL_ERROR "Missing Studio theme file ${pack}/${asset}")
            endif()
        endforeach()
    endforeach()
    add_custom_target(RenegadeStudioThemeAssets
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${RENEGADE_UI_PACK_DIR}" "$<TARGET_FILE_DIR:RenegadeStudio>/Content/UI/GenrePacks"
        VERBATIM)
    add_dependencies(RenegadeStudio RenegadeStudioThemeAssets)
endif()
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/loading"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/UI/Loading" VERBATIM)

add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/prefabs"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/UI/Prefabs" VERBATIM)

# Technical masks and a reproducible ordinary-layer authoring example.
add_custom_command(TARGET RenegadeStudio POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/examples"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/UI/Examples"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/docs/SCREEN_LIQUID_FILL_AUTHORING.md"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/UI/Examples/Readme.md"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/docs/UI_WORLD_NAVIGATION_AUTHORING.md"
        "$<TARGET_FILE_DIR:RenegadeStudio>/Content/UI/Examples/NavigationReadme.md" VERBATIM)
