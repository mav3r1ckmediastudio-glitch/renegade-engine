#include "../Studio/src/EditableExamplePreparation.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using renegade::studio::PrepareEditableExampleFiles;

namespace
{
    void Check(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    void Write(const fs::path& path, const char* text)
    {
        std::ofstream file(path);
        file << text;
        file.close();
        Check(static_cast<bool>(file), "Could not write test fixture");
    }

    std::string Read(const fs::path& path)
    {
        std::ifstream file(path);
        std::string text;
        std::getline(file, text);
        return text;
    }

    struct TempDirectory
    {
        fs::path path;

        TempDirectory()
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            const auto tmp = fs::temp_directory_path();
            for (int attempt = 0; attempt < 100; ++attempt)
            {
                const auto candidate = tmp / ("renegade-example-test-" +
                    std::to_string(stamp) + "-" + std::to_string(attempt));
                if (fs::create_directory(candidate))
                {
                    path = candidate;
                    return;
                }
            }
            throw std::runtime_error("Could not create unique test root");
        }

        ~TempDirectory()
        {
            std::error_code ignored;
            fs::remove_all(path, ignored);
        }
    };
}

int main()
{
    try
    {
        TempDirectory temp;
        const auto stock = temp.path / "Stock" / "Village";
        const auto source = stock / "Village.renegade";
        fs::create_directories(stock / "Content");
        Write(source, "stock descriptor");
        Write(stock / "Content" / "Scene.txt", "stock scene");

        const auto parent = temp.path / "Editable";
        const auto destination = parent / "Village";
        const auto descriptor = destination / source.filename();
        int staged = 0;
        const auto stageName = [&] {
            ++staged;
            return ".rg-staging";
        };

        const auto fresh = PrepareEditableExampleFiles(source, parent, destination, "village", stageName);
        Check(fresh.error.empty() && fresh.projectId == "village" &&
              fresh.descriptor == descriptor.u8string(), "Fresh copy failed");
        Check(Read(descriptor) == "stock descriptor" &&
              Read(destination / "Content" / "Scene.txt") == "stock scene", "Copy is incomplete");
        Check(!fs::exists(parent / ".rg-staging") && staged == 1, "Fresh copy left a staging folder");

        Write(destination / "Content" / "Scene.txt", "local edit");
        const auto reused = PrepareEditableExampleFiles(source, parent, destination, "village", stageName);
        Check(reused.error.empty() && reused.descriptor == fresh.descriptor && staged == 1,
              "Reuse rebuilt an existing project");
        Check(Read(destination / "Content" / "Scene.txt") == "local edit" &&
              Read(stock / "Content" / "Scene.txt") == "stock scene", "Reuse lost edits or changed stock");

        const auto blocked = parent / "Blocked";
        fs::create_directory(blocked);
        Write(blocked / "local.txt", "keep this");
        const auto failedPublish = PrepareEditableExampleFiles(source, parent, blocked, "village", stageName);
        Check(!failedPublish.error.empty() && failedPublish.descriptor.empty() &&
              Read(blocked / "local.txt") == "keep this" && !fs::exists(parent / ".rg-staging"),
              "Failed publication damaged the destination or left staging");

        const auto missing = temp.path / "Missing" / source.filename();
        const auto absent = parent / "Absent";
        const auto failedCopy = PrepareEditableExampleFiles(missing, parent, absent, "village", stageName);
        Check(!failedCopy.error.empty() && failedCopy.descriptor.empty() &&
              !fs::exists(absent) && !fs::exists(parent / ".rg-staging"),
              "Failed copy left an editable project or staging");

        const auto occupiedStage = parent / ".rg-staging";
        fs::create_directory(occupiedStage);
        Write(occupiedStage / "other.txt", "not ours");
        const auto collided = PrepareEditableExampleFiles(source, parent, absent, "village", stageName);
        Check(!collided.error.empty() && collided.descriptor.empty() && !fs::exists(absent) &&
              Read(occupiedStage / "other.txt") == "not ours", "Stage collision removed another copy");

        const auto overlap = parent / "Overlap";
        const auto overlapDescriptor = overlap / source.filename();
        const auto overlapResult = PrepareEditableExampleFiles(source, parent, overlap, "village", [&] {
            fs::create_directory(overlap);
            Write(overlapDescriptor, "other copy won");
            return ".rg-overlap";
        });
        Check(overlapResult.error.empty() && overlapResult.descriptor == overlapDescriptor.u8string() &&
              Read(overlapDescriptor) == "other copy won" && !fs::exists(parent / ".rg-overlap"),
              "Overlapping publication overwrote the winning copy or left staging");
        std::cout << "Editable example preparation: six scenarios passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
