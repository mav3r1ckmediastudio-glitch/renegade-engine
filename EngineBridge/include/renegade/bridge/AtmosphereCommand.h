#pragma once
#include "renegade/bridge/CommandService.h"

namespace renegade::bridge
{
    // Narrow edits avoid replacing other weather fields or a running preset.
    class AtmosphereCommand final : public ICommand
    {
    public:
        using Weather = wi::scene::WeatherComponent;
        enum class Field { Small, Medium, Large, Horizon };
        static XMFLOAT4 Read(const Weather& w, Field field)
        {
            const auto& layer = w.volumetricCloudParameters.layerFirst;
            if (field == Field::Small) return layer.gradientSmall;
            if (field == Field::Medium) return layer.gradientMedium;
            if (field == Field::Large) return layer.gradientLarge;
            return {w.horizon.x,w.horizon.y,w.horizon.z,w.IsOverrideFogColor() ? 1.f : 0.f};
        }
        AtmosphereCommand(wi::scene::Scene& scene, wi::ecs::Entity id, Field field, XMFLOAT4 next)
            : scene_(scene), id_(id), field_(field), after_(next) {}
        bool Execute() override
        {
            auto* w=scene_.weathers.GetComponent(id_);
            if (!w || applied_) return false;
            const auto& v=after_;
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z) || !std::isfinite(v.w)) return false;
            if (field_ != Field::Horizon &&
                !(0 <= v.x && v.x < v.y && v.y <= v.z && v.z < v.w && v.w <= 1)) return false;
            before_=Read(*w,field_);
            if (before_.x==v.x && before_.y==v.y && before_.z==v.z && before_.w==v.w) return false;
            Set(*w,v);
            applied_=true;
            return true;
        }
        bool TryUndo() override
        {
            auto* w=scene_.weathers.GetComponent(id_);
            if (!w || !applied_) return false;
            Set(*w,before_);
            applied_=false;
            return true;
        }
        void Undo() override { (void)TryUndo(); }

    private:
        void Set(Weather& w, XMFLOAT4 v) const
        {
            auto& layer=w.volumetricCloudParameters.layerFirst;
            switch (field_)
            {
            case Field::Small: layer.gradientSmall=v; break;
            case Field::Medium: layer.gradientMedium=v; break;
            case Field::Large: layer.gradientLarge=v; break;
            case Field::Horizon:
                w.horizon={v.x,v.y,v.z};
                w.SetOverrideFogColor(v.w!=0);
                break;
            }
        }
        wi::scene::Scene& scene_;
        wi::ecs::Entity id_;
        Field field_;
        XMFLOAT4 before_{},after_{};
        bool applied_=false;
    };
}
