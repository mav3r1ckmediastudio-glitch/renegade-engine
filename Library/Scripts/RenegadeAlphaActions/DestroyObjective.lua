if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Destroy Targets Objective",
        category = "Objectives",
        description = "Counts distinct event senders and sends completion to a target. Send reset for a new round.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "required", label = "Required Count", type = "integer", default = 3, min = 1, max = 1024},
            {name = "completion", label = "Completion", type = "string", default = "complete"},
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
    on_start=function(self) self.seen={};self.count=0 end,
    on_event=function(self,event)
        if event.name=="reset" then self.seen={};self.count=0;return end
        if event.name~="destroyed" or self.count>=self.properties.required then return end
        local sender=event.sender
        if not sender then return end
        for _,previous in ipairs(self.seen) do
            if renegade.entity.equals(sender,previous) then return end
        end
        self.seen[#self.seen+1]=sender
        self.count=self.count+1
        if self.count==self.properties.required then send(self,self.properties.completion) end
    end
}
