#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include "wiPlatform.h"
namespace wi { class Application; }
namespace renegade::studio::weapons {
void Choose(const std::filesystem::path& project, const std::filesystem::path& model = {}, bool useAsArms = false);
void Choose(const std::filesystem::path& project,const std::filesystem::path& model,bool useAsArms,bool assembled);
using PublishCharacterFit = std::function<bool(const std::filesystem::path& fittedScene,
    const std::string& equipmentId, bool melee, std::string& status)>;
void ChooseCharacter(const std::filesystem::path& project, const std::filesystem::path& model, PublishCharacterFit publish);
bool Run(wi::Application& application);
bool Wheel(HWND window, WPARAM buttons, LPARAM position);
void Close(wi::Application& application);
}
