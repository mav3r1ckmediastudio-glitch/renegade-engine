# Shared by the full Studio test graph and the small startup-only preflight.
# Use the production Win32 components without linking Wicked or EngineBridge.
get_filename_component(RENEGADE_STARTUP_SOURCE_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

add_executable(RenegadeStartupHandshakeTests
    "${CMAKE_CURRENT_LIST_DIR}/StartupHandshakeV512NativeTests.cpp"
    "${RENEGADE_STARTUP_SOURCE_ROOT}/Studio/src/StartupIdentityPrompt.cpp"
    "${RENEGADE_STARTUP_SOURCE_ROOT}/Studio/src/StartupMediaFoundationPlayer.cpp"
    "${RENEGADE_STARTUP_SOURCE_ROOT}/Studio/src/StudioUserPreferences.cpp"
)
target_compile_features(RenegadeStartupHandshakeTests PRIVATE cxx_std_17)
target_compile_definitions(RenegadeStartupHandshakeTests PRIVATE
    UNICODE _UNICODE NOMINMAX)
target_compile_options(RenegadeStartupHandshakeTests PRIVATE
    "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
    "$<$<CXX_COMPILER_ID:MSVC>:/W4>")
target_link_libraries(RenegadeStartupHandshakeTests PRIVATE
    user32 gdi32 mfplat mf mfuuid evr strmiids ole32 propsys)
set_target_properties(RenegadeStartupHandshakeTests PROPERTIES
    FOLDER "Renegade/Tests")

# The default mode needs no playback endpoint. Real movie/audio playback remains
# an explicit --media invocation on supported hardware, never an implied pass.
add_test(NAME RenegadeStartupHandshakeTests
    COMMAND RenegadeStartupHandshakeTests
        "${RENEGADE_STARTUP_SOURCE_ROOT}/Studio/assets/startup")
set_tests_properties(RenegadeStartupHandshakeTests PROPERTIES
    RUN_SERIAL TRUE TIMEOUT 30 LABELS "Startup;Native")

add_test(NAME RenegadeStartupAssetsContract
    COMMAND "${CMAKE_COMMAND}"
        "-DRENEGADE_SOURCE_DIR=${RENEGADE_STARTUP_SOURCE_ROOT}"
        -P "${CMAKE_CURRENT_LIST_DIR}/StartupAssetsContract.cmake")
set_tests_properties(RenegadeStartupAssetsContract PROPERTIES
    TIMEOUT 10 LABELS "Startup;Assets")
