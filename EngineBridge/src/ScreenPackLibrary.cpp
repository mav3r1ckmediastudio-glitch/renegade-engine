#include "renegade/bridge/ScreenPackLibrary.h"
#include "renegade/bridge/AuthoringDocumentSnapshot.h"
#include "renegade/bridge/DependencyService.h"
#include "renegade/bridge/ScreenLibraryService.h"
#include "json.hpp"
#include <filesystem>
#include <cctype>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace renegade::bridge
{
namespace
{
    namespace fs = std::filesystem;
    using Json = nlohmann::json;
    using Files = std::unordered_map<std::string,std::string>;
    using Bytes = std::vector<std::uint8_t>;

    Json Manifest(const fs::path& path)
    {
        std::ifstream input(path,std::ios::binary);
        if (!input || fs::file_size(path)>8*1024*1024) throw std::runtime_error("Missing or oversized UI catalogue.");
        return Json::parse(input);
    }

    std::string Source(const fs::path& base,const std::string& rel,const char* extension)
    {
        const auto p=fs::u8path(rel);
        if (p.has_root_path() || p.extension()!=extension || rel.find(':')!=std::string::npos ||
            rel.find('\\')!=std::string::npos || p.lexically_normal()!=p ||
            *p.begin()==".." || !fs::is_regular_file(base/p))
            throw std::runtime_error("Invalid or missing pack file: "+rel);
        const auto actual=fs::canonical(base/p);
        const auto within=actual.lexically_relative(base);
        if (within.empty() || *within.begin()=="..") throw std::runtime_error("Pack file outside library.");
        return actual.generic_u8string();
    }

    std::array<int,4> Edges(const Json& obj)
    {
        std::array<int,4> edges{obj.at("left"),obj.at("top"),obj.at("right"),obj.at("bottom")};
        for (int side:edges) if (side<0 || side>8192) throw std::runtime_error("Invalid UI borders.");
        return edges;
    }

    std::string Group(std::string k)
    {
        std::transform(k.begin(),k.end(),k.begin(),[](unsigned char c){return char(std::tolower(c));});
        auto has=[&](const char* s){return k.find(s)!=std::string::npos;};
        if (has("input_prompts") || has("cursors")) return "Input prompts";
        if (has("loading")) return "Loading";
        if (has("compass") || has("map_") || has("direction")) return "Navigation";
        if (has("icons/")) return "Icons";
        if (has("slot") || has("inventory") || has("craft") || has("item_")) return "Inventory";
        if (has("bar_") || has("heart") || has("progress") || has("slider")) return "Health & bars";
        if (has("frame") || has("panel") || has("box") || has("popup") || has("bg_") ||
            has("controls/") || has("background")) return "Panels & frames";
        return "Decoration";
    }

    std::string Folder(const ScreenPackItem& item)
    {
        // A stable relative identity keeps both density variants together across themes.
        std::uint64_t key=14695981039346656037ull;
        for (unsigned char c:item.key) {key^=c; key*=1099511628211ull;}
        std::ostringstream path;
        path<<"Content/UI/GenreUI/v1/"<<item.genre<<"/"<<std::hex<<key<<std::dec<<"/"<<(item.art.button?'b':'i');
        for (int v:item.art.edges) path<<'-'<<v;
        return path.str()+"/";
    }

    std::string ArtworkKey(const ScreenPackArtwork& art)
    {
        const auto end=art.folder.rfind('/',art.folder.size()-2);
        if (end==std::string::npos || !end) return {};
        const auto start=art.folder.rfind('/',end-1);
        return start==std::string::npos ? std::string{} : art.folder.substr(start+1,end-start-1);
    }

    void Images(const fs::path& base,ScreenPackItem& item,const std::string& relative,const std::string& state)
    {
        for (bool hd:{false,true})
            item.files.emplace(item.art.Texture(state,hd),Source(base,(hd?"2x/":"1x/")+relative,".png"));
    }

    bool PrepareFiles(const std::string& root,const Files& files,std::vector<ProjectDocumentWrite>& writes,std::string& error)
    {
        for (const auto& pair:files)
        {
            auto target=ResolveDependencyPath(root,pair.first);
            if (!target.accepted) {error="Unsafe UI destination: "+pair.first;return false;}
            ProjectDocumentWrite write;
            write.destinationPath=target.absolutePath;
            if (!ReadAuthoringDocumentSnapshot(pair.second,write.content,error) || write.content.empty()) return false;
            if (target.exists)
            {
                if (!MatchesAuthoringDocumentSnapshot(target.absolutePath,write.content,error))
                {error="A project copy has changed. Kept the existing artwork.";return false;}
                continue;
            }
            writes.push_back(std::move(write));
        }
        return true;
    }

    bool Commit(const std::string& root,std::vector<ProjectDocumentWrite>& writes,
                std::string& error,ProjectDocumentTransactionHook hook={})
    {
        if (writes.empty()) return true;
        ProjectDocumentTransactionOptions options;
        options.allowedRoot=root;
        options.journalDirectory=(fs::u8path(root)/"Intermediate/Transactions").generic_u8string();
        options.operationHook=std::move(hook);
        const auto result=ProjectDocumentTransaction().Execute(writes,options);
        if (!result.success) error=result.message;
        return result.success;
    }

    void Paint(ScreenWidget& widget,const ScreenPackItem* item)
    {
        auto& s=widget.style;
        if (!item)
        {
            const auto text=s.text;
            const float opacity=s.opacity;
            s=MakeScreenWidgetStyleTemplate(widget.kind,widget.rect.height);
            s.text=text;
            s.opacity=opacity;
            return;
        }
        const auto& art=item->art;
        const auto assign=[&](ScreenVisualState& v,const char* state)
        {
            v.imageResourcePath=art.Texture(art.button?state:"normal");
            v.imageTint={255,255,255,255};
            if (art.button) v.foreground={246,246,246,255};
        };
        assign(s.normal,"normal");
        assign(s.hover,"hover");
        assign(s.pressed,"pressed");
        assign(s.focused,"focus");
        assign(s.disabled,"disabled");
        s.borderWidth=s.cornerRadius=0;
        if (!art.button) widget.resourcePath=item->Image();
        widget.themeOverrides|=11;
        if (widget.component) widget.component->overrides|=11;
    }

    // Stage serialization separately. A single journal owns the final multi-screen replace.
    bool Encode(ScreenPackChange& change,std::string& error)
    {
        const auto dir=fs::temp_directory_path()/("RenegadeTheme-"+GenerateStableId());
        if (!fs::create_directory(dir)) {error="Cannot stage screen edits.";return false;}
        struct Cleanup {fs::path dir;~Cleanup(){std::error_code ec;fs::remove_all(dir,ec);}} cleanup{dir};
        const auto file=(dir/"Preview.renegade-screen").generic_u8string();
        return WriteScreenDocument(file,change.preview,error) &&
            ReadAuthoringDocumentSnapshot(file,change.after,error);
    }
}

bool ScreenPackLibrary::Scan(const std::string& directory,const std::string& genre,
    std::vector<ScreenPackItem>& items,std::string& error)
{
    items.clear();
    try
    {
        if (genre!="Fantasy" && genre!="Military" && genre!="Cyberpunk" && genre!="Unknown Signal Horror")
            throw std::runtime_error("Choose an installed theme.");
        const auto base=fs::canonical(fs::u8path(directory)/genre);
        const auto density=base/"1x";
        const auto buttons=Manifest(density/"Button_States/button_styles.json");
        const auto high=Manifest(base/"2x/Button_States/button_styles.json");
        const auto cues=Manifest(base/"SFX/cues.json");
        std::set<std::string> keys;
        for (const auto& style:buttons.at("styles"))
        {
            ScreenPackItem item;
            item.key=style.at("id").get<std::string>();
            if (!keys.insert(item.key).second) throw std::runtime_error("Duplicate button style.");
            item.name=style.at("label").get<std::string>();
            item.genre=genre;
            item.category="Buttons";
            item.art.button=true;
            item.width=style.at("size_px").at(0);
            item.height=style.at("size_px").at(1);
            item.art.edges=Edges(style.at("nine_slice_border_px"));
            item.art.folder=Folder(item);
            const auto& styles=high.at("styles");
            auto match=std::find_if(styles.begin(),styles.end(),[&](const Json& v){return v.at("id")==item.key;});
            if (match==styles.end() || match->at("states")!=style.at("states"))
                throw std::runtime_error("Inconsistent button resolutions.");
            for (const char* state:{"normal","pressed","hover","disabled","focus","selected"})
                Images(base,item,style.at("states").at(state).get<std::string>(),state);
            for (std::string cue:{"button_press","hover"})
                item.files.emplace(item.art.folder+cue+".wav",Source(base,"SFX/"+cues.at(cue).get<std::string>(),".wav"));
            items.push_back(std::move(item));
        }
        std::map<std::string,std::array<int,4>> borders;
        for (auto folder:{density,density/"Extension",density/"World_Compass"})
        {
            const auto map=folder/"nine_slice_manifest.json";
            if (!fs::exists(map)) continue;
            const auto manifest=Manifest(map);
            for (const auto& entry:manifest.at("assets"))
            {
                const auto k=(folder/fs::u8path(entry.at("source").get<std::string>())).lexically_normal().lexically_relative(density);
                borders[k.generic_u8string()]=Edges(entry.at("borders_px"));
            }
        }
        for (auto root:{base,base/"Original Core"})
        {
            if (!fs::is_directory(root/"1x")) continue;
            for (const auto& entry:fs::recursive_directory_iterator(root/"1x"))
            {
                if (!entry.is_regular_file() || entry.path().extension()!=".png") continue;
                const auto rel=entry.path().lexically_relative(root/"1x").generic_u8string();
                if (rel.rfind("Button_States/",0)==0 || rel.rfind("Extension/slice_sources/",0)==0) continue;
                ScreenPackItem item;
                item.genre=genre;
                item.key=(root==base?"":"classic/")+rel;
                item.name=(root==base?"":"Classic ")+entry.path().stem().generic_u8string();
                std::replace(item.name.begin(),item.name.end(),'_',' ');
                if (!item.name.empty()) item.name.front()=char(std::toupper((unsigned char)item.name.front()));
                item.category=Group(rel);
                if (root==base && borders.count(rel)) item.art.edges=borders.at(rel);
                item.art.folder=Folder(item);
                Images(root,item,rel,"normal");
                items.push_back(std::move(item));
            }
        }
        std::stable_sort(items.begin(),items.end(),[](const auto& a,const auto& b){
            if (a.art.button!=b.art.button) return a.art.button;
            if (a.art.button) return false;
            return a.name<b.name;
        });
        if (keys.empty()) throw std::runtime_error("No button styles installed.");
        error.clear();
        return true;
    }
    catch (const std::exception& e) {error=e.what();items.clear();return false;}
}

bool ScreenPackLibrary::Add(const std::string& root,ScreenAuthoringSession& session,
    const ScreenPackItem& item,ScreenRect bounds,StableId& created,std::string& error)
{
    ScreenWidget w;
    w.kind=item.art.button?ScreenWidgetKind::Button:ScreenWidgetKind::Image;
    w.name=item.name;
    w.text=item.art.button?"Button":"";
    w.rect=bounds;
    w.enabled=item.art.button;
    w.style=MakeScreenWidgetStyleTemplate(w.kind,bounds.height);
    w.imageFit=item.art.IsSliced()?ScreenImageFit::Stretch:ScreenImageFit::Contain;
    Paint(w,&item);
    auto next=session;
    if (!(item.art.button ? next.CreateButtonWithUniqueAction(std::move(w),created,error) :
        next.CreateWidget(std::move(w),false,created,error))) return false;
    std::vector<ProjectDocumentWrite> writes;
    if (!PrepareFiles(root,item.files,writes,error) || !Commit(root,writes,error)) return false;
    session=std::move(next);
    return true;
}

bool ScreenPackLibrary::Preview(const std::string& root,const ScreenAuthoringSession& session,
    const ScreenPackItem* style,ScreenPackScope scope,const StableId& selected,
    ScreenPackPlan& plan,std::string& error,const std::vector<ScreenPackItem>* collection)
{
    plan={};
    if (!session.IsLoaded() || root.empty()) {error="Open a project screen first.";return false;}
    if (scope==ScreenPackScope::Project && session.IsDirty())
    {error="Save pending changes before applying a project theme.";return false;}
    plan.root=root;
    plan.scope=scope;
    plan.project=session.ProjectId();
    plan.active=session.Document().envelope.documentId;
    plan.revision=session.Revision();
    std::map<std::string,const ScreenPackItem*> equivalents;
    if (style && style->art.button && collection && scope!=ScreenPackScope::Selection)
        for (const auto& alternative:*collection)
            if (!alternative.art.button && alternative.genre==style->genre)
                equivalents.emplace(ArtworkKey(alternative.art),&alternative);
    const auto consider=[&](ScreenPackChange change)
    {
        auto& doc=change.preview;
        std::size_t count=0;
        for (auto& widget:doc.widgets)
        {
            const bool single=scope==ScreenPackScope::Selection;
            if (single && widget.id!=selected) continue;
            const bool image=widget.kind==ScreenWidgetKind::Image;
            const bool button=widget.kind==ScreenWidgetKind::Button || widget.kind==ScreenWidgetKind::Toggle;
            if (image && (!style || (single && style->art.button) || widget.video || widget.carousel ||
                widget.cameraSource || widget.navigation || widget.hurt)) continue;
            if (!image && (!button || (style && !style->art.button))) continue;
            ScreenPackArtwork existing;
            const auto& s=widget.style;
            const bool managed=ScreenPackArtwork::Parse(s.normal.imageResourcePath,existing);
            if (!style && (!managed || !existing.button)) continue;
            const auto* replacement=style;
            if (!single)
            {
                // Preserve authored image buttons, linked components and gameplay slots.
                if (widget.component || widget.actionId.rfind("inventory.",0)==0 ||
                    (widget.themeOverrides&8)==0) continue;
                if (image)
                {
                    if (!managed || existing.button || widget.resourcePath!=s.normal.imageResourcePath) continue;
                    const auto alt=equivalents.find(ArtworkKey(existing));
                    if (alt==equivalents.end() || alt->second->Image()==widget.resourcePath) continue;
                    replacement=alt->second;
                }
                // Never replace a hand-edited mix of visual states during a bulk change.
                const auto compatible=[&](const ScreenVisualState& state,const char* name)
                {
                    return managed ? state.imageResourcePath==existing.Texture(image?"normal":name)
                                   : state.imageResourcePath.empty();
                };
                if (!compatible(s.normal,"normal") || !compatible(s.hover,"hover") ||
                    !compatible(s.pressed,"pressed") || !compatible(s.focused,"focus") ||
                    !compatible(s.disabled,"disabled")) continue;
            }
            Paint(widget,replacement);
            if (replacement && !plan.files.count(replacement->Image()))
                plan.files.insert(replacement->files.begin(),replacement->files.end());
            ++count;
        }
        if (!count) return true;
        if (!ValidateScreenDocument(doc,plan.project,error)) return false;
        plan.controls+=count;
        plan.changes.push_back(std::move(change));
        return true;
    };
    if (!consider({session.FilePath(),session.persistedBytes_,{},session.Document()})) return false;
    if (scope==ScreenPackScope::Project)
    {
        const auto catalogue=EnumerateProjectScreenLibrary(root,plan.project);
        if (!catalogue.succeeded || !catalogue.diagnostics.empty())
        {error=catalogue.succeeded ? catalogue.diagnostics.front():catalogue.error;return false;}
        for (const auto& entry:catalogue.screens)
        {
            if (entry.documentId==plan.active) continue;
            ScreenPackChange change;
            std::string hint;
            if (!ResolveProjectScreenLibraryDocument(root,plan.project,entry.documentId,entry.pathHint,
                    change.preview,change.file,hint,error) ||
                !ReadAuthoringDocumentSnapshot(change.file,change.before,error) ||
                !ReadScreenDocument(change.file,plan.project,change.preview,error) ||
                change.preview.envelope.documentId!=entry.documentId ||
                !MatchesAuthoringDocumentSnapshot(change.file,change.before,error) ||
                !consider(std::move(change))) return false;
        }
    }
    if (!plan.controls)
    {
        error=!style?"No themed controls to reset.":scope==ScreenPackScope::Selection?
            "Select a matching button, toggle or image first.":"No eligible controls. Custom artwork is protected.";
        return false;
    }
    error.clear();
    return true;
}

bool ScreenPackLibrary::Apply(ScreenAuthoringSession& session,ScreenPackPlan& plan,
                             std::string& error,ProjectDocumentTransactionHook hook)
{
    try
    {
        if (!session.IsLoaded() || session.Revision()!=plan.revision || session.ProjectId()!=plan.project ||
            session.Document().envelope.documentId!=plan.active || plan.changes.empty())
        {error="The screen changed. Preview the theme again.";return false;}
        std::vector<ProjectDocumentWrite> writes;
        if (!PrepareFiles(plan.root,plan.files,writes,error)) return false;
        if (plan.scope!=ScreenPackScope::Project)
        {
            auto next=session;
            if (!next.CommitMutation(plan.changes.front().preview,error) ||
                !Commit(plan.root,writes,error,std::move(hook))) return false;
            session=std::move(next);
            return true;
        }
        if (session.IsDirty()) {error="Save the current screen first.";return false;}
        for (auto& change:plan.changes)
        {
            if (!Encode(change,error)) return false;
            writes.push_back({change.file,change.after,{}});
        }
        for (const auto& change:plan.changes)
        {
            if (!MatchesAuthoringDocumentSnapshot(change.file,change.before,error) ||
                !PreserveScreenUpgradeOriginal(change.file,change.preview,error)) return false;
        }
        if (!Commit(plan.root,writes,error,std::move(hook))) return false;
        return session.Reload(error);
    }
    catch (const std::exception& e) {error=e.what();return false;}
}

bool ScreenPackLibrary::UndoProject(ScreenAuthoringSession& session,const ScreenPackPlan& plan,std::string& error)
{
    if (!session.IsLoaded() || session.ProjectId()!=plan.project || session.IsDirty() ||
        plan.scope!=ScreenPackScope::Project || plan.changes.empty())
    {error="Save pending edits before restoring the last project theme.";return false;}
    std::vector<ProjectDocumentWrite> writes;
    for (const auto& change:plan.changes)
    {
        if (change.after.empty() || !MatchesAuthoringDocumentSnapshot(change.file,change.after,error)) return false;
        writes.push_back({change.file,change.before,{}});
    }
    return Commit(plan.root,writes,error) && session.Reload(error);
}
}
