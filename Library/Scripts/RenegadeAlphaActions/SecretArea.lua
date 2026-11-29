if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Secret Area",
        category = "Objectives",
        description = "Entering the radius announces the secret and fires its discovery event once per level session.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "message", label = "Message", type = "string", default = "Secret discovered"},
            {name = "discovery", label = "Discovery", type = "string", default = "secret"},
            {name = "display_seconds", label = "Display Seconds", type = "float", default = 3, min = 0.01, max = 3600},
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
    on_update = function(self,dt)
        if not self.found and nearby(self) then
            self.found = true
            self.remaining = self.properties.display_seconds
            send(self,self.properties.discovery)
        end
        if self.remaining and self.remaining > 0 then
            renegade.ui.show_prompt(self.properties.message)
            self.remaining = self.remaining-dt
        end
    end
}
