-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Nightjar Drop: the samples that people sent wait here, and go on a pad one at a time.
--
-- server.py receives them. A script has no sockets, so the two talk through files in STATE: the server writes
-- queue.tsv, this page writes cmd-<number>. The page starts the server when the doors are opened for the first time, or
-- with the doors closed, when SAVED is pressed or a loop waits that Nightjar Receive has kept.
--
-- The 4-D encoder or a knob on the left picks a sample, one on the right a tag, a pad is picked as always by playing it, and LOAD puts the sample
-- there. A pad is never filled by its press alone: the pads can be played while the page is open.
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

local VERSION = "0.13.0"       -- as in server.py
local PORT = 3030
local CARD = "/run/media/mmcblk0p1/Native Instruments/"
local MOD = CARD.."Maschine Resources/Custom/3.7.3/Scripts/Mods/nightjar-drop/"
local SAMPLES = CARD.."Nightjar Drop"
local STATE = "/tmp/nightjar-drop/"
local START_LOG = "/tmp/nightjar-drop-start.txt"
local CALLS_FILE = SAMPLES.."/Crowd calls.txt"
local KEPT_NEWS = SAMPLES.."/Kept loops/New"      -- there while a loop of Nightjar Receive waits to be fetched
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

local ROWS = 6
local ROW_HEIGHT = 38
local CHIPS = 4                 -- tags on the right display, each above a knob
local HEAD_HEIGHT = 35          -- Maschine's row of buttons

-- What the performer can ask the crowd for, without a file of their own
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

    if not string.find(Text, "\nend\n$") then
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
    self.Tag = nil              -- only samples with this tag
    self.Turned = { 0, 0 }      -- what the knobs on the left and on the right have turned since the last step
    self.FirstTag = 0           -- the tag on the first chip, 0 for all of them
    self.Buttons = {}
    NightjarDropPads.start(STATE.."pads.tsv", sendQuietly)

    self:setupScreen()

end

------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:setupScreen()

    self.Screen = ScreenMaschine(self)
    local Left, Right = self.Screen.ScreenLeft, self.Screen.ScreenRight
    self.Fixed, self.Widgets, self.Shown = {}, {}, {}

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
    insert(Right, "Logo", "Logo", 115, 20)          -- as in the mixer, but above the address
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

-- What the list is about: the sounds that wait, or with SAVED all that are on the card
-- It is another table whenever it changes: what is worked out from the up to 500 sounds is kept until then
function NightjarDropPage:getAll()

    if not self.Queue then
        return NOTHING
    end
    return self.ShowSaved and self.Saved or not self.ShowSaved and self.Queue.Items or NOTHING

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

function NightjarDropPage:move(Steps)

    if self.Calls then
        self.Sure = false
        self.CallIndex = math.max(1, math.min(#self.Calls, self.CallIndex + Steps))
        return
    end
    local Items = self:getItems()
    local _, Index = self:getSelected(Items)
    local Item = Items[math.max(1, math.min(#Items, Index + Steps))]
    self.Selected = Item and Item.Id

end

-- The tags of the samples that wait, most used first. The guests' cloud also counts those that were loaded
function NightjarDropPage:getWaitingTags()

    local All = self:getAll()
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

function NightjarDropPage:moveTag(Steps)

    local Tags = self:getWaitingTags()
    self.Tag = Tags[math.max(0, math.min(#Tags, self:getTagIndex(Tags) + Steps))]

end

-- Where the picked tag is, 0 for all of them
function NightjarDropPage:getTagIndex(Tags)

    for Index, Tag in ipairs(Tags) do
        if Tag == self.Tag then
            return Index
        end
    end
    return 0

end

-- The strip of tags. It scrolls so that the next tag is on it before it is picked
function NightjarDropPage:refreshTags()

    local Tags, Counts = self:getWaitingTags()
    local At = self:getTagIndex(Tags)
    local First = math.max(At - CHIPS + 2, math.min(At - 1, self.FirstTag))
    First = math.max(0, math.min(#Tags - CHIPS + 1, First))
    self.FirstTag = First
    for Chip = 1, CHIPS do
        local Index = First + Chip - 1
        local Tag = Tags[Index]
        local Text = Tag and Tag.." "..Counts[Tag] or Index == 0 and #Tags > 0 and "all "..#self:getAll() or nil
        self:show("Chip"..Chip, Text, Index == At and "on" or "off")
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
    if self.ShowSaved and self.Queue and self.Queue.Saved ~= self.SavedCount then
        local List = parseQueue(readFile(STATE.."saved.tsv") or "")
        if List then
            self.Saved, self.SavedCount = List.Items, self.Queue.Saved
        end
    end
    self:followCall()
    self:followChop()
    self:followLoops()
    if self.Starting then
        self.Starting = self.Starting + 1
        if self.Queue and self.Queue.Version == VERSION then
            self.Starting = nil
            if self.Opening then            -- SAVED and kept loops need the server too, but not the doors
                send("open")
            end
        elseif self.Starting > START_STEPS then
            self.Starting = nil
            self:say("The receiver did not start")
            NightjarDropPage.trace("drop: no server: "..string.sub(readFile(START_LOG) or "no log", -600))
        end
    end
    local Known = {}
    for _, Tag in ipairs((self:getWaitingTags())) do
        Known[Tag] = true
    end
    if self.Tag and not Known[self.Tag] then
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
            self:showSaved(false)
            self.Selected = Call.Id
            self:say(Call.Takes == 1 and "1 phone made this sound" or Call.Takes.." phones made this sound")
        elseif Call and Call.Phase == "none" and not self.Cancelled then
            self:say("No phone sent anything")
        end
        self.CallOn, self.Cancelled = nil, nil
    end

end

-- A loop that has just been kept is picked, ready for LOAD
function NightjarDropPage:followLoops()

    if not self.Queue or self.ShowSaved or self.Load then
        return
    end
    for _, Item in ipairs(self.Queue.Items) do
        local Id = Item.IsLoop and tonumber(Item.Id)
        if Id and Id > (self.LastLoop or 0) then
            self.LastLoop, self.Selected, self.Tag = Id, Item.Id, nil
        end
    end

end

function NightjarDropPage:pressCall()

    local Call = self:getCall()
    if Call then
        if Call.Phase == "call" and Call.Left > 0 then
            self.Cancelled = true
            send("cancel")
        end
    elseif self.Calls then
        self.Calls, self.Sure = nil, false
    elseif self.Queue then
        self.Calls = readCalls()
        self.CallIndex = math.max(1, math.min(#self.Calls, self.CallIndex or 1))
    end

end

function NightjarDropPage:startCall()

    send("call", self.Calls[self.CallIndex])
    self.Calls, self.Sure = nil, false

end

-- Keeps the list as Calls. On an error the old one stays
function NightjarDropPage:saveCalls(Calls)

    if not writeCalls(Calls) then
        self:say("Could not save the calls on the card")
        return false
    end
    self.Calls = readCalls()
    self.CallIndex = math.max(1, math.min(#self.Calls, self.CallIndex))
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
    table.remove(Calls, self.CallIndex)
    if self:saveCalls(Calls) then
        self:say(#Calls > 0 and "Deleted" or "The built-in calls are back")
    end

end

------------------------------------------------------------------------------------------------------------------------
-- Crowd chop: the picked sound goes to the phones as 16 slices, and people send it back in their own order
------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:pressChop()

    if self.Queue.Chop then
        send("unshare")
        self:say(self.Queue.Chop.Count == 1 and "Chop ended, 1 beat came back" or "Chop ended, "..self.Queue.Chop.Count.." beats came back")
        return
    end
    local Item = self:getSelected(self:getItems())
    if not Item then
        return
    end
    if not self.Queue.Open then
        self:say("Press OPEN first, so that people can send")
    elseif (tonumber(Item.Seconds) or 0) < MIN_LOOP then
        self:say("This sound is too short to chop")
    else
        send("share", Item.Id)
        self.Sharing = SHARE_STEPS
        self:say("Getting it ready for the phones...")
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
        self.CallIndex, self.Edit = Edit.Index, nil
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

-- The page while a call is picked or on
function NightjarDropPage:refreshCall()

    local Call, Calls = self:getCall(), self.Calls
    local First = Calls and math.max(0, math.min(#Calls - ROWS, self.CallIndex - 3)) or 0
    for Row = 1, ROWS do
        local Text = Calls and not Call and Calls[First + Row]
        local Look = Text and First + Row == self.CallIndex and "on" or "off"
        self:show("Row"..Row, Text and "" or nil, Look)
        self:show("Name"..Row, Text or nil, Look)
        self:show("Info"..Row, nil)
    end
    local Joined = Call and (Call.Joined == 1 and "1 phone is in" or Call.Joined.." phones are in")
    self:show("Quiet", Call and (Call.Phase == "mix" and "Mixing the crowd" or Call.Left > 0 and "In "..Call.Left.." seconds"
        or Call.Left > -4 and "NOW!" or Call.Takes.." of "..Call.Joined.." arrived") or nil)
    self:show("Hint", Joined or nil)
    self:show("Logo", nil)
    self:show("Title", Call and Call.Text or Calls[self.CallIndex])
    self:show("By", not Call and "The phones count down 20 seconds, then record 4" or "All takes become one sound in the list")
    self:show("Tags", "Turn the music down for the moment itself")
    self:show("Pad", nil)
    self:show("Message", self.Message)
    self:refreshTags()
    if not Call then
        self:setButtons({ [2] = { "BACK", true }, [4] = { self.Sure and "SURE?" or "DELETE", self.Sure }, [5] = { "EDIT" },
                          [6] = { "NEW" }, [8] = { "GO" } })
    else
        self:setButtons({ [2] = { Call.Phase == "call" and Call.Left > 0 and "CANCEL" or "" } })
    end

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

-- Open: whether the doors open once the server is there
function NightjarDropPage:start(Open)

    self.Starting, self.Quitting, self.Opening = 0, false, Open
    startServer()

end

function NightjarDropPage:showSaved(Show)

    self.ShowSaved, self.Tag, self.Selected, self.Position = Show, nil, nil, 1
    self.Saved, self.SavedCount = nil, nil

end

function NightjarDropPage:pressSaved()

    self:showSaved(not self.ShowSaved)
    if self.ShowSaved and not self.Queue and not self.Starting then
        self:start(false)
    end
    self:poll()

end

function NightjarDropPage:pressDoors()

    if self.Starting then
        self.Opening = true
        return
    end
    if self.Queue then
        send(self.Queue.Open and "close" or "open")
    else
        self:start(true)
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarDropPage:refresh()

    if self.Edit then                   -- it stays when the server or the page goes
        self:refreshEdit()
        return
    end
    self:hideEdit()
    if not self.Queue then
        self.Calls, self.Sure = nil, false
    end
    if self.Calls or self:getCall() and not self.Load then
        self:refreshCall()
        return
    end
    local Items = self:getItems()
    local Item, Index = self:getSelected(Items)
    local Queue, Pad = self.Queue, getPad()
    local First = math.max(0, math.min(#Items - ROWS, Index - 3))

    for Row = 1, ROWS do
        local Entry = Items[First + Row]
        local Look = Entry and Entry == Item and "on" or "off"
        self:show("Row"..Row, Entry and "" or nil, Look)
        self:show("Name"..Row, Entry and Entry.Name or nil, Look)
        self:show("Info"..Row, Entry and (Entry.Tags ~= "" and Entry.Tags or Entry.By) or nil, Look)
    end

    local Open = Queue and Queue.Open
    self:show("Quiet", not Item and (self.ShowSaved and (self.Saved and "Nothing saved yet" or "Reading the card...") or self.Starting and (self.Opening and "Opening the doors..." or "Fetching the loop...") or Open and "Waiting for sounds" or "The doors are closed") or nil)
    self:show("Hint", not Item and (self.ShowSaved and "Every sound that people send is kept here" or Open and "They show up here as people send them" or "Press OPEN to let people send sounds") or nil)

    self:show("Title", Item and Item.Name or nil)
    self:show("By", Item and (Item.By ~= "" and "from "..Item.By..", " or "")..Item.Seconds.." s"..(Item.Loop and ", "..Item.Loop or "")..(self.ShowSaved and ", "..Item.Night or "") or nil)
    self:show("Tags", Item and Item.Tags ~= "" and Item.Tags or nil)
    local _, _, Reason = lookAtPad()
    self:show("Pad", Item and Pad and "to "..Pad.Label.."  "..Pad.Name or nil, Reason and "off" or "on")
    local Exposed = Queue and Queue.Open and isMcpOn()
    local Message = self.Load and "Loading..." or self.Message or Item and Reason
        or Exposed and "MCP Server is on: guests can control this device" or nil
    self:show("Message", Message)
    self:show("Logo", not Item and not Message and "" or nil)       -- while the right display has nothing else to show

    self:refreshTags()
    local Address = self.HostName ~= "" and self.HostName or Queue and Queue.Address or ""
    local Number = Queue and Queue.Address ~= "" and Queue.Address ~= Address and "  or  "..Queue.Address..":"..PORT or ""
    self:show("Address", Open and Address..":"..PORT..Number or nil, Exposed and "bad" or "good")

    local Busy = self.Load ~= nil
    self:setButtons({
        { self.Starting and self.Opening and "OPENING" or Open and "CLOSE" or "OPEN", Open },
        { Queue and not Busy and "CALL" or "" },
        { not Busy and "SAVED" or "", self.ShowSaved },
        { Busy and "" or Queue and Queue.Chop and "END CHOP" or self.Sharing and "WAIT" or Queue and Item and "CHOP" or "", Queue and Queue.Chop ~= nil },
        { self.Tag and "ALL TAGS" or "" },
        [6] = { Item and not Busy and not self.ShowSaved and "SKIP" or "" },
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
            self:poll()
            if not self.Queue and not self.Starting and readFile(KEPT_NEWS) then
                self:start(false)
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
        elseif self.Calls and Index == 4 then
            self:deleteCall()
        elseif self.Calls and (Index == 5 or Index == 6) then
            self:startEdit(Index == 5 and self.CallIndex or #self.Calls + 1)
        elseif Index == 1 then
            self:pressDoors()
        elseif Index == 2 then
            self:pressCall()
        elseif Index == 3 then
            self:pressSaved()
        elseif Index == 4 then
            if not self.Sharing then
                self:pressChop()
            end
        elseif Index == 8 and self.Calls then
            self:startCall()
        elseif Index == 5 then
            self.Tag = nil
        elseif Index == 6 then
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
            else
                self:moveTag(Steps)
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
