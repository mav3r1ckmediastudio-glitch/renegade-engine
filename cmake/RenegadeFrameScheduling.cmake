# Derive the private translation units in the build tree. The renderer
# input already contains the UMA and Studio wireframe fixes. Never patch the pin.
set_source_files_properties("${CMAKE_SOURCE_DIR}/EngineBridge/src/RenderSettingsService.cpp"
    "${CMAKE_SOURCE_DIR}/EngineBridge/src/RiverFlowRenderer.cpp"
    "${CMAKE_SOURCE_DIR}/EngineBridge/src/PlaceableWaterfallRenderer.cpp"
    "${CMAKE_SOURCE_DIR}/EngineBridge/src/RiverWaterwayRenderer.cpp"
    TARGET_DIRECTORY RenegadeEngineBridge PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_LIST_DIR}")
if(NOT WIN32 OR RENEGADE_TEST_FORCE_WARP)
    return()
endif()

find_package(Git REQUIRED)
set(_frame_dir "${CMAKE_CURRENT_BINARY_DIR}/RenegadeFrameScheduling")
set(_frame_patch "${CMAKE_CURRENT_LIST_DIR}/RenegadeFrameScheduling.patch")
set(_frame_wicked "${CMAKE_SOURCE_DIR}/WickedEngine/WickedEngine")
# Use the collision overlay's generated terrain source and retain its changes.
# Its generating overlay tracks the pinned input for reconfiguration.
set(_frame_sources "${_wf_generated}" "${_p3_terrain_output}"
    "${_frame_wicked}/wiGraphicsDevice_DX12.cpp" "${_frame_wicked}/wiHairParticle.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${_frame_patch}" "${_frame_wicked}/wiGraphicsDevice_DX12.cpp" "${_frame_wicked}/wiHairParticle.cpp")
file(MAKE_DIRECTORY "${_frame_dir}/stage")
foreach(_source IN LISTS _frame_sources)
    get_filename_component(_name "${_source}" NAME)
    file(READ "${_source}" _text)
    file(WRITE "${_frame_dir}/stage/${_name}" "${_text}")
endforeach()
unset(_text)
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "GIT_CEILING_DIRECTORIES=${_frame_dir}"
        "${GIT_EXECUTABLE}" apply --no-index --whitespace=nowarn "${_frame_patch}"
    WORKING_DIRECTORY "${_frame_dir}/stage" RESULT_VARIABLE _frame_result ERROR_VARIABLE _frame_error)
if(NOT _frame_result EQUAL 0)
    message(FATAL_ERROR "Frame scheduling overlay does not match the renderer. ${_frame_error}")
endif()

foreach(_source IN LISTS _frame_sources)
    get_filename_component(_name "${_source}" NAME)
    set(_derived "${_frame_dir}/${_name}")
    file(COPY_FILE "${_frame_dir}/stage/${_name}" "${_derived}" ONLY_IF_DIFFERENT)
    if(_source STREQUAL _wf_generated)
        set(_targets WickedEngine_emb_shaders WickedEngine_ext_shaders)
    else()
        set(_targets WickedEngine_common)
    endif()
    foreach(_target IN LISTS _targets)
        set_source_files_properties("${_source}" TARGET_DIRECTORY ${_target} PROPERTIES HEADER_FILE_ONLY TRUE)
        set_source_files_properties("${_derived}" TARGET_DIRECTORY ${_target} PROPERTIES
            SKIP_UNITY_BUILD_INCLUSION TRUE INCLUDE_DIRECTORIES "${CMAKE_CURRENT_LIST_DIR};${_frame_wicked}")
        target_sources(${_target} PRIVATE "${_derived}")
    endforeach()
endforeach()
set_source_files_properties("${CMAKE_SOURCE_DIR}/EngineBridge/src/RiverFlowRenderer.cpp"
    TARGET_DIRECTORY RenegadeEngineBridge PROPERTIES COMPILE_DEFINITIONS RENEGADE_DX12_FRAME_SCHEDULING)
message(STATUS "Renegade optional parallel rendering overlay ready")
