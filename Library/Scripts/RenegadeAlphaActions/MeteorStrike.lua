if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Meteor Strike",
        role = "ACTION",
        category = "Effects",
        description = "Send strike to the landing marker to launch a meteor towards it.",
        properties = {
            { name = "flight", label = "Flight Effect", type = "string", default = "builtin:meteor-trail" },
            { name = "impact", label = "Impact Effect", type = "string", default = "builtin:meteor-impact" },
            { name = "offset", label = "Approach Offset", type = "vector3", default = {x=-32, y=48, z=8} },
            { name = "seconds", label = "Flight Time", type = "float", default = 2.5, min = 0.1, max = 30 },
            { name = "linger", label = "Impact Duration", type = "float", default = 4, min = 0.1, max = 30 },
            { name = "shake_radius", label = "Shake Radius", type = "float", default = 48, min = .1, max = 500 },
            { name = "shake_strength", label = "Shake Strength", type = "float", default = .25, min = 0, max = 1 },
            { name = "scorch", label = "Scorch Size", type = "float", default = 3, min = .1, max = 50 },
            { name = "sound", label = "Impact Sound Source", type = "entity" },
            { name = "target", label = "Impact Event Target", type = "entity" },
            { name = "automatic", label = "Strike On Start", type = "boolean", default = false }
        }
    })
end
local function position(self, remaining)
    local p, d = self.landing, self.properties.offset
    return {x=p.x+d.x*remaining, y=p.y+d.y*remaining, z=p.z+d.z*remaining}
end

local function launch(self)
    if self.trail or self.cloud then return end
    self.landing = assert(renegade.transform.get_world_position(self.entity))
    self.age = 0
    self.trail = assert(renegade.particles.spawn(self.properties.flight, position(self, 1)))
end

local function clear(self)
    if self.trail then renegade.particles.destroy(self.trail) end
    if self.cloud then renegade.particles.destroy(self.cloud) end
    self.trail, self.cloud = nil, nil
end

return {
    on_start = function(self)
        if self.properties.automatic then launch(self) end
    end,
    on_event = function(self, event)
        if event.name == "strike" then launch(self) end
    end,
    on_update = function(self, dt)
        if not self.trail and not self.cloud then return end
        self.age = self.age + dt
        if self.trail then
            local remaining = math.max(0, 1-self.age/self.properties.seconds)
            local pose = position(self, remaining)
            if self.properties.flight == "builtin:meteor-trail" then
                local angle = self.age * .95
                pose.qx, pose.qy = .8 * math.sin(angle), .6 * math.sin(angle)
                pose.qz, pose.qw = 0, math.cos(angle)
            end
            assert(renegade.particles.set_transform(self.trail, pose))
            if remaining > 0 then return end
            clear(self)
            self.age = 0
            self.cloud = assert(renegade.particles.spawn(self.properties.impact, self.landing))
            if renegade.camera and renegade.player.is_present() then
                local p = renegade.player.get_position()
                if p then
                    local dx,dy,dz = p.x-self.landing.x,p.y-self.landing.y,p.z-self.landing.z
                    local gain = 1-math.sqrt(dx*dx+dy*dy+dz*dz)/self.properties.shake_radius
                    if gain > 0 then renegade.camera.shake(gain*self.properties.shake_strength,.7) end
                end
            end
            local target, sound = self.properties.target, self.properties.sound
            local custom_sound = sound and renegade.entity.is_valid(sound)
            if renegade.effects then
                renegade.effects.ground_impact(self.landing, self.properties.scorch, not custom_sound)
            end
            if custom_sound then renegade.audio.play(sound) end
            if target and renegade.entity.is_valid(target) then
                renegade.events.send(target, "meteor.impact", "")
            end
        elseif self.age >= self.properties.linger then
            clear(self)
        end
    end,
    on_stop = clear
}
