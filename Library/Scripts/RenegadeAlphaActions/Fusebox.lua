if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Fuse and Fusebox",
        category = "Puzzles",
        description = "Consumes the configured fuse from inventory and powers its target. Use an Inventory Pickup for the loose fuse.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "target", label = "Target", type = "entity"},
            {name = "prompt", label = "Prompt", type = "string", default = "Fit fuse"},
            {name = "container", label = "Container", type = "string", default = "player"},
            {name = "key", label = "Key", type = "string", default = "fuse"},
            {name = "denied", label = "Denied", type = "string", default = "Fuse required"},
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
        if self.powered or not nearby(self) then return end
        renegade.ui.show_prompt(self.properties.prompt)
        if not renegade.input.was_pressed("interact") then return end
        local p = self.properties
        if not p.target or not renegade.entity.is_valid(p.target) then return end
        local offset = 0
        repeat
            local page, reason = renegade.inventory.list(p.container,offset,64)
            if not page then renegade.ui.show_prompt(reason); return end
            for _,stack in ipairs(page.stacks) do
                if stack.definition_id == p.key then
                    do
                        local ok, err = renegade.inventory.remove(p.container,stack.instance_id,1)
                        if not ok then renegade.ui.show_prompt(err); return end
                    end
                    self.powered=true
                    renegade.events.send(p.target,"on","")
                    return
                end
            end
            if page.next_offset <= offset or page.next_offset >= page.total_stacks then break end
            offset = page.next_offset
        until false
        renegade.ui.show_prompt(p.denied)
    end
}
