if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Flickering Light",
        category = "Lighting",
        description = "Attach to a light. Use on and off events to start or stop its lighting pattern.",
        role = "ACTION",
        properties = {
            {name = "frequency", label = "Frequency", type = "float", default = 1.2, min = 0.01, max = 3600},
            {name = "start_on", label = "Start On", type = "boolean", default = true},
            {name = "depth", label = "Flicker Strength", type = "float", default = 0.8, min = 0, max = 1},
        }
    })
end

local function restore(self)
    if self.light then renegade.light.set_state(self.entity,self.light) end
end

return {
    on_start = function(self)
        self.light = assert(renegade.light.get_state(self.entity))
        self.phase = 0
        self.enabled = self.properties.start_on
    end,
    on_event = function(self,event)
        if event.name == "on" then self.enabled = true
        elseif event.name == "off" then self.enabled = false; restore(self) end
    end,
    on_update = function(self, dt)
        if not self.enabled then return end
        self.phase = (self.phase + dt * self.properties.frequency) % 100
        local t = self.phase * 2 * math.pi
        local state = {}
        for k,v in pairs(self.light) do state[k] = v end
        state.intensity = self.light.intensity * (1 - self.properties.depth * (.5 + .25 * math.sin(t * 7.1) + .25 * math.sin(t * 11.9)))
        assert(renegade.light.set_state(self.entity,state))
    end,
    on_stop = restore
}
