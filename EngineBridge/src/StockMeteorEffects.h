#pragma once

#include "renegade/bridge/ParticleEffectService.h"

namespace renegade::bridge
{
    inline ParticleEffect MakeStockMeteorEffect(bool impact)
    {
        ParticleEffect effect;
        effect.id = GenerateStableId();
        effect.name = impact ? "Meteor Impact" : "Meteor Trail";

        ParticleEffectLayer flame;
        flame.id = GenerateStableId();
        flame.name = "Fire";
        flame.emitter = MakeNewParticleEmitterState();
        flame.material.blendMode = wi::enums::BLENDMODE_ADDITIVE;
        flame.emitter.emitCount = impact ? 0.f : 90.f;
        flame.emitter.burstOnCreate = impact ? 100 : 12;
        flame.emitter.size = impact ? 1.4f : .85f;
        flame.emitter.life = impact ? .85f : .32f;
        flame.emitter.randomLife = .15f;
        flame.emitter.velocity.y = impact ? 4.f : 1.f;
        flame.emitter.color = {1.f,.33f,.045f,1.f};
        flame.emitter.emissiveColor = {1.f,.16f,.012f};
        flame.emitter.emissiveStrength = 4.f;
        flame.shape.type = ParticleShapeType::Sphere;
        flame.shape.radius = impact ? 1.7f : .45f;
        effect.layers.push_back(flame);

        ParticleEffectLayer smoke;
        smoke.id = GenerateStableId();
        smoke.name = "Smoke";
        smoke.emitter = MakeNewParticleEmitterState();
        smoke.material.blendMode = wi::enums::BLENDMODE_ALPHA;
        smoke.emitter.emitCount = impact ? 0.f : 30.f;
        smoke.emitter.burstOnCreate = impact ? 90 : 0;
        smoke.emitter.size = impact ? 2.1f : .6f;
        smoke.emitter.life = impact ? 3.2f : .8f;
        smoke.emitter.velocity.y = impact ? 2.5f : .5f;
        smoke.emitter.color = {.21f,.16f,.13f,.55f};
        smoke.shape.type = impact ? ParticleShapeType::Ring : ParticleShapeType::Sphere;
        smoke.shape.radius = impact ? 3.f : .4f;
        smoke.sizeVariation = .45f;
        effect.layers.push_back(smoke);
        return effect;
    }
}
