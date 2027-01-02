-- Runs the page with a made-up project and prints its widgets, for preview.py: lua preview.lua <full|few|none|caught>
arg={[0]=arg[0],"NightjarMixerPage.lua",nil,arg[1]}
local W={} W.__index=function(_,k) return rawget(W,k) or function() end end
function W:setText(t) self.text=t end function W:setVisible(v) self.visible=v end function W:setSelected(v) self.selected=v end
function W:style(_,c) self.class=c end function W:setPos(x,y) self.x,self.y=x,y end function W:setPaletteColorIndex(c) self.color=c end
function W:setAttribute(a,v) self[a]=v end
local side={} local function w() return setmetatable({},W) end
local list={}
NI={APP={isStandalone=function() return true end},HW={FEATURE={}},UTILS={Symbol=function(x) return x end},GUI={insertLabel=function(s,n) local l=w() l.id=n l.side=s.side list[#list+1]=l return l end,enableCropModeForLabel=function()end,
  ParameterWidgetHelper={getValueString=function(p) return p[2] end,getParameterName=function(p) return p[1] end}},DATA={Group={getLabel=function(i) return string.char(65+i).."1" end}}}
App={getWorkspace=function() return {getLinkEnabledParameter=function() return {getValue=function() return true end} end} end} NHLController={setEncoderMode=function()end} MaschineHelper={getModulatedValueNormalized=function(p) return p[3] end} LEDHelper={updateLeftRightLEDsWithParameters=function()end}
package.preload['Scripts/Shared/Helpers/classy']=function() return function(_,base) local c={} c.__index=c return setmetatable(c,{__index=base,__call=function(_,...) local o=setmetatable({},c) o:__init(...) return o end}) end end
for _,m in ipairs{"Pages/PageMaschine","Components/ScreenMaschine","Helpers/MaschineHelper","Helpers/LedHelper"} do package.preload["Scripts/Shared/"..m]=function() return true end end
package.preload["Scripts/Mods/nightjar-mixer/SendGroup"]=function() dofile((arg[1]:gsub("[^/]*$","SendGroup.lua"))) return true end
package.preload["Scripts/Mods/nightjar-mixer/SendBoard"]=function() dofile((arg[1]:gsub("[^/]*$","SendBoard.lua"))) return true end
package.preload["Scripts/Mods/nightjar-mixer/SoundColors"]=function() dofile((arg[1]:gsub("[^/]*$","SoundColors.lua"))) return true end
PageMaschine={__init=function(s,_,c) s.Controller=c s.ParameterHandler={} end,onShow=function()end}
ScreenMaschine=function() local s={ScreenLeft={side=0},ScreenRight={side=1},ScreenButton={},addScreenButtonBar=function()end} for i=1,8 do s.ScreenButton[i]=w() end return s end
local function vec(l) return {size=function() return #l end,at=function(_,i) return l[i+1] end} end
local function db(v) return math.log(v)/math.log(10)*20 end
local function plug(recv,on,level,status,channel) local p={{"Enable","",on and 1 or 0},{"Level",level,({["0.0 dB"]=1,["-3.9 dB"]=.8,["-12.0 dB"]=.5,["-6.0 dB"]=.7,["-1.5 dB"]=.92})[level]}} p[recv and 6 or 3]={"Status",status,0}
  for i=1,24 do p[i]=p[i] or {"","",0} end local caught=arg[3]=="caught" if recv then p[17]={"Catch",caught and "On" or "Off",0} p[20]={"Loop",caught and "4 bars" or "Ready",0} p[22]={"Kept",caught and "Saved" or "--",0} else p[10]={"Stems","Ready",0} p[5]={"Name",channel or "Mix",0} end
  return {name=recv and "Nightjar Receive" or "Nightjar Send",getModule=function() return {getInfo=function() return {getId=function() return 1 end} end,getNumPages=function() return 3 end,getParameter=function(_,_,a,i) return p[a*8+i+1] end} end} end
NI.DATA.ModuleInfo={ID_PLUGINHOST=1} NI.DATA.SlotAlgorithms={getDisplayName=function(s) return s.name end}
local function obj(name,color,l,r,slots,sounds) return {getChain=function() return {getSlots=function() return vec(slots) end} end,getDisplayName=function() return name end,getMuteParameter=function() return {getValue=function() return name=="Clap" end} end,getColorParameter=function() return {getValue=function() return color end} end,
  getLevel=function(_,c) local d=c==0 and l or r return d and 10^(d/20) or 0 end,getSounds=function() return vec(sounds or {}) end} end
local S={ full={obj("Adder Kit",2,-9,-12,{plug(false,true,"0.0 dB","Sending","Kit")},{obj("Drums[98] ANT 1 Slice 1",0,-3,-3,{plug(false,true,"-3.9 dB","Sending","Slice")}),obj("Clap",3,-13,-14,{plug(false,true,"-3.9 dB","Sending","Clap")}),obj("Bass",8,-15,-16,{plug(false,true,"0.0 dB","Waiting","Bass")}),obj("Hats",5,-19,-24,{plug(false,false,"-12.0 dB","Off")})}),
   obj("Night Pads",11,-60,nil,{},{obj("From Live",9,-8,-6,{plug(true,true,"-6.0 dB","Receiving")}),obj("Bass Move",12,-1,-0.5,{plug(true,true,"-1.5 dB","Gaps")})})} }
S.few={obj("Adder Kit",2,-9,-12,{plug(false,true,"0.0 dB","Sending","Kit")},{obj("Drums[98] ANT 1 Slice 1",0,-3,-3,{plug(false,true,"-3.9 dB","Sending","Slice")})}),obj("Night Pads",11,nil,nil,{},{obj("From Live",9,-8,-6,{plug(true,true,"-6.0 dB","Receiving")})})}
S.none={} S.caught=S.full
local song=obj("Song",0,-2,-4,(arg[3]=="full" or arg[3]=="caught") and {plug(false,true,"0.0 dB","Sending")} or {}) song.getGroups=function() return vec(S[arg[3]]) end
NI.DATA.StateHelper={getFocusSong=function() return song end,getFocusGroupIndex=function() return 0 end}
dofile(arg[1]) local p=NightjarMixerPage({updateScreenButtonLEDs=function()end,getShiftPressed=function() return false end,CapacitiveList={assignParametersToCaps=function()end}})
NightjarSendGroup.look=function() return 0,arg[3]=="none" and {} or {0},{} end NightjarSendGroup.step=function() end NightjarMixerPage.Views={sounds=print,crowd=print}
NightjarSendBoard.Levels={Mix={-2,-4},Kit={-9,-12},Slice={-7,-7},Clap={-99.9,-99.9},Bass={-15,-16}} NightjarSendBoard.read=function() return NightjarSendBoard.Levels end p:onShow(true) for _=1,70 do p:onControllerTimer() end assert(not p.Failed)
for _,l in ipairs(list) do
  local f={} for i,k in ipairs{"side","x","y","class","id","look","frame","color","text"} do f[i]=rawget(l,k) or "" end
  if rawget(l,"visible")~=false then print(table.concat(f,"\t")) end
end
for i,b in ipairs(p.Screen.ScreenButton) do if rawget(b,"visible")==true then print(table.concat({"button",i,b.text,b.selected and 1 or 0},"\t")) end end
