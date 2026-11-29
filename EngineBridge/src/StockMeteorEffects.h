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
        if (!impact) {
            auto& fire = effect.layers[0];
            fire.shape.radius = 1.3f;
            fire.emitter.emitCount = 64.f;
            fire.emitter.size = 2.65f;
            fire.emitter.life = .68f;
            fire.emitter.randomLife = .2f;
            fire.sizeVariation = .42f;
            fire.emitter.color = {1.f,.23f,.018f,1.f};
            fire.emitter.emissiveColor = {1.f,.13f,.004f};
            fire.emitter.emissiveStrength = 2.5f;

            auto& soot = effect.layers[1];
            soot.shape.radius = 1.25f;
            soot.emitter.size = 2.8f;
            soot.emitter.emitCount = 27.f;
            soot.emitter.life = 2.4f;
            soot.emitter.randomLife = .45f;
            soot.emitter.velocity.y = 1.35f;
            soot.emitter.rotation = .48f;
            soot.emitter.color = {.027f,.024f,.024f,.95f};
            soot.lifetime.enabled = true;
            soot.lifetime.keys = {{0,.52f,{1,1,1,0}}, {.19f,.87f,{1,1,1,1}},
                {.69f,1.45f,{1,1,1,.94f}}, {1,2.1f,{1,1,1,0}}};

            auto head = fire;
            head.name = "White-hot head";
            head.id = GenerateStableId();
            head.shape.radius = 1.08f;
            head.shape.surface = true;
            head.emitter.size = 1.65f;
            head.emitter.emitCount = 180.f;
            head.emitter.burstOnCreate = 28;
            head.emitter.life = .145f;
            head.emitter.randomLife = .04f;
            head.emitter.color = {1.f,.82f,.3f,1.f};
            head.emitter.emissiveColor = {1.f,.65f,.14f};
            head.emitter.emissiveStrength = 6.f;
            effect.layers.push_back(head);

            auto sparks = head;
            sparks.name = "Embers";
            sparks.id = GenerateStableId();
            sparks.shape.radius = 2.25f;
            sparks.emitter.size = .14f;
            sparks.emitter.scaleY = 1.9f;
            sparks.emitter.emitCount = 26.f;
            sparks.emitter.burstOnCreate = 4;
            sparks.emitter.life = .8f;
            sparks.emitter.randomLife = .27f;
            sparks.emitter.normalFactor = 4.f;
            sparks.emitter.gravity.y = -1.6f;
            effect.layers.push_back(sparks);
        }
        if (impact) {
            auto& fire = effect.layers[0];
            fire.shape.radius = 2.6f;
            fire.emitter.size = 3.6f;
            fire.emitter.life = 1.45f;
            fire.emitter.burstOnCreate = 51;
            fire.emitter.normalFactor = 3.5f;
            fire.emitter.velocity = {-.9f,5.4f,.45f};
            fire.sizeVariation = .55f;
            fire.lifetime.enabled = true;
            fire.lifetime.keys = {{0,.48f,{1,1,1,.78f}}, {.17f,1.f,{1,1,.8f,1}},
                {.64f,1.35f,{1,.4f,.12f,.65f}}, {1,1.65f,{.5f,.15f,.04f,0}}};

            auto& smoke = effect.layers[1];
            smoke.name = "Rising smoke";
            smoke.shape.type = ParticleShapeType::Sphere;
            smoke.shape.radius = 2.3f;
            smoke.emitter.size = 3.4f;
            smoke.emitter.burstOnCreate = 32;
            smoke.emitter.life = 3.55f;
            smoke.emitter.randomLife = .34f;
            smoke.emitter.color = {.079f,.065f,.06f,.9f};
            smoke.emitter.velocity = {-1.3f,4.5f,.6f};
            smoke.emitter.normalFactor = 2.3f;
            smoke.lifetime.enabled = true;
            smoke.lifetime.keys = {{0,.35f,{1,1,1,0}}, {.18f,.92f,{1,1,1,.8f}},
                {.58f,1.45f,{1,1,1,.94f}}, {1,1.95f,{1,1,1,0}}};

            auto flash = fire;
            flash.id = GenerateStableId();
            flash.name = "Contact flash";
            flash.emitter.size = 5.f;
            flash.emitter.life = .19f;
            flash.emitter.randomLife = .025f;
            flash.emitter.burstOnCreate = 12;
            flash.emitter.emissiveColor = {1,.78f,.38f};
            flash.emitter.color = {1,.92f,.55f,1};
            flash.emitter.emissiveStrength = 6.f;
            flash.lifetime.enabled = false;

            auto dust = smoke;
            dust.id = GenerateStableId();
            dust.name = "Ground dust";
            dust.shape.type = ParticleShapeType::Cylinder;
            dust.shape.radius = 1.7f;
            dust.shape.height = .35f;
            dust.shape.surface = true;
            dust.emitter.size = 1.9f;
            dust.emitter.velocity = {0,.7f,0};
            dust.emitter.normalFactor = 9.f;
            dust.emitter.drag = .98f;
            dust.emitter.color = {.24f,.17f,.095f,.8f};
            dust.emitter.life = 1.9f;
            dust.emitter.burstOnCreate = 47;
            dust.speedVariation = .55f;

            auto embers = flash;
            embers.id = GenerateStableId();
            embers.name = "Incandescent ejecta";
            embers.shape.radius = 1.2f;
            embers.emitter.burstOnCreate = 86;
            embers.emitter.size = .22f;
            embers.emitter.scaleY = 1.9f;
            embers.emitter.normalFactor = 10.f;
            embers.emitter.velocity = {0,7.3f,0};
            embers.emitter.gravity = {0,-12.f,0};
            embers.emitter.life = 1.32f;
            embers.emitter.randomLife = .32f;
            embers.speedVariation = .5f;
            effect.layers.push_back(flash);
            effect.layers.push_back(dust);
            effect.layers.push_back(embers);

            auto updraft = embers;
            updraft.id = GenerateStableId();
            updraft.name = "Rising embers";
            updraft.shape.type = ParticleShapeType::Cylinder;
            updraft.shape.radius = 5.2f;
            updraft.shape.surface = true;
            updraft.shape.height = .9f;
            updraft.emitter.burstOnCreate = 260;
            updraft.emitter.size = .38f;
            updraft.emitter.scaleY = 1.3f;
            updraft.emitter.velocity = {-.65f,2.9f,.28f};
            updraft.emitter.normalFactor = 3.2f;
            updraft.emitter.gravity = {-.18f,.85f,.12f};
            updraft.emitter.drag = .99f;
            updraft.emitter.life = 3.1f;
            updraft.emitter.randomLife = .65f;
            updraft.emitter.color = {1.f,.52f,.09f,1.f};
            updraft.emitter.emissiveColor = {1.f,.51f,.085f};
            updraft.emitter.emissiveStrength = 13.f;
            updraft.sizeVariation = .52f;
            updraft.speedVariation = .43f;
            updraft.lifetime.enabled = true;
            updraft.lifetime.keys = {{0,.32f,{1,1,1,0}}, {.16f,1.f,{1,1,1,1}},
                {.72f,.92f,{1,.88f,.44f,1}}, {1,.24f,{1,.22f,.04f,0}}};
            effect.layers.push_back(updraft);
        }
        return effect;
    }
}
