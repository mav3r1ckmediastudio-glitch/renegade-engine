#include "renegade/bridge/ScreenPackLibrary.h"
#include "renegade/bridge/ScreenLibraryService.h"
#include "renegade/bridge/AuthoringDocumentSnapshot.h"
#include <filesystem>
#include <iostream>
#include <fstream>
#include <stdexcept>

using namespace renegade::bridge;
namespace fs=std::filesystem;

int main(int argc,char** argv)
{
    const auto root=fs::temp_directory_path()/("Renegade-ScreenPacks-"+GenerateStableId());
    const auto project=GenerateStableId();
    const auto dir=root.generic_u8string();
    fs::create_directories(root/"Content");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    std::string error;
    int checks=0;
    auto expect=[&](bool ok,const std::string& label)
    {
        if (!ok) throw std::runtime_error(label+" "+error);
        ++checks;
    };
    try
    {
        ScreenPackArtwork art;
        expect(!ScreenPackArtwork::Parse("Content/UI/MyButtons/normal.png",art),"Custom art");
        expect(!ScreenPackArtwork::Parse("Content/UI/GenreUI/v1/demo/b-4-4--2-4/normal.png",art),"Negative inset");
        const auto tiny=ScreenSliceAxis(17,22,14);
        expect(tiny[1]<=tiny[2] && tiny[0]==0 && tiny[3]==17,"Tiny bounds");
        const auto wide=ScreenSliceAxis(380,12,21);
        expect(wide[1]==12 && wide[2]==359,"Preserve corners");
        ScreenPackItem item;
        if (argc>1)
        {
            for (const char* genre:{"Military","Unknown Signal Horror","Cyberpunk","Fantasy"})
            {
                std::vector<ScreenPackItem> items;
                expect(ScreenPackLibrary::Scan(argv[1],genre,items,error),genre);
                int buttons=0;
                for (const auto& i:items)
                {
                    expect(ScreenPackArtwork::Parse(i.Image(),art),"Image identity");
                    if (i.art.button)
                    {
                        ++buttons;
                        expect(i.files.size()==14 && art.IsSliced(),"Six states, two densities and two cues");
                    }
                    else expect(i.files.size()==2,"Density pair");
                }
                expect(buttons==(std::string(genre)=="Fantasy"?8:5),"All button families");
                item=items.front();
            }
        }
        else
        {
            // Baseline CI has no dependency on distribution-only art.
            item.name="Preview";item.art.button=true;item.genre="demo";
            item.art.folder="Content/UI/GenreUI/v1/demo/sample/b-2-2-2-2/";
            const auto file=root/"input.png";
            std::ofstream(file,std::ios::binary)<<"test content";
            for (const char* name:{"normal","hover","pressed","focus","disabled","selected"})
                for (bool hd:{false,true}) item.files[item.art.Texture(name,hd)]=file.generic_u8string();
            for (auto cue:{"hover.wav","button_press.wav"}) item.files[item.art.folder+cue]=file.generic_u8string();
        }
        auto a=CreateProjectScreenLibraryDocument(dir,project,ScreenUsage::Menu);
        auto b=CreateProjectScreenLibraryDocument(dir,project,ScreenUsage::Modal);
        expect(a.succeeded && b.succeeded,"Menu and modal");
        ScreenAuthoringSession session;
        expect(session.Open((root/a.pathHint).generic_u8string(),project,error),"Open");
        const auto original=session.Document();
        const auto id=original.widgets.front().id;
        ScreenPackPlan plan;
        auto preview=[&](ScreenPackScope scope){
            return ScreenPackLibrary::Preview(dir,session,&item,scope,id,plan,error);
        };
        expect(preview(ScreenPackScope::Selection) && !session.IsDirty() && !fs::exists(root/item.Image()),"No preview writes");
        expect(ScreenPackLibrary::Apply(session,plan,error),"Apply");
        expect(session.FindWidget(id)->style.hover.imageResourcePath==item.art.Texture("hover"),"Hover image");
        expect(session.FindWidget(id)->actionId==original.widgets.front().actionId &&
            session.Document().focusOrder==original.focusOrder,"Preserve routing");
        expect(session.Undo(error) && session.FindWidget(id)->style.normal.imageResourcePath.empty(),"Undo");
        expect(!ScreenPackLibrary::Apply(session,plan,error),"Stale preview");
        expect(preview(ScreenPackScope::Project) && plan.controls==2,"Preview all");
        auto fail=[](ProjectDocumentTransactionStage phase,std::size_t index,const std::string&,std::string&){
            return phase==ProjectDocumentTransactionStage::AfterReplace && index==0 ?
                ProjectDocumentTransactionHookAction::Fail : ProjectDocumentTransactionHookAction::Continue;
        };
        expect(!ScreenPackLibrary::Apply(session,plan,error,fail),"Injected failure");
        for (const auto& c:plan.changes) expect(MatchesAuthoringDocumentSnapshot(c.file,c.before,error),"No partial writes");
        expect(preview(ScreenPackScope::Project) && ScreenPackLibrary::Apply(session,plan,error),"Commit all");
        expect(session.Reload(error) && session.FindWidget(id)->style.pressed.imageResourcePath==
            item.art.Texture("pressed"),"Reopen");
        expect(ScreenPackLibrary::UndoProject(session,plan,error),"Project undo");
        for (const auto& c:plan.changes) expect(MatchesAuthoringDocumentSnapshot(c.file,c.before,error),"Exact undo");
        expect(preview(ScreenPackScope::Screen) && ScreenPackLibrary::Apply(session,plan,error),"Local style");
        expect(ScreenPackLibrary::Preview(dir,session,nullptr,ScreenPackScope::Screen,{},plan,error) &&
            ScreenPackLibrary::Apply(session,plan,error) && session.FindWidget(id)->style.normal.imageResourcePath.empty(),
            "Default resets managed buttons");
        expect(session.Undo(error) && session.Undo(error),"Restore local baseline");
        const auto frame=[&](std::string genre)
        {
            ScreenPackItem image;
            image.genre=genre;
            image.name="Frame";
            image.art.folder="Content/UI/GenreUI/v1/"+genre+"/abcdef/i-0-0-0-0/";
            for (bool high:{false,true}) image.files[image.art.Texture("normal",high)]=item.files.at(item.art.Texture("normal",high));
            return image;
        };
        const auto start=frame("other");
        const std::vector<ScreenPackItem> alternatives{frame(item.genre)};
        StableId image;
        expect(ScreenPackLibrary::Add(dir,session,start,{40,60,150,70},image,error),"Place image");
        expect(ScreenPackLibrary::Preview(dir,session,&item,ScreenPackScope::Screen,{},plan,error,&alternatives) &&
            plan.controls==2 && plan.files.size()==16 && ScreenPackLibrary::Apply(session,plan,error) &&
            session.FindWidget(image)->resourcePath==alternatives.front().Image(),"Match image by logical key");
        expect(session.Undo(error) && session.FindWidget(image)->resourcePath==start.Image() &&
            session.Undo(error) && session.FindWidget(image)==nullptr,"Undo themed image and original drop");
        ScreenWidget custom=original.widgets.front();
        custom.id={};
        custom.name="Custom";
        custom.style.hover.imageResourcePath="Content/UI/Own.png";
        StableId keep;
        expect(session.CreateButtonWithUniqueAction(custom,keep,error),"Custom button");
        expect(preview(ScreenPackScope::Screen) && plan.controls==1 && ScreenPackLibrary::Apply(session,plan,error) &&
            session.FindWidget(keep)->style.hover.imageResourcePath=="Content/UI/Own.png","Preserve custom hover");
        expect(session.Undo(error) && session.Undo(error),"Undo custom test");
        expect(preview(ScreenPackScope::Project),"New preview");
        std::ofstream(root/b.pathHint,std::ios::app)<<"\n";
        expect(!ScreenPackLibrary::Apply(session,plan,error),"Detect external edit");
        expect(MatchesAuthoringDocumentSnapshot(plan.changes.front().file,plan.changes.front().before,error),"Guard active screen");
        std::cout<<"Screen packs passed "<<checks<<" checks\n";
        return 0;
    }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
