-- The mixer page against a stand-in project: lua mixer.lua ../mixer/NightjarMixerPage.lua
local W={}; W.__index=function(_,k) return rawget(W,k) or function() end end
function W:setText(t) self.text=t end function W:setVisible(v) self.visible=v end function W:setSelected(v) self.selected=v end function W:style(_,c) self.class=c end function W:setPos(x,y) self.x,self.y=x,y end function W:setAttribute(a,v) self[a]=v drawn=drawn+1 end function W:setPaletteColorIndex(c) self.color=c end
drawn=0; MUTE={}
local function w() return setmetatable({},W) end
local TYPE_HOST=7
-- A project whose objects can die: using a dead one is an error here and a crash on the device
local function object(o) return setmetatable(o,{__index=function(_,k) error("no "..tostring(k),2) end}) end
local function vector(list) return object{size=function() return #list end,at=function(_,i) assert(i<#list,"past the end") return list[i+1] end} end
local function param(name,value,text) return object{name=name,value=value,text=text} end
local function slot(name,params,host)
  local s; s=object{name=name,params=params,dead=false,getModule=function() assert(not s.dead,"dead slot used") return object{
    getInfo=function() return object{getId=function() return host==false and 1 or TYPE_HOST end} end,
    getNumPages=function() return math.ceil(#params/8) end,getParameter=function(_,g,p,i) assert(g==0) return params[p*8+i+1] end} end}
  return s end
local onoff=function(p) return p.value>=0.5 and "On" or "Off" end
local db=function(p) return string.format("%.2f",p.value) end
local function send(on) return slot("Nightjar Send",{param("Enable",on,onoff),param("Level",1,db),param("Status",0,function() return "Sending" end)}) end
local function receive(on) return slot("Nightjar Receive",{param("Enable",on,onoff),param("Level",0.5,db),param("Source",0,db),param("Delay",0,db),param("Align",0,db),param("Status",0,function() return "Receiving" end)}) end
local function holder(name,slots,more) local o={slots=slots,getChain=function() return object{getSlots=function() return vector(slots) end} end,getDisplayName=function() return name end,getColorParameter=function() return object{getValue=function() return #name end} end,getMuteParameter=function() return object{getValue=function() return MUTE[name]==true end} end,getLevel=function(_,c) return LEVEL and LEVEL(name,c) or 0 end}
  for k,v in pairs(more or {}) do o[k]=v end return object(o) end
local kick=holder("Kick",{slot("Sampler",{},false),send(1)}); local bass=holder("Bass",{receive(0)})
local A=holder("Adder Kit",{slot("EQ",{},false)},{getSounds=function() return vector{kick,holder("Empty",{}),bass} end})
local B=holder("Pads",{send(0)},{getSounds=function() return vector{} end})
local groups={A,B}
local song=holder("Song",{send(1)},{getGroups=function() return vector(groups) end})

N={}; local link={value=true,getValue=function(l) return l.value end}; App={getWorkspace=function() return {getLinkEnabledParameter=function() return link end} end}; local inStack=false; NHLController={getPageStack=function() return {isPageInStack=function(_,id) return id==42 and inStack end} end,setEncoderMode=function()end,setPadMode=function()end}
NI={APP={isStandalone=function() return true end},HW={FEATURE={PADS=true},ENC_MODE_NONE=0,PAD_MODE_SOUND=1},UTILS={Symbol=function(x) return x end},GUI={insertLabel=function(_,n) local l=w() l.id=n N[#N+1]=l N[n]=l return l end,enableCropModeForLabel=function()end,ParameterWidgetHelper={getValueString=function(p) return p.text(p) end,getParameterName=function(p) return p.name end}},
 DATA={ModuleInfo={ID_PLUGINHOST=TYPE_HOST},SlotAlgorithms={getDisplayName=function(s) return s.name end},StateHelper={getFocusSong=function() return song end,getFocusGroupIndex=function() return 0 end},Group={getLabel=function(i) return string.char(65+i).."1" end},
 ParameterAccess={setBoolParameter=function(_,q,v) q.value=v end,addParameterWheelDelta=function(_,p,d) p.value=math.max(0,math.min(1,p.value+d/100)) end,addParameterEncoderDelta=function(_,p,d) p.value=math.max(0,math.min(1,p.value+d)) end}}}
MaschineHelper={getModulatedValueNormalized=function(p) return p.value end}
local leds; LEDHelper={updateLeftRightLEDsWithParameters=function(_,n,i) leds=n.." "..i end}
package.preload['Scripts/Shared/Helpers/classy']=function() return function(_,base) local c={} c.__index=c return setmetatable(c,{__index=base,__call=function(_,...) local o=setmetatable({},c) o:__init(...) return o end}) end end
for _,m in ipairs{"Pages/PageMaschine","Components/ScreenMaschine","Helpers/MaschineHelper","Helpers/LedHelper"} do package.preload["Scripts/Shared/"..m]=function() return true end end
package.preload["Scripts/Mods/nightjar-mixer/SendGroup"]=function() dofile((arg[1]:gsub("[^/]*$","SendGroup.lua"))) return true end   -- sendgroup.lua tests what it does
package.preload["Scripts/Mods/nightjar-mixer/SendBoard"]=function() dofile((arg[1]:gsub("[^/]*$","SendBoard.lua"))) return true end
package.preload["Scripts/Mods/nightjar-mixer/SoundColors"]=function() dofile((arg[1]:gsub("[^/]*$","SoundColors.lua"))) return true end
local H={}; H.__index=H; function H:update() end
PageMaschine={__init=function(s,_,c) s.Controller=c s.ParameterHandler=setmetatable({Parameters={}},H) end,onShow=function()end,updateParameters=function(s) s.ParameterHandler:update() end}
ScreenMaschine=function() local s={ScreenLeft=w(),ScreenRight=w(),ScreenButton={},addParameterBar=function()end,addScreenButtonBar=function()end} for i=1,8 do s.ScreenButton[i]=w() end return s end
dofile(arg[1]); local log={}; NightjarMixerPage.trace=function(t) log[#log+1]=t end
local p=NightjarMixerPage({PageManager={getPageID=function() return 42 end},updateScreenButtonLEDs=function()end,getShiftPressed=function() return SHIFT==true end,CapacitiveList={assignParametersToCaps=function()end}})
local h,b=p.ParameterHandler,p.Screen.ScreenButton
local function tick(n) for _=1,n or 60 do p:onControllerTimer() end assert(not p.Failed,log[#log]) end
local function part(k,i) return N["NightjarMixer"..k..i] end
local function col(i) if not part("Plate",i).visible then for _,k in ipairs{"Bar","Name","NameTop","NameBottom","Fader","MeterLeft","Lamp","Value"} do assert(not part(k,i).visible) end return b[i].text.."|off|||" end return table.concat({b[i].text,b[i].selected and "on" or "off",part("Where",i).text.." "..part("Name",i).text,part("Status",i).text,part("Value",i).text},"|") end
local function is(i,want) assert(col(i)==want,i..": "..col(i).." instead of "..want) end
SHIFT=true; p:onShow(true); assert(N.NightjarMixerQuiet.text=="Listening..." and N.NightjarMixerQuiet.visible and N.NightjarMixerLogo.visible); tick()
is(1,"SEND|on|MASTER Master|Sending|1.00"); is(2,"SEND|on|A1 : 1 Kick|Sending|1.00"); is(3,"RECEIVE|off|A1 : 3 Bass|Receiving|0.50"); is(4,"SEND|off|B1 Pads|Sending|1.00"); is(5,"|off|||")
assert(b[4].visible and not b[5].visible and leds=="1 1"); song.slots[1].params[1].value=0; kick.slots[2].params[1].value=0; tick(); local before=drawn; tick(); assert(drawn==before,"draws only changes"); song.slots[1].params[1].value=1; kick.slots[2].params[1].value=1; tick()
-- looks: out and in differ, off is grey, the colour is the sound's, the logo stays while the right display is free
assert(part("Fader",1).look=="send" and part("Fader",3).look=="off" and part("Plate",3).look=="receive" and part("Fader",1).frame=="f63" and part("Fader",3).frame=="f32")
assert(part("Bar",1).color==0 and part("Bar",2).color==5 and N.NightjarMixerLogo.visible and not N.NightjarMixerQuiet.visible and part("Bar",6).x==127)
-- names that are too long for a line get two, at a space, or inside a long word but never inside a letter
do local get=kick.getDisplayName; local function lines(n) kick.getDisplayName=function() return n end; tick(6); local a,t,u=part("Name",2),part("NameTop",2),part("NameBottom",2); assert(t.visible==u.visible and a.visible~=t.visible); return a.visible and a.text or t.text.."|"..u.text end
for n,want in pairs{["Snare"]="Snare",[""]="",["Drums[98] ANT 1 Slice 1"]="Drums[98] ANT 1|Slice 1",["Guitar[71] Gm Resonate"]="Guitar[71] Gm|Resonate",["Drums[98] ANT 1 Slice 16"]="Drums[98] ANT 1|Slice 16"} do assert(lines(n)==want,lines(n)) end
local a,c=lines(("\195\164"):rep(20)):match("^(.*)|(.*)$"); assert(#a%2==0 and a..c==("\195\164"):rep(20) and #a>16); assert(lines("Verylongnamewithoutspaces"):gsub("|","")=="Verylongnamewithoutspaces")
kick.getDisplayName=get; tick(6); is(2,"SEND|on|A1 : 1 Kick|Sending|1.00") end
-- the colours of the Sends that are on go into a file, once they hold still, and only when they change
do local files,open={},io.open; io.open=function(path,mode) if path:match("^/tmp/") then return nil end assert(path=="/run/media/mmcblk0p1/Native Instruments/Nightjar Colors.txt" and mode=="w"); return {write=function(_,t) files[#files+1]=t end,close=function() end} end
local ps=kick.slots[2].params; for i=4,12 do ps[i]=param("p"..i,0,function() return ({[5]="Drums",[12]="Drums[98] ANT 1\nSlice 1"})[i] or "" end) end
NightjarSoundColors.Written=nil; tick(200); assert(#files==1 and files[1]=="FFFF00 Drums[98] ANT 1 Slice 1\nend\n" or error(files[1])); ps[12].text=function() return "Off" end; tick(200); assert(#files==2 and files[2]=="FFFF00 Drums\nend\n" or error(files[2]))
ps[1].value=0; tick(200); assert(#files==3 and files[3]=="end\n"); io.open=function() return nil,"no card" end; ps[1].value=1; tick(200); assert(not p.Failed); io.open=open; for i=12,4,-1 do ps[i]=nil end; tick(6) end
-- arrows run only while audio flows, meters follow the sound of each strip
local function runs(k,i) local f={} for _=1,60 do p:onControllerTimer() f[part(k,i).frame]=true end local n=0 for _ in pairs(f) do n=n+1 end return n end
assert(runs("Flow",1)==4 and runs("Flow",3)==1 and part("Flow",3).frame=="f0" and runs("Lamp",1)==1 and part("Lamp",1).frame=="f2")
LEVEL=function(n,c) return n=="Kick" and (c==0 and 1 or 0.0317) or n=="Bass" and 0/0 or 0 end; tick(3)
assert(part("MeterLeft",2).frame=="f30" and part("MeterRight",2).frame=="f15" and part("MeterLeft",1).frame=="f0" and part("MeterLeft",3).frame=="f0"); LEVEL=nil; tick(3)
do local st=kick.slots[2].params[3]; local was=st.text; st.text=function() return "Waiting" end; tick(6); assert(runs("Lamp",2)==2 and runs("Flow",2)==1); st.text=was; tick(6) end
-- on and off, level, both on plug-ins that have no focus; releases and empty columns do nothing
p:onScreenButton(3,true); p:onScreenButton(3,false); is(3,"RECEIVE|on|A1 : 3 Bass|Receiving|0.50"); p:onScreenButton(3,true); is(3,"RECEIVE|off|A1 : 3 Bass|Receiving|0.50"); is(4,"SEND|off|B1 Pads|Sending|1.00")
p:onScreenEncoder(3,0.25); is(3,"RECEIVE|off|A1 : 3 Bass|Receiving|0.75"); p:onScreenButton(7,true); p:onScreenEncoder(7,1); assert(not p.Failed)
-- without SHIFT: the views, then what is about all; the strips stay. SHIFT brings their switches back
do local group,look=0,{0,{0,1},{}}; NI.DATA.StateHelper.getFocusGroupIndex=function() return group end; NightjarSendGroup.look=function() return look[1],look[2],look[3] end
  local pressed,message=0; NightjarSendGroup.getButton=function() if NightjarSendGroup.Run then return "STOP 1/4",true end return message end; NightjarSendGroup.press=function() pressed=pressed+1; if NightjarSendGroup.Run then NightjarSendGroup.Run,message=nil,"STOPPED" else NightjarSendGroup.Run={} end NightjarSendGroup.Message=message end; NightjarSendGroup.step=function() end
  local function row() local t={} for i=1,8 do t[i]=b[i].text..(b[i].selected and "+" or "") assert(b[i].visible==(b[i].text~="")) end return table.concat(t,"|") end
  local function wants(w) assert(row()==w,row().." instead of "..w) end
  SHIFT=false; tick(20); wants("LIVE+|||LINK+|ALL OFF|||A1 TO LIVE"); assert(part("Plate",2).visible and N.NightjarMixerLogo.visible)
  local opened={}; p.Views={live=error,sounds=function() opened[#opened+1]="sounds" end,crowd=function() opened[#opened+1]="crowd" end}; p:onScreenButton(1,true); p:onScreenButton(2,true); p:onScreenButton(3,true); p:onScreenButton(3,false); p:onScreenButton(7,true); assert(table.concat(opened," ")=="sounds crowd" and pressed==0); wants("LIVE+|SOUNDS|CROWD|LINK+|ALL OFF|||A1 TO LIVE")
  SHIFT=true; tick(6); is(1,"SEND|on|MASTER Master|Sending|1.00"); is(3,"RECEIVE|off|A1 : 3 Bass|Receiving|0.75"); SHIFT=false; tick(20)
  -- another view takes the buttons at once: nothing is drawn on them any more
  p.Views.sounds=function() p:onShow(false); b[1].text="theirs" end; p:onScreenButton(2,true); assert(b[1].text=="theirs"); p:onShow(true); tick(); p.Views={}
  local stems,sent={},{}
  local function full(s,name) local q=s.params; for i=4,12 do q[i]=param("p"..i,0,function() return ({[5]=name,[12]="Off"})[i] or "" end) end q[9]=param("Record Stems",0,onoff); q[10]=param("Stems",0,function() return stems.text end); q[11]=param("Stems Length",0,function() return "1:23" end) return q end
  local late=send(1); full(late,"Late"); bass.slots[2]=late; full(kick.slots[2],"Kick"); tick()
  local open=io.open; io.open=function(path) if path:match("^/tmp/") then return nil end return {write=function(_,t) sent[#sent+1]=t end,close=function() end} end; NightjarSoundColors.Written=nil
  -- some sounds were given no Send by hand: then the button is for the tracks alone
  stems.text="Ready"; tick(20); wants("LIVE+|||LINK+|ALL OFF|REC STEMS||A1 TO LIVE")
  p:onScreenButton(4,true); assert(link.value==false); wants("LIVE+|||LINK|ALL OFF|REC STEMS||A1 TO LIVE"); p:onScreenButton(4,true); assert(link.value)
  -- off takes all of them, on the master and in other groups too, but no Receive; then on
  local rec=bass.slots[1].params[1]; local was=rec.value; rec.value=1; look={0,{},{}}; p:onScreenButton(5,true); tick(20); assert(song.slots[1].params[1].value==0 and kick.slots[2].params[1].value==0 and late.params[1].value==0 and rec.value==1); wants("LIVE+|||LINK+|ALL ON|REC STEMS||"); rec.value=was
  p:onScreenButton(5,true); tick(20); assert(B.slots[1].params[1].value==1 and late.params[1].value==1 and row():match("ALL OFF")); B.slots[1].params[1].value=0
  -- a Send taken out while they are switched is passed over
  p:onScreenButton(5,true); table.remove(bass.slots); late.dead=true; tick(); assert(kick.slots[2].params[1].value==0); p:onScreenButton(5,true); tick(12); late.dead=false; bass.slots[2]=late; B.slots[1].params[1].value=0; tick()
  -- stems: start, stop, start again when Maschine has kept the old value
  local r=kick.slots[2].params[9]; p:onScreenButton(6,true); assert(r.value==1); stems.text="Recording"; tick(20); assert(row():match("STOP 1:23%+")); p:onScreenButton(6,true); assert(r.value==0); stems.text="Saving"; tick(20); assert(row():match("SAVING")); stems.text="Card full"; tick(20); assert(row():match("CARD FULL"))
  stems.text="Saved"; r.value=1; local turns,add={},NI.DATA.ParameterAccess.addParameterWheelDelta; NI.DATA.ParameterAccess.addParameterWheelDelta=function(a,q,d,...) turns[#turns+1]=d; add(a,q,d,...) end; p:onScreenButton(6,true); assert(r.value==1 and table.concat(turns," ")=="-200 200"); NI.DATA.ParameterAccess.addParameterWheelDelta=add
  -- all sounds have their Send: the button asks for the tracks, only the group's, in the order of its sounds; the file says the plain colours again after a while, on a second press, and when the page goes
  tick(20); sent={}; p:onScreenButton(8,true); assert(#sent==1 and sent[1]=="010104 Kick\n010304 Late\nend\n" and pressed==0,sent[1]); tick(6); assert(row():match("|ASKING 20%+$")); tick(980); assert(#sent==1); tick(20); assert(#sent==2 and sent[2]=="FFFF00 Kick\nFFFF00 Late\nend\n",sent[2]); assert(row():match("A1 TO LIVE$"))
  p:onScreenButton(8,true); p:onScreenButton(8,true); assert(#sent==4 and sent[4]==sent[2]); p:onScreenButton(8,true); p:onShow(false); assert(#sent==6 and sent[6]==sent[2]); p:onShow(true)
  group,look=1,{1,{},{}}; tick(20); wants("LIVE+|||LINK+|ALL OFF|REC STEMS||"); p:onScreenButton(8,true); assert(#sent==6 and pressed==0)
  -- one press: first the Sends, then, once a search has found them, the tracks. Only the button to stop shows meanwhile
  group,look=0,{0,{4},{1}}; tick(20); p:onScreenButton(8,true); assert(pressed==1); wants("LIVE+|||||||STOP 1/4+"); p:onScreenButton(5,true); p:onScreenButton(2,true); assert(late.params[1].value==1); tick(20); assert(#sent==6)
  NightjarSendGroup.Run,message,look=nil,"DONE",{0,{},{1,4}}; NightjarSendGroup.Message="DONE"; tick(100); assert(#sent==7 and sent[7]:match("^010104 Kick") and p.AskUntil and not p.ToLive,#sent); p:onScreenButton(8,true); assert(#sent==8); message=nil; NightjarSendGroup.Message=nil
  -- stopped, or on another group by then: no tracks
  look={0,{4},{1}}; tick(20); p:onScreenButton(8,true); p:onScreenButton(8,true); assert(pressed==3 and not p.ToLive); tick(100); message=nil; NightjarSendGroup.Message=nil
  p:onScreenButton(8,true); NightjarSendGroup.Run,NightjarSendGroup.Message=nil,"NO PLUG-IN"; tick(100); assert(not p.ToLive); p:onScreenButton(8,true); NightjarSendGroup.Run,NightjarSendGroup.Message=nil,"DONE"; group=1; tick(100); assert(not p.ToLive and #sent==8); group=0; NightjarSendGroup.Message=nil
  -- all Sends of the group are off and were put there by the button: it takes them away, and no tracks follow. By hand: it leaves them
  look={0,{},{1,4}}; late.params[1].value=0; kick.slots[2].params[1].value=0; tick(20); assert(row():match("REMOVE A1$")); local n=pressed; p:onScreenButton(8,true); assert(pressed==n+1 and not p.ToLive); NightjarSendGroup.Run=nil; look={0,{},{}}; tick(20); assert(row():match("||$")); kick.slots[2].params[1].value=1
  -- a Send put on one sound by hand is a choice: the others get none
  look={0,{4},{}}; tick(20); n=pressed; p:onScreenButton(8,true); assert(pressed==n and #sent==9); p:onScreenButton(8,true)
  -- CATCH: every Receive that is on and has memory, at once, and it is kept without another press
  local onText=function(q) return q.value>=0.5 and "On" or "Off" end; local loop,kept="Filling","--"
  local function memory(s,new) local q=s.params; for i=7,22 do q[i]=param("q"..i,0,function() return "" end) end q[17]=param("Catch",0,onText); q[20]=param("Loop",0,function() return loop end); if new then q[21]=param("Keep",0,onText); q[22]=param("Kept",0,function() return kept end) end return q end
  local old=receive(1); bass.slots[3]=old; memory(old); local q=memory(bass.slots[1],true); q[1].value=1; tick(); assert(row():match("|LISTENING|")); p:onScreenButton(7,true); assert(q[17].value==0)
  loop="Ready"; tick(20); assert(row():match("|CATCH|")); p:onScreenButton(7,true); assert(q[17].value==1 and old.params[17].value==1 and q[21].value==0); loop="4 bars"; tick(60); assert(q[21].value==1); kept="Saving"; tick(20); assert(row():match("|SAVING%+|")); kept="Saved"; tick(20); assert(row():match("|CAUGHT%+|"))
  -- Receive did not take Keep yet: asked again, but not for ever, and not when the card refused
  kept,q[21].value="--",0; tick(60); assert(q[21].value==1); q[21].value=0; tick(200); q[21].value=0; tick(60); assert(q[21].value==0 and not p.Keeping); kept="Card full"; tick(20); assert(row():match("|CARD FULL%+|"))
  p:onScreenButton(7,true); assert(q[17].value==0 and old.params[17].value==0 and not p.Keeping); loop,kept="Ready","No card"; tick(20); p:onScreenButton(7,true); assert(q[17].value==1); tick(100); assert(q[21].value==0); p:onScreenButton(7,true)
  -- only a Receive without Keep, from an older project: its loop plays and is not saved
  q[1].value,kept=0,"--"; tick(20); p:onScreenButton(7,true); tick(20); assert(old.params[17].value==1 and row():match("|NOT SAVED%+|")); p:onScreenButton(7,true); assert(old.params[17].value==0)
  -- a Receive that is off neither catches nor counts
  q[1].value,old.params[1].value=0,0; tick(20); assert(row():match("|REC STEMS||")); p:onScreenButton(7,true); assert(q[17].value==0); table.remove(bass.slots); for i=22,7,-1 do q[i]=nil end
  io.open=open; SHIFT=true; table.remove(bass.slots); for i=12,4,-1 do kick.slots[2].params[i]=nil end; tick() end
-- from a strip to its panel: PLUG-IN with a hand on the encoder, or up to two seconds after
do local S,D=NI.DATA.StateHelper,NI.DATA; local tab,group,sound,slots,moves=3,0,1,{},{}; local was=S.getFocusGroupIndex; NI.HW.BUTTON_PLUGIN,NI.HW.BUTTON_BROWSE=77,78; D.LEVEL_TAB_SONG,D.LEVEL_TAB_GROUP,D.LEVEL_TAB_SOUND=0,1,2
  rawset(song,"getLevelTab",function() return tab end); S.getFocusGroupIndex=function() return group end; S.getFocusSoundIndex=function() return sound end
  -- Maschine takes note of a change a moment later. Another group has another sound in focus
  local late; local function later(name,f) moves[#moves+1]=name; late=late or f end
  D.SongAccess={setLevelTab=function(_,s,t) assert(s==song) later("tab",function() tab=t end) end,setFocusGroup=function(_,s,g,b) assert(s==song and b==false) for i,x in ipairs(groups) do if x==g then later("group",function() group,sound=i-1,1 end) end end end}
  D.GroupAccess={setFocusSound=function(_,g,s,b) assert(g==A and b==false) later("sound",function() sound=s==kick and 0 or s==bass and 2 or error("which") end) end}
  local function key() return tab==0 and "M" or tab==1 and "G"..group or group.."/"..sound end
  D.ChainAccess={setFocusSlot=function(_,v,s,b) assert(b==false) local k=key() for i=0,v:size()-1 do if v:at(i)==s then later("slot",function() slots[k]=i end) end end end}; S.getFocusSlotIndex=function() return slots[key()] or 0 end
  local opened,plain={},0; local has=true; local open=NightjarMixerPage.openPanel; NightjarMixerPage.openPanel=function() if has then opened[#opened+1]=key().." "..S.getFocusSlotIndex() end return has end; p.Controller.onControlButton=function(_,on,b) assert(on and b==77) plain=plain+1 end
  local function plugin() return p:onPageButton(77,1,true) end
  local function wait(n) for _=1,n or 60 do p:onControllerTimer(); if late then late(); late=nil end end assert(not p.Failed,log[#log]) end
  -- no strip in hand, an empty column, another button, the release: Maschine's own
  assert(not plugin()); p:onCapTouched(8,true); assert(not plugin() and not p.Jump); p:onCapTouched(8,false); p:onCapTouched(2,true); assert(not p:onPageButton(78,1,true) and not p:onPageButton(77,1,false) and not p.Jump)
  -- held for long: the sound, then its slot, and only then the panel, once
  wait(300); assert(plugin()); assert(#opened==0); wait(); assert(#opened==1 and opened[1]=="0/0 1" and not p.Jump and plain==0,opened[1]); p:onCapTouched(2,false)
  -- let go: two seconds. Turned without a report of touches: the same
  p:onShow(true); p:onCapTouched(3,true); p:onCapTouched(3,false); wait(110); assert(not plugin()); p:onScreenEncoder(3,0); wait(80); assert(plugin()); wait(); assert(opened[2]=="0/2 0")
  -- a group and the master, from wherever the focus is. The last encoder counts, and one that is held is not forgotten when it turns
  p:onShow(true); p:onCapTouched(1,true); p:onCapTouched(4,true); p:onScreenEncoder(4,0); wait(200); moves={}; assert(plugin()); wait(); assert(opened[3]=="G1 0" and table.concat(moves," "):match("^tab") ,opened[3]); p:onShow(true); p:onScreenEncoder(1,0); assert(plugin()); wait(); assert(opened[4]=="M 0")
  -- already there: at once. Without the front panels: Maschine's plug-in page
  p:onShow(true); p:onScreenEncoder(1,0); assert(plugin()); wait(2); assert(#opened==5); has=false; p:onShow(true); p:onScreenEncoder(1,0); assert(plugin()); wait(); assert(plain==1 and #opened==5); has=true
  -- the focus won't move, or the plug-in goes: the mixer stays. Another page cancels it. Other strips after the arrows, and not while Sends are added
  p:onShow(true); local set=D.SongAccess.setLevelTab; D.SongAccess.setLevelTab=function() end; p:onScreenEncoder(2,0); assert(plugin()); wait(100); assert(not p.Jump and #opened==5); p:onScreenEncoder(2,0); assert(plugin()); p:onShow(false); p:onShow(true); assert(not p.Jump); D.SongAccess.setLevelTab=set
  p:onScreenEncoder(4,0); assert(plugin()); local gone=table.remove(B.slots); wait(); assert(not p.Jump and #opened==5); B.slots[1]=gone; wait(); p:onScreenEncoder(2,0); h.PrevNextPageFunc(1); assert(not plugin()); p:onScreenEncoder(2,0); NightjarSendGroup.Run={At=1,Sounds={},Wait=9999}; assert(not plugin()); NightjarSendGroup.Run=nil
  rawset(song,"getLevelTab",nil); S.getFocusGroupIndex=was; NightjarMixerPage.openPanel=open; p:onShow(true); tick() end
-- a plug-in is taken out while the page shows: never touched again, and gone after the next search
kick.slots[2].dead=true; table.remove(kick.slots,2); p:onScreenButton(2,true); p:onScreenEncoder(2,1); assert(not p.Failed,log[#log]); tick(); is(2,"RECEIVE|off|A1 : 3 Bass|Receiving|0.75")
-- a whole group goes
table.remove(groups,2); p:onScreenButton(3,true); assert(not p.Failed); tick(); is(3,"|off|||")
-- more than eight: arrow pages
for i=1,9 do bass.slots[#bass.slots+1]=send(1) end; tick(); assert(leds=="2 1" and not N.NightjarMixerLogo.visible); h.PrevNextPageFunc(1); assert(leds=="2 2"); is(3,"SEND|on|A1 : 3 Bass|Sending|1.00"); is(4,"|off|||"); h.PrevNextPageFunc(1); assert(h.PageIndex==2)
for i=1,9 do table.remove(bass.slots) end; tick(); assert(h.PageIndex==1 and leds=="1 1")
-- nothing there, no project, and an error only once
groups[1]=nil; table.remove(song.slots); tick(); assert(N.NightjarMixerQuiet.text:match("^All quiet") and N.NightjarMixerQuiet.visible and N.NightjarMixerHint.text~=""); song=nil; tick()
NI.DATA.StateHelper.getFocusSong=function() error("x") end; local n=#log; for _=1,100 do p:onControllerTimer() end; assert(p.Failed and #log==n+1); p:onShow(false)
if arg[2] then dofile(arg[2]) end
-- Maschine's busy page covers this one while a plug-in loads: the run goes on. Leaving the page stops it
local stops=0; NightjarSendGroup.stop=function() stops=stops+1 end
inStack=true; p:onShow(false); assert(stops==0); p:onShow(true); inStack=false; p:onShow(false); assert(stops==1); p:onShow(true)
-- mod.lua: the panel of the mod, which then takes the mixer's place and comes back to it, or the one of make_overlay.py on top
do local top,hand=42,nil; NHLController.getPageStack=function() return {getTopPage=function() return top end} end
  local page={id=42,instance={},open=function() top="mixer" end}; local mods={trace=print,page=function(s) page.ready=s.ready return page end,shiftButton=function() end,wrap=function(m,f,w) assert(m:match("HardwareControllerBase$") and f=="onControllerTimer"); page.timer=w end,focusPanel=function() return hand end}
  dofile((arg[1]:gsub("[^/]*$","mod.lua"))).setup(mods); page.ready(); local open=NightjarMixerPage.openPanel
  do local order=""; page.instance.watch=function() order=order.."watch" end; page.timer(function() order=order.."Maschine " end); assert(order=="Maschine watch"); page.instance=nil; page.timer(function() end); page.instance={} end   -- the mutes, on every page
  assert(rawget(_G,"NightjarPanelPage")==nil and open()==false); local n=0; NightjarPanelPage={PageID=42,getFocusPanel=function() return "nightjarsend" end,open=function() n=n+1 end}
  hand={open=function() n=n+10 end}; assert(open() and n==10); NightjarPanelPage.Return(); assert(top=="mixer"); NightjarPanelPage.Return=nil; hand,NightjarPanelPage.PageID=nil,9; assert(open() and n==11 and NightjarPanelPage.Return==nil)
  NightjarPanelPage.getFocusPanel=function() end; assert(open()==false); mods.focusPanel=nil; assert(open()==false) end
-- mutes, and what a Send sends. The Sends' side is played here; board_test.cpp has the real one
do local real,rename=io.open,os.rename; local said,writes,levels="",0,nil; local fresh
  io.open=function(path,mode) if path=="/tmp/nightjar-mixer.txt.new" then assert(mode=="w"); fresh="" return {write=function(_,...) fresh=fresh..table.concat{...} end,close=function() end} elseif path=="/tmp/nightjar-levels.txt" then return levels and {read=function() return levels() end,close=function() end} end return nil,"no" end
  os.rename=function(a,b) assert(a=="/tmp/nightjar-mixer.txt.new" and b=="/tmp/nightjar-mixer.txt"); said,writes=fresh,writes+1 return true end
  local function body() return (said:gsub("^nightjar 1 %d+\n","")) end
  NI.DATA.StateHelper.getFocusSong=function() return song end; p.Failed=false; SHIFT=false; LEVEL=nil; MUTE={}; for i=#groups,1,-1 do groups[i]=nil end
  local ps={param("Enable",1,onoff),param("Level",1,db),param("Status",0,function() return "Sending" end),param("Signal",0,db),param("Name",0,function() return "Drums" end)}
  local q=holder("Tom",{slot("Nightjar Send",ps)}); groups[1]=holder("Kit",{},{getSounds=function() return vector{q} end}); song=holder("Song",{},{getGroups=function() return vector(groups) end})
  local function watch(n) for _=1,n or 30 do p:watch() end end
  -- with the mixer closed: found, and a mute is told within a tenth of a second, once more every second, and its end once
  NightjarMixerPage.Showing=false; p.SearchGroup=nil; watch(60); assert(#p.Places==1 and body()=="end\n",body()); local w0=writes; watch(200); assert(writes==w0)
  MUTE.Tom=true; watch(3); assert(body()=="muted Drums\nend\n" and writes==w0+1); watch(100); assert(writes==w0+3); MUTE.Tom=nil; watch(3); assert(body()=="end\n" and writes==w0+4); watch(200); assert(writes==w0+4)
  local last=tonumber(said:match("^nightjar 1 (%d+)")); MUTE.Kit=true; watch(3); assert(body()=="muted Drums\nend\n" and tonumber(said:match("^nightjar 1 (%d+)"))>last)    -- the group's too
  ps[5].text=function() return "Drums 2" end; watch(30); assert(body()=="muted Drums 2\nend\n"); ps[5].text=function() return "Drums" end; MUTE={}; watch(30)
  NightjarSendGroup.Run={}; p.SearchGroup=nil; watch(50); assert(p.SearchGroup==nil); NightjarSendGroup.Run=nil
  -- shown: it asks for the levels, and draws what goes out and not the sound's output
  p:onShow(true); watch(3); assert(body()=="levels\nend\n"); LEVEL=function() return 1 end; local n,l=0,"0 300"; levels=function() n=n+1 return n.."\n"..l.." Drums\nend\n" end
  local function see() tick(12); return part("Word",1).text,part("Band",1).frame,part("MeterLeft",1).frame,part("MeterRight",1).frame,part("MeterLeft",1).look end
  local function want(...) local got=table.concat({see()}," ") assert(got==table.concat({...}," "),got) end
  tick(60); want("LIVE","f0","f30","f15","send"); assert(part("Band",1).visible and not part("Lamp",1).visible and not part("Status",1).visible)
  l="300 999"; tick(3); assert(part("MeterLeft",1).frame~="f15"); tick(30); want("LIVE","f0","f15","f0","send")   -- it falls, and doesn't drop
  ps[3].text=function() return "Waiting" end; want("ONLY YOU","f1","f15","f0","off"); ps[3].text=function() return "Tempo differs" end; want("TEMPO DIFFERS","f3","f15","f0","send"); ps[3].text=function() return "Sending" end
  l="999 999"; MUTE.Tom=true; tick(30); want("MUTED","f2","f0","f0","send"); assert(part("Flow",1).frame=="f0"); MUTE={}
  ps[1].value=0; ps[3].text=function() return "Off" end; want("ONLY YOU","f1","f0","f0","off"); MUTE.Kit=true; want("MUTED","f2","f0","f0","off"); MUTE={}; ps[1].value=1; ps[3].text=function() return "Sending" end
  -- the file stands still, is half written or gone: a Send of an older version. The sound's output is the next best, and a mute doesn't reach it
  for _,f in ipairs{function() return "7\n0 0 Drums\nend\n" end,function() return "8\n0 0 Dru" end,false} do levels=f or nil; tick(60); MUTE.Tom=true; want("LIVE","f0","f30","f30","send"); MUTE={} end
  -- a Receive keeps its lamp and the sound's meter
  q.slots[1]=receive(1); tick(30); assert(part("Lamp",1).visible and part("Status",1).visible and not part("Band",1).visible and part("MeterLeft",1).frame=="f30"); MUTE.Tom=true; watch(30); assert(body()=="levels\nend\n")
  -- nothing can be written: once in the log, and it goes on
  local notes=0; NightjarSendBoard.trace=function() notes=notes+1 end; io.open=function() return nil,"full" end; NightjarMixerPage.Showing=false; watch(3); NightjarMixerPage.Showing=true; watch(3); assert(notes==1); io.open,os.rename=real,rename end
print("mixer ok")
