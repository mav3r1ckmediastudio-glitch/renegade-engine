if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Electrical Hazard",
        category = "Hazards",
        description = "Cycles on and off. Damages a nearby player only during the powered phase.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "interval", label = "Interval", type = "float", default = 1, min = 0.01, max = 3600},
            {name = "damage", label = "Damage", type = "float", default = 12, min = 0.01, max = 3600},
            {name = "active", label = "Start Enabled", type = "boolean", default = true},
            {name = "powered_seconds", label = "Powered Seconds", type = "float", default = 2, min = 0.01, max = 3600},
            {name = "off_seconds", label = "Off Seconds", type = "float", default = 1, min = 0.01, max = 3600},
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

return {
    on_start=function(self) self.active=self.properties.active;self.cooldown=0;self.phase=0 end,
    on_event=function(self,event)
        if event.name=="on" then self.active=true elseif event.name=="off" then self.active=false end
    end,
    on_update=function(self,dt)
        if not self.active then return end
        self.cooldown=math.max(0,self.cooldown-dt)
        self.phase=(self.phase+dt)%(self.properties.powered_seconds+self.properties.off_seconds)
        if self.phase>=self.properties.powered_seconds then return end
        if self.cooldown==0 and nearby(self) and renegade.player.change_health(-self.properties.damage) then
            self.cooldown=self.properties.interval
        end
    end
}
