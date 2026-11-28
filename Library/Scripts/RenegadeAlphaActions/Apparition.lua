if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Proximity-Triggered Apparition",
        category = "Horror",
        description = "Reveals its authored model briefly and plays the configured sound. Trigger by event or nearby player.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "duration", label = "Duration", type = "float", default = 1.5, min = 0.01, max = 3600},
            {name = "sound", label = "Sound", type = "entity"},
            {name = "proximity", label = "Proximity Trigger", type = "boolean", default = true},
            {name = "repeatable", label = "Repeatable", type = "boolean", default = false},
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

local function reveal(self)
    if self.remaining or (self.seen and not self.properties.repeatable) then return end
    self.seen=true;self.remaining=self.properties.duration
    assert(renegade.transform.set_local_scale(self.entity,self.scale))
    if self.properties.sound and renegade.entity.is_valid(self.properties.sound) then renegade.audio.play(self.properties.sound) end
end
return {
    on_start=function(self)
        self.scale=assert(renegade.transform.get_local_scale(self.entity))
        assert(renegade.transform.set_local_scale(self.entity,{x=0,y=0,z=0}))
    end,
    on_event=function(self,event) if event.name=="activate" then reveal(self) end end,
    on_update=function(self,dt)
        if self.properties.proximity then
            local inside=nearby(self)
            if inside and not self.inside then reveal(self) end
            self.inside=inside
        end
        if not self.remaining then return end
        self.remaining=self.remaining-dt
        if self.remaining<=0 then self.remaining=nil; renegade.transform.set_local_scale(self.entity,{x=0,y=0,z=0}) end
    end,
    on_stop=function(self)
        if self.scale then renegade.transform.set_local_scale(self.entity,self.scale) end
    end
}
