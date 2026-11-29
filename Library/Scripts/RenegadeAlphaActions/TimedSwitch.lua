if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Timed Switch",
        category = "Puzzles",
        description = "Activation opens a timed window. Using the switch again extends it.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "input_event", label = "Input Event", type = "string", default = "activate"},
            {name = "on_event", label = "On Event", type = "string", default = "open"},
            {name = "off_event", label = "Off Event", type = "string", default = "close"},
            {name = "duration", label = "Duration", type = "float", default = 5, min = 0.01, max = 3600},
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
    on_event = function(self, event)
        if event.name ~= self.properties.input_event then return end
        if not self.remaining then send(self, self.properties.on_event) end
        self.remaining = self.properties.duration
    end,
    on_update = function(self, dt)
        if not self.remaining then return end
        self.remaining = self.remaining - dt
        if self.remaining <= 0 then
            self.remaining = nil
            send(self, self.properties.off_event)
        end
    end
}
