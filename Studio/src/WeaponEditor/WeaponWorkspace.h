#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include <utility>
#include "wiPlatform.h"
namespace wi { class Application; }
namespace renegade::studio::weapons {
void Choose(const std::filesystem::path& project, const std::filesystem::path& model = {}, bool useAsArms = false);
void Choose(const std::filesystem::path& project,const std::filesystem::path& model,bool useAsArms,bool assembled);
using PublishCharacterFit = std::function<bool(const std::filesystem::path& fittedScene,
    const std::string& equipmentId, bool melee, std::string& status)>;
std::vector<std::pair<int,std::string>> WorkspaceChoices(const std::filesystem::path& project);
void OpenWorkspaceChoice(const std::filesystem::path& project,int choice);
std::string AdoptStockPickup(const std::filesystem::path& project,const std::filesystem::path& stock,
    const std::filesystem::path& file, std::string& relative);
void ChooseCharacter(const std::filesystem::path& project, const std::filesystem::path& model, PublishCharacterFit publish);
struct PlayerWeaponRequest {
    std::string projectId, equipmentId, name;
};
bool TakePlayerWeaponRequest(PlayerWeaponRequest& request);
bool Run(wi::Application& application);
bool Wheel(HWND window, WPARAM buttons, LPARAM position);
void Close(wi::Application& application);
}
