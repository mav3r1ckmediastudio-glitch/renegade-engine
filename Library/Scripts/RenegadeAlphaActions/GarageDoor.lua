if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Rising Garage Door",
        category = "Access",
        description = "Vertical shutter with direct interaction, switch events and optional safety-beam endpoints. Mount a beam across the opening clear of the shutter.",
        role = "ACTION",
        properties = {
            {name = "speed", label = "Speed", type = "float", default = 2, min = 0.01, max = 3600},
            {name = "height", label = "Height", type = "float", default = 3.5, min = 0.01, max = 3600},
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "beam_start", label = "Beam Start", type = "entity"},
            {name = "beam_end", label = "Beam End", type = "entity"},
            {name = "direct", label = "Direct Interaction", type = "boolean", default = true},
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
    on_start = function(self)
        self.origin = assert(renegade.transform.get_local_position(self.entity))
        self.offset = {x=0,y=self.properties.height,z=0}
        local v=self.offset
        self.length=math.sqrt(v.x*v.x+v.y*v.y+v.z*v.z)
        self.progress=0
        self.destination=0

    end,
    on_event = function(self,event)
        if event.name=="close" then
            self.ack = event.sender
            if self.progress==0 and self.ack then renegade.events.send(self.ack,"closed","");self.ack=nil end
        else
            self.ack=nil
        end
        if event.name=="open" or event.name=="activate" then self.destination=1
        elseif event.name=="close" or event.name=="reset" then self.destination=0
        elseif event.name=="toggle" then self.destination=1-self.destination end

    end,
    on_update = function(self,dt)
        if self.properties.direct and nearby(self) then
            renegade.ui.show_prompt("Operate shutter")
            if renegade.input.was_pressed("interact") then self.destination=1-self.destination end
        end
        if self.destination==self.progress or self.length < .0001 then return end
        if self.destination==0 then
            local a,b=self.properties.beam_start,self.properties.beam_end
            if a and b then
                local start=renegade.transform.get_world_position(a)
                local finish=renegade.transform.get_world_position(b)
                if start and finish and renegade.physics.raycast(start,finish) then self.destination=1 end
            end
        end
        local step=dt*self.properties.speed/self.length
        if self.destination > self.progress then self.progress=math.min(self.destination,self.progress+step)
        else self.progress=math.max(self.destination,self.progress-step) end
        local p,v,t=self.origin,self.offset,self.progress
        assert(renegade.transform.set_local_position(self.entity,{x=p.x+t*v.x,y=p.y+t*v.y,z=p.z+t*v.z}))
        if self.progress==0 and self.ack then
            renegade.events.send(self.ack,"closed","")
            self.ack=nil
        end
    end
}
