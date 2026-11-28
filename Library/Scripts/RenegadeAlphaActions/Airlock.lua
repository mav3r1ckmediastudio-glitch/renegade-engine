if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Airlock Controller",
        category = "Access",
        description = "Routes requests to two doors. Requires a closed acknowledgement from each door before releasing its opposite.",
        role = "ACTION",
        properties = {
            {name = "inner", label = "Inner", type = "entity"},
            {name = "outer", label = "Outer", type = "entity"},
        }
    })
end

local function command(self,side,event)
    local door=self.properties[side]
    if door and renegade.entity.is_valid(door) then renegade.events.send(door,event,"") end
end
return {
    on_event=function(self,event)
        if event.name=="request_inner" or event.name=="request_outer" then
            self.request=event.name=="request_inner" and "inner" or "outer"
            command(self,self.request=="inner" and "outer" or "inner","close")
        elseif self.request then
            local opposite=self.request=="inner" and "outer" or "inner"
            if event.name~="closed" or not event.sender or not self.properties[opposite] then return end
            if not renegade.entity.equals(event.sender,self.properties[opposite]) then return end
            command(self,self.request,"open")
            self.request=nil
        end
    end
}
