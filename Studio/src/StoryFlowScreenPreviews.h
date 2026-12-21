#pragma once

#include "renegade/bridge/ScreenService.h"
#include "renegade/bridge/WindowsGameBuildProjectService.h"
#include "renegade/screen/ScreenRenderer.h"
#include <WickedEngine.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

namespace renegade::studio
{
    // A small, input-free instance of the UI Designer renderer. Retain only
    // the resulting texture once the font atlas has had a frame to update.
    class StoryFlowScreenPreviews
    {
        using Id = bridge::StableId;
        struct Frame
        {
            wi::RenderPath2D path;
            screen::ScreenRenderer renderer;
            unsigned draws = 0;
            ~Frame() { renderer.Reset(path); }

            bool Load(bridge::ScreenDocument& document, const std::string& root, std::string& error)
            {
                // Keep authored images, widgets and text. A thumbnail must
                // never launch a level camera, start a video or play its audio.
                for (auto& widget : document.widgets)
                {
                    widget.video.reset();
                    widget.cameraSource.reset();
                }
                const float w = document.designWidth, h = document.designHeight;
                if (!(w > 0 && h > 0 && std::isfinite(w) && std::isfinite(h))) return false;
                const float scale = 640.f / std::max(w, h);
                const auto width = static_cast<uint32_t>(std::max(1.f, std::round(w * scale)));
                const auto height = static_cast<uint32_t>(std::max(1.f, std::round(h * scale)));
                path.init(width, height);
                renderer.SetInputEnabled(false);
                renderer.SetViewport({0, 0, float(width), float(height)});
                if (!renderer.Load(document, root, path, {}, error)) return false;
                path.Update(0.f);
                path.PreRender();
                return path.GetRenderResult2D().IsValid();
            }
        };

        struct Entry
        {
            std::unique_ptr<Frame> frame;
            wi::graphics::Texture texture;
            bool visible = false;
        };
        std::unordered_map<Id, Entry> entries_;
        bool created_ = false;

    public:
        void Clear() { entries_.clear(); }

        void BeginUpdate()
        {
            created_ = false;
            for (auto& pair : entries_) pair.second.visible = false;
        }

        // Bound the work of opening a large timeline. Moving or zooming a
        // card reuses its texture. Missing assets retry on explicit refresh.
        void Request(const std::string& root, const Id& project, const Id& documentId,
            const std::string& hint)
        {
            auto it = entries_.find(documentId);
            if (it != entries_.end())
            {
                it->second.visible = true;
                return;
            }
            if (created_ || wi::backlog::isActive()) return;
            created_ = true;
            auto& entry = entries_[documentId];
            entry.visible = true;
            std::string file, error;
            bridge::ScreenDocument document;
            auto frame = std::make_unique<Frame>();
            if (root.empty() || documentId.empty() ||
                !bridge::ResolveRuntimeScreenDocumentPath(root, project, documentId, hint, file, error) ||
                !bridge::ReadScreenDocument(file, project, document, error) ||
                document.envelope.documentId != documentId ||
                !frame->Load(document, root, error))
            {
                wi::backlog::post("Journey screen preview unavailable for " + hint + ". " + error,
                    wi::backlog::LogLevel::Warning);
                return;
            }
            entry.texture = frame->path.GetRenderResult2D();
            entry.frame = std::move(frame);
        }

        const wi::graphics::Texture* Find(const Id& id) const
        {
            const auto entry = entries_.find(id);
            return entry == entries_.end() ? nullptr : &entry->second.texture;
        }

        void EndUpdate()
        {
            for (auto it = entries_.begin(); it != entries_.end();)
            {
                if (!it->second.visible) it = entries_.erase(it);
                else
                {
                    auto& frame = it->second.frame;
                    if (frame && frame->draws >= 2) frame.reset();
                    ++it;
                }
            }
        }

        void Render() const
        {
            // Record off-screen passes before Story Flow opens its own pass.
            for (const auto& pair : entries_)
            {
                const auto& frame = pair.second.frame;
                if (frame && frame->draws < 2)
                {
                    frame->path.Render();
                    ++frame->draws;
                }
            }
        }
    };
}
