#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace renegade::studio
{
    struct EditableExampleResult
    {
        std::string descriptor;
        std::string projectId;
        std::string error;
    };

    // Run on the Hub's worker. Studio validates the returned descriptor and
    // project ID before adding it to recents. Only owned staging is cleaned up.
    EditableExampleResult PrepareEditableExampleFiles(
        const std::filesystem::path& source,
        const std::filesystem::path& parent,
        const std::filesystem::path& destination,
        const std::string& projectId,
        const std::function<std::string()>& makeStagingName);
}
