#include "EditableExamplePreparation.h"

#include <stdexcept>
#include <system_error>

namespace renegade::studio
{
    namespace fs = std::filesystem;

    EditableExampleResult PrepareEditableExampleFiles(
        const fs::path& source,
        const fs::path& parent,
        const fs::path& destination,
        const std::string& projectId,
        const std::function<std::string()>& makeStagingName)
    {
        EditableExampleResult result;
        result.projectId = projectId;
        const auto descriptor = destination / source.filename();

        if (!fs::exists(descriptor))
        {
            fs::path staging;
            try
            {
                fs::create_directories(parent);
                const auto candidate = parent / makeStagingName();
                if (!fs::create_directory(candidate))
                    throw std::runtime_error("Temporary example folder is already in use.");
                staging = candidate;
                fs::copy(source.parent_path(), staging, fs::copy_options::recursive);

                std::error_code installed;
                fs::rename(staging, destination, installed);
                if (installed && !fs::is_regular_file(descriptor))
                    throw fs::filesystem_error("Could not publish editable example",
                                               staging, destination, installed);
            }
            catch (const std::exception& failure)
            {
                result.error = failure.what();
            }

            if (!staging.empty())
            {
                std::error_code cleanup;
                fs::remove_all(staging, cleanup);
            }
        }

        if (result.error.empty())
            result.descriptor = descriptor.u8string();
        return result;
    }
}
