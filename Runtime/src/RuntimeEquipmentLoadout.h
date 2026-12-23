#pragma once

#include <algorithm>
#include "RuntimePlayerViewAnimation.h"
#include "renegade/bridge/EquipmentAssetService.h"
#include "renegade/bridge/GameplayInputService.h"
#include "renegade/bridge/PlayerService.h"
#include "renegade/bridge/ProjectileAssetService.h"

namespace renegade::runtime
{
    struct RuntimeStormAnimationInput {bool chargeHeld=false, releasePressed=false;};
    // A placed Lightning AoE is fire-and-forget. Its arms recover automatically
    // while LMB remains held, without changing continuous beam/fireball casting.
    inline RuntimeStormAnimationInput ResolveStormOneShotAnimation(
        bool isNaturalStorm,bool alreadyCast,unsigned spellPhase,
        bool chargeHeld,bool releasePressed) noexcept {
        if(!isNaturalStorm || !alreadyCast)return {chargeHeld,releasePressed};
        return {false,spellPhase==1 || spellPhase==2};
    }

    // Runtime-owned resolved assets. Scene settings remain immutable authoring data.
    struct RuntimeEquipmentLoadout
    {
        bridge::EquipmentAssetDocument primary, offHand;
        bridge::EquipmentActionState actions;
        struct ProjectileRequest {
            bridge::StableId equipmentId;
            bridge::EquipmentAction action;
            bridge::ProjectileAssetDocument projectile;
            std::string launchSocketName;
            float releaseSeconds = 0;
            unsigned socketPolicy = 0;
            std::string secondSocketName;
            bridge::EquipmentFireMode fireMode = bridge::EquipmentFireMode::Projectile;
            float hitscanRangeMetres = 100.0f;
            float hitscanDamage = 10.0f;
            float channelDamagePerSecond = 20.0f;
            float stormRadiusMetres=2.5f,stormDurationSeconds=2.6f,stormStrikeDamage=21.f;
            unsigned stormStrikeCount=8;
        };
        struct ScheduledProjectile { ProjectileRequest request; wi::ecs::Entity animation; };
        std::vector<ScheduledProjectile> scheduledProjectiles;
        std::array<unsigned,12> projectileSequence{};
        // Call only after native animation/ammunition accepted the action.
        void ScheduleProjectile(ProjectileRequest request, wi::ecs::Entity animation) {
            const unsigned index=unsigned(request.action);
            if(request.socketPolicy==1 && projectileSequence[index]%2)
                request.launchSocketName=request.secondSocketName;
            ++projectileSequence[index];
            const bool both=request.socketPolicy==2;
            request.socketPolicy=0;
            if(both) {
                auto second=request;second.launchSocketName=request.secondSocketName;
                scheduledProjectiles.push_back({std::move(second),animation});
            }
            scheduledProjectiles.push_back({std::move(request),animation});
        }
        std::vector<ProjectileRequest> ReleaseProjectiles(wi::ecs::Entity animation,float time,bool cancelled) {
            std::vector<ProjectileRequest> result;
            for(auto it=scheduledProjectiles.begin();it!=scheduledProjectiles.end();) {
                if(cancelled || it->animation!=animation)it=scheduledProjectiles.erase(it);
                else if(std::isfinite(time) && time+0.000001f>=it->request.releaseSeconds) {
                    result.push_back(std::move(it->request));it=scheduledProjectiles.erase(it);
                } else ++it;
            }
            return result;
        }
        std::vector<ProjectileRequest> resolvedProjectiles, pendingProjectiles;
        // Both shots use the firearm's Attack state. AlternateUse on the
        // animation side remains AimIn, so aiming never launches a shot.
        bool pendingAltFire = false;
        bool WantsAlternateShot(const bridge::GameplayInputFrame& input) const noexcept {
            return input.altFirePressed && authored && ready &&
                std::any_of(primary.equipment.actions.begin(),primary.equipment.actions.end(),[](const auto& action){
                    return action.action==bridge::EquipmentAction::PrimaryUse && action.animationAction=="Attack" &&
                        !action.activeWhileHeld && !action.holdUntilRelease;
                }) &&
                std::any_of(resolvedProjectiles.begin(), resolvedProjectiles.end(), [](const auto& shot) {
                    return shot.action == bridge::EquipmentAction::AlternateUse &&
                        (shot.fireMode == bridge::EquipmentFireMode::Projectile ||
                         shot.fireMode == bridge::EquipmentFireMode::Hitscan);
                });
        }
        std::vector<ProjectileRequest> TakeProjectileRequests() {
            std::vector<ProjectileRequest> result;
            result.swap(pendingProjectiles);
            return result;
        }
        RuntimeReloadStageRequest reloadStageRequest;
        bool stagedReloadDispatched = false;
        void AfterNativePresentation(const RuntimePlayerViewAnimationState& native) {
            if(reloadStageRequest.dispatch && !native.reloadStageAccepted) {
                actions.Abort(primary.equipment.assetId,bridge::EquipmentHand::Primary);
                stagedReloadDispatched=false;
            }
            if(native.reloadStageCompleted && stagedReloadDispatched) {
                actions.CompleteActive(primary.equipment.assetId,bridge::EquipmentHand::Primary);
                stagedReloadDispatched=false;
            }
            if(native.shotAccepted)actions.ClearStageProgress(primary.equipment.assetId,bridge::EquipmentHand::Primary);
        }
        bool dispatched = false;
        bool chargePresentation = false, releasePresentation = false;
        float projectileChargeSeconds = 0;
        float ChargeLimit() const {
            float limit=0;
            for(const auto& r:resolvedProjectiles)
                if(r.action==bridge::EquipmentAction::Release)limit=std::max(limit,r.projectile.fullChargeSeconds);
            return limit;
        }
        bool offHandBlockPresentation = false;
        struct QueuedStrike {
            bool pending=false, released=false;
            unsigned direction=0;
            float seconds=0, age=0, gestureX=0, gestureY=0;
            std::string item;
        } queuedStrike;
        bool chainedChargeStarted=false, chainedReleasedCharge=false, chainInputWindow=false;
        unsigned chainedDirection=0, chainedCount=0;
        float chainedSeconds=0;
        bool authored = false;
        bool ready = false;
        std::string error;

        bool Load(const std::string& root, const bridge::StableId& project,
            const bridge::PlayerControllerSettings& settings)
        {
            *this = {};
            authored = !settings.primaryEquipmentAssetId.empty() ||
                !settings.offHandEquipmentAssetId.empty();
            if (!authored) { ready = true; return true; }
            if (!bridge::ValidateStartingEquipment(root, project,
                    settings.primaryEquipmentAssetId, settings.offHandEquipmentAssetId, error))
                return false;
            bridge::EquipmentAssetDocument p, o;
            if (!settings.primaryEquipmentAssetId.empty() &&
                !bridge::LoadEquipmentAsset(root, project, settings.primaryEquipmentAssetId, p, error))
                return false;
            if (!settings.offHandEquipmentAssetId.empty() &&
                !bridge::LoadEquipmentAsset(root, project, settings.offHandEquipmentAssetId, o, error))
                return false;
            std::vector<ProjectileRequest> resolved;
            // Resolve once per loadout, never read project files in the fire loop.
            for (const auto& binding : p.equipment.projectiles) {
                bridge::ProjectileAssetDocument projectile;
                if (binding.fireMode == bridge::EquipmentFireMode::Projectile &&
                    !bridge::LoadProjectileAsset(root, project, binding.projectileAssetId, projectile, error))
                    return false;
                resolved.push_back({p.equipment.assetId, binding.action, std::move(projectile),binding.launchSocketName,binding.releaseSeconds,
                    binding.socketPolicy,binding.secondSocketName,binding.fireMode,binding.hitscanRangeMetres,binding.hitscanDamage,binding.channelDamagePerSecond,binding.stormRadiusMetres,binding.stormDurationSeconds,
                    binding.stormStrikeDamage,binding.stormStrikeCount});
            }
            primary = std::move(p);
            offHand = std::move(o);
            resolvedProjectiles = std::move(resolved);
            scheduledProjectiles.clear();projectileSequence={};pendingAltFire=false;
            ready = true;
            return true;
        }

        bridge::StableId Presentation(const bridge::StableId& legacy) const
        {
            if (!authored) return legacy;
            return ready ? primary.equipment.presentationAssetId : bridge::StableId{};
        }

        bool Allows(bridge::EquipmentAction action, const char* semantic) const
        {
            if (!authored) return true; // Accepted legacy assemblies retain their path.
            if (!ready || primary.equipment.assetId.empty()) return false;
            for (const auto& definition : primary.equipment.actions)
            {
                if (definition.action != action) continue;
                // This adapter admits the immediate paired-animation subset.
                // Staged/held actions require the subsequent action-state adapter.
                return definition.animationAction == semantic &&
                    definition.prepareSeconds == 0 && definition.windupSeconds == 0 &&
                    definition.recoverySeconds == 0 && !definition.holdUntilRelease && !definition.activeWhileHeld && definition.stages.empty();
            }
            return false;
        }

        bool HasChargeRelease() const
        {
            const bridge::EquipmentActionDefinition* charge = nullptr;
            const bridge::EquipmentActionDefinition* release = nullptr;
            for (const auto& action : primary.equipment.actions) {
                if (action.action == bridge::EquipmentAction::PrimaryUse) return false;
                if (action.action == bridge::EquipmentAction::Charge) charge = &action;
                if (action.action == bridge::EquipmentAction::Release) release = &action;
            }
            return charge && release && charge->animationAction == "Charge" &&
                charge->holdUntilRelease && !charge->activeWhileHeld && !release->activeWhileHeld && release->animationAction == "Release" &&
                release->prepareSeconds == 0 && release->windupSeconds == 0 &&
                !release->holdUntilRelease;
        }

        bool channelActive=false;
        const ProjectileRequest* StormBinding() const {
            for(const auto& r:resolvedProjectiles)
                if(r.fireMode==bridge::EquipmentFireMode::Storm && r.action==bridge::EquipmentAction::Cast)return &r;
            return nullptr;
        }
        // Basic hand-thrown explosives fire once per physical click. The full
        // throw clip owns the release marker; this reference is not a cookable
        // fuse or hold-to-charge spell. Other magic and firearms are unaffected.
        const ProjectileRequest* ClickThrowBinding() const {
            if(primary.equipment.name!="Thrown Grenade P3 Playground")return nullptr;
            for(const auto& p:resolvedProjectiles)
                if(p.action==bridge::EquipmentAction::Release &&
                   p.fireMode==bridge::EquipmentFireMode::Projectile &&
                   p.projectile.grenade.enabled)
                    return &p;
            return nullptr;
        }
        bridge::GameplayInputFrame RouteClickThrow(bridge::GameplayInputFrame input,
            bool equipped,bool nativeBusy,float dt) {
            auto output=input;
            output.firePressed=output.reloadPressed=output.toggleEquipmentPressed=false;
            pendingProjectiles.clear();
            chargePresentation=false;
            releasePresentation=false;
            if(!ready || !std::isfinite(dt) || dt<=0)return output;
            if(input.cancelEquipmentPressed || !equipped)return output;
            if(input.firePressed && !nativeBusy) {
                if(const auto* grenade=ClickThrowBinding()) {
                    pendingProjectiles.push_back(*grenade);
                    releasePresentation=true;
                }
            }
            return output;
        }
        const ProjectileRequest* ChannelBinding() const {
            for(const auto& r:resolvedProjectiles)
                if(r.fireMode==bridge::EquipmentFireMode::Channel && r.action==bridge::EquipmentAction::Cast)return &r;
            return nullptr;
        }
        bridge::GameplayInputFrame RouteChannel(bridge::GameplayInputFrame input,bool equipped,bool nativeBusy,float dt) {
            auto output=input;
            output.firePressed=output.reloadPressed=output.toggleEquipmentPressed=false;
            pendingProjectiles.clear();releasePresentation=false;
            if(!ready || !std::isfinite(dt) || dt<=0)return output;
            bool wasHeld=false;
            for(const auto& c:actions.Channels())
                if(c.itemId==primary.equipment.assetId && c.definition.action==bridge::EquipmentAction::Cast &&
                    c.phase!=bridge::EquipmentActionPhase::Ready && c.phase!=bridge::EquipmentActionPhase::Recovery)
                    wasHeld=true;
            if(!equipped || input.cancelEquipmentPressed || input.toggleEquipmentPressed) {
                actions.Abort(primary.equipment.assetId,bridge::EquipmentHand::Primary);
                chargePresentation=channelActive=false;
                output.toggleEquipmentPressed=input.toggleEquipmentPressed;
                output.cancelEquipmentPressed=input.cancelEquipmentPressed || input.toggleEquipmentPressed;
                actions.TakeEvents();return output;
            }
            if(input.firePressed && !nativeBusy && !(actions.ReservedHands()&1))
                actions.Begin(primary.equipment,bridge::EquipmentAction::Cast,bridge::EquipmentHand::Primary);
            if(!input.fireDown)actions.Release(primary.equipment.assetId,bridge::EquipmentHand::Primary);
            actions.Update(dt);
            chargePresentation=channelActive=false;
            for(const auto& c:actions.Channels())
                if(c.itemId==primary.equipment.assetId && c.definition.action==bridge::EquipmentAction::Cast) {
                    chargePresentation=c.phase==bridge::EquipmentActionPhase::Prepare ||
                        c.phase==bridge::EquipmentActionPhase::Windup || c.phase==bridge::EquipmentActionPhase::Active;
                    channelActive=c.phase==bridge::EquipmentActionPhase::Active && !c.released && input.fireDown;
                }
            // Release ends gameplay immediately; the existing native Release pair is the cast end.
            releasePresentation=wasHeld && !input.fireDown;
            if(!input.fireDown){channelActive=chargePresentation=false;}
            actions.TakeEvents();
            return output;
        }

        void RefreshChargePresentation()
        {
            chargePresentation = false;
            for (const auto& channel : actions.Channels())
                if (channel.ownerHand == bridge::EquipmentHand::Primary &&
                    channel.definition.action == bridge::EquipmentAction::Charge &&
                    channel.phase != bridge::EquipmentActionPhase::Ready &&
                    channel.phase != bridge::EquipmentActionPhase::Active &&
                    channel.phase != bridge::EquipmentActionPhase::Recovery)
                    chargePresentation = true;
        }

        void RefreshOffHandBlockPresentation()
        {
            offHandBlockPresentation = false;
            for(const auto& channel:actions.Channels())
                if(channel.ownerHand==bridge::EquipmentHand::OffHand &&
                    channel.definition.action==bridge::EquipmentAction::Block &&
                    channel.phase==bridge::EquipmentActionPhase::Active)
                    offHandBlockPresentation=true;
        }

        bridge::GameplayInputFrame RouteStaged(bridge::GameplayInputFrame input,
            bool equipped, bool nativeBusy, float dt, bool currentAim = false, bool chargePairsAvailable = false, bool offHandBlockAvailable = false, bool directionalMelee = false, bool chainWindow = false, unsigned direction = 0, float fullChargeSeconds = 1, float queuedReleaseSeconds = 0.75f, bool reloadAllowed = true)
        {
            if(ChannelBinding() || StormBinding())return RouteChannel(input,equipped,nativeBusy,dt);
            if(ClickThrowBinding())return RouteClickThrow(input,equipped,nativeBusy,dt);
            pendingProjectiles.clear();
            reloadStageRequest={};
            releasePresentation = false;
            chainedChargeStarted = false;
            RefreshChargePresentation();
            RefreshOffHandBlockPresentation();
            if (!authored) return input;
            auto output = Route(input, equipped);
            output.firePressed = output.altFirePressed = output.reloadPressed = output.toggleEquipmentPressed = false;
            if (!ready || !std::isfinite(dt) || dt <= 0) return output;
            bool releaseOwned=false, recoveryOwned=false;
            for(const auto& c:actions.Channels())
                if(c.ownerHand==bridge::EquipmentHand::Primary && c.definition.action==bridge::EquipmentAction::Release &&
                   c.phase!=bridge::EquipmentActionPhase::Ready) {
                    releaseOwned=true;
                    recoveryOwned=c.phase==bridge::EquipmentActionPhase::Recovery || (dispatched && !nativeBusy);
                }
            chainInputWindow=directionalMelee && releaseOwned && (chainWindow || recoveryOwned);
            const bool chainsAvailable=directionalMelee && chargePairsAvailable && HasChargeRelease() && equipped;
            if(!chainsAvailable || (queuedStrike.pending && queuedStrike.item!=primary.equipment.assetId) ||
               input.cancelEquipmentPressed || input.reloadPressed || input.toggleEquipmentPressed)
                {queuedStrike={};chainedReleasedCharge=false;}
            if(chainsAvailable && releaseOwned && (chainWindow || recoveryOwned) &&
               input.firePressed && !queuedStrike.pending && !input.cancelEquipmentPressed &&
               !input.reloadPressed && !input.toggleEquipmentPressed) {
                queuedStrike={};queuedStrike.pending=true;
                queuedStrike.direction=std::min(direction,3u);queuedStrike.item=primary.equipment.assetId;
            }
            if(queuedStrike.pending) {
                if(!queuedStrike.released) {
                    queuedStrike.seconds=std::min(queuedStrike.seconds+dt,fullChargeSeconds);
                    if(std::isfinite(input.player.lookYaw)&&std::isfinite(input.player.lookPitch)) {
                        queuedStrike.gestureX+=input.player.lookYaw;
                        queuedStrike.gestureY+=input.player.lookPitch;
                        if(std::max(std::abs(queuedStrike.gestureX),std::abs(queuedStrike.gestureY))>=0.025f) {
                            queuedStrike.direction=std::abs(queuedStrike.gestureX)>=std::abs(queuedStrike.gestureY)?
                                (queuedStrike.gestureX<0?0:1):(queuedStrike.gestureY>0?2:3);
                            queuedStrike.gestureX=queuedStrike.gestureY=0;
                        }
                    }
                    queuedStrike.released=!input.fireDown;
                }
                if(queuedStrike.released) {
                    queuedStrike.age+=dt;
                    if(queuedStrike.age>queuedReleaseSeconds)queuedStrike={};
                }
            }
            if (dispatched && !nativeBusy) {
                actions.CompleteActive(primary.equipment.assetId, bridge::EquipmentHand::Primary);
                dispatched = false;
            }
            // Consume a press only when both gameplay and native presentation are free.
            // Existing native animation retains ammo, jump and paired completion rules.
            if (input.cancelEquipmentPressed) {
                const bool cancelled=actions.Cancel(primary.equipment.assetId, bridge::EquipmentHand::Primary);
                if(cancelled && stagedReloadDispatched) {
                    reloadStageRequest.cancel=true;stagedReloadDispatched=false;
                }
                actions.Cancel(offHand.equipment.assetId, bridge::EquipmentHand::OffHand);
                if(cancelled)projectileChargeSeconds=0;
            }
            // Enable held block only for a loaded, compatible independent-hand presentation.
            if(offHandBlockAvailable && !input.cancelEquipmentPressed && input.offHandUsePressed &&
                !(actions.ReservedHands()&2) && !offHand.equipment.assetId.empty()) {
                for(const auto& definition:offHand.equipment.actions)
                    if(definition.action==bridge::EquipmentAction::Block &&
                        definition.animationAction=="Block" && definition.activeWhileHeld)
                        actions.Begin(offHand.equipment,bridge::EquipmentAction::Block,bridge::EquipmentHand::OffHand);
            }
            if(!input.offHandUseDown) actions.Release(offHand.equipment.assetId,bridge::EquipmentHand::OffHand);
            if (!input.cancelEquipmentPressed && !nativeBusy && !(actions.ReservedHands() & 1)) {
                const auto begin = [&](bridge::EquipmentAction action, const char* semantic) {
                    auto item = primary.equipment;
                    for (const auto& definition : item.actions)
                        if (definition.action == action && definition.animationAction == semantic && !definition.activeWhileHeld &&
                            (!definition.holdUntilRelease || action == bridge::EquipmentAction::PrimaryUse || action == bridge::EquipmentAction::Charge))
                            return actions.Begin(item, action, bridge::EquipmentHand::Primary);
                    return false;
                };
                if (input.toggleEquipmentPressed)
                    begin(equipped ? bridge::EquipmentAction::Unequip : bridge::EquipmentAction::Equip,
                        equipped ? "Unequip" : "Equip");
                else if (equipped && input.reloadPressed && reloadAllowed)
                    begin(bridge::EquipmentAction::Reload, "Reload");
                else if (equipped && (input.firePressed || queuedStrike.pending || WantsAlternateShot(input))) {
                    if (chargePairsAvailable && HasChargeRelease()) {
                        if(begin(bridge::EquipmentAction::Charge, "Charge")) {
                            projectileChargeSeconds=0;
                            chainedReleasedCharge=queuedStrike.pending && queuedStrike.released;
                            if(queuedStrike.pending) {
                            chainedChargeStarted=true;chainedDirection=queuedStrike.direction;
                            chainedSeconds=queuedStrike.seconds;++chainedCount;queuedStrike={};
                            }
                        }
                    }
                    else if (begin(bridge::EquipmentAction::PrimaryUse, "Attack")) {
                        // Latch only on acceptance, never from a later press during windup.
                        pendingAltFire = WantsAlternateShot(input);
                    }
                }
            }
            if (!input.fireDown) actions.Release(primary.equipment.assetId, bridge::EquipmentHand::Primary);
            if (actions.ReservedHands() & 1) output.aimDown = currentAim;
            if(offHandBlockAvailable && !offHand.equipment.assetId.empty()) output.aimDown=false;
            // A jump/aim pair that began during preparation must finish before dispatch.
            actions.Update(dt, true, nativeBusy && !dispatched ? 1 : 0);
            auto events = actions.TakeEvents();
            for (const auto& event : events)
                if (event.ownerHand == bridge::EquipmentHand::Primary &&
                    event.phase == bridge::EquipmentActionPhase::Active &&
                    event.action == bridge::EquipmentAction::Charge)
                    actions.RetargetActive(primary.equipment, bridge::EquipmentAction::Release, bridge::EquipmentHand::Primary);
            auto releaseEvents = actions.TakeEvents();
            events.insert(events.end(), releaseEvents.begin(), releaseEvents.end());
            for (const auto& event : events) {
                if (event.ownerHand != bridge::EquipmentHand::Primary ||
                    event.phase != bridge::EquipmentActionPhase::Active || event.stageCompleted) continue;
                if (event.action == bridge::EquipmentAction::Charge) continue;
                const auto definition=std::find_if(primary.equipment.actions.begin(),primary.equipment.actions.end(),
                    [&](const auto& a){return a.action==event.action;});
                if(definition!=primary.equipment.actions.end() && !definition->stages.empty()) {
                    const bool stillActive=std::any_of(actions.Channels().begin(),actions.Channels().end(),[&](const auto& c){
                        return c.itemId==event.itemId && c.ownerHand==event.ownerHand && c.phase==bridge::EquipmentActionPhase::Active && c.stageIndex==event.stageIndex;});
                    if(!stillActive)continue;
                    const auto& stage=definition->stages[event.stageIndex];
                    reloadStageRequest.dispatch=true;reloadStageRequest.refillAmmo=stage.refillAmmo;reloadStageRequest.seconds=stage.activeSeconds;
                    reloadStageRequest.action=stage.animationAction=="ReloadPartial"?PlayerViewAction::ReloadPartial:PlayerViewAction::Reload;
                    stagedReloadDispatched=true;
                    continue;
                }
                const bool alternate = event.action == bridge::EquipmentAction::PrimaryUse && pendingAltFire;
                const auto bindingAction = alternate ? bridge::EquipmentAction::AlternateUse : event.action;
                for (const auto& request : resolvedProjectiles)
                    if (request.action == bindingAction)
                    {
                        auto snapshot=request;
                        if(event.action==bridge::EquipmentAction::Release && snapshot.projectile.fullChargeSeconds>0) {
                            snapshot.projectile.burning=bridge::ProjectileChargedBurning(snapshot.projectile,projectileChargeSeconds);
                            snapshot.projectile.minimumChargeBurning={};
                            snapshot.projectile.damage=bridge::ProjectileChargedDamage(snapshot.projectile,projectileChargeSeconds);
                            snapshot.projectile.fullChargeSeconds=0;snapshot.projectile.minimumChargeDamage=0;
                        }
                        pendingProjectiles.push_back(std::move(snapshot));
                    }
                dispatched = true;
                releasePresentation = event.action == bridge::EquipmentAction::Release;
                output.firePressed = event.action == bridge::EquipmentAction::PrimaryUse;
                output.altFirePressed = alternate;
                output.reloadPressed = event.action == bridge::EquipmentAction::Reload;
                output.toggleEquipmentPressed = event.action == bridge::EquipmentAction::Equip ||
                    event.action == bridge::EquipmentAction::Unequip;
            }
            RefreshChargePresentation();
            if(chargePresentation && input.fireDown && !input.cancelEquipmentPressed)
                projectileChargeSeconds=std::min(ChargeLimit(),projectileChargeSeconds+dt);
            else if(!chargePresentation)projectileChargeSeconds=0;
            RefreshOffHandBlockPresentation();
            return output;
        }

        bridge::GameplayInputFrame Route(bridge::GameplayInputFrame input, bool equipped) const
        {
            input.firePressed &= Allows(bridge::EquipmentAction::PrimaryUse, "Attack");
            input.reloadPressed &= Allows(bridge::EquipmentAction::Reload, "Reload");
            input.aimDown &= Allows(bridge::EquipmentAction::AlternateUse, "AimIn");
            input.toggleEquipmentPressed &= equipped
                ? Allows(bridge::EquipmentAction::Unequip, "Unequip")
                : Allows(bridge::EquipmentAction::Equip, "Equip");
            return input;
        }
    };
}
