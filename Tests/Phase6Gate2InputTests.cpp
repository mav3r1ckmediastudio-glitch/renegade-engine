#include "renegade/bridge/GameplayInputService.h"
#include "renegade/bridge/StudioProjectService.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
    namespace fs = std::filesystem;

    int failures = 0;

    void Check(const bool condition, const std::string& message)
    {
        if (!condition)
        {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    }

    fs::path TestRoot()
    {
        const auto stamp = std::chrono::high_resolution_clock::now()
            .time_since_epoch().count();
        return fs::temp_directory_path() /
            ("renegade-phase6-gate2-" + std::to_string(stamp));
    }

    const renegade::bridge::GameplayActionBinding& Binding(
        const renegade::bridge::GameplayInputMap& map,
        const renegade::bridge::GameplayAction action)
    {
        return map.bindings[static_cast<std::size_t>(action)];
    }
}

int main()
{
    using namespace renegade::bridge;

    const fs::path root = TestRoot();
    std::error_code ec;
    fs::create_directories(root / "Content" / "Data", ec);
    Check(!ec, "could not create test project root");

    GameplayInputMap map;
    bool created = false;
    std::string error;
    Check(EnsureGameplayInputMap(
            root.generic_u8string(), map, created, error),
        "default gameplay input map was not created: " + error);
    Check(created, "first ensure did not report map creation");
    const fs::path inputMapPath =
        root / "Content" / "Data" / "GameplayInput.renegade-input";
    Check(fs::is_regular_file(inputMapPath),
        "input-map file was not created in Content/Data");

    Check(Binding(map, GameplayAction::MoveForward).keyboard == "W",
        "move-forward default is not W");
    Check(Binding(map, GameplayAction::LookYaw).mouse == "MOUSE_X",
        "look-yaw default is not mouse X");
    Check(Binding(map, GameplayAction::Jump).gamepad == "BUTTON_2",
        "jump gamepad default was not retained from Gate 1");
    Check(Binding(map, GameplayAction::Interact).keyboard == "E",
        "S7 Interact default is not E");
    Check(Binding(map, GameplayAction::Pause).keyboard == "ESCAPE",
        "pause default is not Escape");
    Check(Binding(map, GameplayAction::Reset).keyboard == "F8",
        "reset default is not F8");

    Check(Binding(map, GameplayAction::Fire).mouse == "MOUSE_LEFT" &&
            Binding(map, GameplayAction::Reload).keyboard == "R",
        "fire/reload defaults were not assigned");
    Check(Binding(map, GameplayAction::Aim).mouse == "MOUSE_RIGHT", "aim default is not right mouse");
    Check(Binding(map, GameplayAction::ToggleEquipment).keyboard == "Q", "equipment default is not Q");
    Check(Binding(map, GameplayAction::CancelEquipment).keyboard == "C", "cancel default is not C");
    Check(Binding(map,GameplayAction::OffHandUse).mouse=="MOUSE_RIGHT",
        "off-hand default is not right mouse");
    Check(Binding(map, GameplayAction::AltFire).keyboard=="V", "alternate fire default");
    auto rebound = map;
    rebound.bindings[static_cast<std::size_t>(GameplayAction::AltFire)].keyboard="Z";
    rebound.bindings[static_cast<std::size_t>(GameplayAction::OffHandUse)].keyboard="B";
    rebound.bindings[static_cast<std::size_t>(GameplayAction::OffHandUse)].mouse="";
    rebound.bindings[static_cast<std::size_t>(GameplayAction::CancelEquipment)].keyboard = "X";
    rebound.bindings[static_cast<std::size_t>(GameplayAction::MoveForward)].keyboard = "I";
    rebound.bindings[static_cast<std::size_t>(GameplayAction::MoveBackward)].keyboard = "K";
    Check(WriteGameplayInputMap(root.generic_u8string(), rebound, error),
        "rebound input map did not persist: " + error);

    GameplayInputMap reopened;
    Check(ReadGameplayInputMap(root.generic_u8string(), reopened, error),
        "persisted input map did not reopen: " + error);
    Check(Binding(reopened, GameplayAction::AltFire).keyboard=="Z", "alternate fire rebind lost");
    Check(Binding(reopened, GameplayAction::MoveForward).keyboard == "I" &&
            Binding(reopened, GameplayAction::MoveBackward).keyboard == "K",
        "keyboard rebinds did not round-trip");

    Check(Binding(reopened, GameplayAction::CancelEquipment).keyboard == "X", "cancel binding did not round-trip");

    Check(Binding(reopened,GameplayAction::OffHandUse).keyboard=="B" &&
        Binding(reopened,GameplayAction::OffHandUse).mouse.empty(),"off-hand binding did not round-trip");
    Check(TryParseGameplayAction("off_hand_use",reopened.bindings.back().action) &&
        reopened.bindings.back().action==GameplayAction::OffHandUse,"stable off-hand action ID");
    created = true;
    GameplayInputMap ensured;
    Check(EnsureGameplayInputMap(
            root.generic_u8string(), ensured, created, error),
        "second ensure rejected a valid persisted input map: " + error);
    Check(!created, "second ensure rewrote an existing input map");
    Check(Binding(ensured, GameplayAction::MoveForward).keyboard == "I",
        "ensure replaced a creator-authored binding with defaults");

    auto invalid = reopened;
    invalid.bindings[static_cast<std::size_t>(GameplayAction::Jump)].keyboard =
        "CTRL+ALT+J";
    Check(!ValidateGameplayInputMap(invalid, error),
        "unsupported binding token was accepted");
    Check(!WriteGameplayInputMap(root.generic_u8string(), invalid, error),
        "invalid input map was written to disk");

    GameplayAction parsed{};
    Check(TryParseGameplayAction("pause", parsed) &&
            parsed == GameplayAction::Pause,
        "stable pause action ID did not parse");
    Check(std::string(GameplayActionId(GameplayAction::Reset)) == "reset",
        "stable reset action ID changed");
    Check(TryParseGameplayAction("interact", parsed) &&
            parsed == GameplayAction::Interact &&
            std::string(GameplayActionId(GameplayAction::Interact)) == "interact",
        "S7 stable Interact action ID did not round-trip");

    // Existing version-1 projects have no [action.interact] section. S7 must
    // adopt them without rewriting creator-authored bindings, supplying E only
    // as the appended Action's default.
    {
        std::ifstream source(inputMapPath, std::ios::binary);
        std::string legacyText{
            std::istreambuf_iterator<char>(source),
            std::istreambuf_iterator<char>()};
        const std::string interactHeader = "[action.interact]\n";
        const std::string pauseHeader = "[action.pause]\n";
        const auto first = legacyText.find(interactHeader);
        const auto next = legacyText.find(pauseHeader, first);
        Check(first != std::string::npos && next != std::string::npos,
            "persisted map did not contain the S7 Interact section");
        if (first != std::string::npos && next != std::string::npos)
            legacyText.erase(first, next - first);

        const auto fireStart = legacyText.find("[action.fire]\n");
        const auto settingsStart = legacyText.find("[settings]", fireStart);
        if (fireStart != std::string::npos && settingsStart != std::string::npos)
            legacyText.erase(fireStart, settingsStart - fireStart);
        const auto resetKey = legacyText.find("keyboard = F8", legacyText.find("[action.reset]"));
        if (resetKey != std::string::npos)
            legacyText.replace(resetKey, std::string("keyboard = F8").size(), "keyboard = R");
        const fs::path legacyPath = root / "legacy-v1.renegade-input";
        std::ofstream legacy(legacyPath, std::ios::binary | std::ios::trunc);
        legacy << legacyText;
        legacy.close();

        GameplayInputMap legacyMap;
        error.clear();
        Check(ReadGameplayInputMapFile(
                legacyPath.generic_u8string(), legacyMap, error),
            "pre-S7 version-1 input map did not migrate in memory: " + error);
        Check(Binding(legacyMap, GameplayAction::AltFire).keyboard=="V" &&
            Binding(legacyMap,GameplayAction::Aim).mouse=="MOUSE_RIGHT",
            "legacy input map lost aim or alt fire");
        Check(Binding(legacyMap, GameplayAction::Interact).keyboard == "E",
            "legacy input map did not receive the S7 E Interact default");
        Check(Binding(legacyMap, GameplayAction::Reset).keyboard == "F8" &&
                Binding(legacyMap, GameplayAction::Reload).keyboard == "R" &&
                Binding(legacyMap, GameplayAction::Fire).mouse == "MOUSE_LEFT",
            "old R reset map did not adopt fire/reload safely");
        Check(Binding(legacyMap, GameplayAction::MoveForward).keyboard == "I",
            "legacy migration disturbed an authored binding");
    }

    // A recent v1 document lacking Cancel and OffHandUse retains authored bindings.
    {
        std::ifstream source(inputMapPath, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(source),std::istreambuf_iterator<char>()};
        const auto begin=text.find("[action.cancel_equipment]");
        const auto end=text.find("[settings]",begin);
        Check(begin!=std::string::npos && end!=std::string::npos,"cancel section missing");
        if(begin!=std::string::npos && end!=std::string::npos)text.erase(begin,end-begin);
        const auto path=root/"pre-cancel.renegade-input";
        {std::ofstream out(path,std::ios::binary);out<<text;}
        GameplayInputMap migrated;
        Check(ReadGameplayInputMapFile(path.generic_u8string(),migrated,error),"pre-cancel migration failed");
        Check(Binding(migrated,GameplayAction::CancelEquipment).keyboard=="C" &&
            Binding(migrated,GameplayAction::MoveForward).keyboard=="I" &&
            Binding(migrated,GameplayAction::OffHandUse).mouse=="MOUSE_RIGHT","migration replaced authored controls");
        std::ifstream check(path,std::ios::binary);
        Check(std::string(std::istreambuf_iterator<char>(check),std::istreambuf_iterator<char>())==text,
            "in-memory migration rewrote authored document");
    }

    // Production Studio project creation/opening must govern the document and
    // register it through the accepted Always Include dependency contract.
    const fs::path parent = root / "projects";
    fs::create_directories(parent, ec);
    StudioProjectService studio;
    studio.Initialize((root / "editor-state.ini").generic_u8string());
    Check(studio.CreateStoryFlowProject(parent.generic_u8string(), "InputProject", false),
        "Studio project creation did not stage with Gate 2 input migration: " +
            studio.LastError());
    if (studio.HasPendingProject())
    {
        const auto& project = studio.PendingProject();
        constexpr const char* declaration =
            "data:Content/Data/GameplayInput.renegade-input";
        Check(std::find(
                project.alwaysInclude.begin(),
                project.alwaysInclude.end(),
                declaration) != project.alwaysInclude.end(),
            "Studio project did not register gameplay input as Always Include");
        Check(fs::is_regular_file(
                fs::u8path(project.rootPath) /
                fs::u8path(GameplayInputDocumentRelativePath)),
            "Studio project did not create the governed gameplay input document");
    }
    else
    {
        Check(false, "Studio project candidate was not staged");
    }

    fs::remove_all(root, ec);
    if (failures != 0)
    {
        std::cerr << failures << " Phase 6 Gate 2 test(s) failed.\n";
        return 1;
    }

    std::cout << "Phase 6 Gate 2 gameplay input persistence tests passed.\n";
    return 0;
}
