-- Run from the repository root with a Lua interpreter.
local root = "Library/Scripts/RenegadeAlphaActions/"
local sent, particles, deleted = {}, {}, {}
renegade = {
    metadata = function(meta) schema = meta end,
    entity = {is_valid = function(ref) return ref ~= nil end},
    events = {send = function(target, name, payload) sent[#sent+1] = name end},
    transform = {get_world_position = function() return {x=2,y=3,z=4} end},
    particles = {
        spawn = function(id, pos) particles[#particles+1] = pos; return #particles end,
        set_transform = function(id, pos) particles[id] = pos; return true end,
        destroy = function(id) deleted[id] = true end
    }
}
local function load_action(name)
    local action = dofile(root .. name .. ".lua")
    local owner = {entity = 1, properties = {target=2}}
    for _,p in ipairs(schema.properties) do
        if p.default ~= nil then owner.properties[p.name] = p.default end
    end
    if action.on_start then action.on_start(owner) end
    return owner, function(name, payload)
        action.on_event(owner,{name=name,payload=payload})
    end, function(dt) action.on_update(owner,dt) end, action
end
local owner, event, tick = load_action("Countdown")
event("start"); tick(4); event("cancel"); tick(10); assert(#sent==0)
event("start"); tick(10); tick(10); assert(table.concat(sent)=="activate")
sent={}
owner,event,tick=load_action("TimedSwitch")
event("activate"); tick(4); event("activate"); tick(4); assert(#sent==1)
tick(1); assert(table.concat(sent,",")=="open,close")
sent={}
owner,event=load_action("SwitchSequence")
event("step","green"); event("step","red"); event("step","blue"); event("step","green")
event("step","green"); assert(table.concat(sent,",")=="incorrect,open")
sent={}
owner,event=load_action("MultiSwitch")
event("on","A"); event("on","A"); event("on","B"); event("off","A"); event("off","A")
assert(table.concat(sent,",")=="open,close")
sent={}
local meteor
owner,event,tick,meteor=load_action("MeteorStrike")
event("strike"); event("strike"); assert(#particles==1 and particles[1].y==51)
tick(1.25)
local pose = particles[1]
assert(pose.y == 27 and pose.qx > 0)
assert(math.abs(pose.qx^2 + pose.qy^2 + pose.qz^2 + pose.qw^2 - 1) < 1e-6)
tick(1.25)
assert(deleted[1] and particles[2].y==3 and sent[1]=="meteor.impact")
tick(4); assert(deleted[2]); event("strike"); meteor.on_stop(owner); assert(deleted[3])
owner.properties.flight = "custom-project-trail"
event("strike"); tick(.25); assert(particles[#particles].qx == nil); meteor.on_stop(owner)
print("PASS: countdown, timed switch, switch sequence, multi-switch and meteor lifecycles")
-- Exercise the interactive Actions at a known player position.
local plays,breaks,prompts=0,0,{}
renegade.player={is_present=function() return true end,get_position=function() return {x=2,y=3,z=4} end}
renegade.input={was_pressed=function() return true end}
renegade.ui={show_prompt=function(msg) prompts[#prompts+1]=msg end}
renegade.audio={play=function() plays=plays+1 end}
renegade.physics={break_destructible=function() breaks=breaks+1;return true end}
local intensity=10
renegade.light={
    get_state=function() return {intensity=10} end,
    set_state=function(_,v) intensity=v.intensity;return true end
}
owner,event,tick=load_action("SwitchableLight")
event("off"); assert(intensity==0); event("toggle");assert(intensity==10)
for _,name in ipairs({"AlarmBeacon","FlickeringLight"}) do
    owner,event,tick=load_action(name)
    tick(.1);assert(intensity<10);event("off");assert(intensity==10)
end
owner,event,tick=load_action("RandomAmbientSound")
owner.properties.source_a=3;tick(20);assert(plays==1)
owner,event,tick=load_action("ReadableDocument")
tick(.1);assert(prompts[#prompts]==owner.properties.text);tick(.1);assert(prompts[#prompts]==owner.properties.prompt)
sent={}
owner,event,tick=load_action("SecretArea");tick(.2);tick(4);assert(#sent==1)
owner,event,tick=load_action("CollapsingFloor");tick(.1);tick(1);tick(10);assert(breaks==1)
owner,event,tick=load_action("Rockfall");event("release");tick(2);event("release");tick(3);assert(breaks==2)
owner,event,tick=load_action("TriggeredParticle");event("play");local fx=owner.effect;tick(4);assert(deleted[fx])
local transferred,added,removed=0,0,0
renegade.inventory={
    list=function() return {stacks={{quantity=1,definition_id="keycard",instance_id="k"}},total_stacks=1,next_offset=1} end,
    transfer=function() transferred=transferred+1;return true end,
    add=function() added=added+1;return true end,
    remove=function() removed=removed+1;return true end
}
for _,name in ipairs({"SearchableContainer","InventoryPickup"}) do
    owner,event,tick=load_action(name);tick(.1)
end
assert(transferred==2)
owner,event,tick=load_action("Dispenser");tick(.1);tick(.1);assert(added==1)
owner,event,tick=load_action("ItemLock");owner.properties.consume=true;sent={};tick(.1)
assert(removed==1 and sent[1]=="open")
print("PASS: lighting, interaction, ambient sound, inventory, particles and destructible traps")
local shakes=0
renegade.camera={shake=function(strength, seconds) assert(strength>0 and seconds>0);shakes=shakes+1;return true end}
owner,event=load_action("TriggeredCameraShake");event("shake");assert(shakes==1)
local pos,angle,blocked={x=0,y=0,z=0},0,false
renegade.transform.get_local_position=function() return {x=0,y=0,z=0} end
renegade.transform.set_local_position=function(_,v) pos=v;return true end
renegade.transform.rotate_local=function(_,v) angle=angle+v.x+v.y+v.z;return true end
renegade.transform.set_local_scale=function() return true end
renegade.physics.raycast=function() return blocked and {} or nil end
renegade.input.was_pressed=function() return false end
for _,name in ipairs({"Lift","MovingPlatform","GarageDoor"}) do
    owner,event,tick=load_action(name);event("open");tick(10);assert(pos.y>3)
    event("close");tick(10);assert(pos.y==0)
end
event("open");tick(10);owner.properties.beam_start=2;owner.properties.beam_end=3
event("close");blocked=true;tick(.1);assert(pos.y==3.5)
for _,name in ipairs({"HingedDoor","Trapdoor"}) do
    angle=0;owner,event,tick=load_action(name);event("open");tick(2);assert(math.abs(angle-math.pi/2)<.00001)
    event("close");tick(2);assert(math.abs(angle)<.00001)
end
owner,event,tick=load_action("RotatingMachinery");tick(1);local last=angle;event("stop");tick(1);assert(last==angle)
local health=50
renegade.player.change_health=function(amount) health=health+amount;return true end
renegade.input.was_pressed=function() return true end
owner,event,tick=load_action("HealthPickup");tick(.1);tick(.1);assert(health==75)
for _,name in ipairs({"ElectricalHazard","ToxicZone"}) do
    owner,event,tick=load_action(name);local before=health;tick(.1);assert(health<before)
    local after=health;event("off");tick(3);assert(health==after)
end
print("PASS: door movement, obstruction response, rotation, health and hazards")
owner,event=load_action("CombinationLock");sent={}
for digit in ("1234"):gmatch(".") do event("digit",digit) end
assert(sent[1]=="open")
owner,event,tick=load_action("PressurePlate");sent={};tick(.1);tick(.1);assert(#sent==1)
owner.properties.player=false;tick(.1);assert(sent[2]=="close")
owner,event,tick=load_action("TripAlarm");owner.properties.beam_start=1;owner.properties.beam_end=2
sent={};blocked=true;tick(.1);tick(.1);blocked=false;tick(.1);blocked=true;tick(.1);assert(#sent==2)
local function sent_by(action,owner,name,sender) action.on_event(owner,{name=name,sender=sender}) end
local air
owner,event,tick,air=load_action("Airlock");owner.properties.inner=4;owner.properties.outer=5
renegade.entity.equals=function(a,b) return a==b end
sent={};event("request_inner");sent_by(air,owner,"closed",4);assert(#sent==1)
sent_by(air,owner,"closed",5);assert(sent[2]=="open")
owner,event,tick=load_action("OneWayDoor");sent={};tick(.1);assert(sent[1]=="open")
owner,event,tick=load_action("ProximityMine");event("disarm");local before=health;tick(2);assert(health==before)
event("arm");tick(1);assert(health<before);local after=health;tick(10);tick(3);assert(health==after)
renegade.transform.get_local_scale=function() return {x=1,y=1,z=1} end
for _,name in ipairs({"Apparition","JumpScare"}) do
    owner,event,tick=load_action(name);event("activate");assert(owner.seen);tick(3);assert(not owner.remaining)
end
print("PASS: airlock acknowledgement, access puzzles, mines, sensors and scares")
owner,event,tick=load_action("Fusebox");owner.properties.key="keycard";sent={};tick(.1);tick(.1);assert(sent[1]=="on" and #sent==1)
for _,spec in ipairs({{"CollectObjective","collected"},{"DestroyObjective","destroyed"}}) do
    local goal;owner,event,tick,goal=load_action(spec[1]);owner.properties.required=2;sent={}
    sent_by(goal,owner,spec[2],2);sent_by(goal,owner,spec[2],2);assert(#sent==0)
    sent_by(goal,owner,spec[2],3);assert(#sent==1)
end
owner,event,tick=load_action("DamageableObject");sent={}
event("damage","50");event("damage","50");event("damage","1");assert(table.concat(sent,",")=="damaged,destroyed")
tick(5);assert(not owner.fx)
for _,name in ipairs({"SpikeTrap","ArrowTrap","Crusher"}) do
    owner,event,tick=load_action(name);event("activate");local before=health
    tick(.5);tick(1);assert(health<before)
    local damaged=health;tick(5);tick(5);assert(health==damaged)
end
local rounds=0
renegade.player.add_ammo=function(n) rounds=rounds+n;return true end
owner,event,tick=load_action("AmmoPickup");tick(.1);tick(.1);assert(rounds==10)
local moved=0
renegade.player.set_velocity=function() moved=moved+1;return true end
renegade.input.is_down=function() return true end
owner,event,tick=load_action("Ladder");tick(.1)
owner,event,tick=load_action("Conveyor");tick(.1);event("stop");tick(.1);assert(moved==2)
print("PASS: inventory puzzle, objectives, staged damage, traps, ammo and traversal")

-- Two shooters can share the action without triggering one another's visuals.
do
    local positions,scales={},{}
    local brightness=0
    local muzzleZ=2
    renegade.entity.equals=function(a,b) return a==b end
    renegade.transform={
        get_world_position=function() return {x=0,y=1.1,z=muzzleZ} end,
        set_local_position=function(e,v) positions[e]=v end,
        set_local_scale=function(e,v) scales[e]=v end,
        rotate_local=function() end
    }
    renegade.player={get_position=function() return {x=0,y=0,z=10} end}
    renegade.light={
        get_state=function() return {intensity=brightness} end,
        set_state=function(_,v) brightness=v.intensity; muzzleZ=0 end
    }
    local fx=dofile(root.."NpcMuzzleLight.lua")
    local self={entity=1, properties={shooter=2,flash=3,tracer=4,brightness=8,duration=.075,speed=50}}
    fx.on_start(self)
    fx.on_event(self,{name="ai.weapon_fired",sender=9,payload="hit=1"})
    assert(brightness==0 and scales[3].x==0 and scales[4].x==0)
    fx.on_event(self,{name="ai.weapon_fired",sender=2,payload="hit=1"})
    assert(brightness==8 and scales[3].x==1 and scales[4].x==1 and positions[3].z==2 and positions[4].z==2)
    fx.on_update(self,.1)
    assert(brightness==0 and scales[3].x==0 and positions[4].z==7)
    fx.on_update(self,.1)
    assert(scales[4].x==0)
    fx.on_event(self,{name="ai.weapon_fired",sender=2,payload="hit=0"})
    fx.on_update(self,.04)
    assert(math.abs(positions[4].x)>.1)
    fx.on_stop(self)
    assert(brightness==0 and scales[3].x==0 and scales[4].x==0)
    print("PASS: NPC muzzle flash, moving tracer, misses, sender filtering and cleanup")
end
