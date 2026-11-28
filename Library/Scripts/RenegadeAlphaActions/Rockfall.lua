if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Rockfall",
        category = "Traps",
        description = "Send release to break an overhead destructible cluster after its warning delay.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "delay", label = "Delay", type = "float", default = 1.5, min = 0.01, max = 3600},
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
    on_event = function(self,event)
        if event.name == "release" and not self.spent and not self.remaining then
            self.remaining = self.properties.delay
            send(self,"rockfall.warning")
        end
    end,
    on_update = function(self,dt)
        if not self.remaining then return end
        self.remaining = self.remaining - dt
        if self.remaining <= 0 then
            self.remaining = nil
            assert(renegade.physics.break_destructible(self.entity))
            self.spent = true
            send(self,"rockfall.released")
        end
    end
}
