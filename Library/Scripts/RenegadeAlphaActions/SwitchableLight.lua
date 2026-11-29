if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Switchable Light",
        category = "Lighting",
        description = "Attach to a light. Accepts on, off and toggle events and preserves its authored intensity.",
        role = "ACTION",
        properties = {
            {name = "start_on", label = "Start On", type = "boolean", default = true},
        }
    })
end

local function restore(self)
    if self.light then renegade.light.set_state(self.entity,self.light) end
end

local function set(self, on)
    self.on = on
    local state = {}
    for k,v in pairs(self.light) do state[k] = v end
    state.intensity = on and self.light.intensity or 0
    assert(renegade.light.set_state(self.entity,state))
end
return {
    on_start = function(self)
        self.light = assert(renegade.light.get_state(self.entity))
        set(self,self.properties.start_on)
    end,
    on_event = function(self,event)
        if event.name == "toggle" then set(self,not self.on)
        elseif event.name == "on" then set(self,true)
        elseif event.name == "off" then set(self,false) end
    end,
    on_stop = restore
}
