if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Triggered Particle Effect",
        category = "Effects",
        description = "Send play to spawn the selected effect at the owner. Send stop to remove it.",
        role = "ACTION",
        properties = {
            {name = "preset", label = "Preset", type = "string", default = "builtin:meteor-impact"},
            {name = "duration", label = "Duration", type = "float", default = 3, min = 0.01, max = 3600},
        }
    })
end

local function clear(self)
    if self.effect then renegade.particles.destroy(self.effect); self.effect = nil end
end
return {
    on_event = function(self,event)
        if event.name == "stop" then clear(self); return end
        if event.name ~= "play" then return end
        clear(self)
        self.effect = assert(renegade.particles.spawn(self.properties.preset,
            assert(renegade.transform.get_world_position(self.entity))))
        self.remaining = self.properties.duration
    end,
    on_update = function(self,dt)
        if not self.effect then return end
        self.remaining = self.remaining - dt
        if self.remaining <= 0 then clear(self) end
    end,
    on_stop = clear
}
