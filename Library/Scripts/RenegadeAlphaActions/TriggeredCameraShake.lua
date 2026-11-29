if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Triggered Camera Shake",
        category = "Effects",
        description = "Send shake to produce a distance-scaled camera movement. Reduced Motion is respected.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 32, min = 0.01, max = 3600},
            {name = "strength", label = "Shake Strength", type = "float", default = 0.18, min = 0, max = 1},
            {name = "duration", label = "Shake Duration", type = "float", default = 0.7, min = 0.01, max = 10},
        }
    })
end

return {
    on_event = function(self,event)
        if event.name ~= "shake" or not renegade.player.is_present() then return end
        local origin = renegade.transform.get_world_position(self.entity)
        local player = renegade.player.get_position()
        if not origin or not player then return end
        local dx,dy,dz = player.x-origin.x,player.y-origin.y,player.z-origin.z
        local gain = 1 - math.sqrt(dx*dx+dy*dy+dz*dz)/self.properties.radius
        if gain > 0 then assert(renegade.camera.shake(gain*self.properties.strength,self.properties.duration)) end
    end
}
