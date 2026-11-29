if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Collapsing Floor",
        category = "Traps",
        description = "Warns then breaks the owning destructible floor. Trigger by proximity or a collapse event.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "warning_seconds", label = "Warning Seconds", type = "float", default = 0.8, min = 0.01, max = 3600},
            {name = "proximity", label = "Player Proximity", type = "boolean", default = true},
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
    if self.spent or self.remaining then return end
    self.remaining = self.properties.warning_seconds
    send(self,"floor.warning")
end
return {
    on_event = function(self,event)
        if event.name == "collapse" then trigger(self) end
    end,
    on_update = function(self,dt)
        if self.spent then return end
        if self.properties.proximity and nearby(self) then trigger(self) end
        if not self.remaining then return end
        self.remaining = self.remaining-dt
        if self.remaining <= 0 then
            assert(renegade.physics.break_destructible(self.entity))
            self.spent = true
            send(self,"floor.broken")
        end
    end
}
