-- SPDX-License-Identifier: Apache-2.0
-- The page against a stand-in for Maschine and the real server: lua page.lua <drop folder> <scratch folder>
local DROP, SCRATCH = arg[1], arg[2]
local W = {} W.__index = function(_, k) return rawget(W, k) or function() end end
function W:setText(t) self.text = t end function W:setVisible(v) self.visible = v end
function W:setSelected(v) self.selected = v end function W:setAttribute(_, v) self.look = v end
local function w() return setmetatable({ visible = true }, W) end
local N = {}
function string:getName() return self end    -- a zone is only its name here
local SAMPLER, HOST = 3, 7
-- Reading what is not there is an error, and so is using what was removed
local function object(o) return setmetatable(o, { __index = function(_, k) error("no "..tostring(k), 2) end }) end
local function vector(list) return object{ size = function() return #list end, at = function(_, i) assert(i < #list) return list[i + 1] end,
    getFocusObject = function() return list.focus end, calcIndex = function(_, x) for i, y in ipairs(list) do if x == y then return i - 1 end end end } end
local function slot(name, id) return object{ name = name, getModule = function() return object{ getInfo = function() return object{ getId = function() return id end } end } end } end
local function sound(name, slots, zones)
    local s = { name = name, slots = slots, zones = zones or {} }
    s.getChain = function() return object{ getSlots = function() return vector(s.slots) end } end
    s.getDisplayName = function() return s.name end
    s.level = 0 s.getLevel = function(_, channel) return channel == 0 and s.level or 0 end
    return object(s)
end
local pads = { sound("Kick", { slot("Sampler", SAMPLER), slot("Nightjar Send", HOST) }, { "old 1", "old 2" }),
               sound("Empty", {}), sound("Synth", { slot("Massive", HOST) }), sound("In", { slot("Nightjar Receive", HOST) }),
               sound("Sent", { slot("Nightjar Send", HOST) }) }
local focus, mcp, rounds = 0, false, false
NPOS = 4294967295 App = {}
local function sampler(s) return s.slots[1] and s.slots[1].name == "Sampler" and object{ getZones = function() local v = vector(s.zones) return object{ size = v.size, getFocusObject = v.getFocusObject, calcIndex = v.calcIndex } end } or nil end
NI = { HW = { FEATURE = { PADS = true }, BUTTON_WHEEL_LEFT = 11, BUTTON_WHEEL_RIGHT = 12, BUTTON_WHEEL_UP = 13, BUTTON_WHEEL_DOWN = 14, ENC_MODE_NONE = 0, PAD_MODE_SOUND = 1, PAGE_FILE_BROWSER_DIALOG = 99 },
    UTILS = { Symbol = function(x) return x end, 
        NativeOSHelpers = { mdnsHostName = function() return "maschine-plus.local" end, isEnhancementEnabled = function(_, id) assert(id == "mcp-server") return true, mcp end } },
    GUI = { insertLabel = function(_, n) local l = w() N[n:gsub("NightjarDrop", "")] = l return l end, enableCropModeForLabel = function() end },
    DATA = { ModuleInfo = { ID_SAMPLER = SAMPLER }, Group = { getLabel = function(i) return string.char(65 + i).."1" end },
        SlotAlgorithms = { getDisplayName = function(s) return s.name end },
        StateHelper = { getFocusGroupIndex = function() return 0 end, getFocusSoundIndex = function() return focus end,
            getFocusSong = function() return object{ getGroups = function() return vector{ object{ getSounds = function() return vector(pads) end } } end } end,
            getFocusSound = function() return pads[focus + 1] end, getFocusSampler = function(_, s) return sampler(s) end },
        ChainAccess = { setFocusSlot = function() end },
        SamplerAccess = { loadIntoNewZone = function(_, path) local s = pads[focus + 1] if not sampler(s) then table.insert(s.slots, 1, slot("Sampler", SAMPLER)) end s.zones[#s.zones + 1] = path.text s.zones.focus = path.text end,
            removeZone = function(_, _, zone) local z = pads[focus + 1].zones for i, x in ipairs(z) do if x == zone then table.remove(z, i) z.focus = nil return end end error("no such zone") end,
            cycleZoneSelection = function() local z = pads[focus + 1].zones z.focus = z[1] end },
    } }
-- Maschine's file browser, on this computer's files. A list that goes round, or one that stops at its ends
local browser = {}      -- without a root: "SD Card" alone, as on the device
local function list(dir) local names = {} for name in io.popen("ls -Ap '"..dir.."' 2>/dev/null"):lines() do names[#names + 1] = name end browser.dir, browser.names, browser.at = dir, names, math.max(1, #names // 2) end
function browser:setDirectoriesOnly(v) assert(v == false) end
function browser:goToRoot() if self.root then list(self.root) else self.dir, self.names, self.at = "", { "SD Card/" }, 1 end end
function browser:canGoToSelectedItem() local n = self.names[self.at] return n ~= nil and n:sub(-1) == "/" end
function browser:hasValidSelectedItem() local n = self.names[self.at] return n ~= nil and n:sub(-1) ~= "/" end
function browser:goToSelectedItem() assert(self:canGoToSelectedItem()) if self.dir == "" then list(SCRATCH.."/") else list(self.dir..self.names[self.at]) end end
function browser:getSelectedItem() local n, dir = self.names[self.at], self.dir return object{ getName = function() return (n:gsub("/$", "")) end, getPath = function() return { text = dir..n } end } end
function browser:selectPrevNextItem(next) assert(type(next) == "boolean") local at = self.at + (next and 1 or -1)
    if rounds then at = (at - 1) % #self.names + 1 end self.at = math.max(1, math.min(#self.names, at)) end
NHLController = { setEncoderMode = function() end, setPadMode = function() end }
package.preload["Scripts/Shared/Helpers/classy"] = function() return function(_, base) local c = {} c.__index = c return setmetatable(c, { __index = base, __call = function(_, ...) local o = setmetatable({}, c) o:__init(...) return o end }) end end
for _, m in ipairs{ "Pages/PageMaschine", "Components/ScreenMaschine", "Helpers/MaschineHelper", "Helpers/LedHelper" } do package.preload["Scripts/Shared/"..m] = function() return true end end
PageMaschine = { __init = function(s, _, c) s.Controller = c end, onShow = function() end, updateParameters = function() end,
    onWheelButton = function() return "base" end, onWheelDirection = function() return "base" end }
ScreenMaschine = function() local s = { ScreenLeft = w(), ScreenRight = w(), ScreenButton = {}, addScreenButtonBar = function() end } for i = 1, 8 do s.ScreenButton[i] = w() end return s end

-- The page's own text with this computer's folders
package.preload["Scripts/Mods/nightjar-drop/Pads"] = function() return dofile(DROP.."/Pads.lua") end
package.preload["Scripts/Mods/nightjar-drop/FindPath"] = function() return dofile(DROP.."/FindPath.lua") end
local text = assert(io.open(DROP.."/NightjarDropPage.lua")):read("a")
local function set(name, value) local n text, n = text:gsub("\nlocal "..name.." = [^\n]*", function() return "\nlocal "..name.." = "..value end) assert(n == 1, name) end
set("MOD", string.format("%q", SCRATCH.."/nightjar-drop/")) set("SAMPLES", string.format("%q", SCRATCH.."/samples"))
set("STATE", string.format("%q", SCRATCH.."/state/")) set("START_LOG", string.format("%q", SCRATCH.."/start.txt")) set("PORT", "3931")
assert(load(text, "@NightjarDropPage.lua"))()
local log = {} NightjarDropPage.trace = function(t) log[#log + 1] = t end NightjarFindPath.trace = NightjarDropPage.trace
local page = NightjarDropPage({ getPage = function(_, id) assert(id == 99) return { ColumnFileBrowser = browser } end, updateScreenButtonLEDs = function() end, CapacitiveList = { assignParametersToCaps = function() end } })
local b = page.Screen.ScreenButton
local function sleep(s) os.execute("sleep "..s) end
local function tick(n) for _ = 1, (n or 1) * 5 do page:onControllerTimer() end assert(not page.Failed, table.concat(log, "\n")) end
local function untilTrue(what, f) for _ = 1, 100 do tick() if f() then return end sleep(0.05) end error(what.."\n"..table.concat(log, "\n")) end
local function press(i) page:onScreenButton(i, true) page:onScreenButton(i, false) tick() end
local function post(name, tags) return assert(os.execute("curl -sf --noproxy '*' -o /dev/null --data-binary @"..SCRATCH.."/tone.wav 'http://127.0.0.1:3931/api/samples?name="..name.."&from=Ana&tags="..tags.."'")) end

page:onShow(true) tick()
assert(b[1].text == "OPEN" and b[8].text == "" and N.Quiet.text == "The doors are closed" and not N.Row1.visible and not N.Title.visible and N.Logo.visible)
press(1) assert(b[1].text == "OPENING")
untilTrue("open", function() return b[1].text == "CLOSE" end) assert(b[1].selected and N.Address.text:find("^maschine%-plus.local:3931"))
post("One", "vocal,loud") post("Two", "vocal") post("Three", "clap")
untilTrue("three", function() return N.Name3.visible end)
assert(not N.Logo.visible and N.Name1.text == "One" and N.Row1.look == "on" and N.Row2.look == "off" and N.Title.text == "One" and N.Tags.text == "vocal, loud" and N.By.text:find("from Ana, 0%.5 s"))
assert(N.Chip1.text == "all 3" and N.Chip1.look == "on" and N.Chip2.text == "vocal 2" and N.Chip3.text == "clap 1" and N.Chip4.text == "loud 1" and N.Pad.text == "to A1 : 1  Kick" and b[8].text == "LOAD" and b[5].text == "")
-- picking: the wheel stops at both ends, the knob in small turns, tags filter
page:onWheel(1) assert(N.Title.text == "Two") page:onWheel(-1) page:onWheel(-1) assert(N.Title.text == "One")
for _ = 1, 5 do page:onScreenEncoder(1, 0.01) end assert(N.Title.text == "Two") page:onWheel(-1)
page:onScreenEncoder(6, 0.05) assert(N.Chip2.look == "on" and N.Chip1.look == "off" and not N.Name3.visible and b[5].text == "ALL TAGS")
page:onScreenEncoder(8, 0.05) assert(N.Chip3.look == "on" and N.Title.text == "Three")
page:onScreenEncoder(5, 0.5) assert(N.Chip4.look == "on" and N.Title.text == "One") page:onScreenEncoder(5, -0.5) assert(N.Chip1.look == "on" and b[5].text == "")
page:onScreenEncoder(5, 0.05) press(5) assert(N.Chip1.look == "on" and N.Name3.visible)
-- more tags than fit: the strip scrolls, and the next one is always on it
local queue = page.Queue page.Queue = { Items = { { Id = "x", Name = "X", By = "", Tags = "", Seconds = "1", Has = { a = true, b = true, c = true, d = true, e = true, f = true } } } }
local strip = function() page:refreshTags() local all = {} for i = 1, 4 do all[i] = N["Chip"..i].text:sub(1, 1)..(N["Chip"..i].look == "on" and "*" or "") end return table.concat(all, " ") end
local seen = {} for i = 1, 8 do seen[i] = strip() page:moveTag(1) end assert(table.concat(seen, ",") == "a* a b c,a a* b c,a a b* c,a b c* d,b c d* e,c d e* f,c d e f*,c d e f*", table.concat(seen, ","))
for i = 1, 7 do seen[i] = strip() page:moveTag(-1) end assert(seen[2] == "c d e* f" and seen[4] == "b c* d e" and seen[7] == "a* a b c", table.concat(seen, ","))
page.Queue, page.Tag, page.Selected = queue, nil, "1" page:refresh() page:onWheel(-1) page:onWheel(-1)
-- a Sampler with two old zones and a Send: only the new zone stays, and the Send
press(8) untilTrue("loaded", function() return N.Title.text ~= "One" end) assert(N.Message.text == "Loaded on A1 : 1")
local kick = pads[1] assert(#kick.zones == 1 and kick.zones[1]:find("One.wav$") and #kick.slots == 2 and kick.slots[2].name == "Nightjar Send")
local last = assert(io.open(SCRATCH.."/samples/Last load.txt")):read("a") assert(last:find("into SD Card.*into samples.*path of .*One.*focus on a zone\nremove one of 2 zones\nfocus on a zone\nremove one of 1 zones\nloadIntoNewZone, zones before: 0\nLoaded on A1"), last)
-- "That's you!": what plays is told, on any pad and with another in focus, but not twice in half a second
local function state() return io.popen("curl -s --noproxy '*' http://127.0.0.1:3931/api/state"):read("a") end
local told = {} local tell = NightjarDropPads.send NightjarDropPads.send = function(...) told[#told + 1] = table.concat({ ... }, " ") tell(...) end
local function hear(...) for _, level in ipairs{ ... } do kick.level = level NightjarDropPads.tick() NightjarDropPads.tick() end local all = table.concat(told, ",") told = {} return all end
focus = 1 assert(hear(0, 0.005, 0) == "") assert(hear(0.4, 0.5, 0.3, 0.2) == "played 1") assert(hear(0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1, 0.1) == "")
assert(hear(0.4) == "played 1") untilTrue("played", function() return state():find('"pads": {"1": true}', 1, true) end)
-- after a RELOAD it is still known
NightjarDropPads.start(NightjarDropPads.File, NightjarDropPads.send) assert(#NightjarDropPads.Places == 1 and hear(0, 0.4) == "played 1")
-- another sample on the pad is somebody else's, also when it came without Drop
local zone = kick.zones.focus kick.zones.focus = "other" for _ = 1, 15 do hear(0) end assert(hear(0.4) == "off 1" and #NightjarDropPads.Places == 0 and hear(0, 0.4) == "")
kick.zones.focus = zone kick.level = 0
-- pads that hold something else are left alone, playing them never loads
focus = 2 tick(60) assert(b[8].text == "" and N.Message.text == "This pad holds Massive") page:pressLoad() assert(not page.Load)
focus = 3 tick(60) assert(b[8].text == "" and N.Message.text == "This pad has a Nightjar Receive")
-- a pad with only a Send, and one that is empty
focus = 4 tick() rounds, browser.root = true, "/" press(8) untilTrue("second", function() return not N.Name2.visible end) assert(#pads[5].slots == 2 and #pads[5].zones == 1)
-- SKIP takes it off the list; the file is kept apart
press(6) untilTrue("skipped", function() return N.Quiet.visible end) assert(N.Quiet.text == "Waiting for sounds")
assert(io.popen("ls "..SCRATCH.."/samples/*/Skipped"):read("a"):find("Three.wav")) assert(not N.Chip1.visible)
-- another pad during the search: nothing is loaded
post("Four", "") focus = 1 untilTrue("four", function() return N.Title.text == "Four" end)
press(8) focus = 0 tick() assert(N.Message.text == "Not loaded: another pad was picked" and #pads[1].zones == 1 and N.Title.text == "Four") focus = 1
-- an error during a load ends the load, not the page
local step = NightjarFindPath.step NightjarFindPath.step = function() error("boom") end press(8) tick() assert(not page.Load and N.Message.text:find("went wrong") and b[8].text == "LOAD") NightjarFindPath.step = step tick(60)
-- a browser that doesn't show the card: it says so, or asks the server, whose MCP server is not there
for _, goesRound in ipairs{ true, false } do rounds, browser.root = goesRound, DROP.."/" press(8)
    untilTrue("no way", function() return (N.Message.text or ""):find("^No the card in ") end) assert(N.Title.text == "Four" and #pads[2].zones == 0) tick(60) end
local goToRoot = browser.goToRoot browser.goToRoot = function() error("gone") end press(8) tick() assert(N.Message.text == "Maschine's browser can't be used")
tick(60) mcp = true tick() assert(N.Address.look == "bad" and N.Address.text:find("^maschine%-plus.local:3931") and N.Message.text:find("guests can control")) press(8) untilTrue("answer", function() return (N.Message.text or ""):find("MCP Server is off") end) assert(N.Title.text == "Four")
-- the page after a RELOAD finds the server again; closed doors refuse
local shown = N N = {} local again = NightjarDropPage(page.Controller) N = shown again:onShow(true) assert(again.Queue.Open and #again.Queue.Items == 1)
-- a crowd call: picked from the list or the performer's file, on for everyone, called off, and picked once it is a sound
press(2) assert(b[2].text == "BACK" and b[8].text == "GO" and N.Name1.text == "Everybody clap!" and N.Row1.look == "on" and b[1].text == "") press(2) assert(b[2].text == "CALL" and N.Title.text == "Four")
local file = io.open(SCRATCH.."/samples/Crowd calls.txt", "w") file:write("\239\187\191First one\r\n\r\n  Say it's on!  \r\n") file:close()
press(2) assert(N.Name1.text == "First one" and N.Name2.text == "Say it's on!" and not N.Name3.visible) page:onWheel(1) page:onWheel(1) assert(N.Row2.look == "on")
-- the calls are changed on the device: with the encoder as on Maschine's own page for names, or with knobs and buttons
local function typed(text) for c in text:gmatch(".") do if c == " " then press(5) else for i = 1, 78 do if N["Key"..i].text == c then page:onScreenEncoder(6, 0.04 * (i - page.Edit.Key) + (i > page.Edit.Key and 0.001 or -0.001)) page.Turned[2] = 0 assert(N["Key"..i].look == "on", c) end end assert(page:onWheelButton(true) and page:onWheelButton(false)) end end end
local function calls() local f = io.open(SCRATCH.."/samples/Crowd calls.txt") local t = f:read("a") f:close() return t end
assert(page:onWheelButton(true) == "base" and page:onWheelDirection(true, 11) == "base" and not N.Key1.visible and not N.Edit.visible)
press(5) assert(N.Edit.text == "Say it's on!|" and N.Key1.visible and N.Key1.look == "on" and not N.Name1.visible and not N.Title.visible and b[8].text == "SAVE" and b[2].text == "")
press(6) typed("?") assert(N.Edit.text == "Say it's on?|") page.Turned[1] = 0 page:onScreenEncoder(1, -0.041) press(5) assert(N.Edit.text == "Say it's on |?" and N.Help.text:find("^13 of 60"))
press(7) assert(N.Name2.text == "Say it's on!" and N.Row2.look == "on" and not N.Key1.visible and b[5].text == "EDIT") assert(calls():find("First one\r\n", 1, true))
press(6) assert(N.Quiet.text == "New call" and N.Edit.text == "|") press(8) assert(N.Hint.text == "Write something first") press(6)
page:onWheelDirection(true, 14) assert(N.Key27.look == "on") page:onWheelDirection(true, 12) assert(N.Key28.look == "on") page:onWheelDirection(true, 11) page:onWheelDirection(true, 13) assert(N.Key1.look == "on") page:onWheel(-1) assert(N.Key78.look == "on") page:onWheel(1)
typed(" Bark like a dog! ") press(8) assert(calls() == "First one\nSay it's on!\nBark like a dog!\n" and N.Row3.look == "on" and N.Name3.text == "Bark like a dog!" and N.Message.text == "Saved")
page:onWheel(-1) page:onWheel(-1) press(5) press(4) assert(N.Edit.text == "|") typed(("ab"):rep(31)) page.Turned[1] = 0 assert(N.Edit.text == "..."..("ab"):rep(20).."|" and N.Hint.text:find("at most 60")) page:onScreenEncoder(1, -1.2) assert(N.Edit.text == "..."..("ab"):rep(10).."|"..("ab"):rep(10).."...") page:onScreenEncoder(1, -9) assert(N.Edit.text == "|"..("ab"):rep(20).."...") press(8) assert(calls():find("^"..("ab"):rep(30).."\nSay"))
file = io.open(SCRATCH.."/samples/Crowd calls.txt", "w") file:write("Olé\nSay it's on!\nx\n") file:close() press(2) press(2) press(5) assert(N.Help.text:find("^3 of")) press(6) assert(N.Edit.text == "Ol|") press(8) assert(calls():find("^Ol\nSay"))
-- a card that can't be written loses nothing
local rename = os.rename os.rename = function() return nil, "full" end press(5) typed("a") press(8) assert(N.Hint.text:find("^Could not save") and N.Edit.text == "Ola|") os.rename = rename press(7) assert(calls():find("^Ol\n") and not io.open(SCRATCH.."/samples/Crowd calls.txt.new"))
-- DELETE asks first, and without calls the built-in ones are back
press(4) assert(b[4].text == "SURE?" and b[4].selected) page:onWheel(1) assert(b[4].text == "DELETE") page:onWheel(-1) press(4) press(4) assert(calls() == "Say it's on!\nx\n" and N.Name1.text == "Say it's on!" and b[4].text == "DELETE")
page:onWheel(1) press(4) press(4) assert(calls() == "Say it's on!\n") press(4) press(4) assert(calls() == "" and N.Name6.text == "Sing one long note!" and N.Message.text:find("built%-in"))
press(6) typed("Hey") press(8) assert(N.Name6.text == "Hey" and calls():find("^Everybody clap!\n.*\nHey\n$"))
file = io.open(SCRATCH.."/samples/Crowd calls.txt", "w") file:write("First one\nSay it's on!\n") file:close() press(2) press(2) assert(N.Row2.look == "on")
press(8) untilTrue("call", function() return b[2].text == "CANCEL" end) assert(N.Title.text == "Say it's on!" and N.Quiet.text:find("^In %d+ seconds") and N.Hint.text == "0 phones are in" and b[8].text == "")
press(2) untilTrue("cancelled", function() return b[2].text == "CALL" end) assert(N.Title.text == "Four")
local before = page.Queue page.Queue = { Open = true, Address = "", Items = { before.Items[1], { Id = "9", Name = "Crowd", By = "37 phones", Tags = "crowd", Seconds = "2", Has = { crowd = true } } }, Call = { Phase = "mix", Id = "9", Left = -9, Joined = 40, Takes = 37, Text = "Clap" } }
page:followCall() page:refresh() assert(N.Quiet.text == "Mixing the crowd" and b[2].text == "") page.Queue.Call.Phase = "done" page:followCall() page:refresh() assert(N.Title.text == "Crowd" and N.Message.text == "37 phones made this sound" and b[8].text == "LOAD")
page.Queue, page.Selected = before, nil page:refresh()
-- crowd chop: the picked sound goes to the phones when the doors are open, and comes back as another sound of the list
assert(b[4].text == "CHOP") press(4) assert(N.Message.text == "This sound is too short to chop" and page.Queue.Chop == nil)
page.Queue.Items[1].Seconds = "2.0" page.Queue.Open = false page:pressChop() assert(N.Message.text ~= nil and page.Message == "Press OPEN first, so that people can send") page.Queue.Open = true
page:pressChop() assert(page.Sharing) page.Sharing = 1 tick() tick() assert(N.Message.text == "This sound can't be chopped" and b[4].text == "CHOP")      -- the server finds it too short as well
page.Sharing, page.Text = 9, page.Text page.Queue.Chop = { Id = "1", Count = 3, Name = "Four" } page:followChop() page:refresh() assert(N.Message.text == "On the phones: Four" and b[4].text == "END CHOP" and b[4].selected)
page:pressChop() assert(page.Message == "Chop ended, 3 beats came back") page.Queue.Chop = nil page:refresh() assert(b[4].text == "CHOP" and not b[4].selected)
-- SAVED has all but the skipped one, newest first, also those that were loaded; LOAD leaves the list as it is
press(3) untilTrue("saved", function() return N.Name3.visible and N.Name1.text == "Four" end) assert(b[3].selected and b[6].text == "" and N.Name3.text == "One" and not N.Name4.visible)
assert(N.Chip1.text == "all "..#page.Saved and N.By.text:find("^from Ana, 0%.5 s, %d+%-%d%d%-%d%d$"))
for _, item in ipairs(page.Saved) do assert(item.Name ~= "Three") end
page:onScreenEncoder(5, 0.05) assert(N.Chip2.look == "on" and N.Title.text == "Two") focus, browser.goToRoot = 1, goToRoot rounds, browser.root = true, "/"
page:refresh() press(8) untilTrue("loaded again", function() return (N.Message.text or ""):find("^Loaded on") end) assert(N.Title.text == "Two" and #pads[2].zones == 1)
press(3) assert(not b[3].selected and N.Title.text == "Four")
press(1) untilTrue("closed", function() return b[1].text == "OPEN" end)
assert(not os.execute("curl -sf --noproxy '*' -o /dev/null --data-binary @"..SCRATCH.."/tone.wav http://127.0.0.1:3931/api/samples"))
io.open(SCRATCH.."/state/cmd-99999999999999", "w"):write("quit"):close()
untilTrue("ended", function() return page.Queue == nil end) assert(N.Quiet.text == "The doors are closed" and not N.Title.visible)
-- after a restart they are still there, and looking at them doesn't open the doors
press(3) untilTrue("saved after a restart", function() return N.Name1.visible end) assert(b[1].text == "OPEN" and b[3].selected and page.Selected == "s1" and N.Name3.text == "One")
press(8) untilTrue("an old one", function() return (N.Message.text or ""):find("^Loaded on") end)
io.open(SCRATCH.."/state/cmd-99999999999999", "w"):write("quit"):close() untilTrue("ended", function() return page.Queue == nil end)
-- a loop that Nightjar Receive has kept: opening the page fetches it with the doors closed, and picks it
press(3) assert(not b[3].selected and b[1].text == "OPEN" and N.Quiet.text == "The doors are closed")
local function keep(name) local w = assert(io.open(SCRATCH.."/tone.wav", "rb")):read("a") local kept = SCRATCH.."/samples/Kept loops/" os.execute("mkdir -p '"..kept.."'")
    local info = "INFOINAM"..string.pack("<s4", name.."\0")..(#name % 2 == 0 and "\0" or "")
    local f = io.open(kept..name..".wav", "wb") f:write(w, "acid", string.pack("<s4", string.pack("<I4I2I2I4I4I2I2f", 0, 60, 0x8000, 0, 4, 4, 4, 98.5)), "LIST", string.pack("<s4", info)) f:close() io.open(kept.."New", "w"):close() end
page:onShow(false) keep("Bass") page:onShow(true) assert(N.Quiet.text == "Fetching the loop..." and b[1].text == "OPEN")
untilTrue("the loop", function() return N.Title.text == "Bass" and N.Title.visible end) assert(b[1].text == "OPEN" and N.By.text == "0.5 s, 1 bar, 98.5 BPM" and N.Info1.text == "loop" and b[8].text == "LOAD")
press(1) untilTrue("open", function() return b[1].text == "CLOSE" end) post("Five", "") untilTrue("five", function() return N.Name2.visible end) assert(N.Title.text == "Bass") page:onWheel(1) assert(N.Title.text == "Five")
page:onShow(false) keep("Drums") sleep(1) page:onShow(true) assert(N.Title.text == "Drums") tick(3) page:onWheel(-1) assert(N.Title.text == "Five") tick(3) assert(N.Title.text == "Five")
io.open(SCRATCH.."/state/cmd-99999999999999", "w"):write("quit"):close() untilTrue("ended", function() return page.Queue == nil end)
print("page: all good")
