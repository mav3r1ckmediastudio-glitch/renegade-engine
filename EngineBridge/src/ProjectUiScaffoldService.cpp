#include "renegade/bridge/AssetRegistryService.h"
#include "renegade/bridge/InventoryPagedScreenAdapter.h"
#include "renegade/bridge/ProjectUiScaffoldService.h"
#include "renegade/bridge/ScreenService.h"
#include "renegade/bridge/StoryFlowLevelLifecycleService.h"
#include "renegade/bridge/GameplayInputService.h"
#include <filesystem>
#include <fstream>
#include <wiHelper.h>
#include "renegade/bridge/CreatorVideoWorkflowService.h"
#include <map>
#include <algorithm>
#include <vector>
#include <utility>

namespace renegade::bridge
{
namespace
{
    struct Choice { const char* action; const char* label; bool enabled=true; };
    ScreenWidget Label(const char* name, const std::string& text, float top, float bottom, float size)
    {
        ScreenWidget w;w.id=GenerateStableId();w.kind=ScreenWidgetKind::Text;
        w.name=name;w.text=text;w.enabled=false;w.rect={0,0,400,60};
        w.layoutMode=ScreenLayoutMode::Anchored;w.anchors={.06f,top,.94f,bottom,0,0,0,0};
        w.style=MakeScreenWidgetStyleTemplate(w.kind,60);
        w.style.text.fontSize=size;w.style.text.wrap=true;
        w.style.text.horizontalAlignment=ScreenHorizontalAlignment::Center;
        w.style.text.verticalAlignment=ScreenVerticalAlignment::Center;
        return w;
    }
    ScreenDocument Page(const ProjectMetadata& project, const std::string& name,
        const std::string& message, std::initializer_list<Choice> choices,
        bool enabled=true, ScreenUsage usage=ScreenUsage::Menu)
    {
        ScreenDocument d;const auto hint="Content/Screens/"+name+".renegade-screen";
        d.envelope=CreateDocumentEnvelope(project.projectId,RuntimeScreenDocumentType,hint,
            "Renegade editable project UI scaffold v1");
        d.usage=usage;d.enabledInGame=enabled;
        auto bg=Label("Background","",0,1,24);bg.kind=ScreenWidgetKind::Image;
        bg.anchors={0,0,1,1,0,0,0,0};bg.style=MakeScreenWidgetStyleTemplate(bg.kind,720);
        bg.style.normal.background={18,23,32,255};d.widgets.push_back(bg);
        std::string title=name;
        if(name=="Accessibility")title="ACCESS";
        else if(name=="AccessibilityMore")title="APPEARANCE";
        else if(name=="AccessibilityTargets")title="TARGETS";
        else if(name=="MainMenu")title="MAIN MENU";
        else if(name=="NewGame")title="NEW GAME";
        else if(name=="SaveLoad")title="SAVE / LOAD";
        d.widgets.push_back(Label("Title",title,.025f,.15f,24));
        d.widgets.push_back(Label("Description",message,.16f,choices.size()<=2?.65f:.32f,
            choices.size()<=2?18.0f:12.0f));
        if(choices.size())
        {
            ScreenWidget group;group.id=GenerateStableId();group.kind=ScreenWidgetKind::Image;
            group.name="Actions";group.rect={0,0,800,400};group.enabled=false;
            group.layoutMode=ScreenLayoutMode::Anchored;
            group.anchors={.06f,choices.size()<=2?.72f:.36f,.94f,.94f,0,0,0,0};
            group.container.mode=ScreenChildLayout::Grid;group.container.columns=2;
            group.container.padding=4;group.container.gap=12;
            const bool freePause = name == "Pause" || name == "Title";
            const auto parent=group.id;
            if (!freePause) d.widgets.push_back(group);
            size_t index = 0;
            for(const auto& choice:choices)
            {
                bool declared=false;for(const auto& action:d.actions)declared|=action.id==choice.action;
                if(!declared)d.actions.push_back({choice.action});
                ScreenWidget button;button.id=GenerateStableId();button.kind=ScreenWidgetKind::Button;
                button.name=choice.label;button.text=choice.label;button.actionId=choice.action;
                button.enabled=choice.enabled;button.parentId=parent;button.rect={0,0,300,64};
                if (freePause)
                {
                    button.parentId.clear();
                    button.rect = {(d.designWidth - 360.0f) * 0.5f,
                        (name == "Title" ? 592.0f : 256.0f) + static_cast<float>(index++) * 80.0f, 360.0f, 64.0f};
                }
                button.style=MakeScreenWidgetStyleTemplate(button.kind,64);
                button.style.text.fontSize=20;button.style.text.wrap=true;
                if(choice.enabled)d.focusOrder.push_back(button.id);
                d.widgets.push_back(std::move(button));
            }
        }
        return d;
    }
    std::vector<ScreenDocument> BuildScaffoldPages(const ProjectMetadata& project)
    {
        std::vector<ScreenDocument> pages;
        auto add=[&](const std::string& name,const std::string& message,
            std::initializer_list<Choice> choices,bool enabled=true,ScreenUsage usage=ScreenUsage::Menu)
        {pages.push_back(Page(project,name,message,choices,enabled,usage));};
    add("Title",project.name,{{"continue","CONTINUE"}});
    add("MainMenu","Choose where to go.",{{"new_game","NEW GAME"},{"load_game","LOAD/SAVE"},
        {"options","OPTIONS"},{"credits","CREDITS"},{"exit","EXIT"}});
    add("NewGame","Start the editable starter Level. Add your Player and gameplay in the Level Editor.",
        {{"start","START"},{"ui.back","BACK"}});
    add("SaveLoad","Choose a saved game.",
        {{"game.load.quick","QUICK SAVE"},{"game.load.1","SLOT 1"},{"game.load.2","SLOT 2"},
         {"game.load.3","SLOT 3"},{"ui.back","BACK"}});
    add("SaveGame","Choose a slot to save your progress.",
        {{"game.save.1","SAVE 1"},{"game.save.2","SAVE 2"},{"game.save.3","SAVE 3"},{"ui.back","BACK"}});
    add("Options","Player accessibility is ready. Other settings need your game modules.",
        {{"graphics","GRAPHICS"},{"audio","AUDIO"},{"controls","CONTROLS"},
        {"accessibility","ACCESS"},{"ui.back","BACK"}});
    add("Graphics","No graphics-settings module is configured. Add and wire your game's settings here.",{{"ui.back","BACK"}});
    add("Audio","No audio-settings module is configured. Add and wire your game's settings here.",{{"ui.back","BACK"}});
    add("Controls","Default gameplay: WASD move, mouse look, Space jump, Escape pause. Edit the project input map to configure bindings.",{{"ui.back","BACK"}});
    add("Accessibility","Settings belong to this player and persist across game restarts.",
        {{RuntimeUiTextScaleIncreaseAction,"TEXT +"},{RuntimeUiTextScaleDecreaseAction,"TEXT -"},
        {RuntimeUiScaleIncreaseAction,"UI +"},{RuntimeUiScaleDecreaseAction,"UI -"},
        {"more","MORE"},{"ui.back","BACK"}});
    add("AccessibilityMore","Adjust focus, contrast, reduced motion and larger targets.",
        {{RuntimeUiReducedMotionToggleAction,"MOTION"},{RuntimeUiContrastCycleAction,"CONTRAST"},
        {RuntimeUiFocusColorCycleAction,"COLOUR"},{RuntimeUiFocusWidthCycleAction,"WIDTH"},
        {"targets","TARGETS"},{"ui.back","BACK"}});
    add("AccessibilityTargets","Choose target size or restore the default text and UI scale.",
        {{RuntimeUiTargetSizeCycleAction,"TARGET SIZE"},{RuntimeUiScaleResetAction,"UI 1X"},
        {RuntimeUiTextScaleResetAction,"TEXT 1X"},{"ui.back","BACK"}});
    add("Credits","Your game. Your team. Edit this Screen to add your credits.",{{"ui.back","BACK"}});
    add("Exit","Exit the game?",{{"confirm","EXIT"},{"ui.back","BACK"}});
    add("Pause","Gameplay is paused. Resume keeps the current Level session.",
        {{"ui.back","RESUME"},{"save_game","SAVE GAME"},{"options","OPTIONS"},{"main_menu","MAIN MENU"}},true,ScreenUsage::Modal);
    add("Death","Retry the Level or return to the main menu.",{{"retry","RETRY"},{"main_menu","MAIN MENU"}});
    add("Victory","Level complete.",{{"continue","FINISH"},{"main_menu","MAIN MENU"}});
    add("Loading","Loading...",{},true,ScreenUsage::Overlay);
    auto& loading=pages.back();
    loading.schemaVersion=3;
    auto& backdrop=loading.widgets.front();
    backdrop.backgroundPanel=true;
    backdrop.style.normal.background={0,0,0,255};
    backdrop.style.disabled=backdrop.style.normal;
    loading.widgets.erase(loading.widgets.begin()+1);
    auto& hint=loading.widgets.back();
    hint.name="Hint text";
    hint.anchors={.1f,.79f,.9f,.95f,0,0,0,0};
    hint.hintListPath="Content/UI/Hints/Loading.txt";
    ScreenWidget showcase;
    showcase.id=GenerateStableId();
    showcase.kind=ScreenWidgetKind::Image;
    showcase.name="Turning compass";
    showcase.rect={100,132,400,400};
    showcase.style=MakeScreenWidgetStyleTemplate(showcase.kind,400);
    showcase.style.normal.background={0,0,0,0};
    showcase.style.disabled=showcase.style.normal;
    showcase.enabled=false;
    showcase.video.emplace();
    showcase.imageFit=ScreenImageFit::Contain;
    auto smoke=showcase;
    smoke.id=GenerateStableId();
    smoke.name="Rising smoke";
    smoke.rect={0,465,1280,255};
    smoke.imageFit=ScreenImageFit::Stretch;
    smoke.video->additive=true;
    loading.widgets.insert(loading.widgets.begin()+1,{showcase,smoke});
    add("HUD","ESCAPE // PAUSE",{},true,ScreenUsage::Hud);
    // The starter HUD is a transparent, editable overlay. Values remain
    // designer-friendly fallbacks until a possessed Player exposes attributes.
    auto& hud=*std::find_if(pages.begin(),pages.end(),[](const auto& d){
        return d.envelope.pathHint=="Content/Screens/HUD.renegade-screen";});
    hud.widgets.erase(hud.widgets.begin(),hud.widgets.begin()+2);
    hud.widgets[0].name="Pause Hint";
    hud.widgets[0].anchors={.04f,.93f,.44f,.97f,0,0,0,0};
    hud.widgets[0].style.text.fontSize=14;
    hud.widgets[0].style.text.horizontalAlignment=ScreenHorizontalAlignment::Left;
    const auto addMeter=[&](const char* name,const char* attribute,
        const float top,const ScreenColor colour)
    {
        auto label=Label((std::string(name)+" Label").c_str(),name,
            top,top+.032f,17.0f);
        label.anchors={.04f,top,.28f,top+.032f,0,0,0,0};
        label.style.text.horizontalAlignment=ScreenHorizontalAlignment::Left;
        hud.widgets.push_back(std::move(label));

        ScreenWidget meter;
        meter.id=GenerateStableId();meter.kind=ScreenWidgetKind::Progress;
        meter.name=std::string(name)+" Bar";meter.rect={0,0,360,22};
        meter.layoutMode=ScreenLayoutMode::Anchored;
        meter.anchors={.04f,top+.033f,.30f,top+.058f,0,0,0,0};
        meter.style=MakeScreenWidgetStyleTemplate(meter.kind,22);
        meter.style.normal.foreground=colour;
        meter.style.hover=meter.style.normal;
        meter.style.pressed=meter.style.normal;
        meter.style.focused=meter.style.normal;
        meter.style.disabled=meter.style.normal;
        meter.fill=1.0f; // Editor preview; Runtime reads player attributes.
        ScreenBinding binding;
        binding.property=ScreenBindingProperty::Fill;
        binding.operation=ScreenBindingOperation::Ratio;
        binding.source.attributeId=std::string(attribute)+".current";
        binding.denominator.attributeId=std::string(attribute)+".maximum";
        binding.missingPolicy=ScreenBindingMissingPolicy::AuthoredFallback;
        meter.bindings.push_back(std::move(binding));
        hud.widgets.push_back(std::move(meter));
    };
    addMeter("HEALTH","health",.715f,{224,66,77,255});
    addMeter("STAMINA","stamina",.785f,{62,202,135,255});
    addMeter("MANA","mana",.855f,{76,147,238,255});
    auto crosshair=Label("Crosshair","+",.475f,.525f,23.0f);
    crosshair.anchors={.485f,.465f,.515f,.535f,0,0,0,0};
    crosshair.style.text.horizontalAlignment=ScreenHorizontalAlignment::Center;
    hud.widgets.push_back(std::move(crosshair));
    const char* optional[]={"Inventory","Trading","Crafting","Character","Skills","Journal","Map","Dialogue"};
    for(const auto* name:optional)add(name,
        std::string(name)+" is disabled until its gameplay module and data bindings are configured. Enable and wire this editable Screen in your project.",{},false,ScreenUsage::Overlay);
        return pages;
    }
}

const std::vector<std::string>& ProjectUiScaffoldTemplateNames()
{
    static const std::vector<std::string> names={"Title","MainMenu","NewGame","SaveLoad","SaveGame","Options",
        "Graphics","Audio","Controls","Accessibility","AccessibilityMore","AccessibilityTargets",
        "Credits","Exit","Pause","Death","Victory","Loading","HUD","Inventory","Trading","Crafting",
        "Character","Skills","Journal","Map","Dialogue"};
    return names;
}
bool MakeProjectUiScaffoldTemplate(const std::string& projectId,const std::string& templateName,
    ScreenDocument& document,std::string& error)
{
    const auto& names=ProjectUiScaffoldTemplateNames();
    if(!IsValidStableId(projectId)||std::find(names.begin(),names.end(),templateName)==names.end())
    {error="Choose an available UI scaffold template and a valid project.";return false;}
    if(templateName=="Inventory") {
        InventoryGridLayout layout;layout.visibleRows=4;
        document=MakeInventoryPagedGridScreen(projectId,"Content/Screens/Inventory.renegade-screen",layout);
        // Item art is project-owned. An unconfigured template has no missing proof-only assets.
        for(auto& w:document.widgets)if(w.name.rfind("Paged Icon ",0)==0)w.resourcePath.clear();
        error.clear();return true;
    }
    ProjectMetadata project;project.projectId=projectId;project.name="YOUR GAME";
    for(auto& page:BuildScaffoldPages(project))
        if(std::filesystem::u8path(page.envelope.pathHint).stem().generic_u8string()==templateName)
        {document=std::move(page);error.clear();return true;}
    error="The selected UI scaffold template is unavailable.";return false;
}

bool PopulateLoadingScreenMedia(const std::string& projectRoot,const StableId& projectId,
    ScreenDocument& screen,std::string& error)
{
    namespace fs=std::filesystem;
    const auto root=fs::u8path(projectRoot);
    const auto stock=fs::u8path(wi::helper::GetExecutablePath()).parent_path()/"Content/UI/Loading";
    AssetRegistry registry;
    std::string diagnostic;
    (void)ReadAssetRegistry(projectRoot,projectId,registry,diagnostic);
    for (auto& widget:screen.widgets)
    {
        if (!widget.video) continue;
        const std::string stem=widget.video->additive ? "RisingSmoke" : "TurningCompass";
        const auto product="Content/Video/"+stem+".rasset";
        const auto prior=std::find_if(registry.records.begin(),registry.records.end(),
            [&](const AssetRecord& entry){return entry.projectRelativePath==product;});
        if (prior!=registry.records.end() && fs::is_regular_file(root/product))
        {
            widget.video->assetId=prior->assetId;
            continue;
        }
        const auto file=stock/(stem+".mp4");
        if (!fs::is_regular_file(file)) continue;
        const auto imported=CreatorVideoWorkflowService{}.ImportVideo(projectRoot,projectId,file.generic_u8string());
        if (!imported.succeeded) {error=imported.error;return false;}
        widget.video->assetId=imported.assetId;
    }
    const auto hints=root/"Content/UI/Hints/Loading.txt";
    if (fs::exists(hints)) return true;
    fs::create_directories(hints.parent_path());
    std::ofstream list(hints,std::ios::binary);
    list<<"Press Escape to open the pause menu.\nYou can adjust the interface in Options.\n";
    list.close();
    if (!list) {error="Could not write the starter hint list.";return false;}
    return true;
}
bool SeedProjectUiScaffold(ProjectService& projects,std::string& error)
{
    namespace fs=std::filesystem;
    if(!projects.HasProject()){error="UI scaffold requires a staged new project.";return false;}
    const auto project=projects.CurrentProject();const auto root=fs::u8path(project.rootPath);
    const auto flowPath=(root/fs::u8path(project.startupFlow)).generic_u8string();
    FlowDocument flow;
    if(!ReadFlowDocument(flowPath,project.projectId,flow,error))return false;
    if(flow.nodes.size()!=1||!flow.routes.empty())
    {error="UI scaffold can only seed a new, empty Story Flow.";return false;}
    std::map<std::string,StableId> nodes;nodes["Start"]=flow.startNodeId;
    std::map<std::string,ScreenDocument> pages;
    for(auto d:BuildScaffoldPages(project))
    {
        const auto name=fs::u8path(d.envelope.pathHint).stem().generic_u8string();
        if (name=="Loading" && !PopulateLoadingScreenMedia(project.rootPath,project.projectId,d,error)) return false;
        if(d.enabledInGame)
        {
            FlowNode n;n.id=GenerateStableId();n.kind=FlowNodeKind::Screen;
            // A HUD is visible for authoring, but runs as the Level's passive
            // project-default overlay; it must not have a navigation route.
            n.name=d.usage==ScreenUsage::Hud?"Player HUD":name;
            n.screenDocumentId=d.envelope.documentId;n.screenPathHint=d.envelope.pathHint;
            nodes[name]=n.id;flow.nodes.push_back(std::move(n));
        }
        pages.emplace(name,std::move(d));
    }
    // Reuse the same editable Options assets with distinct Flow context nodes.
    const char* settings[]={"Options","Graphics","Audio","Controls","Accessibility","AccessibilityMore","AccessibilityTargets"};
    for(const auto* name:settings)
    {
        const auto& d=pages.at(name);FlowNode n;n.id=GenerateStableId();n.kind=FlowNodeKind::Screen;
        n.name=std::string("Paused ")+name;n.screenDocumentId=d.envelope.documentId;
        n.screenPathHint=d.envelope.pathHint;nodes[std::string("Paused ")+name]=n.id;flow.nodes.push_back(std::move(n));
    }
    StoryFlowNewLevelRequest levelRequest;levelRequest.projectRoot=project.rootPath;
    levelRequest.projectId=project.projectId;levelRequest.flowPath=flowPath;levelRequest.flow=flow;
    levelRequest.levelName="Starter Level";levelRequest.scenePathHint="Content/Scenes/Starter.wiscene";
    const auto level=StoryFlowLevelLifecycleService{}.CreateNewLevel(levelRequest);
    if(!level.succeeded){error=level.message;return false;}flow=level.committedFlow;nodes["Level"]=level.levelNodeId;
    for(const auto& item:std::initializer_list<std::pair<const char*,FlowNodeKind>>{
        {"Quit",FlowNodeKind::Quit},{"Complete",FlowNodeKind::CompleteGame}})
    {FlowNode n;n.id=GenerateStableId();n.name=item.first;n.kind=item.second;nodes[item.first]=n.id;flow.nodes.push_back(std::move(n));}
    auto route=[&](const std::string& from,const char* action,const std::string& to,const char* entry="")
    {FlowRoute r;r.id=GenerateStableId();r.sourceNodeId=nodes.at(from);r.outcome=action;
        r.destinationNodeId=nodes.at(to);r.destinationEntry=to=="Level"&&std::string(entry).empty()?"start":entry;
        flow.routes.push_back(std::move(r));};
    route("Start",GameStartOutcome,"Title");route("Title","continue","MainMenu");
    route("MainMenu","new_game","NewGame");route("MainMenu","load_game","SaveLoad");
    route("MainMenu","options","Options");route("MainMenu","credits","Credits");route("MainMenu","exit","Exit");
    route("NewGame","start","Level");route("NewGame","ui.back","MainMenu");
    route("SaveLoad","ui.back","MainMenu");route("Credits","ui.back","MainMenu");
    route("Exit","confirm","Quit");route("Exit","ui.back","MainMenu");
    route("Level","ui.pause","Pause");route("Level","level.failed","Death");route("Level","level.complete","Victory");
    route("Pause","ui.back","Level","renegade.ui.resume");route("Pause","main_menu","MainMenu");
    route("Pause","options","Paused Options");
    route("Pause","save_game","SaveGame");route("SaveGame","ui.back","Pause");
    route("Death","retry","Level");route("Death","main_menu","MainMenu");
    route("Victory","continue","Complete");route("Victory","main_menu","MainMenu");
    for(const auto& prefix: {std::string{},std::string{"Paused "}})
    {
        route(prefix+"Options","graphics",prefix+"Graphics");route(prefix+"Options","audio",prefix+"Audio");
        route(prefix+"Options","controls",prefix+"Controls");route(prefix+"Options","accessibility",prefix+"Accessibility");
        route(prefix+"Options","ui.back",prefix.empty()?"MainMenu":"Pause");
        for(const auto* name:{"Graphics","Audio","Controls","Accessibility"})route(prefix+name,"ui.back",prefix+"Options");
        route(prefix+"Accessibility","more",prefix+"AccessibilityMore");
        route(prefix+"AccessibilityMore","targets",prefix+"AccessibilityTargets");
        route(prefix+"AccessibilityMore","ui.back",prefix+"Accessibility");
        route(prefix+"AccessibilityTargets","ui.back",prefix+"AccessibilityMore");
    }
    for(const auto& item:pages)
    {
        const auto& d=item.second;const auto path=root/fs::u8path(d.envelope.pathHint);
        fs::create_directories(path.parent_path());
        if(fs::exists(path)){error="Scaffold destination already exists: "+d.envelope.pathHint;return false;}
        if(!WriteScreenDocument(path.generic_u8string(),d,error))return false;
    }
    if(!WriteFlowDocument(flowPath,flow,error)||
        !WriteGameplayInputMap(project.rootPath,MakeDefaultGameplayInputMap(),error))return false;
    const auto& hud=pages.at("HUD");
    if(!projects.SetAlwaysInclude({"data:Content/Data/GameplayInput.renegade-input"}))
    {error=projects.LastError();return false;}
    if(!projects.SetDefaultHud(hud.envelope.documentId,hud.envelope.pathHint))
    {error=projects.LastError();return false;}
    error.clear();return true;
}
}
