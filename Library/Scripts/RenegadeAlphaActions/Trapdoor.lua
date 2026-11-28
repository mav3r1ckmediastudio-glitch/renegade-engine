if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Trapdoor",
        category = "Traps",
        description = "Releases a hinged floor around its local X pivot. Use an open event from a pressure plate.",
        role = "ACTION",
        properties = {
            {name = "radius", label = "Radius", type = "float", default = 2.5, min = 0.01, max = 3600},
            {name = "direct", label = "Direct Interaction", type = "boolean", default = false},
            {name = "angle", label = "Open Angle (degrees)", type = "float", default = 90, min = -170, max = 170},
            {name = "speed", label = "Speed", type = "float", default = 75, min = 0.01, max = 3600},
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
    on_start=function(self) self.current=0;self.open=false end,
    on_event=function(self,event)
        if event.name=="close" then
            self.ack = event.sender
            if self.current==0 and self.ack then renegade.events.send(self.ack,"closed","");self.ack=nil end
        else
            self.ack=nil
        end
        if event.name=="open" or event.name=="activate" then self.open=true
        elseif event.name=="close" or event.name=="reset" then self.open=false
        elseif event.name=="toggle" then self.open=not self.open end
    end,
    on_update=function(self,dt)
        if self.properties.direct and nearby(self) then
            renegade.ui.show_prompt("Operate door")
            if renegade.input.was_pressed("interact") then self.open=not self.open end
        end
        local goal=self.open and self.properties.angle or 0
        local step=self.properties.speed*dt
        local delta=math.max(-step,math.min(step,goal-self.current))
        if delta==0 then return end
        local rotation={x=0,y=0,z=0}
        rotation.x=math.rad(delta)
        assert(renegade.transform.rotate_local(self.entity,rotation))
        self.current=self.current+delta
        if self.current==0 and self.ack then
            renegade.events.send(self.ack,"closed","");self.ack=nil
        end
    end
}
