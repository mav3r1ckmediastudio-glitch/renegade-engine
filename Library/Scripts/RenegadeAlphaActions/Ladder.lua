if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Ladder",
        category = "Movement",
        description = "Climb while holding Interact within the column from the ladder base to the top.",
        role = "ACTION",
        properties = {
            {name = "height", label = "Height", type = "float", default = 4, min = 0.01, max = 3600},
            {name = "width", label = "Width", type = "float", default = 1, min = 0.01, max = 3600},
            {name = "speed", label = "Speed", type = "float", default = 2, min = 0.01, max = 3600},
        }
    })
end

return {
    on_update=function(self,dt)
        if not renegade.player.is_present() then return end
        local p=renegade.player.get_position()
        local base=renegade.transform.get_world_position(self.entity)
        if not p or not base then return end
        local dx,dz=p.x-base.x,p.z-base.z
        if dx*dx+dz*dz>self.properties.width^2 or p.y<base.y-.5 or p.y>base.y+self.properties.height then return end
        renegade.ui.show_prompt("Hold Interact to climb")
        if renegade.input.is_down("interact") then
            renegade.player.set_velocity({x=0,y=self.properties.speed,z=0})
        end
    end
}
