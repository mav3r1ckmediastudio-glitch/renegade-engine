if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Searchable Container",
        category = "Inventory",
        description = "Interact to transfer stock from an authored container. Inventory permissions are required.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "source", label = "Source", type = "string", default = "chest"},
            {name = "destination", label = "Destination", type = "string", default = "player"},
            {name = "prompt", label = "Prompt", type = "string", default = "Search container"},
            {name = "quantity", label = "Units Per Use", type = "integer", default = 1, min = 1, max = 1000},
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
    on_update = function(self,dt)
        if not nearby(self) then return end
        renegade.ui.show_prompt(self.properties.prompt)
        if not renegade.input.was_pressed("interact") then return end
        local p = self.properties
        local inventory = renegade.inventory
        local page, err = inventory.list(p.source,0,1)
        if not page then renegade.ui.show_prompt(err); return end
        local item = page.stacks[1]
        if not item then renegade.ui.show_prompt("Empty"); return end
        local ok, reason = inventory.transfer(p.source,p.destination,item.instance_id,math.min(item.quantity,p.quantity))
        if not ok then renegade.ui.show_prompt(reason) end
    end
}
