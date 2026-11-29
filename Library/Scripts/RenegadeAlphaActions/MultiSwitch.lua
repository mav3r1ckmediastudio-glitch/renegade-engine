if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Multi-Switch Puzzle",
        category = "Puzzles",
        description = "Switches send on/off with a unique name as payload. Activates while enough distinct switches are on.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "required", label = "Required Switches", type = "integer", default = 2, min = 1, max = 64},
            {name = "activate", label = "Activate", type = "string", default = "open"},
            {name = "deactivate", label = "Deactivate", type = "string", default = "close"},
        }
    })
end

local function send(self, name)
    local target = self.properties.target
    if target and renegade.entity.is_valid(target) then
        renegade.events.send(target, name, "")
    end
end

return {
    on_start = function(self)
        self.switches = {}
        self.count = 0
    end,
    on_event = function(self, event)
        local name = event.payload
        if type(name) ~= "string" or name == "" then return end
        local before = self.count
        if event.name == "on" and not self.switches[name] then
            self.switches[name] = true
            self.count = self.count + 1
        elseif event.name == "off" and self.switches[name] then
            self.switches[name] = nil
            self.count = self.count - 1
        end
        local required = self.properties.required
        if before < required and self.count >= required then send(self, self.properties.activate) end
        if before >= required and self.count < required then send(self, self.properties.deactivate) end
    end
}
