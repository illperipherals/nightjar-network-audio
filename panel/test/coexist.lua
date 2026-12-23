-- button 4 next to somebody else's panels, whose page is PanelPage: lua coexist.lua <Built-in/version> <Custom/version>
-- A Nightjar plug-in opens Nightjar's page, another one is left to the functions that were there before.
dofile((arg[0]:gsub("coexist%.lua$","load.lua")))
local focus,shift,opened=nil,false,{}
local function panel(name,key) return {getFocusPanel=function() return focus==key and key or nil end,open=function() opened[#opened+1]=name end,getPicture=function(kind) return focus==key and kind.."-"..key or nil end} end
rawset(_G,"NightjarPanelPage",panel("ours","nightjarsend")); rawset(_G,"PanelPage",panel("theirs","model72"))
rawset(_G,"MaschineHelper",{isShowingPlugins=function() return true end})
rawset(_G,"NI",{DATA={StateHelper={getFocusSlot=function() return nil end,getFocusSlotIndex=function() return 0 end}},GUI={ChainFileCommands={canSave=function() return false end}}})
local function button() local b={} function b:style(t) b.text=t end function b:setVisible(v) b.visible=v end function b:setEnabled(v) b.enabled=v end function b:setSelected() end return b end
local b=button()
local page=setmetatable({Screen={ScreenButton={[4]=b}},Controller={getShiftPressed=function() return shift end},hidePresets=function() end},{__index=ControlPageMK3})
local function press(i) return pcall(page.onScreenButtonDefault,page,i) end -- Maschine's own handler needs more than the stand-ins
focus="nightjarsend"; page:setupScreenButton4(); assert(b.text=="PANEL" and b.visible and b.enabled); assert(press(4) and opened[1]=="ours")
assert(page:getFocusPluginLogoAndColor()=="logo-nightjarsend")
shift=true; page:setupScreenButton4(); assert(b.text=="SAVE" and b.visible and not b.enabled); shift=false
press(3); assert(#opened==1)
focus="somethingelse"; page:setupScreenButton4(); assert(not b.visible); press(4); assert(#opened==1)
-- only when the overlay holds somebody else's panels
focus="model72"; page:setupScreenButton4(); press(4)
if io.open(arg[2].."/Scripts/Maschine/MaschineMH1071/Pages/PanelPage.lua") then assert(b.text=="PANEL" and b.visible and opened[2]=="theirs"); print("coexist ok, with other panels")
else assert(not b.visible and #opened==1); print("coexist ok") end
