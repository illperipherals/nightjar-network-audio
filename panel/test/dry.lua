-- runs NightjarPanelPage.lua with stand-ins for Maschine's interface
local W={} ; W.__index=function(t,k) return rawget(W,k) or function() return t end end
function W:setText(t) self.text=t end function W:style(t) self.styled=t end function W:setVisible(v) self.visible=v end function W:setSelected(v) self.selected=v end function W:setAttribute(a,v) self[a]=v end function W:getStringProperty(k) return k:match("^%l+%-nightjar%l+$") and k or "no" end
local function w() return setmetatable({},W) end
local name="Nightjar Receive"; local vals={1,1,0.13,0.5,0,0.6}; local popped=0
package.preload['Scripts/Shared/Helpers/classy']=function() return function(_,base) local c={} c.__index=c return setmetatable(c,{__index=base,__call=function(_,...) local o=setmetatable({},c) o:__init(...) return o end}) end end
for _,m in ipairs{"Pages/PageMaschine","Components/ScreenMaschine","Helpers/MaschineHelper","Helpers/LedHelper"} do package.preload["Scripts/Shared/"..m]=function() return true end end
PageMaschine={__init=function(s,_,c) s.Controller=c s.ParameterHandler=setmetatable({Parameters={}},{__index={setParameters=function(s,p) s.Parameters=p end}}) end,onShow=function()end,updateParameters=function()end,onScreenButton=function()end,onLeftRightButton=function(s,right,pressed) local h=s.ParameterHandler if pressed and ((h.PageIndex>1 and not right) or (h.PageIndex<h.NumPages and right)) then h.PrevNextPageFunc(right and 1 or -1) end s:updateParameters() end}
local leds; LEDHelper={updateLeftRightLEDsWithParameters=function(_,n,i) leds=n.." "..i end}
ScreenMaschine=function() return {addScreenButtonBar=function()end,ScreenLeft=w(),ScreenRight=w(),ScreenButton={w(),w(),w(),w(),w(),w(),w(),w()}} end
App={}; MaschineHelper={getModulatedValueNormalized=function(p) return p.v end,isAutoWriting=function()end,isShowingPlugins=function() return true end}
NHLController={getPageStack=function() return {pushPage=function()end,popPage=function() popped=popped+1 end,getTopPage=function() return 9 end,isPageInStack=function(_,id) return id==9 and IN_STACK end} end,setEncoderMode=function()end,setPadMode=function()end}
SlotStackStudio={getPluginInfo=function(i) return (i==0 or nil) and 1,name end}
NI={UTILS={PictureManager={getPictureOrLoadFromDisk=function(p) return p end},Symbol=function(s) return s end},HW={FEATURE={PADS=true}},GUI={insertLabel=w,insertBar=w,enableCropModeForLabel=function()end,ParameterWidgetHelper={getValueString=function(p) return tostring(p.v) end}},DATA={ModuleInfo={ID_PLUGINHOST=1},SlotAlgorithms={getDisplayName=function() return name end},StateHelper={getFocusSlot=function() return {getModule=function() return {getNumPages=function() return 1 end,getParameter=function() end,getInfo=function() return {getId=function() return 1 end} end} end} end},ParameterCache={getParameterByPosition=function(_,i) return vals[i+1] and {v=vals[i+1]} end,getNumPages=function() return 1 end,getFocusPage=function() return 0 end}}}
local page,pages=0,1; NI.DATA.ParameterCache.getFocusPage=function() return page end; NI.DATA.ParameterCache.getNumPages=function() return pages end; NI.DATA.ParameterCache.advanceFocusPage=function(_,up) page=math.max(0,math.min(pages-1,page+(up and 1 or -1))) end
-- Receive's buttons: the suggestion as a turn far away, there and back; Catch by its text; none on Send or an old Receive
function PANEL_BUTTONS(p,tick,setName)
  local pages,sug,catch,keep,kept,turns=3,{v=0.035,text="70 ms"},{v=0,text="Off"},nil,nil,{}
  NI.GUI.ParameterWidgetHelper.getValueString=function(q) return q.text or tostring(q.v) end; MaschineHelper.getModulatedValueNormalized=function(q) return type(q.v)=="number" and q.v or 0 end
  NI.DATA.ParameterAccess={addParameterWheelDelta=function(_,q,d) turns[#turns+1]=(q==sug and "S" or q==catch and "C" or q==keep and "K" or "?")..d; q.v=math.max(0,math.min(1,q.v+d/200)) end}
  NI.DATA.StateHelper.getFocusSlot=function() return {getModule=function() return {getNumPages=function() return pages end,getParameter=function(_,g,a,i) assert(g==0 and a<pages) return a==0 and i==6 and sug or a==2 and (i==0 and catch or i==4 and keep or i==5 and kept) or nil end,getInfo=function() return {getId=function() return 1 end} end} end} end
  local b=p.Screen.ScreenButton; local function press(i) p:onScreenButton(i,true); p:onScreenButton(i,false) end
  setName("Nightjar Receive"); p:onShow(true); tick(); assert(b[7].text=="USE 70 ms" and b[7].visible and b[8].text=="CATCH" and not b[8].selected)
  press(7); press(7); press(7); press(8); catch.text="On"; tick(); assert(b[8].selected); press(8); assert(table.concat(turns," ")=="S200 S-50 S200 C200 C-200",table.concat(turns," "))
  sug.text="Auto"; tick(); assert(b[7].text=="" and not b[7].visible)   -- Delay sets itself: nothing to use
  sug.text="--"; tick(); assert(b[7].text=="" and not b[7].visible); press(7); assert(#turns==5)
  pages=2; tick(); assert(not b[8].visible); press(8); assert(#turns==5); pages=3; sug.text="70 ms"
  -- KEEP only while a loop plays. A Receive from an older project has no Keep, and the button says so
  turns={}; catch.text="On"; tick(); assert(b[6].text=="NOT SAVED" and not b[6].selected); press(6); assert(#turns==0); keep,kept={v=0,text="Off"},{v=0,text="--"}; tick(); assert(b[6].text=="KEEP" and b[6].visible and not b[6].selected); press(6); assert(turns[1]=="K200")
  keep.text,kept.text="On","Saving"; tick(); assert(b[6].text=="SAVING" and not b[6].selected); press(6); kept.text="Saved"; tick(); assert(b[6].text=="KEPT" and b[6].selected); press(6); assert(#turns==1)
  keep.text,kept.text="Off","Card full"; tick(); assert(b[6].text=="KEEP" and not b[6].selected); press(6); assert(table.concat(turns," ")=="K200 K-200 K200"); catch.text="Off"; tick(); assert(not b[6].visible); press(6); assert(#turns==3); turns={1,2,3,4,5}
  -- CATCH keeps its loop by itself: again when Receive did not take it yet, not once it is saved or the card refused, not after a second press
  local function many() for _=1,80 do tick() end end; local function count(k) local n=0 for _,x in ipairs(turns) do if x==k then n=n+1 end end return n end
  turns={}; catch.v,keep.v,keep.text,kept.text=0,0,"Off","--"; press(8); assert(turns[1]=="C200" and #turns==1); catch.text="On"; many(); assert(count("K200")>=3 and count("K200")<=5 and turns[3]=="K-200",table.concat(turns," ")); local n=#turns; many(); assert(#turns==n)
  turns={}; catch.v,catch.text=1,"Off"; press(8); assert(table.concat(turns," ")=="C-200 C200"); catch.text,keep.text,kept.text="On","On","Saved"; many(); assert(#turns==2); press(8); keep.text,kept.text="Off","--"; many(); assert(#turns==3)
  catch.text="Off"; press(8); catch.text,kept.text="On","No card"; n=#turns; many(); assert(#turns==n); catch.text="Off"; turns={1,2,3,4,5}
  setName("Nightjar Send"); tick(); assert(not b[6].visible and not b[7].visible and not b[8].visible); press(7); press(8); assert(#turns==5 and not p.Failed); p:onShow(false)
end
dofile(arg[1]); NightjarPanelPage.PageID=9
local p=NightjarPanelPage({PageManager={getPageID=function() return 9 end},updateScreenButtonLEDs=function()end,CapacitiveList={assignParametersToCaps=function()end}})
p:onShow(true); p:updateParameters(); for i=1,4 do p:onControllerTimer() end
assert(not p.Failed); assert(p.Panel=="nightjarreceive"); assert(p.Knobs[1].frame=="f63" and p.Knobs[6].frame=="f38" and p.Meter.frame=="f0" and p.Values[8].text=="")
assert(NightjarPanelPage.getPicture("icon",0)=="icon-nightjarreceive" and NightjarPanelPage.getPicture("logo",1)==nil)
local old=tostring; vals[6]=0; NI.GUI.ParameterWidgetHelper.getValueString=function(p) return p.v==0 and "Searching" or old(p.v) end; p:onControllerTimer(); p:onControllerTimer(); assert(p.Knobs[6].frame=="f11" and p.Knobs[5].frame=="f0"); NI.GUI.ParameterWidgetHelper.getValueString=function(p) return old(p.v) end
name="Nightjar Send"; vals={0,0.5}; p:onControllerTimer(); p:onControllerTimer(); assert(p.Panel=="nightjarsend" and p.Values[3].text=="" and p.Knobs[1].frame=="f0")
NI.GUI.ParameterWidgetHelper.getValueString=function(p) return old(p.v) end
local function lamps(n,list) name=n; for i,x in pairs(list) do vals={0,0,0,0,0,0,0,0}; vals[x[1]]=x[2]; MaschineHelper.getModulatedValueNormalized=function(q) return type(q.v)=="number" and q.v or 0 end; p:onControllerTimer(); p:onControllerTimer(); assert(not p.Failed and p.Knobs[x[1]].frame==x[3],n.." "..x[2].." "..tostring(p.Knobs[x[1]].frame)) end end
lamps("Nightjar Send",{{3,"Waiting","f16"},{3,"Sending","f32"},{3,"Tempo differs","f47"},{3,"In use","f63"},{4,"Low","f21"},{4,"Good","f42"},{4,"Clipping","f63"}})
lamps("Nightjar Receive",{{6,"Receiving","f32"},{6,"Gaps","f42"},{6,"In use","f53"},{6,"Tempo differs","f63"},{8,"Good","f42"}})
local lvl=1; MaschineHelper.getLevelTab=function() return 3 end; NI.DATA.LEVEL_TAB_SOUND=3; NI.DATA.StateHelper.getFocusSound=function() return {getLevel=function(_,c) return c==1 and lvl or 0 end} end
for _,x in ipairs{{1,"f63"},{0.0317,"f32"},{0,"f0"},{5,"f63"},{0/0,"f0"}} do lvl=x[1]; p:onControllerTimer(); p:onControllerTimer(); assert(p.Meter.frame==x[2],p.Meter.frame) end
NI.DATA.StateHelper.getFocusSound=function() error("x") end; p:onControllerTimer(); p:onControllerTimer(); assert(not p.Failed and p.Meter.frame=="f0")
local function src(v) return function() return {getLevel=function(_,c) return c==0 and v or 0 end} end end
NI.DATA.LEVEL_TAB_GROUP=2; NI.DATA.LEVEL_TAB_SONG=1; NI.DATA.StateHelper.getFocusSound=src(0); NI.DATA.StateHelper.getFocusGroup=src(1); NI.DATA.StateHelper.getFocusSong=src(0.0317)
for _,x in ipairs{{2,"f63"},{1,"f32"},{3,"f0"},{7,"f0"}} do MaschineHelper.getLevelTab=function() return x[1] end; p:onControllerTimer(); p:onControllerTimer(); assert(p.Meter.frame==x[2],x[1].." "..p.Meter.frame) end
NI.DATA.StateHelper.getFocusGroup=function() return nil end; MaschineHelper.getLevelTab=function() return 2 end; p:onControllerTimer(); p:onControllerTimer(); assert(not p.Failed and p.Meter.frame=="f0")
local load,high=37,false; MaschineHelper.getCPULevelString=function() return load.."%" end; MaschineHelper.isCPUTooHigh=function() return high end
for _=1,24 do p:onControllerTimer() end; assert(p.Cpu.text=="37%" and p.Cpu.high=="no"); load,high=95,true; for _=1,24 do p:onControllerTimer() end; assert(p.Cpu.text=="95%" and p.Cpu.high=="yes")
MaschineHelper.getCPULevelString=function() error("x") end; for _=1,24 do p:onControllerTimer() end; assert(p.Cpu.text=="" and not p.Failed)
-- the sound or group the plug-in is on, as in Maschine's info bar
local S=NI.DATA.StateHelper; S.getFocusGroupIndex=function() return 8 end; S.getFocusSoundIndex=function() return 15 end; NI.DATA.Group={getLabel=function(i) return i==8 and "B1" or "?" end}
MaschineHelper.getGroupColorByIndex=function(i) return i==9 and 3 end; MaschineHelper.getSoundColorByIndex=function(i) return i==16 and 6 end
MaschineHelper.getMixingObjectName=function(t,prefix) assert(prefix==false); return ({"My project","Adder Kit","Kick"})[t] end
function W:setPaletteColorIndex(i) self.color=i end
for _,x in ipairs{{2,"B1","Adder Kit",4,"GROUP OUTPUT"},{3,"16","Kick",7,"SOUND OUTPUT"},{1,"M","My project",0,"MASTER OUTPUT"}} do MaschineHelper.getLevelTab=function() return x[1] end; p:onControllerTimer(); p:onControllerTimer()
assert(p.MeterTitle.text==x[5],p.MeterTitle.text); assert(p.WhereNumber.text==x[2] and p.WhereName.text==x[3] and p.WhereNumber.color==x[4] and p.WhereName.color==x[4] and p.WhereNumber.visible==true,x[2]) end
MaschineHelper.getMixingObjectName=function() error("x") end; p:onControllerTimer(); p:onControllerTimer(); assert(p.WhereNumber.text=="" and p.WhereName.text=="" and p.WhereNumber.visible==false and not p.Failed)
for _,x in ipairs{{"Drums","normal"},{"Tempo differs","medium"},{"Maschine+ Send","medium"},{"Bass - Maschine+","small"}} do vals={x[1]}; p:onControllerTimer(); p:onControllerTimer(); assert(p.Values[1].size==x[2],x[1]) end
-- the arrow buttons turn the pages, there and back; the base class as in PageMaschine.lua
local tick=function() p:onControllerTimer(); p:onControllerTimer() end; local arrow=function(r) p:onLeftRightButton(r,true); p:onLeftRightButton(r,false); tick() end
name="Nightjar Receive"; tick(); assert(p.PageNumber.text=="" and p.Panel=="nightjarreceive"); arrow(true); assert(page==0)
pages=2; tick(); assert(p.PageNumber.text=="PAGE 1/2" and leds=="2 1"); arrow(false); assert(page==0); vals={1,0.5}; arrow(true); assert(page==1)
assert(p.Panel=="nightjarreceivedetails" and p.PageNumber.text=="PAGE 2/2" and leds=="2 2" and p.Knobs[6].frame=="f0"); arrow(true); assert(page==1)
pages=3; vals={1,0.5,0,0,1,0.4}; NI.GUI.ParameterWidgetHelper.getValueString=function(q) return q.v==0.4 and "Saved" or old(q.v) end; tick(); arrow(true); assert(p.Knobs[6].frame=="f32" and p.Knobs[5].frame=="f63"); NI.GUI.ParameterWidgetHelper.getValueString=function(q) return old(q.v) end; assert(page==2 and p.Panel=="nightjarreceivecatch" and p.PageNumber.text=="PAGE 3/3" and leds=="3 3"); arrow(false); assert(page==1 and p.Panel=="nightjarreceivedetails")
pages,page=1,0; name="Nightjar Send"; tick(); assert(p.Panel=="nightjarsend" and p.PageNumber.text=="" and leds=="1 1"); pages,page=2,1; name="Nightjar Receive"; tick(); assert(p.Panel=="nightjarreceivedetails")
arrow(false); assert(page==0 and p.Panel=="nightjarreceive" and p.PageNumber.text=="PAGE 1/2"); p:onScreenButton(2,true); tick(); assert(page==0 and not p.Failed)
name="Nightjar Send"; vals={1,0.17}; page=1; NI.GUI.ParameterWidgetHelper.getValueString=function(q) return q.v==0.17 and "Recording" or old(q.v) end; tick(); assert(p.Panel=="nightjarsendstems" and p.PageNumber.text=="PAGE 2/2" and p.Knobs[1].frame=="f63" and p.Knobs[2].frame=="f11" and p.Values[2].text=="Recording" and p.Knobs[4].frame=="f0")
name="EQ"; assert(NightjarPanelPage.getPicture("icon",0)==nil); p:onControllerTimer(); p:onControllerTimer(); assert(popped==1 and not p.Failed); p:onScreenButton(1,true); p:updateScreenButtons(); p:onShow(false)
PANEL_BUTTONS(p,tick,function(n) name=n end)
-- opened from the mixer: button 1 goes back there. A page on top of this one doesn't change that, but leaving it does
do local back,b=0,p.Screen.ScreenButton[1]; popped=0; NightjarPanelPage.Return=function() back=back+1 end; p:onShow(true); assert(b.text=="MIXER"); IN_STACK=true; p:onShow(false); p:onShow(true); assert(b.text=="MIXER"); p:onScreenButton(1,true); p:onScreenButton(1,false); assert(back==1 and popped==0)
IN_STACK=false; p:onShow(false); p:onShow(true); assert(b.text=="BACK"); p:onScreenButton(1,true); assert(back==1 and popped==1); p:onShow(false) end print("dry run passed")
