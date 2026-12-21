    struct StudioRenderPath::InspectorTools
    {
        using Widget=wi::gui::Widget;
        SceneInspectorButton unique,library,save,use,refresh;
        SceneInspectorComboBox finish,saved;
        SceneInspectorTextInputField name;
        bool open=false;
        std::string root;
        std::vector<std::string> entries;
        std::array<Widget*,8> MaterialRows()
        { return {&unique,&library,&finish,&name,&save,&use,&saved,&refresh}; }

        std::array<InspectorProfile,3> profiles;
        std::array<MaterialSampleButton,3> chips;
        std::array<SceneInspectorCheckBox,4> more;
        SceneInspectorCheckBox customFog;
        SceneInspectorButton apply,cancel;
        StudioColourWheel colour;
        int editing=-1;
        bool edited=false;
        wi::ecs::Entity owner=wi::ecs::INVALID_ENTITY;
        uint64_t revision=0;
        std::array<Widget*,3> ColourRows(){ return {&colour,&apply,&cancel}; }
        bool Current(StudioRenderPath& path) const
        {
            return owner && path.session_ && path.EditableWeatherEntity()==owner &&
                revision==path.session_->Scenes().Revision() &&
                path.session_->Scenes().GetScene().weathers.Contains(owner);
        }
    };

    void StudioRenderPath::ResetOptionalInspectorRows()
    {
        materialAdvanced_.SetCheck(false);
        if (!inspectorTools_) return;
        auto& tools = *inspectorTools_;
        tools.open = false;
        for (auto& toggle : tools.more) toggle.SetCheck(false);
        for (auto& graph : tools.profiles) graph.Cancel();
        tools.editing = -1;
    }

    void StudioRenderPath::CreateInspectorTools()
    {
        inspectorTools_=std::make_shared<InspectorTools>();
        auto& t=*inspectorTools_;
        auto button=[](auto& b,const char* caption,const char* hint)
        {
            b.Create(caption);
            b.SetText(caption);
            b.SetTooltip(hint);
        };
        button(t.unique,"Make unique","Give this object's material slot its own copy before changing shared properties.");
        button(t.library,"Library","Reuse complete materials across scenes in this project.");
        button(t.save,"Save to library","Save a named copy with its texture bindings. Existing entries are protected.");
        button(t.use,"Use copy","Apply the saved material to just this slot. Undo restores the previous material.");
        button(t.refresh,"Refresh","Rescan the project's Materials folder.");
        t.use.SetAccentOutlineStyle(true);
        t.unique.OnClick([this](const auto&){ ApplySurfaceCopy(false); });
        t.library.OnClick([this](const auto&){
            auto& t=*inspectorTools_;
            t.open=!t.open;
            if (t.open) RefreshProjectMaterials();
            QueueInspectorRefresh();
        });
        t.save.OnClick([this](const auto&){ SaveProjectMaterial(); });
        t.use.OnClick([this](const auto&){ ApplySurfaceCopy(true); });
        t.refresh.OnClick([this](const auto&){ RefreshProjectMaterials(); QueueInspectorRefresh(); });
        t.name.Create("Project material name");
        t.name.SetPlaceholder("New material name");
        t.name.SetCancelInputEnabled(false);
        t.saved.Create("Saved project materials");
        t.finish.Create("Surface finish");
        t.finish.SetTooltip("Sets shader and surface response on the shared material. Keeps texture maps, base colour and UVs. Make unique first for a single wall.");
        for (const char* label : {"Finish presets...","Rough stone","Brushed metal","Polished metal",
            "Woven cloth","Glazed ceramic","Emissive","Unlit"})
            t.finish.AddItem(label);
        t.finish.OnSelect([this](const wi::gui::EventArgs& e){
            inspectorTools_->finish.SetSelectedWithoutCallback(0);
            if (!session_ || !materialInspectorVisible_ || materialWheelOpen_ || mapping_.active ||
                materialDraftRevision_!=session_->Scenes().Revision() ||
                materialDraftOwner_!=session_->Selection().SelectedEntity()) return;
            const auto* m=session_->Scenes().GetScene().materials.GetComponent(materialInspectorEntity_);
            if (!m || m->GetCustomShaderID()>=0 || e.iValue<1 || e.iValue>7) return;
            CommitSelectedMaterial(bridge::SurfaceFinish(bridge::CaptureMaterial(*m),e.iValue));
        });
        for (auto* w:t.MaterialRows()) { w->SetVisible(false); inspectorPanel_.AddWidget(w); }

        using Command=bridge::AtmosphereCommand;
        const char* titles[]={"Small clouds","Medium clouds","Large clouds"};
        for (int i=0;i<3;++i)
        {
            t.profiles[i].Init(titles[i],[this,i](ui::HeightProfile p){
                auto& t=*inspectorTools_;
                if (!t.Current(*this) || !environmentSectionExpanded_[2] || !p.Valid()) return;
                const auto& a=p.points;
                session_->Commands().Execute(std::make_unique<Command>(session_->Scenes().GetScene(),t.owner,
                    static_cast<Command::Field>(i),XMFLOAT4(a[0],a[1],a[2],a[3])));
                QueueInspectorRefresh(); RefreshStatus();
            });
            t.profiles[i].SetVisible(false);
            inspectorPanel_.AddWidget(&t.profiles[i]);
        }
        const char* names[]={"Cloud height profiles","Advanced ocean settings","Advanced weather settings","Advanced lightning settings"};
        for (int i=0;i<4;++i)
        {
            t.more[i].Create(names[i]);
            t.more[i].SetCheck(false);
            t.more[i].OnClick([this](const auto&){ QueueInspectorRefresh(); });
            inspectorPanel_.AddWidget(&t.more[i]);
            t.more[i].SetVisible(false);
        }
        t.more[0].SetTooltip("Enable volumetric clouds to edit the small, medium and large cloud height profiles.");
        t.customFog.Create("Use horizon colour for fog");
        t.customFog.SetTooltip("With realistic sky enabled, override atmospheric fog using the scene horizon colour.");
        t.customFog.OnClick([this](const wi::gui::EventArgs& e){
            auto& t=*inspectorTools_;
            if (!t.Current(*this)) return;
            auto& scene=session_->Scenes().GetScene();
            const auto* w=scene.weathers.GetComponent(t.owner);
            auto v=Command::Read(*w,Command::Field::Horizon);
            v.w=e.bValue ? 1.f : 0.f;
            session_->Commands().Execute(std::make_unique<Command>(scene,t.owner,Command::Field::Horizon,v));
            t.editing=-1;
            QueueInspectorRefresh(); RefreshStatus();
        });
        inspectorPanel_.AddWidget(&t.customFog);
        t.customFog.SetVisible(false);
        const char* fields[]={"Horizon","Water","Extinction"};
        for (int i=0;i<3;i++)
        {
            auto& chip=t.chips[i];
            button(chip,fields[i],i==0?"Fog uses this same horizon colour. Changing it affects the horizon too.":
                i==1?"Water colour. Opacity stays independent.":"Colour absorbed with depth.");
            chip.swatch=true;
            chip.OnClick([this,i](const auto&){
                auto& t=*inspectorTools_;
                if (!t.Current(*this)) return;
                t.editing=t.editing==i?-1:i;
                t.colour.SetPickColor(t.chips[i].tint);
                t.edited=false;
                QueueInspectorRefresh();
            });
            chip.SetVisible(false);
            inspectorPanel_.AddWidget(&chip);
        }
        t.colour.Create("",wi::gui::Window::WindowControls::DISABLE_TITLE_BAR);
        t.colour.SetControlSize(0);
        t.colour.HideFields();
        t.colour.OnColorChanged([this](const auto&){
            auto& t=*inspectorTools_;
            if (t.editing<0) return;
            t.chips[t.editing].tint=t.colour.GetPickColor();
            t.edited=true;
        });
        button(t.apply,"Apply","Commit this colour as one undoable edit.");
        button(t.cancel,"Cancel","Discard the preview.");
        t.apply.SetAccentOutlineStyle(true);
        t.apply.OnClick([this](const auto&){ FinishAtmosphereColour(true); });
        t.cancel.OnClick([this](const auto&){ FinishAtmosphereColour(false); });
        for (auto* w:t.ColourRows()){w->SetVisible(false);inspectorPanel_.AddWidget(w);}
    }

    void StudioRenderPath::FinishAtmosphereColour(bool apply)
    {
        auto& t=*inspectorTools_;
        const int i=std::exchange(t.editing,-1);
        QueueInspectorRefresh();
        if (!apply || !t.edited || i<0 || !t.Current(*this)) return;
        auto& scene=session_->Scenes().GetScene();
        const auto* w=scene.weathers.GetComponent(t.owner);
        const auto c=t.colour.GetPickColor().toFloat3();
        if (i==0)
        {
            using Command=bridge::AtmosphereCommand;
            session_->Commands().Execute(std::make_unique<Command>(scene,t.owner,Command::Field::Horizon,
                XMFLOAT4(c.x,c.y,c.z,w->IsOverrideFogColor()?1.f:0.f)));
            RefreshStatus();
        }
        else
        {
            auto ocean=bridge::CaptureOcean(*w);
            if (!ocean.enabled) return;
            if (i==1) {ocean.waterColor.x=c.x; ocean.waterColor.y=c.y; ocean.waterColor.z=c.z;}
            else {ocean.extinctionColor.x=c.x; ocean.extinctionColor.y=c.y; ocean.extinctionColor.z=c.z;}
            CommitOcean(ocean);
        }
    }
    void StudioRenderPath::UpdateAtmosphereTools(bool visible,bool clouds,
        std::array<std::vector<wi::gui::Widget*>,11>& groups)
    {
        if (!inspectorTools_) return;
        auto& t=*inspectorTools_;
        const auto id=visible?EditableWeatherEntity():wi::ecs::INVALID_ENTITY;
        const auto rev=visible?session_->Scenes().Revision():0;
        const bool changed=t.owner!=id || t.revision!=rev;
        if (changed || (t.editing>=0 && !environmentSectionExpanded_[t.editing==0?4:5])) t.editing=-1;
        t.owner=id;
        t.revision=rev;
        // Hiding a native widget resets its active input state. Keep rows
        // that survive a relayout alive while dragging or typing.
        if (!visible)
            for (auto* w:t.ColourRows()) w->SetVisible(false);
        if (!visible)
        {
            for (auto& chip:t.chips) chip.SetVisible(false);
            for (auto& box:t.more) box.SetVisible(false);
            t.customFog.SetVisible(false);
        }
        for (auto& graph:t.profiles)
        {
            const bool show=visible && environmentSectionExpanded_[2] && t.more[0].GetCheck();
            if (changed || !clouds || !show) graph.Cancel();
            if (!show) graph.SetVisible(false);
        }
        if (!visible) return;
        const auto* w=session_->Scenes().GetScene().weathers.GetComponent(id);
        const auto ocean=bridge::CaptureOcean(*w);
        using Command=bridge::AtmosphereCommand;
        groups[2].push_back(&t.more[0]);
        if (t.more[0].GetCheck())
        {
            for (int i=0;i<3;++i)
            {
                const auto p=Command::Read(*w,static_cast<Command::Field>(i));
                auto& graph=t.profiles[i];
                graph.SetProfile({{p.x,p.y,p.z,p.w}});
                graph.SetEnabled(clouds);
                groups[2].push_back(&graph);
            }
        }
        const auto more=[&](int section,int toggle,std::initializer_list<wi::gui::Widget*> basic)
        {
            auto& rows=groups[section];
            auto previous=rows;
            rows=basic;
            rows.push_back(&t.more[toggle]);
            for (auto* row:previous)
            {
                if (std::find(rows.begin(),rows.end(),row)!=rows.end()) continue;
                if (t.more[toggle].GetCheck()) rows.push_back(row);
                else row->SetVisible(false);
            }
        };
        more(5,1,{&oceanEnabled_,&oceanPreset_,&oceanWaterHeight_,&oceanWaveAmplitude_,
            &t.chips[1],&oceanWaterOpacity_,&t.chips[2]});
        more(6,2,{&environmentPreset_,&weatherTransitionDuration_,&weatherApplyNowButton_,
            &weatherStartTransitionButton_,&weatherCancelTransitionButton_,&precipitationMode_,&precipitationIntensity_});
        more(7,3,{&lightningMode_,&sheetLightningFrequency_,&forkLightningFrequency_,&lightningThunder_,&thunderVolume_});
        if (w->IsRealisticSky())
        {
            t.customFog.SetCheck(w->IsOverrideFogColor());
            groups[4].push_back(&t.customFog);
        }
        else t.customFog.SetVisible(false);
        const bool horizon=!w->IsRealisticSky() || w->IsOverrideFogColor();
        if (horizon) groups[4].push_back(&t.chips[0]);
        else t.chips[0].SetVisible(false);
        if ((t.editing==0 && !horizon) || (t.editing>0 && !ocean.enabled)) t.editing=-1;
        const auto& a=ocean.waterColor;
        const auto& d=ocean.extinctionColor;
        const XMFLOAT3 rgb[]={w->horizon,{a.x,a.y,a.z},{d.x,d.y,d.z}};
        for (int i=0;i<3;++i)
        {
            t.chips[i].SetEnabled(i==0 || ocean.enabled);
            if (t.editing!=i) t.chips[i].tint=wi::Color::fromFloat3(rgb[i]);
        }
        if (t.editing>=0)
        {
            auto& rows=groups[t.editing==0?4:5];
            auto pos=std::find(rows.begin(),rows.end(),&t.chips[t.editing]);
            if (pos!=rows.end()) rows.insert(pos+1,{&t.colour,&t.cancel,&t.apply});
            t.colour.HideFields();
        }
        else for (auto* row:t.ColourRows()) row->SetVisible(false);
    }

    float StudioRenderPath::AtmosphereRowHeight(const wi::gui::Widget* w) const
    {
        if (!inspectorTools_) return 28.f;
        if (w==&inspectorTools_->colour) return 176.f;
        for (const auto& graph:inspectorTools_->profiles) if (w==&graph) return 118.f;
        return 28.f;
    }

    void StudioRenderPath::MoveSurfaceTools(bool hide,float shift)
    {
        if (!inspectorTools_) return;
        for (auto* w:inspectorTools_->MaterialRows())
        {
            if (hide) w->SetVisible(false);
            else if (w->IsVisible())
            {
                const auto p=w->GetPos();
                w->SetPos({p.x,p.y+shift});
            }
        }
    }

    void StudioRenderPath::RefreshProjectMaterials()
    {
        auto& t=*inspectorTools_;
        const int pick=t.saved.GetSelected();
        const std::string prior=pick>=0 && size_t(pick)<t.entries.size()?t.entries[pick]:"";
        t.entries=bridge::project_materials::List(t.root);
        t.saved.ClearItems();
        if (t.entries.empty()) t.saved.AddItem("No saved materials yet");
        int index=0;
        for (const auto& item:t.entries)
        {
            if (item==prior) index=int(&item-t.entries.data());
            t.saved.AddItem(item);
        }
        t.saved.SetSelectedWithoutCallback(index);
    }

    void StudioRenderPath::RefreshSurfaceTools()
    {
        auto& t=*inspectorTools_;
        const auto& scene=session_->Scenes().GetScene();
        const std::string root=session_->Projects().HasProject()?session_->Projects().CurrentProject().rootPath:"";
        if (root!=t.root)
        {
            t.open=false; t.entries.clear(); t.root=root; t.name.SetValue("");
        }
        const auto* m=scene.materials.GetComponent(materialInspectorEntity_);
        const bool editable=m && m->GetCustomShaderID()<0 && !mapping_.active &&
            !materialWheelOpen_ && !pathTracePreviewActive_ && !wi::jobsystem::IsBusy(materialTextureImportWorkload_);
        const int slot=bridge::SurfaceSlot(scene,materialDraftOwner_,materialInspectorEntity_);
        const bool copy=editable && slot>=0 && bridge::SurfaceMaterialCommand::CanAssign(
            scene,materialDraftOwner_,slot,materialInspectorEntity_);
        t.unique.SetEnabled(copy && !m->cameraSource);
        t.unique.SetTooltip(copy?"Copy this slot before changing a shared material.":"Select one unambiguous static mesh slot and finish any active edit.");
        t.finish.SetEnabled(editable);
        t.library.SetEnabled(!t.root.empty());
        t.library.SetText(t.open?"Close library":"Library");
        t.name.SetEnabled(editable); t.save.SetEnabled(editable && !m->cameraSource);
        t.saved.SetEnabled(!t.entries.empty());
        t.use.SetEnabled(copy && !t.entries.empty());
    }

    void StudioRenderPath::LayoutSurfaceTools(float width,float& y)
    {
        if (!inspectorTools_) return;
        auto& t=*inspectorTools_;
        const auto place=[&](wi::gui::Widget& w,float x,float span)
        {
            w.SetVisible(true); w.SetPos({x,y}); w.SetSize({span,28});
        };
        if (!t.open)
        {
            t.saved.SetVisible(false);
            t.use.SetVisible(false);
            t.refresh.SetVisible(false);
            t.name.SetVisible(false);
            t.save.SetVisible(false);
        }
        const float half=(width-8)*.5f;
        place(t.unique,12,half); place(t.library,20+half,half); y+=34;
        if (t.open)
        {
            place(t.saved,12,width); y+=34;
            place(t.use,12,half); place(t.refresh,20+half,half); y+=34;
            place(t.name,12,width); y+=34;
            place(t.save,12,width); y+=34;
        }
        place(t.finish,12,width); y+=34;
    }

    void StudioRenderPath::SaveProjectMaterial()
    {
        if (!session_ || !session_->Projects().HasProject() || !materialInspectorVisible_ ||
            !inspectorTools_->save.IsEnabled() || materialDraftRevision_!=session_->Scenes().Revision() ||
            materialDraftOwner_!=session_->Selection().SelectedEntity() || materialDraftTarget_!=materialInspectorEntity_) return;
        auto& t=*inspectorTools_;
        if (t.root!=session_->Projects().CurrentProject().rootPath) return;
        bridge::SurfaceSample sample;
        if (!sample.Capture(session_->Scenes().GetScene(),materialInspectorEntity_)) return;
        sample.name=t.name.GetValue();
        std::string error;
        if (!bridge::project_materials::Save(t.root,sample,error))
        { studioChrome_.SetStatusText(error); return; }
        RefreshProjectMaterials();
        const auto it=std::find(t.entries.begin(),t.entries.end(),sample.name);
        if (it!=t.entries.end()) t.saved.SetSelectedWithoutCallback(int(it-t.entries.begin()));
        t.name.SetValue("");
        QueueInspectorRefresh();
        studioChrome_.SetStatusText("Saved project material  /  "+sample.name);
    }

    void StudioRenderPath::ApplySurfaceCopy(bool library)
    {
        if (!session_ || !materialInspectorVisible_ || mapping_.active || materialWheelOpen_ ||
            materialDraftRevision_!=session_->Scenes().Revision() || materialDraftTarget_!=materialInspectorEntity_ ||
            materialDraftOwner_!=session_->Selection().SelectedEntity()) return;
        auto& t=*inspectorTools_;
        if (!(library?t.use:t.unique).IsEnabled()) return;
        auto& scene=session_->Scenes().GetScene();
        const int slot=bridge::SurfaceSlot(scene,materialDraftOwner_,materialInspectorEntity_);
        if (slot<0) return;
        bridge::SurfaceSample sample;
        if (library)
        {
            const int i=t.saved.GetSelected();
            if (!session_->Projects().HasProject() || i<0 || size_t(i)>=t.entries.size()) return;
            const auto& project=session_->Projects().CurrentProject();
            std::string error;
            if (t.root!=project.rootPath) return;
            if (!bridge::project_materials::Load(t.root,project.projectId,t.entries[i],sample,error))
            {studioChrome_.SetStatusText(error); return;}
        }
        else
        {
            if (!sample.Capture(scene,materialInspectorEntity_)) return;
            sample.name+=" (local)";
        }
        auto cmd=std::make_unique<bridge::CopySurfaceCommand>(scene,materialDraftOwner_,slot,std::move(sample));
        const auto id=cmd->MaterialID();
        if (!session_->Commands().Execute(std::move(cmd))) return;
        materialInspectorEntity_=id;
        RefreshInspector(); RefreshStatus();
        studioChrome_.SetStatusText(library?"Applied a project material copy":"Material is now unique to this slot");
    }
