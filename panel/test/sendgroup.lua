-- "Send this Group" against a stand-in project: lua sendgroup.lua ../mixer/SendGroup.lua
-- Objects that are not looked up again after a change are an error here, and a crash on the device.
local HOST=7
local function object(o) return setmetatable(o,{__index=function(_,k) error("no "..tostring(k),2) end}) end
local epoch=0       -- counts up with every change to a chain: objects from before are dead
local function live(o) local born=epoch return setmetatable({},{__index=function(_,k) assert(born==epoch,"object kept over a change: "..k) local v=o[k] if v==nil then error("no "..tostring(k),2) end return v end}) end
local function vector(list,more) local v={size=function() return #list end,at=function(_,i) assert(i>=0 and i<#list,"past the end") return live(list[i+1]) end} for k,f in pairs(more or {}) do v[k]=f end return live(v) end

dofile(arg[1]); local S=NightjarSendGroup; local log={}; S.trace=function(t) log[#log+1]=t end
-- the plug-in's list of names is the script's
local file=assert(io.open(arg[0]:gsub("[^/]*$","").."../../plugins/linksend/LinkSender.h")); local text=file:read("a"); file:close()
local NAMES={}; for n in text:match("kSoundNames = {(.-)};"):gmatch('"(.-)"') do NAMES[#NAMES+1]=n end
local script=assert(io.open(arg[1])):read("a"); local mine={}; for n in script:match("local NAMES = {(.-)\n}"):gmatch('"(.-)"') do mine[#mine+1]=n end
assert(#NAMES==52 and table.concat(NAMES,"|")==table.concat(mine,"|"),"the two lists of names differ")
for name,want in pairs{["Kick Adder 1"]="Kick",SubKick="Kick",["BD 808"]="Kick",["Bass Drum"]="Kick",Snare2="Snare",["SD_01"]="Snare",["OpenHH Tight"]="Open Hat",["Open Hi-Hat"]="Open Hat",["HiHat Closed 3"]="Closed Hat",
    ["Closed Hat"]="Closed Hat",["Hi-Hat"]="Hi-Hat",["Hat 4"]="Hi-Hat",Chatter="Sound 5",["Custom Low"]="Sound 5",["Tom Low 2"]="Low Tom",["Tom 3"]="Tom",Override="Sound 5",["Bass Deep"]="Bass",[""]="Sound 5",["Sound 9"]="Sound 5",["Clap-Real"]="Clap",["TomRoll[71] Resonate"]="Tom Roll",["SnareRoll[71] Resonate"]="Snare Roll",Organ="Organ",Organic="Sound 5",Guitar="Guitar",Crash="Crash",CrashLong="Crash",SFX="FX",["Bass G"]="Bass",["OpenHH Resonate 2"]="Open Hat",["ClosedHH Resonate 1"]="Closed Hat",["Kick Resonate"]="Kick",["Kl\195\164ng"]="Sound 5"} do
  assert(S.nameFor(name,4)==want,name..": "..S.nameFor(name,4)) end

-- the project; Turn is how far one step of the wheel goes, Late after how many looks a new plug-in is there
local Turn,Late,Old,Installed=1,0,false,true
-- the file for the exact name, which a new Send takes when Exact is on
local Exact,NoCard,file2=false,false,nil
io.open=function(path,mode) assert(path:match("/Native Instruments/Nightjar Sound Name.txt$")) if NoCard then return nil,"no card" end if mode=="r" then return file2 and {close=function() end} end local t={} return {write=function(_,...) t[#t+1]=table.concat{...} end,close=function() file2=table.concat(t) end} end
os.remove=function() file2=nil return true end
local function plug(name) local s={name=name,on=0,at=0,pos=0} return s end
local function shown(s) if s.at==0 then return "Off" end if s.exact and NAMES[s.at+1]==s.exact[1] then return s.exact[2] end return NAMES[s.at+1]..(s.number and " "..s.number or "") end
local function slotObj(s) return {raw=s,getModule=function() return live{getInfo=function() return live{getId=function() return s.internal and 1 or HOST end} end,getNumPages=function() return s.old and 1 or 2 end,
  getParameter=function(_,g,p,i) assert(g==0) if s.name=="Nightjar Send" and p==0 and i==0 then return live{name="Enable",slot=s} elseif s.name=="Nightjar Send" and p==1 and i==3 and not s.old then return live{name="Sound",slot=s} end end} end} end
local function sound(name,...) local s={name=name,slots={},focus=name=="Kick 1" and 1 or 0,pending=nil} for _,n in ipairs{...} do local p=type(n)=="table" and n or plug(n) p.internal=p.internal or n=="Sampler" s.slots[#s.slots+1]=p end return s end
local function soundObj(s) return {getDisplayName=function() return s.name end,getChain=function() return live{raw=s,getSlots=function()
    local l={} for i,x in ipairs(s.slots) do l[i]=slotObj(x) end
    return vector(l,{raw=s,getFocusObject=function() return s.slots[s.focus] and live(slotObj(s.slots[s.focus])) or nil end,calcIndex=function(_,o) for i,x in ipairs(s.slots) do if x==o.raw then return i-1 end end error("not in it") end}) end} end} end
local kit; local groups
local function arrive() for _,s in ipairs(kit) do if s.pending then s.pending=s.pending-1 if s.pending<0 then s.pending=nil epoch=epoch+1 local p=plug("Nightjar Send") p.old=Old if Exact and file2 then local n,e=file2:match("^(.-)\n(.-)\n$") if e~="" then p.exact={n,e} end end local at=(BAD=="front" and 0 or s.focus)+1 if BAD=="replace" then s.slots[#s.slots]=p at=#s.slots else table.insert(s.slots,at,p) end p.owner=s s.focus=at end end end end
App={}; NI={HOSTING={PluginFilter={SKIP_NOT_EFFECT_PLUGINS=2,SKIP_NOT_VST3_PLUGINS=8}},GUI={ParameterWidgetHelper={getValueString=function(p) return p.name=="Enable" and (p.slot.on==1 and "On" or "Off") or shown(p.slot) end,getParameterName=function(p) return p.name end}},DATA={
  ModuleInfo={ID_PLUGINHOST=HOST},SlotAlgorithms={getDisplayName=function(s) return s.raw.name end},Group={getLabel=function(i) return string.char(65+i).."1" end},
  StateHelper={getFocusGroupIndex=function() return focus end,getFocusSoundIndex=function() return at end,getFocusSong=function() arrive() return groups and live{getGroups=function() local l={} for i,g in ipairs(groups) do l[i]={raw=g,getSounds=function() local m={} for j,s in ipairs(g) do m[j]=soundObj(s) end return vector(m) end} end return vector(l) end} end},
  PluginHelper={getVendors=function(f) assert(f==10) return vector2{"Other",Installed and "Nightjar Solutions" or nil} end,getValidPluginDescriptorsByVendorSize=function(v) return v=="Other" and 1 or 2 end,
    getValidPluginDescriptorByVendorName=function(v,_,i) return v=="Other" and "Send" or ({"Nightjar Receive","Nightjar Send"})[i+1] end,getValidPluginDescriptorByVendor=function(v,_,i) assert(v=="Nightjar Solutions" and i==1) return "descriptor" end,
    createPluginModule=function(a,d,chain,slot,x,fresh) assert(a==App and d=="descriptor" and slot==nil and x==false and fresh==true) created=(created or 0)+1 chain.raw.pending=Late end},
  GroupAccess={setFocusSound=function(_,g,s,b) assert(b==false) focused=(focused or 0)+1 if STUCK then return end for i,x in ipairs(kit) do if x.name==s.getDisplayName() then at=i-1 end end end},
  ChainAccess={removeSlot=function(_,slots,slot) for i,x in ipairs(slots.raw.slots) do if x==slot.raw then table.remove(slots.raw.slots,i) epoch=epoch+1 return end end error("not in it") end,setFocusSlot=function(_,slots,slot,b) assert(b==false) for i,x in ipairs(slots.raw.slots) do if x==slot.raw then slots.raw.focus=i end end end},
  ParameterAccess={addParameterWheelDelta=function(_,p,d,fine,u) assert(u==false) local s=p.slot if s.owner and kit[at+1]~=s.owner then return end if p.name=="Enable" then s.on=d>0 and 1 or 0 else s.pos=math.max(0,math.min(#NAMES-1,s.pos+d*(fine and Turn/4 or Turn))) s.at=math.floor(s.pos) end end}}}
function vector2(l) return {size=function() return #l end,at=function(_,i) return l[i+1] end} end
focus,at=0,0
local function fresh() kit={sound("Kick 1","Sampler"),sound("Sound 2"),sound("Snare","Sampler","EQ"),sound("My Own","Sampler","Nightjar Send"),sound("From Live","Nightjar Receive"),sound("Blip","Sampler"),sound("Kick 2","Sampler")} groups={kit} log={} S.Run=nil S.Message=nil created=0 focus,at=0,2 end
-- what a press would do now, as the mixer asks for it
local function can() local text,lit=S.getButton() if text then return text,lit end local group,lacking,added=S.look() if not group or #lacking+#added==0 then return "",false end return #lacking>0 and "SEND A1" or "UNSEND A1",#lacking==0 end
local function run() for i=1,2000 do S.step() if not S.Run then return i end end error("never ends") end
local function list() local t={} for i,s in ipairs(kit) do local l=s.slots[#s.slots] t[i]=#s.slots..(l and l.name=="Nightjar Send" and shown(l)..l.on or "") end return table.concat(t," ") end
local DONE="2Kick1 0 3Snare1 2Off0 1 2Sound 61 2Kick1"
for _,case in ipairs{{1,0},{1,5},{0.3,0},{3,1}} do Turn,Late=case[1],case[2] fresh()
  assert(S.getButton()==nil); local t,lit=can(); assert(t=="SEND A1" and not lit)
  S.press(); assert(S.getButton()=="STOP 1/4"); run(); assert(S.getButton()=="DONE",S.getButton().." "..table.concat(log,"\n")); assert(list()==DONE,list().." turn "..Turn); assert(created==4)
  for _,i in ipairs{1,3,6,7} do assert(kit[i].focus==(i==1 and 1 or 2) or kit[i].focus==#kit[i].slots,"focus") end assert(at==2,"the sound that had the focus has it again")
  for _=1,50 do S.step() end assert(S.getButton()==nil); t,lit=can(); assert(t=="UNSEND A1" and lit)
  S.press(); run(); assert(list()=="1 0 2 2Off0 1 1 1",list()); assert(S.getButton()=="DONE") end
-- names with a number, as the second of two kicks shows
Turn,Late=1,0; fresh(); S.press(); run(); kit[7].slots[2].number=2; S.Message=nil; assert(can()=="UNSEND A1")
-- a new sound joins a group that is sent: only that one gets a Send
kit[2]=sound("Clap","Sampler"); assert(can()=="SEND A1"); S.press(); run(); assert(list():match("^2Kick1 2Clap1") and created==5)
-- stop, and going away
fresh(); S.press(); for _=1,8 do S.step() end S.press(); assert(not S.Run and S.getButton()=="STOPPED"); local n=created; for _=1,60 do S.step() end assert(created==n and n<4)
fresh(); S.press(); S.step(); S.stop(); assert(not S.Run and not S.Message)
-- the project closes, the group goes, a sound gets a Send by hand meanwhile
fresh(); S.press(); S.step(); groups=nil; run(); assert(S.Message=="STOPPED"); assert(can()=="STOPPED"); S.Message=nil; assert(can()=="")
fresh(); S.press(); S.step(); groups={}; run(); assert(S.Message=="STOPPED")
fresh(); S.press(); kit[7].slots[2]=plug("Nightjar Send"); run(); assert(S.Message=="DONE 3/4" and #kit[7].slots==2)
-- never appears, not installed, an error, an older Send without Sound Name
fresh(); Late=1e9; S.press(); run(); assert(S.Message=="FAILED" and created==1); Late=0
fresh(); Installed=false; S.press(); assert(S.Message=="NO PLUG-IN" and created==0); Installed=true
fresh(); local real=NI.DATA.PluginHelper.createPluginModule; NI.DATA.PluginHelper.createPluginModule=function() error("boom") end; S.press(); run(); assert(S.Message=="FAILED" and log[#log-1]:match("boom")); NI.DATA.PluginHelper.createPluginModule=real
fresh(); Old=true; S.press(); run(); assert(S.Message=="DONE" and kit[1].slots[2].on==1); S.Message=nil; assert(can()=="","does not remove what it cannot tell apart"); Old=false
-- nothing to do
fresh(); groups={{sound("Sound 1")}}; assert(can()==""); S.press(); assert(not S.Run); focus=99; assert(can()==""); S.press(); assert(not S.Run)
-- as on the device: a Send in front of the instrument, one in its place, pads that take the focus, one that never gives it
fresh(); BAD="front"; S.press(); run(); assert(S.Message=="FAILED" and created==1 and #kit[1].slots==1 and kit[1].slots[1].name=="Sampler")
fresh(); BAD="replace"; S.press(); run(); assert(S.Message=="CHECK 1" and created==1); BAD=nil
fresh(); S.press(); for i=1,2000 do if i%7==0 then at=5 end S.step() if not S.Run then break end end assert(S.Message=="DONE" and list()==DONE,list())
fresh(); STUCK=true; S.press(); run(); assert(S.Message=="FAILED" and created==1,S.Message); STUCK=nil
fresh(); S.press(); S.step(); focus=1; run(); assert(S.Message=="STOPPED")
-- exact names: shown when the Send takes them, no file left behind, and all goes on without a card
fresh(); Exact=true; kit[2]=sound("Sound 3","Sampler"); kit[6]=sound("Off","Sampler"); kit[7]=sound("OpenHH Resonate 2","Sampler"); S.press(); run()
assert(S.Message=="DONE" and list()=="2Kick 11 2Sound 31 3Snare1 2Off0 1 2Sound 61 2OpenHH Resonate 21" and file2==nil,list()); S.Message=nil; assert(can()=="UNSEND A1")
fresh(); S.press(); S.step() S.step(); while not file2 do S.step() end S.stop(); assert(file2==nil)
fresh(); NoCard=true; S.press(); run(); assert(S.Message=="DONE" and list()==DONE); NoCard,Exact=false,false
print("send group ok")
