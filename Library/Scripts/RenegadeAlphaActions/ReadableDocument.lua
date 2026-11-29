if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Readable Document",
        category = "Interaction",
        description = "Interact nearby to show the document. Interact again or walk away to close it.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "prompt", label = "Prompt", type = "string", default = "Read document"},
            {name = "text", label = "Text", type = "string", default = "The east gate is locked."},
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
        if not nearby(self) then self.reading=false; return end
        if renegade.input.was_pressed("interact") then self.reading = not self.reading end
        renegade.ui.show_prompt(self.reading and self.properties.text or self.properties.prompt)
    end
}
