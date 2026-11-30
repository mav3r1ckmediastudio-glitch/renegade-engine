add_library(RenegadeRuntimeBootstrap STATIC
    src/RuntimeActions.cpp
    src/RuntimeActions.h
    src/RuntimeBootstrap.cpp
    src/RuntimeBootstrap.h
    src/RuntimeFlow.cpp
    src/RuntimeFlow.h
    src/RuntimeReusableAssets.cpp
    src/RuntimeScreen.cpp
    src/RuntimeScreen.h
    src/RuntimeInventorySession.h
    src/RuntimeInventorySession.cpp
    src/RuntimeGameSaveSlot.h
    src/RuntimeGameSaveSlot.cpp
)

add_library(Renegade::RuntimeBootstrap ALIAS RenegadeRuntimeBootstrap)

target_link_libraries(RenegadeRuntimeBootstrap
    PUBLIC
        Renegade::EngineBridge
        Renegade::ScreenRenderer
)

target_include_directories(RenegadeRuntimeBootstrap
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_options(RenegadeRuntimeBootstrap
    PRIVATE
        "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
)

set_target_properties(RenegadeRuntimeBootstrap PROPERTIES
    FOLDER "Renegade"
)

enable_language(RC)
configure_file(RuntimeImpactTextures.rc.in "${CMAKE_CURRENT_BINARY_DIR}/RuntimeImpactTextures.rc" @ONLY)

add_executable(RenegadeRuntime WIN32
    src/WaterfallTransparentRuntime.cpp
    src/RuntimeApplication.cpp
    src/TerrainPropRuntimeProof.cpp
        src/RuntimeDialogue.cpp
    src/RuntimeLiveDiagnostics.cpp
    src/RuntimeApplication.h
    src/RuntimeBloodEffects.h
    src/RuntimeImpactGeometry.h
    src/RuntimeImpactTextures.h
    src/RuntimeImpactDustResource.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/RuntimeImpactTextures.rc"
    src/RuntimePlayerViewAsset.h
    src/RuntimePlayerViewAnimation.h
    src/RuntimePlayerViewRig.h
    src/RuntimeEquipmentLoadout.h
    src/main_Windows.cpp
)
renegade_stage_default_grass(RenegadeRuntime)

target_include_directories(RenegadeRuntime PRIVATE "${CMAKE_SOURCE_DIR}/WickedEngine/Editor")

target_link_libraries(RenegadeRuntime
    PRIVATE
        Renegade::RuntimeBootstrap
)

target_compile_definitions(RenegadeRuntime
    PRIVATE
        UNICODE
        _UNICODE
)

target_compile_options(RenegadeRuntime
    PRIVATE
        # Debug Runtime scene/VFX templates exceed the standard COFF section limit.
        "$<$<AND:$<CXX_COMPILER_ID:MSVC>,$<COMPILE_LANGUAGE:CXX>>:/bigobj>"
        "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
)

set_target_properties(RenegadeRuntime PROPERTIES
    FOLDER "Renegade"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeRuntime>"
)

add_custom_command(
    TARGET RenegadeRuntime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/terrain/default_grass"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/weather"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/river"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/waterNormalMap.jpg"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/river/waterNormalMap.jpg"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Valid Project/Content/Scenes"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Invalid Version"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Escaping Path"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Missing Scene"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Corrupt Scene/Content/Scenes"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Flow"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Scenes"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Flow"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Scenes"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/UI"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Invalid Screens"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/WickedEngine/dxcompiler.dll"
        "$<TARGET_FILE_DIR:RenegadeRuntime>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/cube.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Valid Project/Content/Scenes/BootstrapTest.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP01/BootstrapProject.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Valid Project/BootstrapProject.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP01/InvalidVersion.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Invalid Version/InvalidVersion.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP01/EscapingPath.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Escaping Path/EscapingPath.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP01/MissingScene.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Missing Scene/MissingScene.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP01/CorruptScene.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Corrupt Scene/CorruptScene.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP01/Corrupt.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP01/Corrupt Scene/Content/Scenes/Corrupt.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP02/Valid Flow/FlowProject.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/FlowProject.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP02/Valid Flow/Content/Flow/Main.renegade-flow"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Flow/Main.renegade-flow"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Scenes/LevelOne.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Scenes/LevelTwo.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP02/Valid Flow/Content/Scenes/LevelOne.wiscene.rmeta"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Scenes/LevelOne.wiscene.rmeta"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP02/Valid Flow/Content/Scenes/LevelTwo.wiscene.rmeta"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP02/Valid Flow/Content/Scenes/LevelTwo.wiscene.rmeta"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Valid Screen/ScreenProject.renegade"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/ScreenProject.renegade"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Valid Screen/Content/Flow/Main.renegade-flow"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Flow/Main.renegade-flow"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Valid Screen/Content/UI/Main.renegade-screen"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/UI/Main.renegade-screen"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Valid Screen/Content/UI/renegade-runtime-background.png"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/UI/renegade-runtime-background.png"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Scenes/LevelOne.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/models/cube.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Scenes/LevelTwo.wiscene"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Valid Screen/Content/Scenes/LevelOne.wiscene.rmeta"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Scenes/LevelOne.wiscene.rmeta"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Valid Screen/Content/Scenes/LevelTwo.wiscene.rmeta"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Valid Screen/Content/Scenes/LevelTwo.wiscene.rmeta"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/LP03/Invalid Screens"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/LP03/Invalid Screens"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/package/Run-LP03-Screen-Proof.cmd"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Run-LP03-Screen-Proof.cmd"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/terrain/grass.wiscene"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/terrain/grass.wiscene"
    COMMAND ${CMAKE_COMMAND}
        "-DFOLIAGE_SOURCE=${CMAKE_SOURCE_DIR}/Content/terrain/foliage"
        "-DFOLIAGE_DESTINATION=$<TARGET_FILE_DIR:RenegadeRuntime>/Content/terrain/foliage"
        -P "${CMAKE_SOURCE_DIR}/Tools/PackageStockFoliage.cmake"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/Content/terrain/grassparticle.png"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/terrain/grassparticle.png"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/Studio/assets/weather/snowflake.dds"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/weather/snowflake.dds"
    VERBATIM
)

renegade_deploy_river_underwater_shader(RenegadeRuntime)

renegade_deploy_river_flow_shaders(RenegadeRuntime)
renegade_deploy_river_course_shaders(RenegadeRuntime)

renegade_deploy_waterfall_resources(RenegadeRuntime)
add_custom_command(TARGET RenegadeRuntime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/Licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/ThirdParty/DirectXTex/LICENSE"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/Licenses/DirectXTex-MIT.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/EngineBridge/assets/moon/README.md"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/Licenses/MoonTexture-Credit.txt"
    VERBATIM)


# G4 lightning authoring: package native thunder WAVs for standalone Runtime.
add_custom_command(TARGET RenegadeRuntime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/Content/weather/thunder"
      "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/weather/thunder"
    COMMENT "Install owner-created thunder audio in Runtime")


add_custom_command(TARGET RenegadeRuntime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/Models/Gibs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/Library/Models/Gibs/Stock.glb"
        "$<TARGET_FILE_DIR:RenegadeRuntime>/Content/Models/Gibs/Stock.glb"
    COMMENT "Install default character gib collection")
# Native rocky riverbed material must hydrate without a source checkout.
add_custom_command(TARGET RenegadeRuntime POST_BUILD
    COMMAND "${CMAKE_COMMAND}"
        "-DRENEGADE_ROCKY_SOURCE=${CMAKE_SOURCE_DIR}/Content/terrain/riverbed/rocky_rugged"
        "-DRENEGADE_ROCKY_OUTPUT=$<TARGET_FILE_DIR:RenegadeRuntime>/Content/terrain/riverbed/rocky_rugged"
        -P "${CMAKE_SOURCE_DIR}/cmake/StageRockyRiverbed.cmake"
    VERBATIM)

renegade_deploy_particle_fields(RenegadeRuntime)
