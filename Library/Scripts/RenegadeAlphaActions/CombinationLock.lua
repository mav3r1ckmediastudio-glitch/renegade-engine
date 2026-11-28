if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Combination Lock",
        category = "Puzzles",
        description = "Each keypad button sends digit with its number in the payload. Reset clears a partial entry.",
        role = "ACTION",
        properties = {
            {name = "target", label = "Target", type = "entity"},
            {name = "code", label = "Code", type = "string", default = "1234"},
            {name = "granted", label = "Granted", type = "string", default = "open"},
            {name = "denied", label = "Denied", type = "string", default = "incorrect"},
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
    on_start=function(self) self.input="" end,
    on_event=function(self,event)
        if event.name=="reset" then self.input=""; return end
        if event.name~="digit" or type(event.payload)~="string" or not event.payload:match("^%d$") then return end
        self.input=self.input..event.payload
        if #self.input>=#self.properties.code then
            send(self,self.input==self.properties.code and self.properties.granted or self.properties.denied)
            self.input=""
        end
    end
}
