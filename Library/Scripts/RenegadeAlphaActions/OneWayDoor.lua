if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "One-Way Door Control",
        category = "Access",
        description = "Use from the permitted world-space side to send open to the door.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "allowed_side", label = "Allowed Side", type = "vector3", default = {x = 0, y = 0, z = -1}},
            {name = "prompt", label = "Prompt", type = "string", default = "Open door"},
        }
    })
end

local function nearby(self)
    if not renegade.player.is_present() then return false end
    local player = renegade.player.get_position()
    local pos = renegade.transform.get_world_position(self.entity)
    if not pos or not player then return false end
    local dx,dy,dz = pos.x-player.x,pos.y-player.y,pos.z-player.z
    return dx*dx+dy*dy+dz*dz <= self.properties.radius*self.properties.radius
end
local function send(self, name)
    local target = self.properties.target
    if target and renegade.entity.is_valid(target) then
        renegade.events.send(target, name, "")
    end
end

return {
    on_update=function(self,dt)
        if not nearby(self) then return end
        local p=renegade.player.get_position()
        local c=renegade.transform.get_world_position(self.entity)
        local d=self.properties.allowed_side
        if (p.x-c.x)*d.x+(p.y-c.y)*d.y+(p.z-c.z)*d.z<0 then return end
        renegade.ui.show_prompt(self.properties.prompt)
        if renegade.input.was_pressed("interact") then send(self,"open") end
    end
}
