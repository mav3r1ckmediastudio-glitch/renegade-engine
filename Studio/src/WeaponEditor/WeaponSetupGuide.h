// Included in the weapon preview. All edits go through the ordinary workspace controls.
    enum class WeaponStep { Kind, Source, Grip, Support, Barrel, Mount, Fit, Mapping, Actions, Timing, PreviewClip, Cues, Playback, Save, Publish };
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
        if (!character)
            add(WeaponStep::Kind, "Choose the weapon type", "Choose Firearm or Melee.",
                "An existing setup starts with its saved type.");
        if (!assembled) {
            add(WeaponStep::Source, character ? "Choose a library weapon" : "Choose the weapon model",
                character ? "Choose a published weapon from the project library." : "Open the world model or keep the loaded one.",
                "If a model is already loaded, choose Next to keep it.");
            add(WeaponStep::Grip, "Set the main grip", "Click the grip on the model, or keep its saved marker.",
                "Orbit with the right mouse button to inspect the fit.");
            if (!melee || twoHandMelee)
                add(WeaponStep::Support, "Check the support hand", "Click where the other hand rests on the model.",
                    "Keep the saved marker or skip this for a one-hand grip.");
        }
        if (!melee)
            add(WeaponStep::Barrel, "Check the barrel", "Click the muzzle to add a launch point if needed.",
                "Keep the saved points for a configured firearm.");
        if (hand && !assembled) {
            add(WeaponStep::Mount, "Attach the weapon", "Preview with arms to attach at the grip marker.",
                "Continue once the fitted model is visible.");
            add(WeaponStep::Fit, "Fit the weapon in the hand", "Drag the gizmo to adjust the selected model.",
                "W moves, E rotates and R scales. F frames it.");
        }
        if (assembled || hand) {
            if (assembled)
                add(WeaponStep::Mapping, "Map the gameplay actions", "Choose a gameplay action and its source clip.",
                    "Play the clip in the next preview to check the mapping.");
            if (!character && (!assembled || !melee)) {
                add(WeaponStep::Actions, melee ? "Set up the swing" : "Set up firing",
                    melee ? "Choose idle, attack and grip. Check reach and damage." : "Choose Primary, optional Alt fire or shared Magazine settings.",
                    melee ? "Play the swing to check the chosen attack." : "Preview the shot from the selected launch point.");
                add(WeaponStep::Timing, melee ? "Time the contact" : "Time the shot",
                    melee ? "Scrub to the point where the swing hits." : "Choose a shot type if needed, then set the release time in the firing animation.",
                    melee ? "The slider sets contact as a percentage of the swing." : "Release time is measured in seconds.");
            }
            add(WeaponStep::PreviewClip, "Choose an animation", "Select a source clip and use Play to preview it.",
                "Use the frame buttons to inspect individual poses.");
            add(WeaponStep::Playback, "Choose a frame", "Scrub the timeline or type the time in seconds.",
                character ? "Stop at the frame where the NPC action happens." : "Inspect grip and weapon motion at contact or release.");
            if (character)
                add(WeaponStep::Cues, "Set the NPC action cue", "Open Action cues at the selected frame.",
                    "Choose the event the character should perform.");
        }
        add(WeaponStep::Save, character ? "Save the fitted character" : "Save the editable setup",
            character ? "Open Save and choose editable setup or equipped prefab." : "Choose Save setup and give the edit a filename.",
            character ? "The prefab uses the same library equipment as the player." : "Reopen the .weapon file to continue editing.");
        if (!character && (hand || assembled))
            add(WeaponStep::Publish, "Publish the player weapon", "Save the weapon to the library for use in a project.",
                linkedItem.empty() ? "Choose a filename for the portable weapon prefab." : "Use Save changes to update the linked weapon.");
        weaponGuide.Start(std::move(pages));
        enterWeaponStep();
    }

    WeaponStep weaponStep() const { return weaponSteps[weaponGuide.Index()]; }

    void enterWeaponStep() {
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
            clearMarkerPreview();
            break;
        case WeaponStep::Fit:
            selectWeapon(true);
            break;
        case WeaponStep::Mapping:
            if (editing) setMode(false);
            selectWeapon(false);
            surfaceOpen = false;
            break;
        case WeaponStep::Timing:
        case WeaponStep::Actions:
            if (editing && assembled) setMode(false);
            if (melee) {
                selectWeapon(false);
                surfaceOpen = false;
                meleeOpen = true;
                refreshMeleeClips();
            } else {
                if(!firingOpen)openFiring();
                if(weaponStep()==WeaponStep::Timing && (newProjectile || firePage==FirePage::Magazine ||
                    (editingAlt()&&!altEnabled())))changeFirePage(FirePage::Primary);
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
        case WeaponStep::Timing:
            if(!melee && !editingAlt() && !originalFiring && firingDraft.is_null())
                region = bounds(firingMode,firingMode);
            else region = melee ? bounds(contactLabel,contactTime) : bounds(fireCaption,fireTime);
            break;
        case WeaponStep::Actions:
            region = {width-cleanRight()+8,85,cleanRight()-16,height-120}; break;
        case WeaponStep::PreviewClip:
            region = bounds(play,nextFrame);
            if (clips.GetState() == wi::gui::ACTIVE)
                region.w = std::min(height-region.y,region.w+10.f*clips.GetSize().y);
            break;
        case WeaponStep::Playback: region = bounds(timeline,cleanTimeInput); break;
        case WeaponStep::Cues: region = bounds(characterEvents,characterEvents); break;
        case WeaponStep::Save: region = bounds(save,save); break;
        case WeaponStep::Publish: region = linkedItem.empty() ? bounds(publishWeapon,publishWeapon) : bounds(saveExisting,saveExisting); break;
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
            assemble.SetText("Preview with arms");
            break;
        case WeaponStep::Publish:
            if (!linkedItem.empty()) {
                cleanSetVisible(publishWeapon,false);
                cleanPlace(saveExisting,12,470,cleanLeft()-24,36);
            }
            break;
        default: break;
        }
    }
