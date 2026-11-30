# Optional authoring utility for the internal example projects.
add_executable(RenegadeAlphaExampleAuthor EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/Tools/AlphaExampleAuthor.cpp)
set_target_properties(RenegadeAlphaExampleAuthor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Studio")
target_link_libraries(RenegadeAlphaExampleAuthor PRIVATE Renegade::EngineBridge)
target_compile_options(RenegadeAlphaExampleAuthor PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>")

# Owner acceptance uses the actual installed environment pack.
add_executable(RenegadeStockEnvironmentPackProof EXCLUDE_FROM_ALL
    ${CMAKE_CURRENT_LIST_DIR}/StockEnvironmentPackProof.cpp)
target_link_libraries(RenegadeStockEnvironmentPackProof PRIVATE Renegade::EngineBridge)
target_compile_options(RenegadeStockEnvironmentPackProof PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>")
add_custom_command(TARGET RenegadeStockEnvironmentPackProof POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/WickedEngine/dxcompiler.dll"
        "$<TARGET_FILE_DIR:RenegadeStockEnvironmentPackProof>" VERBATIM)

add_executable(RenegadeModelImporterRebuildGraphicsProof
    ${CMAKE_CURRENT_LIST_DIR}/ModelImporterRebuildGraphicsProof.cpp
    ${CMAKE_SOURCE_DIR}/Studio/src/ModelImportPreview.cpp
)
target_link_libraries(RenegadeModelImporterRebuildGraphicsProof
    PRIVATE Renegade::EngineBridge)
target_compile_definitions(RenegadeModelImporterRebuildGraphicsProof
    PRIVATE UNICODE _UNICODE)
target_compile_options(RenegadeModelImporterRebuildGraphicsProof
    PRIVATE
        "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>"
        "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>"
)
set_target_properties(RenegadeModelImporterRebuildGraphicsProof
    PROPERTIES FOLDER "Renegade/Tests")
# RenegadeBridgeTests is the aggregate target built before the full CTest run.
# Keep every registered test executable reachable from that aggregate.
add_dependencies(RenegadeBridgeTests RenegadeModelImporterRebuildGraphicsProof)
add_custom_command(TARGET RenegadeModelImporterRebuildGraphicsProof POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/WickedEngine/WickedEngine/dxcompiler.dll"
        "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>"
    VERBATIM)
add_test(NAME RenegadeModelImporterRebuildGraphicsProof
    COMMAND RenegadeModelImporterRebuildGraphicsProof
        "${CMAKE_SOURCE_DIR}/Tests/fixtures/Importer/static_triangle.glb"
        "${CMAKE_SOURCE_DIR}/Tests/fixtures/Importer/external_uri_triangle.glb"
        "${CMAKE_BINARY_DIR}/model-import-rebuild-proof"
    CONFIGURATIONS Release)
set_tests_properties(RenegadeModelImporterRebuildGraphicsProof PROPERTIES
    TIMEOUT 180
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>")

foreach(fbx_fixture IN ITEMS static_textured_cube static_embedded_cube animated_character)
    add_test(NAME RenegadeModelImporterRebuild_${fbx_fixture}
        COMMAND RenegadeModelImporterRebuildGraphicsProof
            "${CMAKE_SOURCE_DIR}/Tests/fixtures/Importer/${fbx_fixture}.fbx"
            "${CMAKE_SOURCE_DIR}/Tests/fixtures/Importer/external_uri_triangle.glb"
            "${CMAKE_BINARY_DIR}/model-import-${fbx_fixture}-proof"
        CONFIGURATIONS Release)
    set_tests_properties(RenegadeModelImporterRebuild_${fbx_fixture} PROPERTIES
        FIXTURES_SETUP ${fbx_fixture}
        TIMEOUT 180 WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>")
    add_test(NAME RenegadeModelImporterRebuild_${fbx_fixture}_ColdReopen
        COMMAND RenegadeModelImporterRebuildGraphicsProof --reopen
            "${CMAKE_BINARY_DIR}/model-import-${fbx_fixture}-proof"
            "SourceAssets/Models/Proof Triangle/${fbx_fixture}.fbx"
        CONFIGURATIONS Release)
    set_tests_properties(RenegadeModelImporterRebuild_${fbx_fixture}_ColdReopen PROPERTIES
        DEPENDS RenegadeModelImporterRebuild_${fbx_fixture}
        FIXTURES_REQUIRED ${fbx_fixture}
        TIMEOUT 180 WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>")
endforeach()

add_test(NAME RenegadeModelImportReliability
    COMMAND RenegadeModelImporterRebuildGraphicsProof --audit-importer
        "${CMAKE_SOURCE_DIR}/Tests/fixtures/Importer/external_uri_triangle.glb"
        "${CMAKE_BINARY_DIR}/model-import-reliability-proof"
    CONFIGURATIONS Release)
set_tests_properties(RenegadeModelImportReliability PROPERTIES
    FIXTURES_SETUP importer_reliability TIMEOUT 300
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>")
add_test(NAME RenegadeModelImportReliabilityColdReopen
    COMMAND RenegadeModelImporterRebuildGraphicsProof --audit-importer-reopen
        "${CMAKE_SOURCE_DIR}/Tests/fixtures/Importer/external_uri_triangle.glb"
        "${CMAKE_BINARY_DIR}/model-import-reliability-proof"
    CONFIGURATIONS Release)
set_tests_properties(RenegadeModelImportReliabilityColdReopen PROPERTIES
    FIXTURES_REQUIRED importer_reliability TIMEOUT 180
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>")

add_test(NAME RenegadeModelImportSnapshotColdReopen
    COMMAND RenegadeModelImporterRebuildGraphicsProof --inspect-snapshot-path
        "${CMAKE_BINARY_DIR}/model-import-reliability-proof/runtime-snapshot-path.txt"
        "${CMAKE_BINARY_DIR}/model-import-reliability-proof"
    CONFIGURATIONS Release)
set_tests_properties(RenegadeModelImportSnapshotColdReopen PROPERTIES
    FIXTURES_REQUIRED importer_reliability
    DEPENDS RenegadeModelImportReliabilityColdReopen TIMEOUT 180
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:RenegadeModelImporterRebuildGraphicsProof>")
