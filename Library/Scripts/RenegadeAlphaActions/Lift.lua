if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Two-Stop Lift",
        category = "Movement",
        description = "Call buttons send open for the upper landing and close for the lower landing; use a kinematic lift body.",
        role = "ACTION",
        properties = {
            {name = "speed", label = "Speed", type = "float", default = 2, min = 0.01, max = 3600},
            {name = "travel", label = "Travel", type = "vector3", default = {x = 0, y = 4, z = 0}},
        }
    })
end

return {
    on_start = function(self)
        self.origin = assert(renegade.transform.get_local_position(self.entity))
        self.offset = self.properties.travel
        local v=self.offset
        self.length=math.sqrt(v.x*v.x+v.y*v.y+v.z*v.z)
        self.progress=0
        self.destination=0

    end,
    on_event = function(self,event)
        if event.name=="open" or event.name=="activate" then self.destination=1
        elseif event.name=="close" or event.name=="reset" then self.destination=0
        elseif event.name=="toggle" then self.destination=1-self.destination end

    end,
    on_update = function(self,dt)

        if self.destination==self.progress or self.length < .0001 then return end

        local step=dt*self.properties.speed/self.length
        if self.destination > self.progress then self.progress=math.min(self.destination,self.progress+step)
        else self.progress=math.max(self.destination,self.progress-step) end
        local p,v,t=self.origin,self.offset,self.progress
        assert(renegade.transform.set_local_position(self.entity,{x=p.x+t*v.x,y=p.y+t*v.y,z=p.z+t*v.z}))
    end
}
