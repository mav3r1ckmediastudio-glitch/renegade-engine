if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Dispenser",
        category = "Inventory",
        description = "Adds the configured item to an authorised container when used; observes its cooldown.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "prompt", label = "Prompt", type = "string", default = "Use dispenser"},
            {name = "destination", label = "Destination", type = "string", default = "player"},
            {name = "definition", label = "Definition", type = "string", default = "supply"},
            {name = "cooldown", label = "Cooldown", type = "float", default = 3, min = 0.01, max = 3600},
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
    on_start = function(self) self.remaining=0 end,
    on_update = function(self,dt)
        self.remaining=math.max(0,self.remaining-dt)
        if not nearby(self) then return end
        renegade.ui.show_prompt(self.properties.prompt)
        if not renegade.input.was_pressed("interact") then return end
        if self.remaining > 0 then return end
        local p = self.properties
        local ok,reason = renegade.inventory.add(p.destination,p.definition,1)
        if ok then self.remaining=p.cooldown else renegade.ui.show_prompt(reason) end
    end
}
