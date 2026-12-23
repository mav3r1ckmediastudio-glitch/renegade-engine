#pragma once
#include "renegade/bridge/ScreenAuthoringSession.h"
#include "renegade/bridge/ScreenPackArtwork.h"
#include "renegade/bridge/ProjectDocumentTransaction.h"
#include <unordered_map>

namespace renegade::bridge
{
    struct ScreenPackItem
    {
        std::string genre, name, category, key;
        ScreenPackArtwork art;
        std::unordered_map<std::string,std::string> files; // project path -> approved source
        int width=0, height=0;
        std::string Image() const { return art.Texture("normal"); }
    };

    enum class ScreenPackScope { Selection, Screen, Project };
    struct ScreenPackChange
    {
        std::string file;
        std::vector<std::uint8_t> before, after;
        ScreenDocument preview;
    };
    struct ScreenPackPlan
    {
        std::string root;
        StableId project, active;
        std::uint64_t revision=0;
        ScreenPackScope scope=ScreenPackScope::Screen;
        std::vector<ScreenPackChange> changes;
        std::unordered_map<std::string,std::string> files;
        std::size_t controls=0;
    };

    class ScreenPackLibrary
    {
    public:
        // Scan only on explicit pack selection. A missing pack never hides custom artwork.
        static bool Scan(const std::string& directory,const std::string& genre,
            std::vector<ScreenPackItem>& items,std::string& error);
        static bool Add(const std::string& root,ScreenAuthoringSession& session,
            const ScreenPackItem& item,ScreenRect bounds,StableId& created,std::string& error);
        // A null style returns managed buttons to the built-in appearance.
        static bool Preview(const std::string& root,const ScreenAuthoringSession& session,
            const ScreenPackItem* style,ScreenPackScope scope,const StableId& selected,
            ScreenPackPlan& plan,std::string& error,
            const std::vector<ScreenPackItem>* collection=nullptr);
        static bool Apply(ScreenAuthoringSession& session,ScreenPackPlan& plan,
            std::string& error,ProjectDocumentTransactionHook hook={});
        static bool UndoProject(ScreenAuthoringSession& session,const ScreenPackPlan& plan,
            std::string& error);
    };
}
