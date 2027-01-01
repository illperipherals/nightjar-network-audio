-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Nightjar Drop: the views SOUNDS and CROWD of the Nightjar page. The mixer is its view LIVE, and a mod of its own.
-- Buttons 1 to 3 are the views everywhere, and button 8 is the main action.
--
-- SOUNDS lists every sound that can go on a pad: what people sent, loops from Nightjar Receive, and other nights. CROWD
-- lists what the room can be asked for: any sound, a loop put in a new order, or one sound from all at once.
--
-- server.py receives them. A script has no sockets, so the two talk through files in STATE: the server writes
-- queue.tsv, this page writes cmd-<number>. The page starts the server when it opens, with the doors closed: nobody can send
-- anything until the performer starts it in CROWD.
--
-- The 4-D encoder or a knob on the left picks a sample, one on the right what the list shows, a pad is picked as always by playing it,
-- and LOAD puts the sample there. A pad is never filled by its press alone: the pads can be played while the page is open.
--
-- What is on the pad stays apart from its sample: Nightjar Send and other effects. A pad with a Nightjar Receive or
-- with an instrument other than the Sampler is left alone. As in the mixer, no object of Maschine is kept from one step to the next.
------------------------------------------------------------------------------------------------------------------------

require "Scripts/Shared/Pages/PageMaschine"
require "Scripts/Shared/Components/ScreenMaschine"
require "Scripts/Shared/Helpers/LedHelper"
require "Scripts/Shared/Helpers/MaschineHelper"
require "Scripts/Mods/nightjar-drop/FindPath"
require "Scripts/Mods/nightjar-drop/Pads"

local class = require 'Scripts/Shared/Helpers/classy'
NightjarDropPage = class( 'NightjarDropPage', PageMaschine )

NightjarDropPage.trace = function() end     -- the loader's log, set by mod.lua
NightjarDropPage.Showing = false
NightjarDropPage.Views = {}                 -- how to open each view, set by mod.lua. The mixer adds LIVE if it is there
NightjarDropPage.View = "sounds"

local VERSION = "0.17.0"       -- as in server.py
local PORT = 3030
local CARD = "/run/media/mmcblk0p1/Native Instruments/"
local MOD = CARD.."Maschine Resources/Custom/3.7.3/Scripts/Mods/nightjar-drop/"
local SAMPLES = CARD.."Nightjar Drop"
local STATE = "/tmp/nightjar-drop/"
local START_LOG = "/tmp/nightjar-drop-start.txt"
local CALLS_FILE = SAMPLES.."/Crowd calls.txt"
local LAST_LOAD = SAMPLES.."/Last load.txt"

local POLL_TICKS = 5            -- the controller timer runs at 50 ticks a second
local START_STEPS = 80          -- of POLL_TICKS, for the server to come up
local ZONE_STEPS = 30           -- for a sample to appear in the Sampler
local CLEAR_STEPS = 10          -- for an old sample to go
local ANSWER_STEPS = 250        -- for the way through the MCP server
local MESSAGE_STEPS = 50
local SHARE_STEPS = 200         -- for the server to cut a long loop
local MIN_LOOP = 1              -- seconds, as in server.py
local KNOB_STEP = 0.04          -- of a turn, for one sample or tag

local SAVED_STEPS = 20          -- at most every two seconds: the list has up to 500 sounds

local ROWS = 6
local ROW_HEIGHT = 38
local CHIPS = 4                 -- filters on the right display, each above a knob
local HEAD_HEIGHT = 35          -- Maschine's row of buttons

-- The QR code is made of labels, because a page has no way to draw. The server cuts it into these shapes, in squares of
-- QR_SQUARE pixels, and knows how many labels of each there are. Of the last it can need more: thousands of addresses took
-- at most 101
local QR_SHAPES = { ["7x1"] = 12, ["1x7"] = 12, ["3x3"] = 6, ["4x1"] = 20, ["1x4"] = 16, ["3x1"] = 28, ["1x3"] = 20, ["2x1"] = 20,
                    ["1x2"] = 14, ["1x1"] = 130 }
local QR_SQUARE = 7
local QR_PAPER = 237            -- as wide as the display is high below the buttons
local SIDE_WIDTH = 29           -- characters beside the code

-- What comes before the calls in CROWD, and after them
local ASK_ANY, ASK_CHOP, FIRST_CALL = 1, 2, 3
local WRITE = "Write a new call..."

-- What the performer can ask the whole crowd to do at once, without a file of their own
local CALLS = { "Everybody clap!", "Say the city's name!", "Everybody shout HEY!", "Stomp your feet!", "Make some noise!", "Sing one long note!" }

-- The keyboard for calls. The server takes 60 characters, and only letters, digits and punctuation
local KEYS = { "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz", "0123456789!?'.,:;-&/()\"#@*" }
local KEYS_IN_ROW = 26
local MAX_CALL = 60
local EDIT_WIDTH = 40           -- characters that fit in the field, also capitals

local NOTHING = {}              -- the list while there is none

local ATTR_LOOK = NI.UTILS.Symbol("look")

------------------------------------------------------------------------------------------------------------------------
-- The server and its files
------------------------------------------------------------------------------------------------------------------------

local function readFile(Path)

    local File = io.open(Path, "rb")
    if not File then
        return nil
    end
    local Text = File:read("a")
    File:close()
    return Text

end

-- Whether the server that wrote the state folder still runs. The folder outlives it when Maschine starts again
local function isServerUp()

    local Pid = string.match(readFile(STATE.."pid") or "", "^%d+")
    local Command = Pid and readFile("/proc/"..Pid.."/cmdline")
    return Command ~= nil and string.find(Command, "nightjar-drop/server.py", 1, true) ~= nil

end

local function startServer()

    local Command = "python3 -I '"..MOD.."server.py' '"..MOD.."web' '"..SAMPLES.."' '"..STATE.."' "..PORT
    os.execute(Command.." >"..START_LOG.." 2>&1 &")
    NightjarDropPads.clear()
    NightjarDropPage.trace("drop starts the server")

end

local CommandCount = 0

local function sendQuietly(...)

    CommandCount = CommandCount + 1
    local Name = string.format("cmd-%d%05d", os.time(), CommandCount)
    local File = io.open(STATE.."new-"..Name, "w")
    if File then
        File:write(table.concat({ ... }, " "))
        File:close()
        os.rename(STATE.."new-"..Name, STATE..Name)
    end

end

local function send(...)

    sendQuietly(...)
    NightjarDropPage.trace("drop: "..table.concat({ ... }, " "))

end

-- A line of queue.tsv or saved.tsv that is about a sound. Third is the status in the one, and the night in the other
local function makeItem(Fields)

    local Item = { Id = Fields[2], Night = Fields[3], Seconds = Fields[4], Name = Fields[5], By = Fields[6], Tags = Fields[7],
                   Path = Fields[8], Has = {} }
    local Bars, Tempo = tonumber(Fields[9]) or 0, tonumber(Fields[10]) or 0
    if Fields[9] and Fields[9] ~= "" then
        Item.IsLoop = true
        Item.Loop = Bars > 0 and (Bars == 1 and "1 bar" or Bars.." bars")..", "
            ..string.gsub(string.gsub(string.format("%.2f", Tempo), "0+$", ""), "%.$", "").." BPM" or nil
    end
    for Tag in string.gmatch(Item.Tags, "[^,]+") do
        Item.Has[(string.gsub(Tag, "^ ", ""))] = true
    end
    return Item

end

-- queue.tsv or saved.tsv as a table, or nil while it is not whole
local function parseQueue(Text)

    if not string.find("\n"..Text, "\nend\n$") then
        return nil
    end
    local Queue = { Items = {}, Tags = {} }
    for Line in string.gmatch(Text, "([^\n]+)\n") do
        local Fields = {}
        for Field in string.gmatch(Line.."\t", "([^\t]*)\t") do
            Fields[#Fields + 1] = Field
        end
        if Fields[1] == "drop" then
            Queue.Version, Queue.Open, Queue.Address, Queue.Saved = Fields[2], Fields[4] == "open", Fields[5] or "", Fields[6]
        elseif Fields[1] == "call" and #Fields >= 7 then
            Queue.Call = { Phase = Fields[2], Id = Fields[3], Left = tonumber(Fields[4]) or 0, Joined = tonumber(Fields[5]) or 0,
                           Takes = tonumber(Fields[6]) or 0, Text = Fields[7] }
        elseif Fields[1] == "chop" and #Fields >= 4 then
            Queue.Chop = { Id = Fields[2], Count = tonumber(Fields[3]) or 0, Name = Fields[4] }
        elseif Fields[1] == "code" and #Fields >= 4 then
            Queue.Code = { Url = Fields[2], Size = tonumber(Fields[3]) or 0, Shapes = Fields[4] }
        elseif Fields[1] == "tag" then
            Queue.Tags[#Queue.Tags + 1] = { Name = Fields[2], Count = tonumber(Fields[3]) or 0 }
        elseif Fields[1] == "item" and #Fields >= 8 then
            Queue.Items[#Queue.Items + 1] = makeItem(Fields)
        end
    end
    return Queue

end

------------------------------------------------------------------------------------------------------------------------
-- Crowd calls
------------------------------------------------------------------------------------------------------------------------

-- One a line in the performer's own file, or the ones above
local function readCalls()

    local Calls = {}
    for Line in string.gmatch(string.gsub(readFile(CALLS_FILE) or "", "^\239\187\191", ""), "[^\r\n]+") do
        local Text = string.match(Line, "^%s*(.-)%s*$")
        if Text ~= "" then
            Calls[#Calls + 1] = Text
        end
    end
    if #Calls == 0 then
        for Index, Text in ipairs(CALLS) do     -- a copy: the performer may change it
            Calls[Index] = Text
        end
    end
    return Calls

end

-- Puts the list in the performer's file, by way of a second file: a full card must not cost the calls that were there
local function writeCalls(Calls)

    local New = CALLS_FILE..".new"
    local File = io.open(New, "wb")
    if not File then
        return false
    end
    local Written = File:write(#Calls > 0 and table.concat(Calls, "\n").."\n" or "")
    local Closed = File:close()
    if Written and Closed and os.rename(New, CALLS_FILE) then
        return true
    end
    os.remove(New)
    return false

end

-- A text as a list of characters. In UTF-8 one can be more than a byte
local function splitText(Text)

    local Characters = {}
    for Character in string.gmatch(Text, "[^\128-\191][\128-\191]*") do
        Characters[#Characters + 1] = Character
    end
    return Characters

end

-- A text in two lines. What doesn't fit in them is cut off
local function wrap(Text)

    local First, Rest = "", ""
    for Word in string.gmatch(Text, "%S+") do
        if Rest == "" and (First == "" or #First + #Word < SIDE_WIDTH) then
            First = First == "" and Word or First.." "..Word
        else
            Rest = Rest == "" and Word or Rest.." "..Word
        end
    end
    return First, Rest ~= "" and Rest or nil

end

------------------------------------------------------------------------------------------------------------------------
-- The pad
------------------------------------------------------------------------------------------------------------------------

local function getPad()

    local Group, Sound = NI.DATA.StateHelper.getFocusGroupIndex(App), NI.DATA.StateHelper.getFocusSoundIndex(App)
    local Object = NI.DATA.StateHelper.getFocusSound(App)
    if not Group or not Sound or Group == NPOS or Sound == NPOS or not Object then
        return nil
    end
    return { Group = Group, Sound = Sound, Label = NI.DATA.Group.getLabel(Group).." : "..(Sound + 1),
             Name = Object:getDisplayName() or "" }

end

-- What is in the focused sound: names in order, whether the first is a Sampler, and why nothing can be loaded there
local function lookAtPad()

    local Sound = NI.DATA.StateHelper.getFocusSound(App)
    local Chain = Sound and Sound:getChain()
    local Slots = Chain and Chain:getSlots()
    local Names, HasSampler, Reason = {}, false, nil
    for Index = 0, (Slots and Slots:size() or 0) - 1 do
        local Slot = Slots:at(Index)
        local Name = NI.DATA.SlotAlgorithms.getDisplayName(Slot) or "?"
        local Key = string.gsub(string.lower(Name), "%A", "")
        local Module = Slot:getModule()
        local Info = Module and Module:getInfo()
        Names[#Names + 1] = Name
        if Key == "nightjarreceive" then
            Reason = "This pad has a Nightjar Receive"
        elseif Index == 0 and Info and Info:getId() == NI.DATA.ModuleInfo.ID_SAMPLER then
            HasSampler = true
        elseif Index == 0 and Key ~= "nightjarsend" then
            Reason = Reason or "This pad holds "..Name
        end
    end
    return Names, HasSampler, Slots and Reason or not Slots and "Pick a pad first" or nil

end

local function getZones()

    local Sampler = NI.DATA.StateHelper.getFocusSampler(App, NI.DATA.StateHelper.getFocusSound(App))
    return Sampler and Sampler:getZones(), Sampler

end

-- What a load is about to do, on the card at once: the loader's log starts anew with Maschine, so after a crash it can't tell
local function note(Text, Mode)

    local File = io.open(LAST_LOAD, Mode or "a")
    if File then
        File:write(Text, "\n")
        File:close()
    end

end

-- Whether Maschine's MCP server is on: then everyone on the network can control the device
local function isMcpOn()

    local Ok, Success, On = pcall(function() return NI.UTILS.NativeOSHelpers.isEnhancementEnabled(App, "mcp-server") end)
    return Ok and Success and On == true

end

------------------------------------------------------------------------------------------------------------------------
-- The page
------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:__init(Controller)

    PageMaschine.__init(self, "NightjarDropPage", Controller)

    self.PageLEDs = {}
    self.Ticks = 0
    self.Queue = nil            -- what the server said last, nil without a server
    self.Selected = nil         -- the id of a sample
    self.Position = 1           -- and where it was, for when it goes
    self.All = false            -- every sound on the card, not only the new ones
    self.Tag = nil              -- and of those only the ones with this tag
    self.Ask = ASK_ANY          -- what is picked in CROWD
    self.Calls = {}
    self.CodeOn = true          -- the QR code in CROWD, while phones can do something
    self.Turned = { 0, 0 }      -- what the knobs on the left and on the right have turned since the last step
    self.FirstTag = 0           -- the filter on the first chip, 0 for the new sounds and 1 for all
    self.Buttons = {}
    NightjarDropPads.start(STATE.."pads.tsv", sendQuietly)

    self:setupScreen()

end

------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:setupScreen()

    self.Screen = ScreenMaschine(self)
    local Left, Right = self.Screen.ScreenLeft, self.Screen.ScreenRight
    self.Fixed, self.Widgets, self.Shown, self.Places = {}, {}, {}, {}

    local function insert(Screen, Name, Style, X, Y, Crop)
        local Label = NI.GUI.insertLabel(Screen, "NightjarDrop"..Name)
        Label:style("", "NightjarDrop"..Style)
        Label:setNoAlign(true)
        if Crop then
            NI.GUI.enableCropModeForLabel(Label)
        end
        self.Widgets[Name] = Label
        self.Fixed[#self.Fixed + 1] = { Label, X, Y }
    end

    for Side, Screen in ipairs({ Left, Right }) do
        self.Screen:addScreenButtonBar(Screen, {"", "", "", ""}, "HeadButton")
        insert(Screen, Side == 1 and "SkyLeft" or "SkyRight", "Sky", 0, 0)
    end
    for Row = 1, ROWS do
        local Y = 5 + (Row - 1) * ROW_HEIGHT
        insert(Left, "Row"..Row, "Row", 6, Y)
        insert(Left, "Name"..Row, "Name", 14, Y, true)
        insert(Left, "Info"..Row, "Info", 262, Y, true)
    end
    insert(Right, "Logo", "Logo", 129, 8)           -- above the filters
    insert(Left, "Quiet", "Quiet", 20, 82)
    insert(Left, "Hint", "Hint", 20, 114)
    insert(Right, "Title", "Title", 16, 10, true)
    insert(Right, "By", "Text", 16, 44, true)
    insert(Right, "Tags", "Tags", 16, 68, true)
    insert(Right, "Pad", "Pad", 16, 104, true)
    insert(Right, "Message", "Text", 16, 134, true)
    for Chip = 1, CHIPS do
        insert(Right, "Chip"..Chip, "Chip", (Chip - 1) * 120 + 4, 167, true)
    end
    insert(Right, "Address", "Address", 16, 202, true)
    insert(Right, "Field", "Row", 6, 8)
    insert(Right, "Edit", "Edit", 14, 8, true)
    for Row, Keys in ipairs(KEYS) do
        for Column = 1, KEYS_IN_ROW do
            insert(Right, "Key"..(Row - 1) * KEYS_IN_ROW + Column, "Key", 6 + (Column - 1) * 18, 56 + (Row - 1) * 36)
        end
    end
    insert(Right, "Help", "Text", 16, 170, true)
    insert(Right, "QrPaper", "QrPaper", 0, 0)
    for Shape, Count in pairs(QR_SHAPES) do
        for Index = 1, Count do
            insert(Right, "Qr"..Shape.."n"..Index, "Qr"..Shape, 0, 0)
            self.Places["Qr"..Shape.."n"..Index] = self.Fixed[#self.Fixed]
            self:show("Qr"..Shape.."n"..Index, nil)        -- a code needs only some of them
        end
    end
    insert(Right, "SideTitle", "SideTitle", 248, 10, true)
    for Line, Y in ipairs({ 46, 68, 92, 128, 150 }) do
        insert(Right, "Side"..Line, Line == 3 and "SideTags" or "SideText", 248, Y, true)
    end
    insert(Right, "SideAddress", "SideAddress", 248, 182, true)
    insert(Right, "SideOther", "SideText", 248, 204, true)

end

------------------------------------------------------------------------------------------------------------------------

-- Changes a widget only when what it shows changes. Without a text it is hidden
function NightjarDropPage:show(Name, Text, Look)

    local Label, Shown = self.Widgets[Name], self.Shown
    if Shown[Name] ~= (Text or false) then
        Shown[Name] = Text or false
        Label:setText(Text or "")
        Label:setVisible(Text ~= nil)
    end
    if Look and Shown[Name.."Look"] ~= Look then
        Shown[Name.."Look"] = Look
        Label:setAttribute(ATTR_LOOK, Look)
    end

end

-- Runs Function. An error during a load ends the load. Any other one stops the page until it is opened again: it must not
-- repeat on every timer tick
function NightjarDropPage:guarded(Function)

    if self.Failed then
        return
    end
    local Ok, Error = pcall(Function)
    if not Ok then
        NightjarDropPage.trace("drop error: "..tostring(Error))
        note("error: "..tostring(Error))
        self.Failed = self.Load == nil
        self.Load = nil
        self:say("Something went wrong, see the guide")
    end

end

function NightjarDropPage:say(Text)

    self.Message, self.MessageSteps = Text, MESSAGE_STEPS

end

------------------------------------------------------------------------------------------------------------------------

-- What the list is about: the sounds that wait, which are the new ones, or all that are on the card
-- It is another table whenever it changes: what is worked out from the up to 500 sounds is kept until then
function NightjarDropPage:getAll()

    if not self.Queue then
        return NOTHING
    end
    return self.All and self.Saved or not self.All and self.Queue.Items or NOTHING

end

function NightjarDropPage:getItems()

    local All = self:getAll()
    if self.ItemListOf == All and self.ItemListTag == self.Tag then
        return self.ItemList
    end
    local Items = {}
    for _, Item in ipairs(All) do
        if not self.Tag or Item.Has[self.Tag] then
            Items[#Items + 1] = Item
        end
    end
    self.ItemList, self.ItemListOf, self.ItemListTag = Items, All, self.Tag
    return Items

end

-- The picked sample and where it is. When it is gone, the one that took its place
function NightjarDropPage:getSelected(Items)

    local Same = Items[self.Position]
    if Same and Same.Id == self.Selected then
        return Same, self.Position
    end
    for Index, Item in ipairs(Items) do
        if Item.Id == self.Selected then
            self.Position = Index
            return Item, Index
        end
    end
    self.Position = math.max(1, math.min(#Items, self.Position))
    local Item = Items[self.Position]
    self.Selected = Item and Item.Id
    return Item, self.Position

end

-- The ids of the new sounds
function NightjarDropPage:isNew(Item)

    local Items = self.Queue and self.Queue.Items or NOTHING
    if self.NewListOf ~= Items then
        self.NewList, self.NewListOf = {}, Items
        for _, Entry in ipairs(Items) do
            self.NewList[Entry.Id] = true
        end
    end
    return self.NewList[Item.Id] == true

end

function NightjarDropPage:move(Steps)

    if self.View == "crowd" then
        self.Sure = false
        self.Ask = math.max(1, math.min(self:getAskCount(), self.Ask + Steps))
        return
    end
    local Items = self:getItems()
    local _, Index = self:getSelected(Items)
    local Item = Items[math.max(1, math.min(#Items, Index + Steps))]
    self.Selected = Item and Item.Id

end

-- The tags of all sounds, most used first. Until the card is read, those of the new ones
function NightjarDropPage:getTags()

    local All = self.Saved or self.Queue and self.Queue.Items or NOTHING
    if self.TagListOf == All then
        return self.TagList, self.TagCounts
    end
    local Tags, Counts = {}, {}
    for _, Item in ipairs(All) do
        for Tag in pairs(Item.Has) do
            if not Counts[Tag] then
                Tags[#Tags + 1] = Tag
            end
            Counts[Tag] = (Counts[Tag] or 0) + 1
        end
    end
    table.sort(Tags, function(A, B)
        if Counts[A] ~= Counts[B] then return Counts[A] > Counts[B] end
        return A < B
    end)
    self.TagList, self.TagCounts, self.TagListOf = Tags, Counts, All
    return Tags, Counts

end

-- The filters are in a row: the new sounds, all of them, and then the tags
function NightjarDropPage:moveFilter(Steps)

    local Tags = self:getTags()
    self:setFilter(math.max(0, math.min(#Tags + 1, self:getFilter(Tags) + Steps)))

end

function NightjarDropPage:setFilter(Index)

    self.All, self.Tag = Index > 0, Index > 1 and self:getTags()[Index - 1] or nil

end

function NightjarDropPage:getFilter(Tags)

    for Index, Tag in ipairs(Tags) do
        if Tag == self.Tag then
            return Index + 1
        end
    end
    return self.All and 1 or 0

end

-- The strip of filters. It scrolls so that the next one is on it before it is picked
function NightjarDropPage:refreshFilters()

    local Tags, Counts = self:getTags()
    local At = self:getFilter(Tags)
    local First = math.max(At - CHIPS + 2, math.min(At - 1, self.FirstTag))
    First = math.max(0, math.min(#Tags - CHIPS + 2, First))
    self.FirstTag = First
    for Chip = 1, CHIPS do
        local Index = First + Chip - 1
        local Tag = Tags[Index - 1]
        local Text = Tag and Tag.." "..Counts[Tag] or Index == 0 and "new "..(self.Queue and #self.Queue.Items or 0)
            or Index == 1 and "all "..(self.Saved and #self.Saved or "") or nil
        self:show("Chip"..Chip, Text, Index == At and "on" or "off")
    end

end

function NightjarDropPage:hideFilters()

    for Chip = 1, CHIPS do
        self:show("Chip"..Chip, nil)
    end

end

------------------------------------------------------------------------------------------------------------------------
-- Loading, in steps of the timer
------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:finishLoad(Text, Loaded)

    local Load = self.Load
    self.Load = nil
    if Loaded and tonumber(Load.Item.Id) then       -- not one from before this server: its sender is long gone
        send("loaded", Load.Item.Id)
        NightjarDropPads.add(Load.Item.Id, Load.Pad.Group, Load.Pad.Sound)
    end
    self:say(Text)
    note(Text)
    NightjarDropPage.trace("  "..Text.."; the pad has "..table.concat((lookAtPad()), ", "))

end

function NightjarDropPage:pressLoad()

    local Item, Pad = self:getSelected(self:getItems()), getPad()
    if self.Load or not Item then
        return
    end
    local Names, _, Reason = lookAtPad()
    if not Pad or Reason then
        self:say(Reason or "Pick a pad first")
        return
    end
    self.Load = { Item = Item, Pad = Pad, Before = Names, Steps = 0 }
    NightjarDropPage.trace("drop loads "..Item.Id.." on "..Pad.Label..", which has "..table.concat(Names, ", "))
    note(os.date("%Y-%m-%d %H:%M:%S").." version "..VERSION..", sample "..Item.Id.." on "..Pad.Label..": "..table.concat(Names, ", "), "w")
    NightjarFindPath.note = note
    self.Load.Step = "path"
    self.Load.Search = NightjarFindPath.start(self.Controller, Item.Path)

end

-- With the path: the pad's old samples go first, one a step, since a list of zones hands out only the one with the focus.
-- Then Maschine loads the file into a new zone of the Sampler, and makes the Sampler if there is none
function NightjarDropPage:loadPath(Path)

    local Load = self.Load
    local Names, HasSampler, Reason = lookAtPad()
    if Reason then
        self:finishLoad(Reason)
        return
    end
    Load.Before, Load.Path = Names, Path
    if HasSampler then
        note("focus on the Sampler")
        local Slots = NI.DATA.StateHelper.getFocusSound(App):getChain():getSlots()
        NI.DATA.ChainAccess.setFocusSlot(App, Slots, Slots:at(0), false)
    end
    Load.Step, Load.Steps = "clear", 0

end

function NightjarDropPage:stepClear()

    local Load = self.Load
    local Zones, Sampler = getZones()
    local Size = Zones and Zones:size() or 0
    if Size > 0 and Size ~= Load.Size then
        Load.Size, Load.Steps = Size, 0
    end
    if Size > 0 and Load.Steps < CLEAR_STEPS then
        local Zone = Zones:getFocusObject()
        if Zone then
            note("remove one of "..Size.." zones")
            NI.DATA.SamplerAccess.removeZone(App, Sampler, Zone)
        else
            note("focus on a zone")
            NI.DATA.SamplerAccess.cycleZoneSelection(App, Sampler, true)
        end
        return
    end
    Load.Zones = Size
    Load.Step, Load.Steps = "zone", 0
    note("loadIntoNewZone, zones before: "..Size)
    local Ok, Error = pcall(function() NI.DATA.SamplerAccess.loadIntoNewZone(App, Load.Path) end)
    if not Ok then
        NightjarDropPage.trace("  loadIntoNewZone: "..tostring(Error))
        self:askMcp("Maschine refused the file. Press UNDO")
    end

end

-- The other way: the server asks Maschine's MCP server, which has to be on
function NightjarDropPage:askMcp(Why)

    local Load = self.Load
    if not isMcpOn() then
        self:finishLoad(Why)
        return
    end
    os.remove(STATE.."answer-"..Load.Item.Id)
    Load.Step, Load.Steps = "answer", 0
    send("load", Load.Item.Id, Load.Pad.Group, Load.Pad.Sound)

end

-- Whether every Nightjar plug-in that was on the pad is still there
local function hasKept(Before, After)

    local Count = 0
    for _, Name in ipairs(Before) do
        Count = Count + (string.find(Name, "Nightjar", 1, true) and 1 or 0)
    end
    for _, Name in ipairs(After) do
        Count = Count - (string.find(Name, "Nightjar", 1, true) and 1 or 0)
    end
    return Count <= 0

end

function NightjarDropPage:stepLoad()

    local Load = self.Load
    if not Load then
        return
    end
    Load.Steps = Load.Steps + 1
    local Pad = getPad()
    local Here = Pad and Pad.Group == Load.Pad.Group and Pad.Sound == Load.Pad.Sound

    if Load.Step == "path" then
        if not Here then
            self:finishLoad("Not loaded: another pad was picked")
            return
        end
        local Over, Path, Why = NightjarFindPath.step(Load.Search)
        if Path then
            self:loadPath(Path)
        elseif Over then
            self:askMcp(Why)
        end
        return
    elseif Load.Step == "clear" then
        if not Here then
            self:finishLoad("Not loaded, another pad was picked. Check "..Load.Pad.Label)
            return
        end
        self:stepClear()
        return
    elseif Load.Step == "zone" then
        if not Here then
            self:finishLoad("Check "..Load.Pad.Label..": another pad was picked", true)
            return
        end
        local Zones = getZones()
        if (Zones and Zones:size() or 0) <= Load.Zones then
            if Load.Steps > ZONE_STEPS then
                NightjarDropPage.trace("  no new zone")
                self:askMcp("Maschine did not load it. Press UNDO")
            end
            return
        end
        if Load.Zones > 0 then
            self:finishLoad("Loaded, but older samples are still on the pad", true)
            return
        end
    else
        local Answer = readFile(STATE.."answer-"..Load.Item.Id)
        if not Answer then
            if Load.Steps > ANSWER_STEPS then
                self:finishLoad("Maschine did not answer")
            end
            return
        end
        os.remove(STATE.."answer-"..Load.Item.Id)
        if string.sub(Answer, 1, 2) ~= "ok" then
            NightjarDropPage.trace("  "..Answer)
            self:finishLoad("Not loaded: "..string.gsub(string.gsub(Answer, "^error ", ""), "%s+$", ""))
            return
        end
    end

    if Here and not hasKept(Load.Before, (lookAtPad())) then
        self:finishLoad("Loaded, but Nightjar is gone from the pad. Press UNDO", true)
    else
        self:finishLoad("Loaded on "..Load.Pad.Label, true)
    end

end

------------------------------------------------------------------------------------------------------------------------
-- The server from the page
------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:poll()

    local Up = isServerUp()
    if not Up then
        self.Queue, self.Text, self.LastLoop = nil, nil, nil
    else
        local Text = readFile(STATE.."queue.tsv")
        if Text and Text ~= self.Text then
            local Queue = parseQueue(Text)
            if Queue then
                self.Queue, self.Text = Queue, Text
            end
        end
        if self.Queue and self.Queue.Version ~= VERSION and not self.Quitting then
            self.Quitting = true            -- left over from before an update
            send("quit")
        end
    end
    self.SavedSteps = math.max(0, (self.SavedSteps or 0) - 1)
    if not self.Queue then
        self.Saved, self.SavedCount, self.SavedSteps = nil, nil, 0
    elseif self.Queue.Saved ~= self.SavedCount and self.SavedSteps == 0 then
        local List = parseQueue(readFile(STATE.."saved.tsv") or "")
        if List then
            self.Saved, self.SavedCount, self.SavedSteps = List.Items, self.Queue.Saved, SAVED_STEPS
        end
    end
    self:followCall()
    self:followChop()
    self:followLoops()
    if self.Starting then
        self.Starting = self.Starting + 1
        if self.Queue and self.Queue.Version == VERSION then
            self.Starting = nil
        elseif self.Starting > START_STEPS then
            self.Starting = nil
            self:say("The receiver did not start")
            NightjarDropPage.trace("drop: no server: "..string.sub(readFile(START_LOG) or "no log", -600))
        end
    end
    local Known = {}
    for _, Tag in ipairs((self:getTags())) do
        Known[Tag] = true
    end
    if self.Tag and self.Saved and not Known[self.Tag] then
        self.Tag = nil
    end

end

-- The crowd call that is on, or nil
function NightjarDropPage:getCall()

    local Call = self.Queue and self.Queue.Call
    return Call and (Call.Phase == "call" or Call.Phase == "mix") and Call or nil

end

-- When a call has ended, its sound is picked, ready for LOAD
function NightjarDropPage:followCall()

    local Call = self.Queue and self.Queue.Call
    if self:getCall() then
        self.CallOn = Call.Id
    elseif self.CallOn then
        if Call and Call.Id == self.CallOn and Call.Phase == "done" then
            self:pickNew(Call.Id)
            self:say(Call.Takes == 1 and "1 phone made this sound" or Call.Takes.." phones made this sound")
        elseif Call and Call.Phase == "none" and not self.Cancelled then
            self:say("No phone sent anything")
        end
        self.CallOn, self.Cancelled = nil, nil
    end

end

-- A loop that has just been kept is picked, ready for LOAD
function NightjarDropPage:followLoops()

    if not self.Queue or self.Load then
        return
    end
    for _, Item in ipairs(self.Queue.Items) do
        local Id = Item.IsLoop and tonumber(Item.Id)
        if Id and Id > (self.LastLoop or 0) then
            self.LastLoop = Id
            self:setFilter(0)
            self.Selected = Item.Id
        end
    end

end

-- Shows a new sound that the crowd has made, picked for LOAD
function NightjarDropPage:pickNew(Id)

    self:setFilter(0)
    self.Selected, self.View = Id, "sounds"

end

-- Keeps the list as Calls. On an error the old one stays
function NightjarDropPage:saveCalls(Calls)

    if not writeCalls(Calls) then
        self:say("Could not save the calls on the card")
        return false
    end
    self.Calls = readCalls()
    self.Ask = math.max(1, math.min(self:getAskCount(), self.Ask))
    return true

end

function NightjarDropPage:copyCalls()

    local Copy = {}
    for Index, Text in ipairs(self.Calls) do
        Copy[Index] = Text
    end
    return Copy

end

-- The first press asks, the second deletes
function NightjarDropPage:deleteCall()

    if not self.Sure then
        self.Sure = true
        return
    end
    self.Sure = false
    local Calls = self:copyCalls()
    table.remove(Calls, self.Ask - FIRST_CALL + 1)
    if self:saveCalls(Calls) then
        self:say(#Calls > 0 and "Deleted" or "The built-in calls are back")
    end

end

------------------------------------------------------------------------------------------------------------------------
-- CROWD: one list of what the room can be asked for, and one button that starts and stops it
------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:getAskCount()

    return FIRST_CALL + #self.Calls     -- with the line for a new call

end

-- The call that is picked, or nil
function NightjarDropPage:getPickedCall()

    return self.Calls[self.Ask - FIRST_CALL + 1]

end

local function canChop(Item)

    return (tonumber(Item.Seconds) or 0) >= MIN_LOOP

end

-- The sounds that are long enough to chop, loops first. Kept until the list on the card changes
function NightjarDropPage:getLoops()

    local All = self.Saved or NOTHING
    if self.LoopListOf ~= All then
        self.LoopList, self.LoopListOf = {}, All
        for _, Loops in ipairs({ true, false }) do
            for _, Item in ipairs(All) do
                if (Item.IsLoop or false) == Loops and canChop(Item) then
                    self.LoopList[#self.LoopList + 1] = Item
                end
            end
        end
    end
    return self.LoopList

end

-- The one to chop: what a knob has picked here, or else the sound picked in SOUNDS, or the newest loop
function NightjarDropPage:getLoop()

    local Loops = self:getLoops()
    for _, Id in ipairs({ self.LoopId or false, self.Selected or false }) do
        for Index, Item in ipairs(Loops) do
            if Item.Id == Id then
                return Item, Index
            end
        end
    end
    return Loops[1], 1

end

function NightjarDropPage:moveLoop(Steps)

    local Loops = self:getLoops()
    local _, Index = self:getLoop()
    local Item = Loops[math.max(1, math.min(#Loops, Index + Steps))]
    self.LoopId = Item and Item.Id

end

function NightjarDropPage:startChop()

    local Item = self:getLoop()
    if not Item then
        self:say("No sound is long enough to chop")
        return
    end
    send("share", Item.Id)
    self.Sharing = SHARE_STEPS
    self:say("Getting it ready for the phones...")

end

-- The text of button 8, and whether what is picked is on
function NightjarDropPage:getAction()

    local Call = self:getCall()
    if Call then
        return Call.Phase == "call" and Call.Left > 0 and "STOP" or "", true
    elseif self.Ask == self:getAskCount() then
        return "WRITE", false
    elseif not self.Queue then
        return "", false
    elseif self.Ask == ASK_ANY then
        return self.Queue.Open and "STOP" or "START", self.Queue.Open
    elseif self.Ask == ASK_CHOP then
        local On = self.Queue.Chop ~= nil
        return On and "STOP" or self.Sharing and "WAIT" or self:getLoop() and "START" or "", On
    end
    return "START", false

end

function NightjarDropPage:pressAction()

    local Text, On = self:getAction()
    if Text == "WRITE" then
        self:startEdit(#self.Calls + 1)
    elseif Text == "WAIT" then
        return
    elseif self:getCall() then
        self.Cancelled = true
        send("cancel")
    elseif self.Ask == ASK_ANY then
        send(On and "close" or "open")
    elseif self.Ask == ASK_CHOP and On then
        local Count = self.Queue.Chop.Count
        send("unshare")
        self:say(Count == 1 and "Stopped, 1 beat came back" or "Stopped, "..Count.." beats came back")
    elseif self.Ask == ASK_CHOP then
        self:startChop()
    else
        send("call", self:getPickedCall())
        self.Sure = false
    end

end

-- Says when the phones have it, or that the server could not read it
function NightjarDropPage:followChop()

    if not self.Sharing then
        return
    end
    self.Sharing = self.Sharing - 1
    if self.Queue and self.Queue.Chop then
        self.Sharing = nil
        self:say("On the phones: "..self.Queue.Chop.Name)
    elseif self.Sharing <= 0 or not self.Queue then
        self.Sharing = nil
        self:say("This sound can't be chopped")
    end

end

------------------------------------------------------------------------------------------------------------------------
-- Writing a call, with the controls of Maschine's own page for names
------------------------------------------------------------------------------------------------------------------------

-- Index is the place in the list, one after the last for a new call. Cursor is how many characters are before it
function NightjarDropPage:startEdit(Index)

    local Characters = splitText(self.Calls[Index] or "")
    self.Edit = { Index = Index, New = self.Calls[Index] == nil, Characters = Characters, Cursor = #Characters, Key = 1 }
    self.Sure, self.Message = false, nil

end

function NightjarDropPage:typeCharacter(Character)

    local Edit = self.Edit
    if #Edit.Characters >= MAX_CALL then
        self:say("A call has at most "..MAX_CALL.." characters")
        return
    end
    Edit.Cursor = Edit.Cursor + 1
    table.insert(Edit.Characters, Edit.Cursor, Character)

end

function NightjarDropPage:typeKey()

    local Row = math.floor((self.Edit.Key - 1) / KEYS_IN_ROW)
    local Column = self.Edit.Key - Row * KEYS_IN_ROW
    self:typeCharacter(string.sub(KEYS[Row + 1], Column, Column))

end

function NightjarDropPage:moveKey(Steps)

    self.Edit.Key = (self.Edit.Key - 1 + Steps) % (#KEYS * KEYS_IN_ROW) + 1

end

function NightjarDropPage:moveCursor(Steps)

    self.Edit.Cursor = math.max(0, math.min(#self.Edit.Characters, self.Edit.Cursor + Steps))

end

function NightjarDropPage:saveEdit()

    local Edit = self.Edit
    local Text = string.match(table.concat(Edit.Characters), "^%s*(.-)%s*$")
    if Text == "" then
        self:say("Write something first")
        return
    end
    local Calls = self:copyCalls()
    Calls[Edit.Index] = Text
    if self:saveCalls(Calls) then
        self.Ask, self.Edit = Edit.Index + FIRST_CALL - 1, nil
        self:say("Saved")
    end

end

function NightjarDropPage:pressEditButton(Index)

    local Edit = self.Edit
    if Index == 4 then
        Edit.Characters, Edit.Cursor = {}, 0
    elseif Index == 5 then
        self:typeCharacter(" ")
    elseif Index == 6 and Edit.Cursor > 0 then
        table.remove(Edit.Characters, Edit.Cursor)
        Edit.Cursor = Edit.Cursor - 1
    elseif Index == 7 then
        self.Edit, self.Message = nil, nil
    elseif Index == 8 then
        self:saveEdit()
    end

end

function NightjarDropPage:refreshEdit()

    local Edit = self.Edit
    for Row = 1, ROWS do
        self:show("Row"..Row, nil)
        self:show("Name"..Row, nil)
        self:show("Info"..Row, nil)
    end
    for Chip = 1, CHIPS do
        self:show("Chip"..Chip, nil)
    end
    for _, Name in ipairs({ "Logo", "Title", "By", "Tags", "Pad", "Message" }) do
        self:show(Name, nil)
    end
    self:show("Address", nil)
    self:show("Quiet", Edit.New and "New call" or "Change this call")
    self:show("Hint", self.Message or "Turn or tilt the 4-D encoder to a letter, and press it")
    local Count = #Edit.Characters
    local First = math.max(0, math.min(Count - EDIT_WIDTH, Edit.Cursor - EDIT_WIDTH / 2))      -- the part around the cursor
    local Last = math.min(Count, First + EDIT_WIDTH)
    self:show("Field", "", "off")
    self:show("Edit", (First > 0 and "..." or "")..table.concat(Edit.Characters, "", First + 1, Edit.Cursor).."|"
        ..table.concat(Edit.Characters, "", Edit.Cursor + 1, Last)..(Last < Count and "..." or ""))
    self:show("Help", Count.." of "..MAX_CALL.." characters. Knobs 1 to 4 move the cursor")
    for Row, Keys in ipairs(KEYS) do
        for Column = 1, KEYS_IN_ROW do
            local Key = (Row - 1) * KEYS_IN_ROW + Column
            self:show("Key"..Key, string.sub(Keys, Column, Column), Key == Edit.Key and "on" or "off")
        end
    end
    self:setButtons({ [4] = { "CLEAR" }, [5] = { "SPACE" }, [6] = { "BACKSPACE" }, [7] = { "CANCEL" }, [8] = { "SAVE" } })

end

function NightjarDropPage:hideEdit()

    self:show("Field", nil)
    self:show("Edit", nil)
    self:show("Help", nil)
    for Key = 1, #KEYS * KEYS_IN_ROW do
        self:show("Key"..Key, nil)
    end

end

-- The buttons of the views, the same everywhere. A view whose mod is not there has none
function NightjarDropPage:setViewButtons(List)

    List[1] = { self.Views.live and "LIVE" or "" }
    List[2] = { "SOUNDS", self.View == "sounds" }
    List[3] = { "CROWD", self.View == "crowd" }
    self:setButtons(List)

end

-- Where the phones find the page, while they can do something there. Returns whether guests could control the device
function NightjarDropPage:refreshAddress()

    local Queue = self.Queue
    local Active = Queue and (Queue.Open or Queue.Chop or self:getCall())
    local Exposed = Active and isMcpOn() or false
    local Address = self.HostName ~= "" and self.HostName or Queue and Queue.Address or ""
    local Number = Queue and Queue.Address ~= "" and Queue.Address ~= Address and "  or  "..Queue.Address..":"..PORT or ""
    self:show("Address", Active and Address..":"..PORT..Number or nil, Exposed and "bad" or "good")
    return Exposed

end

local EXPOSED = "MCP Server is on: guests can control this device"

------------------------------------------------------------------------------------------------------------------------
-- The QR code of the guests' page, in place of the details of what is on
------------------------------------------------------------------------------------------------------------------------

-- Whether what is picked can be joined now, and there is a code for it
function NightjarDropPage:hasCode()

    local Queue, Call = self.Queue, self:getCall()
    if not Queue or not Queue.Code then
        return false
    elseif Call then
        return Call.Phase == "call" and Call.Left > 0
    end
    return self.Ask == ASK_ANY and Queue.Open or self.Ask == ASK_CHOP and Queue.Chop ~= nil

end

-- Puts the labels where the code has its dark squares. Only when it is another code: the address stays the same all night
function NightjarDropPage:placeCode(Code)

    if self.CodeUrl == Code.Url then
        return
    end
    self.CodeUrl, self.CodeNames = Code.Url, {}
    local Edge = math.floor((QR_PAPER - Code.Size * QR_SQUARE) / 2)
    local Counts = {}
    for Shape, X, Y in string.gmatch(Code.Shapes, "(%dx%d):(%d+),(%d+)") do
        Counts[Shape] = (Counts[Shape] or 0) + 1
        local Name = "Qr"..Shape.."n"..Counts[Shape]
        local Place = self.Places[Name]
        if not Place then                       -- a code with a hole may lead nowhere
            NightjarDropPage.trace("drop: too few labels for the QR code of "..Code.Url)
            self.CodeNames = {}
            return
        end
        Place[2], Place[3] = Edge + X * QR_SQUARE, Edge + Y * QR_SQUARE
        Place[1]:setPos(Place[2], HEAD_HEIGHT + Place[3])
        self.CodeNames[#self.CodeNames + 1] = Name
    end

end

-- Shows the code or hides it. Returns whether it shows
function NightjarDropPage:refreshCode(On)

    local Code = On and self.Queue.Code
    if Code and self.CodeUrl ~= Code.Url then
        self:refreshCode(false)                 -- the labels of the one before
        self:placeCode(Code)
    end
    local Names = self.CodeNames or NOTHING
    On = Code and #Names > 0 or false
    if self.CodeShown == On then
        return On
    end
    self.CodeShown = On
    self:show("QrPaper", On and "" or nil)
    for _, Name in ipairs(Names) do
        self:show(Name, On and "" or nil)
    end
    if not On then
        for _, Name in ipairs({ "SideTitle", "Side1", "Side2", "Side3", "Side4", "Side5", "SideAddress", "SideOther" }) do
            self:show(Name, nil)
        end
    end
    return On

end

-- What stands beside the code
function NightjarDropPage:refreshSide()

    local Queue, Call = self.Queue, self:getCall()
    local Chop = not Call and self.Ask == ASK_CHOP and Queue.Chop
    local Exposed = isMcpOn()
    self:show("SideTitle", Call and "Scan to join" or Chop and "Scan to chop" or "Scan to send")
    local First, Second = wrap(Call and Call.Text or Chop and Chop.Name or "Any sound, up to 30 seconds")
    self:show("Side1", First)
    self:show("Side2", Second)
    self:show("Side3", not Call and (Chop and "Beats that came back: "..Chop.Count or "New in SOUNDS: "..#Queue.Items) or nil)
    First, Second = wrap(self.Message or Exposed and EXPOSED or "Phones need the show's Wi-Fi")
    self:show("Side4", First)
    self:show("Side5", Second)
    local Address = string.gsub(Queue.Code.Url, "^%w+://", "")
    local Name = (self.HostName or "") ~= "" and self.HostName..":"..PORT or Address
    self:show("SideAddress", Address, Exposed and "bad" or "good")
    self:show("SideOther", Name ~= Address and Name or nil)

end

function NightjarDropPage:refreshCrowd()

    local Call, Queue = self:getCall(), self.Queue
    local Count = self:getAskCount()
    local First = math.max(0, math.min(Count - ROWS, self.Ask - 3))
    for Row = 1, ROWS do
        local Index = First + Row
        local Text = not Call and (Index == ASK_ANY and "Send us any sound" or Index == ASK_CHOP and "Chop a loop"
            or Index == Count and WRITE or self.Calls[Index - FIRST_CALL + 1]) or nil
        local On = Queue and (Index == ASK_ANY and Queue.Open or Index == ASK_CHOP and Queue.Chop)
        local Look = Index == self.Ask and "on" or "off"
        self:show("Row"..Row, Text and "" or nil, Look)
        self:show("Name"..Row, Text, Look)
        self:show("Info"..Row, Text and On and "on now" or nil, Look == "off" and "new" or Look)
    end
    self:hideFilters()
    self:show("Quiet", Call and (Call.Phase == "mix" and "Mixing the crowd" or Call.Left > 0 and "In "..Call.Left.." seconds"
        or Call.Left > -4 and "NOW!" or Call.Takes.." of "..Call.Joined.." arrived") or nil)
    self:show("Hint", Call and (Call.Joined == 1 and "1 phone is in" or Call.Joined.." phones are in") or nil)
    self:show("Logo", nil)

    local Picked = self:getPickedCall()
    local Loop = not Call and self.Ask == ASK_CHOP and self:getLoop() or nil
    local Chop = self.Ask == ASK_CHOP and Queue and Queue.Chop
    local Title, By, Tags = WRITE, "A call of your own, such as: Bark like a dog", nil
    if Call or Picked then
        Title, By = Call and Call.Text or Picked, Call and "All takes become one sound" or "The phones count down 20 seconds, then record 4"
        Tags = "Turn the music down for the moment itself"
    elseif self.Ask == ASK_ANY then
        Title, By = "Send us any sound", "People record with their phones, or pick a file"
        Tags = Queue and Queue.Open and "The new ones are in SOUNDS: "..#Queue.Items or nil
    elseif self.Ask == ASK_CHOP then
        Title, By = "Chop a loop", "People put your loop in an order of their own"
        Tags = Chop and "Beats that came back: "..Chop.Count or Loop and "Knobs 5 to 8 pick another sound"
            or "First you need a sound of a second or more"
    end
    local HasCode = self:hasCode()
    if self:refreshCode(HasCode and self.CodeOn) then
        for _, Name in ipairs({ "Title", "By", "Tags", "Pad", "Address", "Message" }) do
            self:show(Name, nil)
        end
        self:refreshSide()
    else
        self:show("Title", Title)
        self:show("By", By)
        self:show("Tags", Tags)
        self:show("Pad", (Chop and Chop.Name or Loop and Loop.Name..(Loop.Loop and "  "..Loop.Loop or "")) or nil, "on")
        local Exposed = self:refreshAddress()
        self:show("Message", self.Message or Exposed and EXPOSED or self.Starting and "Starting the receiver..." or nil)
    end

    local Action, On = self:getAction()
    self:setViewButtons({
        [5] = { HasCode and "QR CODE" or "", self.CodeOn },
        [6] = { Picked and not Call and (self.Sure and "SURE?" or "DELETE") or "", self.Sure or false },
        [7] = { Picked and not Call and "EDIT" or "" },
        [8] = { Action, On },
    })

end

function NightjarDropPage:setButtons(List)

    self.Buttons = {}
    local Seen = ""
    for Index = 1, 8 do
        local Entry = List[Index] or { "" }
        self.Buttons[Index] = { Text = Entry[1], On = Entry[2] or false }
        Seen = Seen..Entry[1]..tostring(Entry[2] or false).."|"
    end
    if Seen ~= self.Seen then
        self.Seen = Seen
        self:updateScreenButtons()
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:start()

    self.Starting, self.Quitting = 0, false
    startServer()

end

-- LIVE is a page of another mod, and takes the place of this one
function NightjarDropPage:pressView(Index)

    self.Sure = false
    if Index == 1 then
        self.Views.live()
    else
        self.View = Index == 2 and "sounds" or "crowd"
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:refresh()

    if self.Edit then                   -- it stays when the server or the page goes
        self:refreshCode(false)
        self:refreshEdit()
        return
    end
    self:hideEdit()
    if self.View == "crowd" then
        self:refreshCrowd()
    else
        self:refreshCode(false)
        self:refreshSounds()
    end

end

function NightjarDropPage:refreshSounds()

    local Items = self:getItems()
    local Item, Index = self:getSelected(Items)
    local Pad = getPad()
    local First = math.max(0, math.min(#Items - ROWS, Index - 3))

    for Row = 1, ROWS do
        local Entry = Items[First + Row]
        local Look = Entry and Entry == Item and "on" or "off"
        local New = Entry and self.All and self:isNew(Entry)        -- among the new ones it says nothing
        self:show("Row"..Row, Entry and "" or nil, Look)
        self:show("Name"..Row, Entry and Entry.Name or nil, Look)
        self:show("Info"..Row, Entry and (New and "new" or Entry.Tags ~= "" and Entry.Tags or Entry.By) or nil,
            New and Look == "off" and "new" or Look)
    end

    local Reading = self.Starting or self.Queue and not self.Saved
    self:show("Quiet", not Item and (Reading and "Reading the card..." or not self.Queue and "The receiver is off"
        or self.All and "No sounds yet" or "Nothing new") or nil)
    self:show("Hint", not Item and not Reading and (#(self.Saved or NOTHING) > 0 and "Turn knob 5 for all sounds"
        or "Press CROWD to ask people for sounds") or nil)

    self:show("Title", Item and Item.Name or nil)
    self:show("By", Item and (Item.By ~= "" and "from "..Item.By..", " or "")..Item.Seconds.." s"..(Item.Loop and ", "..Item.Loop or "")
        ..(self.All and not self:isNew(Item) and ", "..Item.Night or "") or nil)
    self:show("Tags", Item and Item.Tags ~= "" and Item.Tags or nil)
    local _, _, Reason = lookAtPad()
    self:show("Pad", Item and Pad and "to "..Pad.Label.."  "..Pad.Name or nil, Reason and "off" or "on")
    local Exposed = self:refreshAddress()
    local Message = self.Load and "Loading..." or self.Message or Item and Reason or Exposed and EXPOSED or nil
    self:show("Message", Message)
    self:show("Logo", not Item and not Message and "" or nil)       -- while the right display has nothing else to show
    if self.Queue then
        self:refreshFilters()
    else
        self:hideFilters()
    end

    local Busy = self.Load ~= nil
    self:setViewButtons({
        [7] = { Item and not Busy and self:isNew(Item) and "SKIP" or "" },
        [8] = { Item and Pad and not Reason and (Busy and "LOADING" or "LOAD") or "", Busy },
    })

end

------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:onShow(Show)

    NightjarDropPage.Showing = Show
    if Show then
        self.Failed, self.Seen = false, nil
        NHLController:setEncoderMode(NI.HW.ENC_MODE_NONE)
        if NI.HW.FEATURE.PADS then
            NHLController:setPadMode(NI.HW.PAD_MODE_SOUND)      -- a borrowed page id has no pad mode of its own
        end
        self.Controller.CapacitiveList:assignParametersToCaps({})
        self:guarded(function()
            for _, Item in ipairs(self.Fixed) do
                Item[1]:setPos(Item[2], HEAD_HEIGHT + Item[3])
            end
            self.HostName = NI.UTILS.NativeOSHelpers.mdnsHostName(App) or ""
            if not self.Edit then
                self.Calls, self.Sure = readCalls(), false
                self.Ask = math.min(self.Ask, self:getAskCount())
            end
            self:poll()
            if not self.Queue and not self.Starting then
                self:start()
            end
            self:refresh()
        end)
    end
    PageMaschine.onShow(self, Show)

end

function NightjarDropPage:updateParameters(ForceUpdate)

    self:guarded(function() self:refresh() end)
    PageMaschine.updateParameters(self, false)

end

function NightjarDropPage:updateScreenButtons(ForceUpdate)

    -- not the base class: on a modifier page id it makes button 1 the pin button
    for Index = 1, 8 do
        local Button, State = self.Screen.ScreenButton[Index], self.Buttons[Index] or { Text = "", On = false }
        Button:setText(State.Text)
        Button:setVisible(State.Text ~= "")
        Button:setEnabled(State.Text ~= "")
        Button:setSelected(State.On)
    end
    self.Controller:updateScreenButtonLEDs(self.Screen.ScreenButton)

end

function NightjarDropPage:onControllerTimer()

    self.Ticks = self.Ticks + 1
    if self.Ticks % POLL_TICKS ~= 0 then
        return
    end
    self:guarded(function()
        self:poll()
        self:stepLoad()
        if self.Message then
            self.MessageSteps = self.MessageSteps - 1
            if self.MessageSteps <= 0 then
                self.Message = nil
            end
        end
        self:refresh()
    end)

end

function NightjarDropPage:onScreenButton(Index, Pressed)

    if not Pressed or (self.Buttons[Index] or { Text = "" }).Text == "" then
        return
    end
    self:guarded(function()
        if self.Edit then
            self:pressEditButton(Index)
        elseif Index <= 3 then
            self:pressView(Index)
            if Index == 1 then
                return                  -- another page shows, and the buttons are its own
            end
        elseif self.View == "crowd" then
            if Index == 5 then
                self.CodeOn = not self.CodeOn
            elseif Index == 6 then
                self:deleteCall()
            elseif Index == 7 then
                self:startEdit(self.Ask - FIRST_CALL + 1)
            elseif Index == 8 then
                self:pressAction()
            end
        elseif Index == 7 then
            send("skip", self.Selected)
        elseif Index == 8 then
            self:pressLoad()
        end
        self:refresh()
    end)

end

function NightjarDropPage:onScreenEncoder(Index, EncoderInc)

    local Side = Index <= 4 and 1 or 2
    self:guarded(function()
        local Turned = self.Turned[Side] + EncoderInc
        local Steps = Turned >= KNOB_STEP and math.floor(Turned / KNOB_STEP) or Turned <= -KNOB_STEP and math.ceil(Turned / KNOB_STEP) or 0
        self.Turned[Side] = Turned - Steps * KNOB_STEP
        if Steps ~= 0 then
            if self.Edit then
                if Side == 1 then self:moveCursor(Steps) else self:moveKey(Steps) end
            elseif Side == 1 then
                self:move(Steps)
            elseif self.View == "sounds" then
                self:moveFilter(Steps)
            elseif self.Ask == ASK_CHOP then
                self:moveLoop(Steps)
            end
            self:refresh()
        end
    end)

end

function NightjarDropPage:onWheel(Inc)

    self:guarded(function()
        if self.Edit then
            self:moveKey(Inc > 0 and 1 or -1)
        else
            self:move(Inc > 0 and 1 or -1)
        end
        self:refresh()
    end)
    return true

end

-- Pressing the 4-D encoder types the letter. Outside the keyboard it does what it does on Maschine's pages
function NightjarDropPage:onWheelButton(Pressed)

    if not self.Edit then
        return PageMaschine.onWheelButton(self, Pressed)
    end
    if Pressed then
        self:guarded(function()
            self:typeKey()
            self:refresh()
        end)
    end
    return true

end

-- And tilting it moves over the keyboard
function NightjarDropPage:onWheelDirection(Pressed, Button)

    if not self.Edit then
        return PageMaschine.onWheelDirection(self, Pressed, Button)
    end
    if Pressed then
        self:guarded(function()
            self:moveKey(Button == NI.HW.BUTTON_WHEEL_LEFT and -1 or Button == NI.HW.BUTTON_WHEEL_RIGHT and 1
                or Button == NI.HW.BUTTON_WHEEL_UP and -KEYS_IN_ROW or KEYS_IN_ROW)
            self:refresh()
        end)
    end
    return true

end
