if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Pressure Plate",
        category = "Puzzles",
        description = "Detects a player in the plate area or a physics body breaking an optional beam above it. Sends one event per state change.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "beam_start", label = "Beam Start", type = "entity"},
            {name = "beam_end", label = "Beam End", type = "entity"},
            {name = "player", label = "Detect Player", type = "boolean", default = true},
            {name = "pressed", label = "Pressed", type = "string", default = "open"},
            {name = "released", label = "Released", type = "string", default = "close"},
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
    on_start=function(self) self.pressed=false end,
    on_update=function(self,dt)
        local pressed=self.properties.player and nearby(self)
        local a,b=self.properties.beam_start,self.properties.beam_end
        if not pressed and a and b then
            local start=renegade.transform.get_world_position(a)
            local finish=renegade.transform.get_world_position(b)
            pressed=start and finish and renegade.physics.raycast(start,finish)~=nil
        end
        pressed=pressed==true
        if pressed==self.pressed then return end
        self.pressed=pressed
        send(self,pressed and self.properties.pressed or self.properties.released)
    end
}
