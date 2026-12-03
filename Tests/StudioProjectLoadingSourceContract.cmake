if(NOT DEFINED RENEGADE_SOURCE_DIR)
    message(FATAL_ERROR "RENEGADE_SOURCE_DIR is required")
endif()
file(READ "${RENEGADE_SOURCE_DIR}/Studio/src/StudioApplication.cpp" studio)
file(READ "${RENEGADE_SOURCE_DIR}/Studio/src/StudioProjectLoading.cpp" preparation)

function(require_order source)
    set(last -1)
    foreach(token IN LISTS ARGN)
        string(FIND "${source}" "${token}" found)
        if(found LESS_EQUAL last)
            message(FATAL_ERROR "Project load contract missing or out of order: ${token}")
        endif()
        set(last "${found}")
    endforeach()
endfunction()

# Limit the search to this workflow, not unrelated adoption calls elsewhere.
string(FIND "${studio}" "void StudioRenderPath::BeginProjectLoad(" begin)
string(FIND "${studio}" "void StudioRenderPath::PrepareHubExample(" finish)
if(begin LESS 0 OR finish LESS_EQUAL begin)
    message(FATAL_ERROR "Could not isolate the Studio project load workflow")
endif()
math(EXPR length "${finish}-${begin}")
string(SUBSTRING "${studio}" "${begin}" "${length}" project_load)
require_order("${project_load}"
    "wi::jobsystem::Priority::Low"
    "PrepareStudioProjectStartup("
    "EVENT_THREAD_SAFE_POINT"
    "CompleteProjectLoad(operation)"
    "if (!operation->startup.error.empty())"
    "DiscardPendingProject()"
    "CommitPendingProjectWithoutScene()"
    "CommitPendingProjectScene("
    "PROJECT ONLINE // GOVERNED RESOURCE WARNING")

require_order("${preparation}"
    "ResolveStoryFlowDocumentPath("
    "ReadFlowDocument("
    "documents.PrepareOpen("
    "if (!startup.preparedScene.IsReady())"
    "startup.preparedScene.MutablePreparedScene()"
    "RestoreMaterialTextureBindings(")

foreach(token IN ITEMS CommitPendingProject DiscardPendingProject Subscribe_Once)
    string(FIND "${preparation}" "${token}" found)
    if(NOT found EQUAL -1)
        message(FATAL_ERROR "Project preparation took ownership of Studio work: ${token}")
    endif()
endforeach()
message(STATUS "Studio project preparation/adoption boundary contract passed")
