-- Runs the page on made-up lists and prints its widgets, for preview.py: lua preview.lua <drop folder> <scratch folder> <view>
local DROP, SCRATCH, VIEW = arg[1], arg[2], arg[3]
local list = {}
Record = function(name, label) label.id, label.side, label.style, label.setPos = name, label.side or 0,
    function(l, _, c) l.class = c end, function(l, x, y) l.x, l.y = x, y end list[#list + 1] = label end
-- The stand-in of page.lua, up to the page
local stand = assert(io.open(DROP.."/test/page.lua")):read("a")
stand = stand:sub(1, assert(stand:find("\nlocal function sleep", 1, true)))
local n stand, n = stand:gsub("insertLabel = function%(_, n%) local l = w%(%)", "insertLabel = function(s, n) local l = w() l.side = s.side Record(n, l)") assert(n == 1)
stand, n = stand:gsub("ScreenLeft = w%(%), ScreenRight = w%(%)", "ScreenLeft = { side = 0 }, ScreenRight = { side = 1 }") assert(n == 1)
-- As if the server ran
stand, n = stand:gsub('assert%(load%(text,', 'text = text:gsub("return Command ~= nil and", "return true or") VERSION = text:match("VERSION = \\"([^\\"]+)") %0') assert(n == 1)
stand = stand:gsub("3931", "3030")
local page = assert(load(stand.."\nreturn page", "@page.lua"))()
NightjarDropPage.Views = { live = print, sounds = print, crowd = print }
local Code = assert(io.open(SCRATCH.."/code")):read("a")
local text = table.concat                      -- tabs between the fields, a line for each
local function write(name, lines) local f = assert(io.open(SCRATCH.."/state/"..name, "w")) f:write(text(lines, "\n"), "\nend\n") f:close() end
local function item(...) return text({ "item", ... }, "\t") end
local queue = { text({ "drop", VERSION, "1", "open", "192.168.8.50", "1" }, "\t"), Code, "tag\tloud\t3", "tag\tvoice\t2", "tag\tdoor\t1",
    item(7, "waiting", "0.5", "Hey hey", "Ben", "voice, loud", "/x/7.wav", "", ""), item(8, "waiting", "1.2", "Door slam", "Ana", "loud, door", "/x/8.wav", "", "") }
if VIEW == "call" then queue[#queue + 1] = text({ "call", "call", "1", "12", "37", "0", "Everybody clap!" }, "\t") end
if VIEW == "chop" then queue[#queue + 1] = "chop\t1\t6\tLive drums" end
write("queue.tsv", queue)
write("saved.tsv", { item(8, "2026-12-31", "1.2", "Door slam", "Ana", "loud, door", "/x/8.wav", "", ""), item(7, "2026-12-31", "0.5", "Hey hey", "Ben", "voice, loud", "/x/7.wav", "", ""),
    item(6, "2026-12-31", "8.0", "Live drums", "Nightjar Receive", "loop", "/x/6.wav", "4", "120.00"), item("s1", "2026-12-30", "4.0", "Everybody stomp!", "the crowd", "crowd", "/x/1.wav", "", ""),
    item("s2", "2026-12-30", "2.1", "Bar noise", "Cem", "bar, loud", "/x/2.wav", "", "") })
page.View = VIEW == "sounds" and "sounds" or "crowd"
page:onShow(true)
for _ = 1, 100 do page:onControllerTimer() end
if VIEW == "sounds" then page.Selected = "7" else page.Ask = VIEW == "chop" and 2 or VIEW == "send" and 1 or 3 end
page:refresh()
assert(not page.Failed)
for _, l in ipairs(list) do
    local f = {} for i, k in ipairs{ "side", "x", "y", "class", "id", "look", "text" } do f[i] = tostring(rawget(l, k) or "") end
    if l.visible then print(text(f, "\t")) end
end
for i, b in ipairs(page.Screen.ScreenButton) do if b.visible then print(text({ "button", i, b.text or "", b.selected and 1 or 0 }, "\t")) end end
