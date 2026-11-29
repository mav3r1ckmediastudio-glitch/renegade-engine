if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Ammo Pickup",
        category = "Items",
        description = "Adds rounds to the currently equipped firearm up to its magazine capacity. Remains available when full.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "rounds", label = "Rounds", type = "integer", default = 10, min = 1, max = 10000},
            {name = "target", label = "Target", type = "entity"},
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
        if self.taken or not nearby(self) then return end
        renegade.ui.show_prompt("Take ammunition")
        if renegade.input.was_pressed("interact") and renegade.player.add_ammo(self.properties.rounds) then
            self.taken=true;renegade.transform.set_local_scale(self.entity,{x=0,y=0,z=0});send(self,"collected")
        end
    end
}
