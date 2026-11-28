if renegade and renegade.metadata then
    renegade.metadata({
        schema_version = 1,
        name = "Random Ambient Sound",
        category = "Audio",
        description = "Plays one of three authored sound sources at random intervals.",
        role = "ACTION",
        properties = {
            {name = "source_a", label = "Source A", type = "entity"},
            {name = "source_b", label = "Source B", type = "entity"},
            {name = "source_c", label = "Source C", type = "entity"},
            {name = "minimum_delay", label = "Minimum Delay", type = "float", default = 4, min = 0.01, max = 3600},
            {name = "maximum_delay", label = "Maximum Delay", type = "float", default = 12, min = 0.01, max = 3600},
        }
    })
end

local function delay(self)
    local low = self.properties.minimum_delay
    local high = math.max(low,self.properties.maximum_delay)
    return low + math.random() * (high-low)
end
return {
    on_start = function(self) self.remaining = delay(self) end,
    on_update = function(self,dt)
        self.remaining = self.remaining - dt
        if self.remaining > 0 then return end
        self.remaining = delay(self)
        local sources = {}
        for _,key in ipairs({"source_a","source_b","source_c"}) do
            local ref = self.properties[key]
            if ref and renegade.entity.is_valid(ref) then sources[#sources+1] = ref end
        end
        if #sources > 0 then renegade.audio.play(sources[math.random(#sources)]) end
    end
}
