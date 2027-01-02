-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Network mixer: every Nightjar Send and Receive of the project on one page, eight at a time. It is the view LIVE of the
-- Nightjar page. SOUNDS and CROWD are the page of Nightjar Drop, a mod of its own that may not be there.
--
-- Per plug-in a strip: a bar in the colour of its sound, arrows that run while audio flows, a fader for the plug-in's
-- level, a meter, and the level in dB. A Receive has a lamp with its status, and its meter is what Maschine measures at the
-- sound's output. A Send's meter is what goes out, and a word says who hears it: LIVE, ONLY YOU or MUTED. A sound or group
-- that is muted mutes its Sends too, on any page: watch() sees to that, and SendBoard.lua tells them. The
-- encoder turns the level, and the arrow buttons turn the pages. With SHIFT, the button above switches it on and off.
-- Maschine's PLUG-IN button, with a hand on the encoder or just after, opens the plug-in's front panel.
-- Without, buttons 1 to 3 are the views, and the others switch Maschine's Link, switch all Sends, record stems, and catch
-- a loop with every Receive, which Nightjar Drop then lists. The last one puts the focused group into Live: a Send on every
-- sound (SendGroup.lua), then a track in Live for each. Once those Sends are all off, it takes them away.
-- Out to the network is the sun of Nightjar's logo, in from it the blue. design.py draws it all and writes style.txt.
--
-- A plug-in can be removed at any moment, and a script that uses an object that is gone can take Maschine down. So
-- the page keeps only where a plug-in is (group, sound, slot) and looks it up again each time.
------------------------------------------------------------------------------------------------------------------------

require "Scripts/Shared/Pages/PageMaschine"
require "Scripts/Shared/Components/ScreenMaschine"
require "Scripts/Shared/Helpers/LedHelper"
require "Scripts/Shared/Helpers/MaschineHelper"
require "Scripts/Mods/nightjar-mixer/SendBoard"
require "Scripts/Mods/nightjar-mixer/SendGroup"
require "Scripts/Mods/nightjar-mixer/SoundColors"

local class = require 'Scripts/Shared/Helpers/classy'
NightjarMixerPage = class( 'NightjarMixerPage', PageMaschine )

NightjarMixerPage.trace = function() end    -- the loader's log, set by mod.lua
NightjarMixerPage.Showing = false
NightjarMixerPage.Views = {}     -- how to open each view, set by mod.lua
NightjarMixerPage.openPanel = function() return false end    -- opens the focused plug-in's panel if it has one, set by mod.lua

local COLUMNS = 8
local POLL_TICKS = 5            -- the controller timer runs at 50 ticks a second
local METER_TICKS = 3
local METER_FALL = 3            -- the segments that a Send's meter falls by at most, each time
local MUTE_TICKS, NAME_TICKS, SEARCH_TICKS = 3, 25, 10     -- on any page: looks at mutes, at the channels' names, at one group
local FLOW_TICKS = 6
local COLOR_TICKS = 50
local ASK_TICKS = 20 * 50       -- each Send tells Live every two seconds, and on Wi-Fi some of it gets lost
local SWITCHES_PER_STEP = 4     -- of all Sends, ten times a second: a script that runs too long restarts Maschine
local KEEP_STEPS, KEEP_AGAIN = 30, 6   -- in polls: how long caught loops are asked to be kept, and how often
local ACTION_TICKS = 15        -- the buttons that ask every plug-in
local PULSE_TICKS = 50          -- a lamp that waits is lit for half of this
local HAND_TICKS = 2 * 50       -- how long PLUG-IN still means the strip whose encoder was let go
local JUMP_TICKS, JUMP_STEPS = 2, 25    -- how often the focus is moved a step towards a plug-in, and how many times at most

local ATTR_LOOK = NI.UTILS.Symbol("look")
local ATTR_FRAME = NI.UTILS.Symbol("frame")
local FADER_FRAMES, METER_SEGMENTS, METER_RANGE = 64, 30, 60    -- as in design.py; the range is in dB

local HEAD_HEIGHT = 35          -- Maschine's row of buttons
local COLUMN_WIDTH = 120
-- The parts of a strip in drawing order: style, and position from the top left of the column
local PARTS = {
    { "Plate", 3, 4 }, { "Bar", 7, 6 }, { "Name", 9, 6 }, { "NameTop", 9, 6, "NameLine" },
    { "NameBottom", 9, 20, "NameLine" }, { "Where", 10, 35 }, { "Flow", 67, 35 }, { "Fader", 11, 54 },
    { "MeterLeft", 64, 54, "Meter" }, { "MeterRight", 86, 54, "Meter" }, { "Lamp", 8, 177 }, { "Status", 32, 177 },
    { "Band", 8, 177 }, { "Word", 8, 177 },
    { "Value", 10, 202 },
}
local NAME_PARTS = { "Name", "NameTop", "NameBottom" }      -- a name has one line, or a top and a bottom one

-- How wide a name's letters are, in hundredths of the font's size, and how many fit in a line. A script can't measure
-- text, so these are the widths of a similar font, and the limits are set by a screenshot of the device.
local WIDTHS = { [" "] = 28, ["."] = 28, [","] = 28, [":"] = 28, ["'"] = 19, ["-"] = 33, ["_"] = 56, ["("] = 33, [")"] = 33,
                 ["["] = 28, ["]"] = 28, ["/"] = 28, f = 28, i = 22, j = 22, l = 22, r = 33, t = 28, m = 83, w = 72,
                 I = 28, J = 50, M = 83, W = 94 }
local ONE_LINE, HALF_LINE = 730, 790        -- at the sizes that design.py gives Name and NameLine

-- Status to the lamp's frame: 1 waits and pulses, 2 is good, 3 a warning, 4 gaps, 5 a fault. Others are off.
local LAMPS = { Waiting = 1, Searching = 1, Connecting = 1, Sending = 2, Receiving = 2, ["Tempo differs"] = 3,
                Gaps = 4, ["In use"] = 5 }
-- What a Send's word says and its colour, by status. With any other status nobody listens
local WORDS = { Sending = { "LIVE", 0 }, ["Tempo differs"] = { "TEMPO DIFFERS", 3 } }
local ONLY_YOU, MUTED = { "ONLY YOU", 1 }, { "MUTED", 2 }
local RECEIVE_PARTS, SEND_PARTS = { Lamp = true, Status = true }, { Band = true, Word = true }
local FLOWS = { Sending = true, Receiving = true, Gaps = true }

-- By the plug-in's name without anything but letters: its label, and where its parameters are, {page, index} from 0
local KINDS = {
    nightjarsend = { Label = "SEND", Look = "send", Enable = {0, 0}, Level = {0, 1}, Status = {0, 2},
                     Name = {0, 4}, Sound = {1, 3}, Record = {1, 0}, Stems = {1, 1}, Length = {1, 2} },
    nightjarreceive = { Label = "RECEIVE", Look = "receive", Enable = {0, 0}, Level = {0, 1}, Status = {0, 5},
                        Catch = {2, 0}, Loop = {2, 3}, Keep = {2, 4}, Kept = {2, 5} },
}

------------------------------------------------------------------------------------------------------------------------
-- Finding the plug-ins
------------------------------------------------------------------------------------------------------------------------

-- The kind of Nightjar plug-in in a slot and its module, or nil
local function getNightjar(Slot)

    local Module = Slot and Slot:getModule()
    local Info = Module and Module:getInfo()
    if not Info or Info:getId() ~= NI.DATA.ModuleInfo.ID_PLUGINHOST then
        return nil
    end
    local Name = NI.DATA.SlotAlgorithms.getDisplayName(Slot) or ""
    local Kind = KINDS[(string.gsub(string.lower(Name), "[^%l]", ""))]
    return Kind, Kind and Module

end

-- The sound, the group or the song at a place. Without Sound it is the group, without Group the song.
local function getObject(Place)

    local Song = NI.DATA.StateHelper.getFocusSong(App)
    if not Song or not Place.Group then
        return Song
    end
    local Groups = Song:getGroups()
    local Group = Groups and Place.Group < Groups:size() and Groups:at(Place.Group) or nil
    if not Group or not Place.Sound then
        return Group
    end
    local Sounds = Group:getSounds()
    return Sounds and Place.Sound < Sounds:size() and Sounds:at(Place.Sound) or nil

end

local function getSlots(Object)

    local Chain = Object and Object:getChain()
    return Chain and Chain:getSlots()

end

-- Kind, module and object at a place, or nil when there is no Nightjar plug-in any more
local function lookUp(Place)

    local Object = Place and getObject(Place)
    local Slots = getSlots(Object)
    if not Slots or Place.Slot >= Slots:size() then
        return nil
    end
    local Kind, Module = getNightjar(Slots:at(Place.Slot))
    return Kind, Module, Object

end

local function getParam(Kind, Module, Name)

    local At = Kind[Name]
    if At[1] >= Module:getNumPages(0) then
        return nil
    end
    return Module:getParameter(0, At[1], At[2])

end

local function getText(Param)

    return Param and NI.GUI.ParameterWidgetHelper.getValueString(Param, false) or ""

end

local function isOn(Param)

    return Param and (MaschineHelper.getModulatedValueNormalized(Param) or 0) >= 0.5 or false

end

-- The name of a Send's channel
local function getChannel(Kind, Module)

    local Sound = getText(getParam(Kind, Module, "Sound"))      -- a Send before 0.6.0 has none
    return Sound ~= "" and Sound ~= "Off" and Sound or getText(getParam(Kind, Module, "Name"))

end

local function isMuted(Place)

    for _, At in ipairs({ { Group = Place.Group }, Place }) do
        local Object = At.Group and getObject(At)
        if Object and Object:getMuteParameter():getValue() then
            return true
        end
    end
    return false

end

-- Where a plug-in is, its name and its colour: "A1 : 3", "Kick", 5. The colour is an index of Maschine's palette, 0 is white
local function getWhere(Place, Object)

    if not Place.Group then
        return "MASTER", "Master", 0
    end
    local Label = NI.DATA.Group.getLabel(Place.Group)
    if Place.Sound then
        Label = Label.." : "..(Place.Sound + 1)
    end
    return Label, Object:getDisplayName() or "", (Object:getColorParameter():getValue() or -1) + 1

end

local function getWidth(Text)

    local Width = 0
    for Letter in string.gmatch(Text, "[%z\1-\127\194-\244][\128-\191]*") do     -- UTF-8
        Width = Width + (WIDTHS[Letter] or string.find(Letter, "^%u") and 70 or 56)
    end
    return Width

end

-- A name in two lines when it is too long for one: "Drums[98] ANT 1 Slice 1" is "Drums[98] ANT 1" and "Slice 1".
-- It breaks at the last space that fits, or inside a word that is too long. Maschine cuts what still doesn't fit.
local function splitName(Name)

    if getWidth(Name) <= ONE_LINE then
        return Name
    end
    local Space, Letter = nil, 1
    for Position in string.gmatch(Name, "()[%z\1-\127\194-\244]") do
        if Position > 1 and getWidth(string.sub(Name, 1, Position - 1)) > HALF_LINE then
            break
        end
        Letter = Position
        if Position > 1 and string.sub(Name, Position, Position) == " " then
            Space = Position
        end
    end
    if Space then
        return string.sub(Name, 1, Space - 1), string.sub(Name, Space + 1)
    end
    return string.sub(Name, 1, Letter - 1), string.sub(Name, Letter)

end

local function toMeterFrame(Decibels)

    return math.floor(math.max(0, math.min(1, 1 + Decibels / METER_RANGE)) * METER_SEGMENTS + 0.5)

end

-- The meter's frame for one channel of a sound, a group or the song
local function getMeterFrame(Object, Channel)

    local Level = Object:getLevel(Channel)
    if type(Level) ~= "number" or not (Level > 0) then
        return 0
    end
    return toMeterFrame(20 * math.log(Level) / math.log(10))

end

------------------------------------------------------------------------------------------------------------------------
-- The page
------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:__init(Controller)

    PageMaschine.__init(self, "NightjarMixerPage", Controller)

    self.PageLEDs = {}
    self.Places = {}        -- what the last complete search found
    self.First = 0          -- the page of eight that shows, from 0
    self.Ticks = 0
    self.ShownAt = 0
    self.AskUntil = nil     -- the tick until which Live is asked for tracks, and the group they are for
    self.AskGroup = nil
    self.ToLive = nil       -- the group whose Sends are being added, for the tracks to follow
    self.Keeping = nil      -- loops were caught and are to be kept, for so many polls
    self.Switching = nil    -- all Sends go on or off: {On, Places, At}
    self.Buttons = {}       -- what the eight buttons show: {Text, On}
    self.Hand = nil         -- the encoder that was touched or turned last: {Column, Held, Until}
    self.Jump = nil         -- the plug-in whose panel is about to open: {Place, Label, Steps}

    self:setupScreen()

    self.ParameterHandler.PrevNextPageFunc = function(Inc)
        self.First = self.First + Inc
        self.Hand = self.Hand and self.Hand.Held and self.Hand or nil     -- other strips now
        self:guarded(function() self:refresh() end)
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:setupScreen()

    local function insert(Screen, Name, Style)
        local Label = NI.GUI.insertLabel(Screen, "NightjarMixer"..Name)
        Label:style("", "NightjarMixer"..Style)
        Label:setNoAlign(true)
        return Label
    end

    self.Screen = ScreenMaschine(self)
    local Screens = { self.Screen.ScreenLeft, self.Screen.ScreenRight }
    self.Fixed, self.Strips = {}, {}

    for Side, Screen in ipairs(Screens) do
        self.Screen:addScreenButtonBar(Screen, {"", "", "", ""}, "HeadButton")
        local Name = Side == 1 and "SkyLeft" or "SkyRight"
        self.Fixed[#self.Fixed + 1] = { insert(Screen, Name, "Sky"), 0, 0 }
    end

    -- The logo fills the right display while no plug-in needs it, and the words the left one
    self.Logo = insert(Screens[2], "Logo", "Logo")
    self.Quiet = insert(Screens[1], "Quiet", "Quiet")
    self.Hint = insert(Screens[1], "Hint", "Hint")
    self.Fixed[#self.Fixed + 1] = { self.Logo, 115, 44 }
    self.Fixed[#self.Fixed + 1] = { self.Quiet, 20, 82 }
    self.Fixed[#self.Fixed + 1] = { self.Hint, 20, 114 }

    for Column = 1, COLUMNS do
        local Strip = { Shown = {} }
        for _, Part in ipairs(PARTS) do
            local Label = insert(Screens[Column <= 4 and 1 or 2], Part[1]..Column, Part[4] or Part[1])
            Strip[Part[1]] = Label
            self.Fixed[#self.Fixed + 1] = { Label, (Column - 1) % 4 * COLUMN_WIDTH + Part[2], Part[3] }
        end
        for _, Part in ipairs(NAME_PARTS) do
            NI.GUI.enableCropModeForLabel(Strip[Part])
        end
        self.Strips[Column] = Strip
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The channel and the colour of each Send that is on, and its place when Live is asked for a track. The master has no colour
function NightjarMixerPage:getColors()

    local Channels = {}
    for _, Place in ipairs(self.Places) do
        local Kind, Module, Object = lookUp(Place)
        if Kind and Kind.Name and Place.Group and isOn(getParam(Kind, Module, "Enable")) then
            local Channel = getChannel(Kind, Module)
            local _, _, Color = getWhere(Place, Object)
            local Asked = self.AskUntil and Place.Group == self.AskGroup
            Channels[#Channels + 1] = { Channel, Color, Asked and (Place.Sound and Place.Sound + 1 or 0) or nil }
        end
    end
    return Channels

end

------------------------------------------------------------------------------------------------------------------------

-- The buttons that are not about one strip
------------------------------------------------------------------------------------------------------------------------

-- Calls Function(Kind, Module, Place) for each Send, until it returns something
function NightjarMixerPage:eachSend(Function)

    for _, Place in ipairs(self.Places) do
        local Kind, Module = lookUp(Place)
        if Kind and Kind.Name then
            local Result = Function(Kind, Module, Place)
            if Result ~= nil then
                return Result
            end
        end
    end

end

-- Whether any Send is on, or nil without a Send
function NightjarMixerPage:isAnySendOn()

    local Any = nil
    self:eachSend(function(Kind, Module)
        Any = Any or isOn(getParam(Kind, Module, "Enable"))
        return Any or nil
    end)
    return Any

end

local BAD_STEMS = { ["No card"] = "NO CARD", ["Can't write"] = "CAN'T WRITE", ["Card full"] = "CARD FULL" }

-- The text of the record button and whether it is lit. All Sends record together, so any of them knows
function NightjarMixerPage:getStemsButton()

    local Stems, Length = nil, ""
    self:eachSend(function(Kind, Module)
        if getParam(Kind, Module, "Record") then        -- a Send before 0.6.0 has none
            Stems, Length = getText(getParam(Kind, Module, "Stems")), getText(getParam(Kind, Module, "Length"))
            return true
        end
    end)
    if not Stems then
        return "", false
    elseif Stems == "Recording" then
        return "STOP "..Length, true
    end
    return Stems == "Saving" and "SAVING" or BAD_STEMS[Stems] or "REC STEMS", false

end

-- What the last button does for the focused group: "add" Sends and then tracks, only the "tracks", or "remove" the Sends.
-- Sends that were put there by hand are taken as a choice: then the other sounds get none
function NightjarMixerPage:getGroupAction()

    local Group, Lacking, Added = NightjarSendGroup.look()
    if not Group then
        return nil
    end
    local On = self:eachSend(function(Kind, Module, Place)
        return Place.Group == Group and isOn(getParam(Kind, Module, "Enable")) or nil
    end)
    if #Lacking > 0 and (#Added > 0 or not On) then
        return "add", Group
    end
    return On and "tracks" or #Added > 0 and "remove" or nil, Group

end

function NightjarMixerPage:getGroupButton()

    if self.AskUntil then
        return "ASKING "..math.max(0, math.ceil((self.AskUntil - self.Ticks) / 50)), true
    end
    local Text, Lit = NightjarSendGroup.getButton()
    if Text then
        return Text, Lit
    end
    local Action, Group = self:getGroupAction()
    local Label = Action and NI.DATA.Group.getLabel(Group)
    return Action == "remove" and "REMOVE "..Label or Action and Label.." TO LIVE" or "", false

end

function NightjarMixerPage:pressGroup()

    if self.AskUntil then
        self:stopAsking()
        return
    end
    self.ToLive = nil
    if NightjarSendGroup.Run then
        NightjarSendGroup.press()       -- stops it
        return
    end
    local Action, Group = self:getGroupAction()
    if Action == "tracks" then
        self:pressTracks(Group)
    elseif Action then
        NightjarSendGroup.press()
        self.ToLive = Action == "add" and NightjarSendGroup.Run and { Group = Group } or nil
    end

end

-- After the Sends come the tracks, once a whole search has found the new Sends
function NightjarMixerPage:followGroup(Searched)

    local ToLive = self.ToLive
    if not ToLive or NightjarSendGroup.Run then
        return
    end
    if not string.find(NightjarSendGroup.Message or "", "^DONE") and not ToLive.Search
        or NI.DATA.StateHelper.getFocusGroupIndex(App) ~= ToLive.Group then
        self.ToLive = nil               -- it was stopped, or did not work
    elseif not ToLive.Search then
        ToLive.Search, self.SearchGroup = true, nil
    elseif Searched then
        self.ToLive = nil
        self:pressTracks(ToLive.Group)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- When it went off by itself, Maschine may still have the old value and a turn to it would be none
local function switchOn(Param)

    if isOn(Param) then
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, -200, true, true)
    end
    NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, 200, true, true)

end

-- Calls Function(Kind, Module, Place) for each Receive that is on and can catch
function NightjarMixerPage:eachReceive(Function)

    for _, Place in ipairs(self.Places) do
        local Kind, Module = lookUp(Place)
        if Kind and Kind.Catch and isOn(getParam(Kind, Module, "Enable")) and getParam(Kind, Module, "Catch") then
            Function(Kind, Module, Place)
        end
    end

end

-- The text of the button that catches, whether it is lit, and whether a loop can be caught
function NightjarMixerPage:getCatchButton()

    local Caught, Ready, Filling, Kept = false, false, false, {}
    self:eachReceive(function(Kind, Module)
        local Loop = getText(getParam(Kind, Module, "Loop"))
        Caught = Caught or getText(getParam(Kind, Module, "Catch")) == "On"
        Ready, Filling = Ready or Loop == "Ready", Filling or Loop == "Filling"
        Kept[getText(getParam(Kind, Module, "Kept"))] = true
    end)
    if Caught then
        for State, Text in pairs(BAD_STEMS) do
            if Kept[State] then
                return Text, true, false
            end
        end
        -- a Receive that a project saved before 0.9.0 has no Keep until it is removed and added again
        return Kept.Saving and "SAVING" or Kept.Saved and "CAUGHT" or Kept["--"] and "CATCH" or "NOT SAVED", true, false
    end
    return Ready and "CATCH" or Filling and "LISTENING" or "", false, Ready

end

-- All Receives that are on catch at the same moment, or go back to the live audio
function NightjarMixerPage:pressCatch()

    local _, Caught, Ready = self:getCatchButton()
    if not Caught and not Ready then
        return
    end
    self:eachReceive(function(Kind, Module)
        local Param = getParam(Kind, Module, "Catch")
        if Caught and getText(Param) == "On" then
            NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, -200, true, true)
        elseif not Caught and getText(getParam(Kind, Module, "Loop")) == "Ready" then
            switchOn(Param)
        end
    end)
    self.Keeping = not Caught and KEEP_STEPS or nil
    NightjarMixerPage.trace("mixer "..(Caught and "goes back to live" or "catches"))

end

-- Keeps what was caught. Receive ignores Keep for half a second after it let go of a loop, so it is asked again until it
-- saves. A Receive from before Keep only plays its loop.
function NightjarMixerPage:keepLoops()

    if not self.Keeping then
        return
    end
    self.Keeping = self.Keeping > 1 and self.Keeping - 1 or nil
    if (self.Keeping or 0) % KEEP_AGAIN ~= KEEP_AGAIN - 1 then
        return
    end
    self:eachReceive(function(Kind, Module)
        local Keep = getParam(Kind, Module, "Keep")
        if getText(getParam(Kind, Module, "Catch")) == "On" and getText(Keep) == "Off"
            and not BAD_STEMS[getText(getParam(Kind, Module, "Kept"))] then
            switchOn(Keep)
        end
    end)

end

-- Maschine's own switch for Ableton Link, the one in its settings, or nil where there is none
local function getLink()

    return NI.APP.isStandalone() and App:getWorkspace():getLinkEnabledParameter() or nil

end

function NightjarMixerPage:pressLink()

    local Link = getLink()
    if Link then
        NI.DATA.ParameterAccess.setBoolParameter(App, Link, not Link:getValue())
        NightjarMixerPage.trace("mixer switched Link, now "..tostring(Link:getValue()))
    end

end

function NightjarMixerPage:pressAllSends()

    local Any = self:isAnySendOn()
    if Any == nil or self.Switching then
        return
    end
    local Places = {}
    self:eachSend(function(_, _, Place) Places[#Places + 1] = Place end)
    self.Switching = { On = not Any, Places = Places, At = 1 }
    NightjarMixerPage.trace("mixer switches "..#Places.." Sends "..(Any and "off" or "on"))

end

-- A few of all Sends at a time. One that was taken out meanwhile is passed over
function NightjarMixerPage:switchSends()

    local Run = self.Switching
    for _ = 1, Run and SWITCHES_PER_STEP or 0 do
        local Kind, Module = lookUp(Run.Places[Run.At])
        local Param = Kind and Kind.Name and getParam(Kind, Module, "Enable")
        if Param and isOn(Param) ~= Run.On then
            NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, Run.On and 200 or -200, true, true)
        end
        Run.At = Run.At + 1
        if Run.At > #Run.Places then
            self.Switching = nil
            return
        end
    end

end

function NightjarMixerPage:pressStems()

    self:eachSend(function(Kind, Module)
        local Param = getParam(Kind, Module, "Record")
        if Param then
            local Recording = getText(getParam(Kind, Module, "Stems")) == "Recording"
            -- When the take was ended elsewhere, Maschine still has the old value and a turn to it would be none
            if isOn(Param) ~= Recording then
                NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, Recording and 200 or -200, true, true)
            end
            NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, Recording and -200 or 200, true, true)
            NightjarMixerPage.trace("mixer "..(Recording and "ends" or "starts").." the stems: "..getText(Param))
            return true
        end
    end)

end

-- Asks Live for the tracks of a group
function NightjarMixerPage:pressTracks(Group)

    self.AskUntil, self.AskGroup = self.Ticks + ASK_TICKS, Group
    NightjarSoundColors.update(self:getColors(), true)
    NightjarMixerPage.trace("mixer asks Live for the tracks of "..NI.DATA.Group.getLabel(Group))

end

-- The file must not go on asking: Live would make the tracks another time when it starts again
function NightjarMixerPage:stopAsking()

    if self.AskUntil then
        self.AskUntil, self.AskGroup = nil, nil
        NightjarSoundColors.update(self:getColors(), true)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Changes a widget only when what it shows changes
local function show(Strip, Part, What, Value)

    local Key = Part..What
    if Strip.Shown[Key] == Value then
        return
    end
    Strip.Shown[Key] = Value
    local Label = Strip[Part]
    if What == "Text" then
        Label:setText(Value)
    elseif What == "Visible" then
        Label:setVisible(Value)
    elseif What == "Color" then
        Label:setPaletteColorIndex(Value)
    elseif What == "Look" then
        Label:setAttribute(ATTR_LOOK, Value)
    else
        Label:setAttribute(ATTR_FRAME, "f"..Value)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Runs Function unless an earlier call failed: an error must not repeat on every timer tick
function NightjarMixerPage:guarded(Function)

    if self.Failed then
        return
    end
    local Ok, Error = pcall(Function)
    if not Ok then
        self.Failed = true
        NightjarMixerPage.trace("mixer stopped: "..tostring(Error))
    end

end

------------------------------------------------------------------------------------------------------------------------

-- One step of the search: the song, or one group with its sounds. A project can have hundreds of sounds, and a
-- script that runs too long restarts Maschine.
function NightjarMixerPage:search()

    local Next = self.SearchGroup       -- nil: start with the song
    local Found = Next and self.Found or {}

    local function add(Place)
        local Slots = getSlots(getObject(Place))
        for Index = 0, (Slots and Slots:size() or 0) - 1 do
            local Kind = getNightjar(Slots:at(Index))
            if Kind then
                Found[#Found + 1] = { Group = Place.Group, Sound = Place.Sound, Slot = Index, Send = Kind.Name ~= nil }
            end
        end
    end

    local Song = NI.DATA.StateHelper.getFocusSong(App)
    local Groups = Song and Song:getGroups()
    local NumGroups = Groups and Groups:size() or 0

    if not Next then
        self.Found = Found
        add({})
        self.SearchGroup = 0
    elseif Next < NumGroups then
        add({ Group = Next })
        local Sounds = Groups:at(Next):getSounds()
        for Index = 0, (Sounds and Sounds:size() or 0) - 1 do
            add({ Group = Next, Sound = Index })
        end
        self.SearchGroup = Next + 1
    end

    if self.SearchGroup >= NumGroups then
        self.Places = Found
        self.SearchGroup = nil
        return true
    end
    return false

end

------------------------------------------------------------------------------------------------------------------------

-- What was found and what each plug-in answers, for the log. Only when the list changed.
function NightjarMixerPage:logPlaces()

    local Lines = {}
    for _, Place in ipairs(self.Places) do
        local Kind, Module, Object = lookUp(Place)
        if Kind then
            local Params = {}
            for _, Name in ipairs({ "Enable", "Level", "Status" }) do
                local Param = getParam(Kind, Module, Name)
                Params[#Params + 1] = Param and NI.GUI.ParameterWidgetHelper.getParameterName(Param).."="..getText(Param)
                    or Name.." missing"
            end
            local Where, Name = getWhere(Place, Object)
            Lines[#Lines + 1] = "  "..Kind.Label.." on "..Where.." "..Name..", slot "..Place.Slot..": "
                ..table.concat(Params, ", ")
        end
    end
    local Key = {}
    for _, Place in ipairs(self.Places) do
        Key[#Key + 1] = tostring(Place.Group).."/"..tostring(Place.Sound).."/"..Place.Slot
    end
    Key = table.concat(Key, " ")
    if Key ~= self.LoggedPlaces then
        self.LoggedPlaces = Key
        NightjarMixerPage.trace("mixer found "..#self.Places.." Nightjar plug-ins")
        for _, Line in ipairs(Lines) do NightjarMixerPage.trace(Line) end
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:getPlace(Column)

    return self.Places[self.First * COLUMNS + Column]

end

------------------------------------------------------------------------------------------------------------------------

-- The buttons without SHIFT. While Sends are added there is only the one to stop it
function NightjarMixerPage:getActions()

    local Actions = {}
    for Index = 1, COLUMNS do
        Actions[Index] = { Text = "", On = false }
    end
    local function set(Index, Text, On)
        Actions[Index] = { Text = Text, On = On or false }
    end
    set(1, "LIVE", true)
    set(8, self:getGroupButton())
    if not NightjarSendGroup.Run then
        set(2, self.Views.sounds and "SOUNDS" or "")
        set(3, self.Views.crowd and "CROWD" or "")
        local Link = getLink()
        set(4, Link and "LINK" or "", Link and Link:getValue())
        local Any = self:isAnySendOn()
        set(5, Any == nil and "" or Any and "ALL OFF" or "ALL ON")
        set(6, self:getStemsButton())
        set(7, self:getCatchButton())
    end
    return Actions

end

function NightjarMixerPage:pressAction(Index)

    if self.Actions and self.Actions[Index].Text == "" then
        return
    end
    self.Actions = nil                  -- show at once what came of it
    if Index == 8 then
        self:pressGroup()
    elseif NightjarSendGroup.Run then
        return
    elseif Index == 2 then
        self.Views.sounds()
    elseif Index == 3 then
        self.Views.crowd()
    elseif Index == 4 then
        self:pressLink()
    elseif Index == 5 then
        self:pressAllSends()
    elseif Index == 6 then
        self:pressStems()
    elseif Index == 7 then
        self:pressCatch()
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Reads the eight plug-ins of this page and draws what changed
function NightjarMixerPage:refresh()

    local Handler = self.ParameterHandler
    local NumPages = math.max(1, math.ceil(#self.Places / COLUMNS))
    self.First = math.max(0, math.min(NumPages - 1, self.First))
    Handler.NumPages, Handler.PageIndex = NumPages, self.First + 1

    local Buttons, Seen = {}, NumPages.." "..self.First
    for Column, Strip in ipairs(self.Strips) do
        local Place = self:getPlace(Column)
        local Kind, Module, Object = lookUp(Place)
        local On = Kind and isOn(getParam(Kind, Module, "Enable")) or false
        for _, Part in ipairs(PARTS) do
            if not string.find(Part[1], "^Name") then
                local Other = Kind and (Kind.Name and RECEIVE_PARTS or SEND_PARTS)
                show(Strip, Part[1], "Visible", Kind ~= nil and not Other[Part[1]])
            end
        end
        local Where, Name, Color, Rest
        if Kind then
            Where, Name, Color = getWhere(Place, Object)
            if Name ~= Strip.FullName then
                Strip.FullName, Strip.Lines = Name, { splitName(Name) }
            end
            Name, Rest = Strip.Lines[1], Strip.Lines[2]
        end
        show(Strip, "Name", "Visible", Kind ~= nil and not Rest)
        show(Strip, "NameTop", "Visible", Rest ~= nil)
        show(Strip, "NameBottom", "Visible", Rest ~= nil)
        if Kind then
            local Level, Status = getParam(Kind, Module, "Level"), getText(getParam(Kind, Module, "Status"))
            local Look = On and Kind.Look or "off"
            Strip.State, Strip.Flowing = Status, On and FLOWS[Status] or false
            Strip.Channel = Kind.Name and On and getChannel(Kind, Module) or nil
            local Word = Kind.Name and (On and WORDS[Status] or ONLY_YOU)
            -- A Send from before mutes were passed on goes on sending, and no levels come from it
            if Word and isMuted(Place) and not (Word ~= ONLY_YOU and self:isOld(Strip.Channel)) then
                Word, Strip.Flowing = MUTED, false
            end
            if Word then
                show(Strip, "Word", "Text", Word[1])
                show(Strip, "Band", "Frame", Word[2])
            end
            show(Strip, "Plate", "Look", Kind.Look)
            show(Strip, "Flow", "Look", Kind.Look)
            for _, Part in ipairs({ "Fader", "Value" }) do
                show(Strip, Part, "Look", Look)
            end
            -- A Send's meter has its colour only while someone gets it
            for _, Part in ipairs({ "MeterLeft", "MeterRight" }) do
                show(Strip, Part, "Look", Word and not WORDS[Status] and "off" or Look)
            end
            show(Strip, Rest and "NameTop" or "Name", "Text", Name)
            show(Strip, "NameBottom", "Text", Rest or "")
            show(Strip, "Bar", "Color", Color)
            show(Strip, "Where", "Text", Where)
            show(Strip, "Status", "Text", Status)
            show(Strip, "Value", "Text", getText(Level))
            local Value = Level and MaschineHelper.getModulatedValueNormalized(Level) or 0
            show(Strip, "Fader", "Frame", math.floor(math.max(0, math.min(1, Value)) * (FADER_FRAMES - 1) + 0.5))
        end
        Buttons[Column] = { Text = Kind and Kind.Label or "", On = On }
    end
    -- The strips' own switches are there with SHIFT, and the strips stay as they are
    if not self.Controller:getShiftPressed() then
        if not self.Actions or self.Ticks >= self.ActionsAt then
            self.Actions, self.ActionsAt = self:getActions(), self.Ticks + ACTION_TICKS
        end
        Buttons = self.Actions
    end
    for _, Button in ipairs(Buttons) do
        Seen = Seen.."|"..Button.Text..tostring(Button.On)
    end
    self.Buttons = Buttons
    self:animate()
    self:updateMeters()

    -- The words and the logo, where there is room for them
    self.Page = self.Page or { Shown = {}, Logo = self.Logo, Quiet = self.Quiet, Hint = self.Hint }
    local Empty = #self.Places == 0
    show(self.Page, "Logo", "Visible", #self.Places <= self.First * COLUMNS + COLUMNS / 2)
    show(self.Page, "Quiet", "Visible", Empty)
    show(self.Page, "Hint", "Visible", Empty)
    show(self.Page, "Quiet", "Text", self.Searched and "All quiet out there" or "Listening...")
    show(self.Page, "Hint", "Text", self.Searched and "Add a Nightjar Receive, or press TO LIVE to send a Group" or "")

    if Seen ~= self.Seen then
        self.Seen = Seen
        self:updateScreenButtons()
        LEDHelper.updateLeftRightLEDsWithParameters(self.Controller, NumPages, self.First + 1)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The arrows run while audio flows, and the lamp of a plug-in that waits for the other side pulses
function NightjarMixerPage:animate()

    local Step = math.floor(self.Ticks / FLOW_TICKS) % 4 + 1
    local Dark = self.Ticks % PULSE_TICKS >= PULSE_TICKS / 2
    for Column, Strip in ipairs(self.Strips) do
        if Strip.Shown.PlateVisible then
            local Lamp = LAMPS[Strip.State] or 0
            show(Strip, "Flow", "Frame", Strip.Flowing and Step or 0)
            show(Strip, "Lamp", "Frame", Lamp == 1 and Dark and 0 or Lamp)
        end
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:updateMeters()

    local Levels = NightjarSendBoard.read()
    for Column, Strip in ipairs(self.Strips) do
        local Kind, _, Object = lookUp(self:getPlace(Column))
        for Channel, Part in ipairs(Kind and { "MeterLeft", "MeterRight" } or {}) do
            local Level = Strip.Channel and Levels[Strip.Channel]
            local Frame = 0
            if Level then
                Frame = math.max(toMeterFrame(Level[Channel]), (Strip.Shown[Part.."Frame"] or 0) - METER_FALL)
            elseif not Kind.Name or Strip.Channel and self:isOld(Strip.Channel) then
                Frame = getMeterFrame(Object, Channel - 1)
            end
            show(Strip, Part, "Frame", Frame)
        end
    end

end

-- Whether a Send that is on says nothing about its level, a second after the page asked for it
function NightjarMixerPage:isOld(Channel)

    return self.Ticks - self.ShownAt > 50 and not (NightjarSendBoard.Levels or {})[Channel]

end

------------------------------------------------------------------------------------------------------------------------

-- On any page, 50 times a second: a mute of a sound or its group is a mute of its Sends. The search goes on here, slowly,
-- while the mixer doesn't show
function NightjarMixerPage:watch()

    self.Watched = (self.Watched or 0) + 1
    if self.Watched % SEARCH_TICKS == 0 and not NightjarMixerPage.Showing and not NightjarSendGroup.Run then
        self:search()
    end
    if self.Watched % MUTE_TICKS ~= 0 then
        return
    end
    local Key, Muted = {}, {}
    for Index, Place in ipairs(self.Places) do
        if Place.Send and isMuted(Place) then
            Muted[#Muted + 1] = Place
            Key[#Key + 1] = Index
        end
    end
    Key = table.concat(Key, " ")
    if Key ~= self.MutedKey or self.Places ~= self.MutedPlaces or self.Watched >= (self.NamesAt or 0) then
        self.MutedKey, self.MutedPlaces, self.NamesAt = Key, self.Places, self.Watched + NAME_TICKS
        self.MutedChannels = {}
        for _, Place in ipairs(Muted) do
            local Kind, Module = lookUp(Place)
            if Kind and Kind.Name then
                self.MutedChannels[#self.MutedChannels + 1] = getChannel(Kind, Module)
            end
        end
    end
    NightjarSendBoard.tell(self.MutedChannels, NightjarMixerPage.Showing, self.Watched)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:onShow(Show)

    NightjarMixerPage.Showing = Show
    if Show then
        self.Failed, self.Seen, self.SearchGroup, self.Actions = false, nil, nil, nil
        self.Hand, self.Jump = nil, nil
        self.ShownAt = self.Ticks
        NHLController:setEncoderMode(NI.HW.ENC_MODE_NONE)
        if NI.HW.FEATURE.PADS then
            NHLController:setPadMode(NI.HW.PAD_MODE_SOUND)      -- a borrowed page id has no pad mode of its own
        end
        self.Controller.CapacitiveList:assignParametersToCaps({})
        self:guarded(function()
            for _, Item in ipairs(self.Fixed) do
                Item[1]:setPos(Item[2], HEAD_HEIGHT + Item[3])
            end
            self:refresh()
        end)
    else
        -- The timer that moves it on runs only while the page shows. But Maschine covers the page with its own busy page
        -- for each plug-in it loads, and comes back to it: then the page is still in the stack.
        local Id = self.Controller.PageManager:getPageID(self)
        if not Id or not NHLController:getPageStack():isPageInStack(Id) then
            NightjarSendGroup.stop()
            self.Switching, self.ToLive, self.Keeping = nil, nil, nil
            self:guarded(function() self:stopAsking() end)
        end
    end
    PageMaschine.onShow(self, Show)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:updateParameters(ForceUpdate)

    self:guarded(function() self:refresh() end)
    PageMaschine.updateParameters(self, false)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:updateScreenButtons(ForceUpdate)

    -- not the base class: on a modifier page id it makes button 1 the pin button
    for Index = 1, COLUMNS do
        local Button, State = self.Screen.ScreenButton[Index], self.Buttons[Index] or { Text = "", On = false }
        Button:setText(State.Text)
        Button:setVisible(State.Text ~= "")
        Button:setEnabled(State.Text ~= "")
        Button:setSelected(State.On)
    end
    self.Controller:updateScreenButtonLEDs(self.Screen.ScreenButton)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:onControllerTimer()

    self.Ticks = self.Ticks + 1
    self:guarded(function()
        if self.Jump and self.Ticks % JUMP_TICKS == 0 and not self.Switching and self:stepJump() then
            return                                  -- another page is open
        end
        if self.Ticks % POLL_TICKS == 0 then
            NightjarSendGroup.step()
            self:switchSends()
            self:keepLoops()
            if self.AskUntil and self.Ticks >= self.AskUntil then
                self:stopAsking()
            end
            local Searched = self:search()
            self:followGroup(Searched)
            if Searched then
                self.Searched = true
                if not NightjarSendGroup.Run then       -- it adds one after the other, and the log takes only 200 lines
                    self:logPlaces()
                end
            end
            if self.Searched and self.Ticks % COLOR_TICKS == 0 and not NightjarSendGroup.Run then
                NightjarSoundColors.update(self:getColors())
            end
            self:refresh()
        else
            self:animate()
            if self.Ticks % METER_TICKS == 0 then
                self:updateMeters()
            end
        end
    end)

end

------------------------------------------------------------------------------------------------------------------------

-- On and off. The wheel function turns any parameter by steps, and this many go past either end.
function NightjarMixerPage:onScreenButton(Index, Pressed)

    if not Pressed then
        return
    end
    self:guarded(function()
        if not self.Controller:getShiftPressed() then
            self:pressAction(Index)
            if NightjarMixerPage.Showing then       -- not when another view took its place
                self:refresh()
            end
            return
        end
        local Place = self:getPlace(Index)
        local Kind, Module, Object = lookUp(Place)
        local Param = Kind and getParam(Kind, Module, "Enable")
        if not Param then
            return
        end
        local Before = getText(Param)
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, isOn(Param) and -200 or 200, true, true)
        NightjarMixerPage.trace("mixer switched "..Kind.Label.." on "..(getWhere(Place, Object))..": "..Before.." to "
            ..getText(Param))
        self:refresh()
    end)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:onScreenEncoder(Index, EncoderInc)

    if not (self.Hand and self.Hand.Held and self.Hand.Column == Index) then     -- Maschine may not report touches
        self.Hand = { Column = Index, Until = self.Ticks + HAND_TICKS }
    end
    self:guarded(function()
        local Place = self:getPlace(Index)
        local Kind, Module, Object = lookUp(Place)
        local Param = Kind and getParam(Kind, Module, "Level")
        if not Param then
            return
        end
        local Before = getText(Param)
        NI.DATA.ParameterAccess.addParameterEncoderDelta(App, Param, EncoderInc, self.Controller:getShiftPressed(), true)
        if not Place.Turned then    -- one line per search is enough
            Place.Turned = true
            NightjarMixerPage.trace("mixer turned "..Kind.Label.." on "..(getWhere(Place, Object))..": "..Before.." to "
                ..getText(Param))
        end
        self:refresh()
    end)

end

------------------------------------------------------------------------------------------------------------------------
-- From a strip to the front panel of its plug-in
------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:onCapTouched(Column, Touched)

    if Touched then
        self.Hand = { Column = Column, Held = true }
    elseif self.Hand and self.Hand.Column == Column then
        self.Hand = { Column = Column, Until = self.Ticks + HAND_TICKS }
    end

end

-- Maschine asks the page before PLUG-IN opens the plug-in page. Without a strip in hand it does that, as everywhere
function NightjarMixerPage:onPageButton(Button, PageID, Pressed)

    if Button ~= NI.HW.BUTTON_PLUGIN or not Pressed or NightjarSendGroup.Run then
        return false
    end
    local Hand, Taken = self.Hand, false
    self:guarded(function()
        local Place = Hand and (Hand.Held or self.Ticks < Hand.Until) and self:getPlace(Hand.Column)
        local Kind = lookUp(Place)
        if Kind then
            self.Jump, Taken = { Place = Place, Label = Kind.Label, Steps = 0 }, true
        end
    end)
    return Taken

end

-- Moves the focus one step towards a plug-in, and returns true once it is there. Maschine takes note of each step first
local function stepFocus(Place)

    local Song, State = NI.DATA.StateHelper.getFocusSong(App), NI.DATA.StateHelper
    local Tab = not Place.Group and NI.DATA.LEVEL_TAB_SONG or Place.Sound and NI.DATA.LEVEL_TAB_SOUND or NI.DATA.LEVEL_TAB_GROUP
    if Song:getLevelTab() ~= Tab then
        NI.DATA.SongAccess.setLevelTab(App, Song, Tab)
    elseif Place.Group and State.getFocusGroupIndex(App) ~= Place.Group then
        NI.DATA.SongAccess.setFocusGroup(App, Song, getObject({ Group = Place.Group }), false)
    elseif Place.Sound and State.getFocusSoundIndex(App) ~= Place.Sound then
        NI.DATA.GroupAccess.setFocusSound(App, getObject({ Group = Place.Group }), getObject(Place), false)
    elseif State.getFocusSlotIndex(App) ~= Place.Slot then
        local Slots = getSlots(getObject(Place))
        NI.DATA.ChainAccess.setFocusSlot(App, Slots, Slots:at(Place.Slot), false)
    else
        return true
    end
    return false

end

-- Returns true when it opened another page
function NightjarMixerPage:stepJump()

    local Jump = self.Jump
    local Kind, _, Object = lookUp(Jump.Place)
    if not Kind or Kind.Label ~= Jump.Label or Jump.Steps >= JUMP_STEPS then
        NightjarMixerPage.trace("mixer did not get to a "..Jump.Label)
        self.Jump = nil
        return false
    end
    Jump.Steps = Jump.Steps + 1
    if not stepFocus(Jump.Place) then
        return false
    end
    self.Jump, self.Hand = nil, nil
    local Panel = NightjarMixerPage.openPanel()
    NightjarMixerPage.trace("mixer goes to "..Kind.Label.." on "..(getWhere(Jump.Place, Object))..(Panel and "" or ", no panel"))
    if not Panel then
        self.Controller:onControlButton(true, NI.HW.BUTTON_PLUGIN)      -- the front panels are not installed
    end
    return true

end
