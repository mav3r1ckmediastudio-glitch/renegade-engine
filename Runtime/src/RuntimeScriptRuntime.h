#include "renegade/bridge/WorldLocationService.h"
#include "renegade/bridge/WorldNavigationService.h"
#pragma once
#include "renegade/bridge/HurtFeedbackService.h"

#include "renegade/bridge/ScriptDocumentService.h"
#include "renegade/bridge/GameplayInputService.h"
#include "renegade/bridge/FlightVehicleService.h"
#include "renegade/bridge/GameplayEventService.h"
#include "renegade/bridge/InventoryGameplayGateway.h"
#include "RuntimeDialogueScriptApi.h"
#include "renegade/bridge/PlayerWeaponAmmo.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <WickedEngine.h>

namespace renegade::runtime
{
    struct RuntimeScriptDiagnostic
    {
        bridge::StableId scriptInstanceId;
        bridge::StableId ownerEntityId;
        std::string sourcePath;
        std::string callback;
        std::string message;
        bool disabledInstance = false;
    };

    // S3 Runtime owner for creator Lua.
    //
    // This class owns one dedicated lua_State for the Runtime process. It does
    // not borrow Wicked's broad global Lua VM. Each ScriptInstanceId receives
    // its own environment, lifecycle table, context table and module cache even
    // when many instances share one governed sourceId.
    class RuntimeScriptRuntime final
    {
    public:
        static constexpr std::uint32_t ApiVersion = 1;
        static constexpr std::size_t DefaultMemoryBudgetBytes = 64u * 1024u * 1024u;
        static constexpr std::size_t DefaultCallbackInstructionBudget = 500000u;

        RuntimeScriptRuntime();
        ~RuntimeScriptRuntime();
        RuntimeScriptRuntime(const RuntimeScriptRuntime&) = delete;
        RuntimeScriptRuntime& operator=(const RuntimeScriptRuntime&) = delete;

        [[nodiscard]] bool Initialize(std::string& error);

        // Start from an already validated S2 document. Per-instance Lua/source
        // failures are isolated into diagnostics and do not fail this call;
        // document/runtime initialization failures do.
        [[nodiscard]] bool StartScene(
            const bridge::ScriptDocument& document,
            wi::scene::Scene& scene,
            std::string projectRoot,
            std::string& error);

        // Runtime convenience seam. If a Scene has no adjacent .rscripts file,
        // the Scene simply starts with zero creator scripts. If a companion
        // exists, its owning Scene ID is resolved from <scene>.rmeta before the
        // S2 document is accepted.
        [[nodiscard]] bool StartSceneFromCompanion(
            const std::string& scenePath,
            const bridge::StableId& expectedProjectId,
            wi::scene::Scene& scene,
            std::string projectRoot,
            std::string& error);

        // Bind the live gameplay state owned by RuntimeApplication. Creator
        // scripts read this state through governed player/input namespaces;
        // they never poll Wicked's global input or receive raw ECS handles.
        bridge::WorldNavigationService& Navigation();
        bridge::HurtFeedbackService& HurtFeedback();
        void SetHurtFeedbackApi(std::function<bool(float,std::optional<float>,std::string&)>,std::function<void()>);
        bridge::WorldLocationService& Locations();
        void ResolveNavigationEntities();

        void SetGameplayState(
            const bridge::RuntimePlayerState* player,
            const bridge::GameplayInputFrame* input) noexcept;

        void SetScriptedFlightFrame(const bridge::ScriptedFlightFrame& frame) noexcept;

        // Optional, host-authorised inventory access per script instance.
        // Must be configured before StartScene; no provider means no Lua
        // inventory namespace and no inventory subsystem construction.
        void SetInventoryGatewayProvider(std::function<
            bridge::InventoryGameplayGateway*(
                const bridge::StableId& scriptInstanceId,
                const bridge::StableId& ownerEntityId)> provider);

        // Configure before StartScene. Empty callbacks omit renegade.dialogue.
        // The host owns the same conversation/memory used by normal NPC input.
        void SetDialogueApi(RuntimeDialogueScriptApi api);
        void SetWorldMapApi(std::function<bool(bool,std::string&)> set,std::function<bool()> get);
        // Host callback reads the same active weapon used by native HUD bindings.
        void SetWeaponAmmoProvider(std::function<bridge::PlayerWeaponAmmo()> provider);

        // Engine/runtime producers publish through the same bounded FIFO that
        // governed creator scripts consume in Update(). This is the single
        // public/cross-system GameplayEventService boundary.
        [[nodiscard]] bool EnqueueGameplayEvent(
            bridge::GameplayEvent event,
            std::string& error);
        // Read-only observer at the governed, accepted event consumer. It is
        // invoked once per event before creator on_event callbacks, never on
        // a rejected producer event. No second gameplay event queue.
        [[nodiscard]] std::vector<bridge::StableId> EntityOwnersForSource(const std::string& path) const;
        void SetGameplayEventObserver(
            std::function<void(const bridge::GameplayEvent&)> observer);

        void Update(float dt) noexcept;
        void SetGroundImpact(std::function<void(XMFLOAT3,float,bool)> present);
        void SetAmmoPickup(std::function<bool(int)> grant);
        void SetPlayerHealthChange(std::function<bool(float)> change);
        float CameraShakeStrength() const noexcept;
        void Pause() noexcept;
        void Resume() noexcept;
        void ResetScene() noexcept;
        void StopScene() noexcept;

        // Explicit process-exit seam. RuntimeApplication calls this before
        // Wicked shutdown so creator Lua never survives the engine subsystems
        // it may eventually reference through renegade.*.
        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept;
        [[nodiscard]] bool IsRunning() const noexcept;
        [[nodiscard]] bool IsPaused() const noexcept;
        [[nodiscard]] std::uint64_t Generation() const noexcept;
        [[nodiscard]] std::size_t ActiveInstanceCount() const noexcept;
        [[nodiscard]] std::size_t DisabledInstanceCount() const noexcept;
        [[nodiscard]] std::size_t PendingEventCount() const noexcept;
        [[nodiscard]] std::size_t DroppedEventCount() const noexcept;
        [[nodiscard]] std::uint64_t DispatchedEventCount() const noexcept;
        [[nodiscard]] std::uint64_t EventDeliveryAttemptCount() const noexcept;
        [[nodiscard]] std::uint64_t LastEventSequence() const noexcept;
        [[nodiscard]] std::string LastEventName() const;
        [[nodiscard]] std::string LastEventTarget() const;
        [[nodiscard]] std::string CurrentPrompt() const;
        [[nodiscard]] const std::vector<RuntimeScriptDiagnostic>&
            Diagnostics() const noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
