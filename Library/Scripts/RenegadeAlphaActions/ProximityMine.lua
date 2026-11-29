if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Proximity Mine",
        category = "Traps",
        description = "Arms on level start. Warns on entry and triggers a burst and distance-scaled player damage at detonation.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "fuse", label = "Fuse", type = "float", default = 0.8, min = 0.01, max = 3600},
            {name = "blast_radius", label = "Blast Radius", type = "float", default = 5, min = 0.01, max = 3600},
            {name = "damage", label = "Damage", type = "float", default = 35, min = 0.01, max = 3600},
            {name = "target", label = "Target", type = "entity"},
            {name = "effect", label = "Effect", type = "string", default = "builtin:meteor-impact"},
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

local function detonate(self)
    local c=assert(renegade.transform.get_world_position(self.entity))
    self.fx=assert(renegade.particles.spawn(self.properties.effect,c))
    self.after=4; self.spent=true
    local p=renegade.player.get_position()
    if p then
        local dx,dy,dz=p.x-c.x,p.y-c.y,p.z-c.z
        local gain=1-math.sqrt(dx*dx+dy*dy+dz*dz)/self.properties.blast_radius
        if gain>0 then renegade.player.change_health(-gain*self.properties.damage) end
    end
    send(self,"detonated")
end
return {
    on_start=function(self) self.armed=true end,
    on_event=function(self,event)
        if event.name=="disarm" then self.armed=false;self.fuse=nil
        elseif event.name=="arm" then self.armed=true end
    end,
    on_update=function(self,dt)
        if self.fx then
            self.after=self.after-dt
            if self.after<=0 then renegade.particles.destroy(self.fx);self.fx=nil end
            return
        end
        if self.spent or not self.armed then return end
        if not self.fuse and nearby(self) then self.fuse=self.properties.fuse;send(self,"mine.warning") end
        if self.fuse then self.fuse=self.fuse-dt;if self.fuse<=0 then detonate(self) end end
    end,
    on_stop=function(self) if self.fx then renegade.particles.destroy(self.fx) end end
}
