// Included in the weapon preview. All edits go through the ordinary workspace controls.
    enum class WeaponStep { Kind, Source, Hands, Grip, Support, Barrel, Mount, Fit, Mapping, Actions, PreviewClip, Cues, Playback, Save, Publish };
    ScreenControlTour weaponGuide;
    std::vector<WeaponStep> weaponSteps;
    wi::gui::Button wizardButton;
    bool guideSaved = false;
    bool guideMelee = false;

    void acknowledgeWeaponSave(WeaponStep step) {
        if (!weaponGuide.Active() || weaponStep() != step) return;
        guideSaved = true;
        if (weaponGuide.Last()) weaponGuide.Stop();
    }

    void startWeaponGuide() {
        std::vector<ScreenControlTour::Step> pages;
        weaponSteps.clear();
        guideMelee = melee;
        guideSaved = false;
        auto add = [&](WeaponStep id, const char* title, const char* instruction, const char* detail) {
            weaponSteps.push_back(id);
            pages.push_back({nullptr, nullptr, title, instruction, detail});
        };
        if(!character && (hand || assembled) && (model.empty() || assembled || !setupPath.empty()))
            add(WeaponStep::Kind,"Choose the weapon type","Choose Firearm or Melee.",
                "Keep the current type if it is already correct.");
        if(!assembled && (character || model.empty()))
            add(WeaponStep::Source,character?"Choose a library weapon":"Choose your model",
                character?"Select a weapon from this project.":"Open an FBX, GLB, glTF, OBJ or library asset.",
                "Choose Next when you can see the model.");
        if(!character && !hand && !assembled){
            add(WeaponStep::Hands,"Choose the hands","Pick hands for your model to continue fitting.",
                "For markers only, exit the guide and save a draft.");
        }else{
            if (!assembled) {
                add(WeaponStep::Grip,"Place the main grip","Click where the right hand holds the weapon.",
                    "Right-drag to orbit. Next keeps an existing grip.");
                if (!melee || twoHandMelee)
                    add(WeaponStep::Support,"Support hand (optional)","Click where the left hand should rest.",
                        "For a one-handed weapon, choose Next.");
            }
            if(!melee)
                add(WeaponStep::Barrel,"Place the firepoint (PSP)","Click the tip of the barrel. Green marks the firepoint.",
                    "Next keeps the current point or camera launch.");
            if (hand && !assembled) {
                if(starterFit.is_null())add(WeaponStep::Mount,"Attach the weapon","Click Fit to hands to use your grip markers.",
                    "You can adjust the position in the next step.");
                add(WeaponStep::Fit,"Check the fit","Drag the arrows to adjust the grip if needed.",
                    "W moves, E rotates, R scales and F frames.");
            }
            if (mapClips && (!melee || assembled))
                add(WeaponStep::Mapping,"Check animations","Choose the action above and its clip below.",
                    "Match Idle and Attack. Check Reload if available.");
            if (!character && (!assembled || !melee))
                add(WeaponStep::Actions,melee?"Check the attack":"Set up your shot",
                    melee?"Choose different idle and attack clips.":"Choose a flash, firing sound and projectile.",
                    melee?"Preview the swing and check its reach.":"Use Test shot to try them together. Next keeps edits.");
            if(character){
                add(WeaponStep::PreviewClip,"Choose an animation","Select a clip and use Play to preview it.",
                    "Use the frame buttons to inspect poses.");
                add(WeaponStep::Playback,"Choose a frame","Scrub the timeline or type a time in seconds.",
                    "Stop at the frame where the NPC acts.");
                add(WeaponStep::Cues,"Set the NPC action cue","Open Action cues at the selected frame.",
                    "Choose the event the character should perform.");
                add(WeaponStep::Save,"Save the fitted character","Open Save and choose a setup or prefab.",
                    "The character uses the player's library weapon.");
            }else{
                add(WeaponStep::Publish,"Play with this weapon",
                    linkedItem.empty()?"Name the weapon and click Equip & test.":"Click Equip & test to start with this weapon.",
                    "Save your level after testing to keep the choice.");
            }
        }
        weaponGuide.Start(std::move(pages));
        enterWeaponStep();
    }

    WeaponStep weaponStep() const { return weaponSteps[weaponGuide.Index()]; }

    void enterWeaponStep() {
        if(placingPoint)finishPlacement(false);
        if(weaponStep()!=WeaponStep::Actions){
            if(firingOpen)clearShotObjects();
            firingOpen=meleeOpen=flashPanel=casingPanel=surfaceOpen=false;
        }
        switch (weaponStep()) {
        case WeaponStep::Grip:
            armMarker(0);
            break;
        case WeaponStep::Support:
            armMarker(1);
            break;
        case WeaponStep::Barrel:
            if (!editing) setMode(true);
            if (spawnPoints.empty()) armMarker(2);
            else selectSpawn(0);
            break;
        case WeaponStep::Mount:
            selectSpawn(-1);
            break;
        case WeaponStep::Fit:
            if(editing){selectSpawn(-1);mount();}
            pauseForFit();
            selectWeapon(true);
            frameWeapon();
            break;
        case WeaponStep::Mapping:
            if (editing) setMode(false);
            selectWeapon(false);
            surfaceOpen = false;
            break;
        case WeaponStep::Actions:
            if (editing && assembled) setMode(false);
            if (melee) {
                selectWeapon(false);
                surfaceOpen = false;
                meleeOpen = true;
                refreshMeleeClips();
            } else {
                if(!firingOpen)openFiring();
                if(firingOpen)changeFirePage(FirePage::Primary);
            }
            break;
        case WeaponStep::PreviewClip:
            if (editing && assembled) setMode(false);
            break;
        default: break;
        }
    }

    bool weaponStepReady() const {
        switch (weaponStep()) {
        case WeaponStep::Source: return !model.empty() && (!character || !characterEquipmentId.empty());
        case WeaponStep::Grip: return points[0].has_value();
        case WeaponStep::Mount: return instance && !editing;
        case WeaponStep::Mapping: return assembledActions.contains("Idle") && assembledActions.contains("Attack");
        case WeaponStep::Actions:
            if(melee)return !restClip.empty() && !attackClip.empty() && restClip!=attackClip;
            if(placingPoint || newProjectile || (!originalFiring && firingDraft.is_null()))return false;
            for(bool alt:{false,true}){
                if(alt && !altEnabled())continue;
                auto shot=bindingFor(alt);
                if(shot.fireMode==bridge::EquipmentFireMode::Projectile && shot.projectileAssetId.empty())return false;
            }
            return true;
        case WeaponStep::Save: return guideSaved;
        default: return true;
        }
    }

    ScreenControlTour::Surface weaponGuideSurface() const {
        const float width = GetLogicalWidth(), height = GetLogicalHeight();
        auto bounds = [](const wi::gui::Widget& first, const wi::gui::Widget& last) {
            const auto a = first.GetPos(), b = last.GetPos();
            const auto s = first.GetSize(), t = last.GetSize();
            const float x = std::min(a.x,b.x)-4, y = std::min(a.y,b.y)-4;
            return XMFLOAT4(x,y,std::max(a.x+s.x,b.x+t.x)-x+4,std::max(a.y+s.y,b.y+t.y)-y+4);
        };
        XMFLOAT4 region{};
        switch (weaponStep()) {
        case WeaponStep::Kind:
            region = bounds(weaponKind,weaponKind);
            if (weaponKind.GetState() == wi::gui::ACTIVE) region.w += 3*weaponKind.GetSize().y;
            break;
        case WeaponStep::Hands: region = bounds(hands[1],hands[3]); break;
        case WeaponStep::Source: region = bounds(open,open); break;
        case WeaponStep::Grip: case WeaponStep::Support: case WeaponStep::Barrel: case WeaponStep::Fit:
            region = {cleanLeft(),viewportTop,width-cleanLeft()-cleanRight(),viewportBottom()-viewportTop}; break;
        case WeaponStep::Mount: region = bounds(assemble,assemble); break;
        case WeaponStep::Mapping:
            region = bounds(actionRole,actionSource);
            if (actionRole.GetState() == wi::gui::ACTIVE || actionSource.GetState() == wi::gui::ACTIVE) {
                // Leave room for the expanded list, its filter and its separate scrollbar.
                const auto& combo = actionRole.GetState() == wi::gui::ACTIVE ? actionRole : actionSource;
                const float extent = 9.f * combo.GetSize().y;
                const float bottom = std::min(height, region.y + region.w + extent);
                if (combo.GetPos().y + combo.GetSize().y + extent > height)
                    region.y = std::max(0.f, region.y - extent);
                region.w = bottom - region.y;
                region.z = std::min(width - region.x, region.z + combo.GetSize().y + 2.f);
            }
            break;
        case WeaponStep::Actions:
            if(melee)region = {width-cleanRight()+8,85,cleanRight()-16,height-120};
            else if(placingPoint)region = {cleanLeft(),viewportTop,width-cleanLeft(),height-viewportTop-30};
            else region = {cleanLeft(),74,width-cleanLeft(),height-105};
            break;
        case WeaponStep::PreviewClip:
            region = bounds(play,nextFrame);
            if (clips.GetState() == wi::gui::ACTIVE)
                region.w = std::min(height-region.y,region.w+10.f*clips.GetSize().y);
            break;
        case WeaponStep::Playback: region = bounds(timeline,cleanTimeInput); break;
        case WeaponStep::Cues: region = bounds(characterEvents,characterEvents); break;
        case WeaponStep::Save: region = bounds(save,save); break;
        case WeaponStep::Publish: region = bounds(nameLabel,equipTest); break;
        }
        ScreenControlTour::Surface surface(region);
        surface.cardBeside = true;
        return surface;
    }

    void layoutWeaponGuide() {
        cleanPlace(backToStudio,10,17,105,32);
        backToStudio.SetText("Back to Studio");
        cleanPlace(wizardButton,121,17,91,32);
        if (!weaponGuide.Active()) return;
        switch (weaponStep()) {
        case WeaponStep::Source:
            cleanPlace(open,cleanLeft()+12,viewportTop+10,224,34);
            break;
        case WeaponStep::Mount:
            cleanPlace(assemble,cleanLeft()+12,viewportTop+10,224,34);
            assemble.SetText("Fit to hands");
            break;
        default: break;
        }
    }
