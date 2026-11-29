if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Switch Sequence",
        category = "Puzzles",
        description = "Send step events with the switch names as payloads in the specified order. Send reset to rearm.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "sequence", label = "Sequence", type = "string", default = "red,blue,green"},
            {name = "completion", label = "Completion", type = "string", default = "open"},
            {name = "mistake", label = "Mistake", type = "string", default = "incorrect"},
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
        self.steps = {}
        for token in self.properties.sequence:gmatch("[^,]+") do
            local name = token:match("^%s*(.-)%s*$")
            if name ~= "" then self.steps[#self.steps + 1] = name end
        end
        self.index = 1
    end,
    on_event = function(self, event)
        if event.name == "reset" then self.index = 1; return end
        if event.name ~= "step" or not self.steps[self.index] then return end
        if event.payload ~= self.steps[self.index] then
            self.index = 1
            send(self, self.properties.mistake)
            return
        end
        self.index = self.index + 1
        if not self.steps[self.index] then send(self, self.properties.completion) end
    end
}
