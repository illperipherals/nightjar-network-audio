-- the plug-in page redraws a value whose text changed without a notice: lua poll.lua <Built-in/version> <Custom/version>
dofile((arg[0]:gsub("poll%.lua$","load.lua")))
local text,gone,focus={"On","0.0 dB","Off","None"},false,"nightjarsend"; local drawn=0
rawset(_G,"NightjarPanelPage",{getFocusPanel=function() return focus end}); rawset(_G,"MaschineHelper",{isShowingPlugins=function() return true end,isAutoWriting=function() return false end})
rawset(_G,"NI",{DATA={ParameterCache={getParameterByPosition=function(_,i) return not gone and text[i+1] and {i=i+1} or nil end}},GUI={ParameterWidgetHelper={getValueString=function(p) return text[p.i] end}}})
local page=setmetatable({ParameterHandler={Parameters={}, updateParamWidgets=function(s) drawn=drawn+1; s.shown=s.Parameters[3] and text[s.Parameters[3].i] or "" end}},{__index=ControlPageMK3})
local function tick(n) for _=1,n do page:onControllerTimer() end end
tick(9); assert(drawn==0); tick(1); assert(drawn==1 and page.ParameterHandler.shown=="Off"); tick(100); assert(drawn==1)
text[3]="Sending"; tick(10); assert(drawn==2 and page.ParameterHandler.shown=="Sending")
gone=true; tick(10); assert(drawn==3 and page.ParameterHandler.shown==""); gone=false; tick(10)
focus=nil; text[3]="Waiting"; tick(20); assert(drawn==4); page.SetupParametersFunc=print; focus="nightjarsend"; tick(20); assert(drawn==4); page.SetupParametersFunc=nil
tick(10); assert(drawn==5 and page.ParameterHandler.shown=="Waiting")
NI.GUI.ParameterWidgetHelper.getValueString=function() error("x") end; tick(50); assert(page.NightjarFailed); print("poll ok")
