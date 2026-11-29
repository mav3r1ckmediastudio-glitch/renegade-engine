if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Rotating Machinery",
        category = "Movement",
        description = "Rotates an object continuously while enabled. Rates are degrees per second.",
        role = "ACTION",
        properties = {
            {name = "rates", label = "Rates", type = "vector3", default = {x = 0, y = 30, z = 0}},
            {name = "automatic", label = "Start Running", type = "boolean", default = true},
        }
    })
end

return {
    on_start=function(self) self.active=self.properties.automatic end,
    on_event=function(self,event)
        if event.name=="start" then self.active=true elseif event.name=="stop" then self.active=false end
    end,
    on_update=function(self,dt)
        if not self.active then return end
        local r=self.properties.rates
        assert(renegade.transform.rotate_local(self.entity,{x=math.rad(r.x*dt),y=math.rad(r.y*dt),z=math.rad(r.z*dt)}))
    end
}
