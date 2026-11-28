if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Conveyor",
        category = "Movement",
        description = "Moves nearby player and a selected physics load along an authored belt velocity.",
        role = "ACTION",
        properties = {
            {name = "velocity", label = "Velocity", type = "vector3", default = {x = 1.5, y = 0, z = 0}},
            {name = "half_extents", label = "Half Extents", type = "vector3", default = {x = 2, y = 0.8, z = 3}},
            {name = "load", label = "Load", type = "entity"},
        }
    })
end

local function inside(p,c,h)
    return p and math.abs(p.x-c.x)<=h.x and math.abs(p.y-c.y)<=h.y and math.abs(p.z-c.z)<=h.z
end
return {
    on_start=function(self) self.running=true end,
    on_event=function(self,event)
        if event.name=="start" then self.running=true elseif event.name=="stop" then self.running=false end
    end,
    on_update=function(self,dt)
        if not self.running then return end
        local c=renegade.transform.get_world_position(self.entity)
        if not c then return end
        local v,h=self.properties.velocity,self.properties.half_extents
        if renegade.player.is_present() and inside(renegade.player.get_position(),c,h) then
            renegade.player.set_velocity(v)
        end
        local load=self.properties.load
        if load and renegade.entity.is_valid(load) and inside(renegade.transform.get_world_position(load),c,h) then
            renegade.physics.set_velocity(load,v)
        end
    end
}
