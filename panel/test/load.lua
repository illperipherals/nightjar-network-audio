local root,over=arg[1],arg[2]
local function any() local t={} return setmetatable(t,{__index=function(_,k) local v=any and rawget(t,k) return v or any() end,__call=function() return any() end}) end
NI=any(); App=any(); NHLController=any(); ScreenMaschineStudio=any()
-- ours, and the three of Maschine's that the plug-in page is built on; stand-ins for the rest
local real={["Scripts/Shared/Helpers/classy"]=true,["Scripts/Shared/Pages/ControlPageStudio"]=true,["Scripts/Shared/Components/SlotStackStudio"]=true}
table.insert(package.searchers,1,function(n)
  local f=io.open(over..'/'..n..'.lua')
  if f then f:close() return assert(loadfile(over..'/'..n..'.lua')) end
  if real[n] then return assert(loadfile(root..'/'..n..'.lua')) end
  assert(io.open(root..'/'..n..'.lua'),"Maschine has no "..n):close()
  return function() return true end
end)
setmetatable(_G,{__index=function(_,k) if k:match("^[A-Z][a-zA-Z]+$") and k~="SlotStackStudio" then return nil end error("undefined global "..k) end})
PageMaschine=(require "Scripts/Shared/Helpers/classy")("PageMaschine")
require "Scripts/Maschine/MaschineMK3/Pages/ControlPageMK3"
assert(rawget(_G,"SlotStackStudio") and SlotStackStudio.getPluginPicture and ControlPageMK3.getFocusPluginLogoAndColor); print("load order ok")
