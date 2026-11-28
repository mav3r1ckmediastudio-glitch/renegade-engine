if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Damageable Object",
        category = "Destruction",
        description = "Receives targeted damage from projectiles or a damage event. Sends stage events and optionally breaks its destructible body.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "health", label = "Health", type = "float", default = 100, min = 0.01, max = 3600},
            {name = "break_body", label = "Break Destructible Body", type = "boolean", default = false},
            {name = "explode", label = "Create Explosion", type = "boolean", default = true},
            {name = "sound", label = "Sound", type = "entity"},
        }
    })
end

local function send(self, name)
    local target = self.properties.target
    if target and renegade.entity.is_valid(target) then
        renegade.events.send(target, name, "")
    end
end

return {
    on_start=function(self) self.health=self.properties.health end,
    on_event=function(self,event)
        if event.name~="damage" or self.health<=0 then return end
        local amount=tonumber(event.payload)
        if not amount or amount~=amount or amount<=0 then return end
        local previous=self.health
        self.health=math.max(0,self.health-amount)
        if previous>self.properties.health*.5 and self.health<=self.properties.health*.5 then
            send(self,"damaged")
        end
        if self.health>0 then return end
        local pos=renegade.transform.get_world_position(self.entity)
        if self.properties.explode and pos then self.fx=renegade.particles.spawn("builtin:meteor-impact",pos);self.remaining=4 end
        if self.properties.sound and renegade.entity.is_valid(self.properties.sound) then renegade.audio.play(self.properties.sound) end
        send(self,"destroyed")
        if self.properties.break_body then renegade.physics.break_destructible(self.entity) end
    end,
    on_update=function(self,dt)
        if not self.fx then return end
        self.remaining=self.remaining-dt
        if self.remaining<=0 then renegade.particles.destroy(self.fx);self.fx=nil end
    end,
    on_stop=function(self) if self.fx then renegade.particles.destroy(self.fx) end end
}
