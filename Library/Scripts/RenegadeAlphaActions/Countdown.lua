if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Countdown",
        role = "ACTION",
        category = "Objectives",
        description = "Send start, restart or cancel. Fires a targeted event when time runs out.",
        properties = {
            { name = "seconds", label = "Duration", type = "float", default = 10, min = 0.1, max = 3600 },
            { name = "target", label = "Completion Target", type = "entity" },
            { name = "completion", label = "Completion Event", type = "string", default = "activate" },
            { name = "automatic", label = "Start Automatically", type = "boolean", default = false }
        }
    })
end
return {
    on_start = function(self)
        if self.properties.automatic then self.remaining = self.properties.seconds end
    end,
    on_event = function(self, event)
        if event.name == "cancel" then
            self.remaining = nil
        elseif event.name == "restart" or (event.name == "start" and not self.remaining) then
            self.remaining = self.properties.seconds
        end
    end,
    on_update = function(self, dt)
        if not self.remaining then return end
        self.remaining = self.remaining - dt
        if self.remaining <= 0 then
            self.remaining = nil
            if self.properties.target and renegade.entity.is_valid(self.properties.target) then
                renegade.events.send(self.properties.target, self.properties.completion, "")
            end
        end
    end
}
