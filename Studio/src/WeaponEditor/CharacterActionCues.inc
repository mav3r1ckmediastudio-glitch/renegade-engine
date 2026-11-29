// Cues belong to the character clip. Times are seconds from its first frame.
    struct CharacterCue {
        std::string event;
        float seconds;
        NLOHMANN_DEFINE_TYPE_INTRUSIVE(CharacterCue, event, seconds)
    };
    std::map<std::string, std::vector<CharacterCue>> characterCues;
    wi::gui::Button characterEvents;
    inline static constexpr const char* cueTypes[] = {
        "Attach to hand", "Release hand", "Nock arrow", "Draw string",
        "Latch string", "Release string", "Launch projectile", "Throw held item",
        "Begin melee contact", "End melee contact", "Eject casing"
    };

    void editCharacterCues(){
        if(!arms.animations.GetCount())return;
        pauseForFit();
        auto& animation=arms.animations[anim];
        const auto duration=std::max(0.f,animation.end-animation.start);
        const auto seconds=std::clamp(animation.timer-animation.start,0.f,duration);
        const auto clip=currentClip();
        const auto found=characterCues.find(clip);
        HMENU menu=CreatePopupMenu();
        if(!menu)return;
        HMENU add=CreatePopupMenu();
        for(size_t i=0;i<std::size(cueTypes);++i)
            AppendMenuA(add,MF_STRING,1+i,cueTypes[i]);
        AppendMenuA(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(add),"Add cue at playhead");
        constexpr int firstSaved=100;
        if(found!=characterCues.end()){
            for(size_t i=0;i<found->second.size();++i){
                const auto& cue=found->second[i];
                const auto label=cue.event+" ("+std::to_string(cue.seconds)+" s)";
                HMENU actions=CreatePopupMenu();
                const auto id=firstSaved+3*i;
                AppendMenuA(actions,MF_STRING,id,"Go to frame");
                AppendMenuA(actions,MF_STRING,id+1,"Move here");
                AppendMenuA(actions,MF_STRING,id+2,"Remove");
                AppendMenuA(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(actions),label.c_str());
            }
        }
        POINT position{};
        GetCursorPos(&position);
        const int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,
            position.x,position.y,0,editorWindow,nullptr);
        DestroyMenu(menu);
        if(!choice)return;
        auto& cues=characterCues[clip];
        if(choice<firstSaved){
            cues.push_back({cueTypes[choice-1],seconds});
        }else{
            const auto index=static_cast<size_t>((choice-firstSaved)/3);
            switch((choice-firstSaved)%3){
            case 0:
                animation.timer=animation.start+std::clamp(cues[index].seconds,0.f,duration);
                animation.last_update_time=-1;
                return;
            case 1: cues[index].seconds=seconds; break;
            case 2: cues.erase(cues.begin()+index); break;
            }
        }
        std::stable_sort(cues.begin(),cues.end(),[](const auto& a,const auto& b){
            return a.seconds<b.seconds;
        });
        if(cues.empty())characterCues.erase(clip);
        status.SetText("Action cues updated for "+clip+". Save setup to keep them.");
    }
