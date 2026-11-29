if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Trip Alarm",
        category = "Traps",
        description = "A physics body crossing the line between two markers activates the target. Clearing the line rearms the alarm.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "beam_start", label = "Beam Start", type = "entity"},
            {name = "beam_end", label = "Beam End", type = "entity"},
            {name = "alarm", label = "Alarm", type = "string", default = "activate"},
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
    on_update=function(self,dt)
        local a,b=self.properties.beam_start,self.properties.beam_end
        if not a or not b then return end
        local start=renegade.transform.get_world_position(a)
        local finish=renegade.transform.get_world_position(b)
        if not start or not finish then return end
        local hit=renegade.physics.raycast(start,finish)~=nil
        if hit and not self.blocked then send(self,self.properties.alarm) end
        self.blocked=hit
    end
}
