if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1, name = "NPC Rifle Shot Effects", role = "ACTION", category = "Effects",
        description = "Attach to the muzzle point light. Assign the firing NPC and optional flash and tracer meshes. Both meshes must be unparented, facing local +Z.",
        properties = {
            {name="shooter", label="Firing NPC", type="entity"},
            {name="flash", label="Muzzle flash mesh", type="entity"},
            {name="tracer", label="Tracer mesh", type="entity"},
            {name="brightness", label="Flash intensity", type="float", default=8, min=0, max=100},
            {name="duration", label="Flash seconds", type="float", default=.075, min=.01, max=1},
            {name="speed", label="Tracer metres per second", type="float", default=52, min=1, max=1000}
        }
    })
end

local transform = renegade and renegade.transform
local function vec(x,y,z) return {x=x,y=y,z=z} end
local hidden, visible = vec(0,0,0), vec(1,1,1)
local function scale(entity,value)
    if entity then transform.set_local_scale(entity,value) end
end
local function intensity(self,value)
    local state = renegade.light.get_state(self.entity)
    if state then
        state.intensity=value
        renegade.light.set_state(self.entity,state)
    end
end
local function orient(entity,oldYaw,oldPitch,yaw,pitch)
    if not entity then return end
    transform.rotate_local(entity,vec(0,-oldYaw,0))
    transform.rotate_local(entity,vec(-oldPitch,0,0))
    transform.rotate_local(entity,vec(pitch,0,0))
    transform.rotate_local(entity,vec(0,yaw,0))
end
local function pose(self,entity,distance)
    if entity then
        local p,v=self.origin,self.direction
        transform.set_local_position(entity,vec(p.x+v.x*distance,p.y+v.y*distance,p.z+v.z*distance))
    end
end

return {
    on_start = function(self)
        local state=renegade.light.get_state(self.entity)
        self.rest=state and state.intensity
        self.yaw,self.pitch,self.shots=0,0,0
        scale(self.properties.flash,hidden)
        scale(self.properties.tracer,hidden)
    end,
    on_event = function(self,event)
        local p=self.properties
        if event.name~="ai.weapon_fired" or not event.sender or not p.shooter
            or not renegade.entity.equals(event.sender,p.shooter) then return end
        -- Capture the animated muzzle before the light setter refreshes its local transform.
        local start = (p.flash or p.tracer) and transform.get_world_position(self.entity)
        if self.rest then intensity(self,p.brightness) end
        self.remaining=p.duration
        if not (p.flash or p.tracer) then return end
        local target=renegade.player.get_position()
        if not start or not target then return end
        local dx,dy,dz=target.x-start.x,target.y+1.1-start.y,target.z-start.z
        self.shots=self.shots+1
        if string.find(event.payload or "", "hit=0",1,true) then
            local horizontal=math.max(.01,math.sqrt(dx*dx+dz*dz))
            local offset=self.shots%2==0 and .85 or -.85
            dx,dz=dx+offset*dz/horizontal,dz-offset*dx/horizontal
        end
        local length=math.sqrt(dx*dx+dy*dy+dz*dz)
        if length<.01 then return end
        self.origin,self.direction=start,vec(dx/length,dy/length,dz/length)
        local yaw,pitch=math.atan(dx,dz),-math.asin(dy/length)
        orient(p.flash,self.yaw,self.pitch,yaw,pitch)
        orient(p.tracer,self.yaw,self.pitch,yaw,pitch)
        self.yaw,self.pitch=yaw,pitch
        pose(self,p.flash,0)
        scale(p.flash,visible)
        self.distance,self.limit=0,math.max(0,length-.3)
        pose(self,p.tracer,0)
        scale(p.tracer,visible)
    end,
    on_update = function(self,dt)
        local p=self.properties
        if self.remaining then
            self.remaining=self.remaining-dt
            if self.remaining<=0 then
                if self.rest then intensity(self,self.rest) end
                scale(p.flash,hidden)
                self.remaining=nil
            end
        end
        if self.distance then
            self.distance=self.distance+p.speed*dt
            if self.distance>=self.limit then
                scale(p.tracer,hidden)
                self.distance=nil
            else
                pose(self,p.tracer,self.distance)
            end
        end
    end,
    on_stop = function(self)
        if self.rest then intensity(self,self.rest) end
        local p=self.properties
        scale(p.flash,hidden)
        scale(p.tracer,hidden)
        orient(p.flash,self.yaw,self.pitch,0,0)
        orient(p.tracer,self.yaw,self.pitch,0,0)
    end
}
