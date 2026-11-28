if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Arrow Trap",
        category = "Traps",
        description = "Attach to the moving trap mesh. An activate event starts warning, travel, hold and return; the hit radius follows the mesh.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "travel", label = "Travel", type = "vector3", default = {x = 0, y = 0, z = 10}},
            {name = "speed", label = "Speed", type = "float", default = 16, min = 0.01, max = 3600},
            {name = "damage", label = "Damage", type = "float", default = 25, min = 0.01, max = 3600},
            {name = "warning", label = "Warning", type = "float", default = 0.45, min = 0.01, max = 3600},
            {name = "hold", label = "Hold", type = "float", default = 0.6, min = 0.01, max = 3600},
            {name = "proximity", label = "Proximity Trigger", type = "boolean", default = false},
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

local function trigger(self)
    if self.phase then return end
    self.phase="warning";self.timer=self.properties.warning;self.hit=false
    send(self,"trap.warning")
end
return {
    on_start=function(self)
        self.home=assert(renegade.transform.get_local_position(self.entity))
        self.travel=self.properties.travel
        local v=self.travel
        self.length=math.sqrt(v.x*v.x+v.y*v.y+v.z*v.z)
        self.progress=0
    end,
    on_event=function(self,event) if event.name=="activate" then trigger(self) end end,
    on_update=function(self,dt)
        local inside=nearby(self)
        if self.properties.proximity and inside and not self.inside then trigger(self) end
        self.inside=inside
        if not self.phase or self.length<=0 then return end
        if self.phase=="warning" or self.phase=="hold" then
            self.timer=self.timer-dt
            if self.timer<=0 then self.phase=self.phase=="warning" and "out" or "back" end
        end
        if self.phase=="out" or self.phase=="back" then
            local step=self.properties.speed*dt/self.length
            self.progress=self.phase=="out" and math.min(1,self.progress+step) or math.max(0,self.progress-step)
            local h,v,t=self.home,self.travel,self.progress
            assert(renegade.transform.set_local_position(self.entity,{x=h.x+v.x*t,y=h.y+v.y*t,z=h.z+v.z*t}))
            if self.progress>=1 then self.phase="hold";self.timer=self.properties.hold
            elseif self.progress<=0 then self.phase=nil end
        end
        if (self.phase=="out" or self.phase=="hold") and not self.hit and nearby(self) then
            self.hit=renegade.player.change_health(-self.properties.damage)
        end
    end
}
