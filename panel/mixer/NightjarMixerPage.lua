-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Network mixer: every Nightjar Send and Receive of the project on one page, eight at a time.
--
-- Per plug-in a strip: a bar in the colour of its sound, arrows that run while audio flows, a fader for the plug-in's
-- level, a meter for what Maschine measures at the sound's output, a lamp with the status, and the level in dB. The
-- button above switches the plug-in on and off, the encoder turns the level, the arrow buttons turn the pages.
-- With SHIFT, the first button sends every sound of the focused group, or takes those Sends off again (SendGroup.lua).
-- The next ones switch all Sends, record stems, ask Live for a track for each Send of the focused group, and switch
-- Maschine's Link.
-- Out to the network is the sunset of Nightjar's logo, in from it the blue. design.py draws it all and writes style.txt.
--
-- A plug-in can be removed at any moment, and a script that uses an object that is gone can take Maschine down. So
-- the page keeps only where a plug-in is (group, sound, slot) and looks it up again each time.
------------------------------------------------------------------------------------------------------------------------

require "Scripts/Shared/Pages/PageMaschine"
require "Scripts/Shared/Components/ScreenMaschine"
require "Scripts/Shared/Helpers/LedHelper"
require "Scripts/Shared/Helpers/MaschineHelper"
require "Scripts/Mods/nightjar-mixer/SendGroup"
require "Scripts/Mods/nightjar-mixer/SoundColors"

local class = require 'Scripts/Shared/Helpers/classy'
NightjarMixerPage = class( 'NightjarMixerPage', PageMaschine )

NightjarMixerPage.trace = function() end    -- the loader's log, set by mod.lua
NightjarMixerPage.Showing = false

local COLUMNS = 8
local POLL_TICKS = 5            -- the controller timer runs at 50 ticks a second
local METER_TICKS = 3
local FLOW_TICKS = 6
local COLOR_TICKS = 50
local ASK_TICKS = 20 * 50       -- each Send tells Live every two seconds, and on Wi-Fi some of it gets lost
local SWITCHES_PER_STEP = 4     -- of all Sends, ten times a second: a script that runs too long restarts Maschine
local PULSE_TICKS = 50          -- a lamp that waits is lit for half of this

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
local FLOWS = { Sending = true, Receiving = true, Gaps = true }

-- By the plug-in's name without anything but letters: its label, and where its parameters are, {page, index} from 0
local KINDS = {
    nightjarsend = { Label = "SEND", Look = "send", Enable = {0, 0}, Level = {0, 1}, Status = {0, 2},
                     Name = {0, 4}, Sound = {1, 3}, Record = {1, 0}, Stems = {1, 1}, Length = {1, 2} },
    nightjarreceive = { Label = "RECEIVE", Look = "receive", Enable = {0, 0}, Level = {0, 1}, Status = {0, 5} },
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

-- The meter's frame for one channel of a sound, a group or the song
local function getMeterFrame(Object, Channel)

    local Level = Object:getLevel(Channel)
    if type(Level) ~= "number" or not (Level > 0) then
        return 0
    end
    local Part = 1 + 20 * math.log(Level) / math.log(10) / METER_RANGE
    return math.floor(math.max(0, math.min(1, Part)) * METER_SEGMENTS + 0.5)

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
    self.AskUntil = nil     -- the tick until which Live is asked for tracks, and the group they are for
    self.AskGroup = nil
    self.Switching = nil    -- all Sends go on or off: {On, Places, At}
    self.Buttons = {}       -- what the eight buttons show: {Text, On}

    self:setupScreen()

    self.ParameterHandler.PrevNextPageFunc = function(Inc)
        self.First = self.First + Inc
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
            local Sound = getText(getParam(Kind, Module, "Sound"))      -- a Send before 0.6.0 has none
            local Channel = Sound ~= "" and Sound ~= "Off" and Sound or getText(getParam(Kind, Module, "Name"))
            local _, _, Color = getWhere(Place, Object)
            local Asked = self.AskUntil and Place.Group == self.AskGroup
            Channels[#Channels + 1] = { Channel, Color, Asked and (Place.Sound and Place.Sound + 1 or 0) or nil }
        end
    end
    return Channels

end

------------------------------------------------------------------------------------------------------------------------

-- The buttons with SHIFT, after the first one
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

-- The text of the button for tracks in Live and whether it is lit. It is about the Sends of the focused group that are on
function NightjarMixerPage:getTracksButton()

    if self.AskUntil then
        return "ASKING "..math.max(0, math.ceil((self.AskUntil - self.Ticks) / 50)), true
    end
    local Group = NI.DATA.StateHelper.getFocusGroupIndex(App)
    local Any = self:eachSend(function(Kind, Module, Place)
        return Group ~= nil and Place.Group == Group and isOn(getParam(Kind, Module, "Enable")) or nil
    end)
    return Any and "TRACKS "..NI.DATA.Group.getLabel(Group) or "", false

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

-- Asks Live for the tracks, or no longer
function NightjarMixerPage:pressTracks()

    if self.AskUntil then
        self:stopAsking()
    elseif self:getTracksButton() ~= "" then
        self.AskUntil, self.AskGroup = self.Ticks + ASK_TICKS, NI.DATA.StateHelper.getFocusGroupIndex(App)
        NightjarSoundColors.update(self:getColors(), true)
        NightjarMixerPage.trace("mixer asks Live for the tracks of "..NI.DATA.Group.getLabel(self.AskGroup))
    end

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
            if getNightjar(Slots:at(Index)) then
                Found[#Found + 1] = { Group = Place.Group, Sound = Place.Sound, Slot = Index }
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
                show(Strip, Part[1], "Visible", Kind ~= nil)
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
            show(Strip, "Plate", "Look", Kind.Look)
            show(Strip, "Flow", "Look", Kind.Look)
            for _, Part in ipairs({ "Fader", "MeterLeft", "MeterRight", "Value" }) do
                show(Strip, Part, "Look", Look)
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
    -- SHIFT changes the buttons, not the strips below them
    local Shift = self.Controller:getShiftPressed()
    local Text, Lit = NightjarSendGroup.getButton(Shift)
    if Shift then
        for Column = 1, COLUMNS do
            Buttons[Column] = { Text = "", On = false }
        end
        if not NightjarSendGroup.Run then
            local Any = self:isAnySendOn()
            Buttons[2] = { Text = Any == nil and "" or Any and "ALL OFF" or "ALL ON", On = Any or false }
            local Stems, Recording = self:getStemsButton()
            Buttons[3] = { Text = Stems, On = Recording }
            local Tracks, Asking = self:getTracksButton()
            Buttons[4] = { Text = Tracks, On = Asking }
            local Link = getLink()
            Buttons[5] = { Text = Link and "LINK" or "", On = Link and Link:getValue() or false }
        end
    end
    if Text then
        Buttons[1] = { Text = Text, On = Lit }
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
    show(self.Page, "Hint", "Text", self.Searched and "Add a Nightjar Send or Receive, or hold SHIFT to send a Group" or "")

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

    for Column, Strip in ipairs(self.Strips) do
        local Kind, _, Object = lookUp(self:getPlace(Column))
        if Kind then
            show(Strip, "MeterLeft", "Frame", getMeterFrame(Object, 0))
            show(Strip, "MeterRight", "Frame", getMeterFrame(Object, 1))
        end
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarMixerPage:onShow(Show)

    NightjarMixerPage.Showing = Show
    if Show then
        self.Failed, self.Seen, self.SearchGroup = false, nil, nil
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
            self.Switching = nil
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
        if self.Ticks % POLL_TICKS == 0 then
            NightjarSendGroup.step()
            self:switchSends()
            if self.AskUntil and self.Ticks >= self.AskUntil then
                self:stopAsking()
            end
            if self:search() then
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
        if self.Controller:getShiftPressed() or Index == 1 and NightjarSendGroup.Run then
            if Index == 1 then
                NightjarSendGroup.press()
            elseif NightjarSendGroup.Run then
                return
            elseif Index == 2 then
                self:pressAllSends()
            elseif Index == 3 then
                self:pressStems()
            elseif Index == 4 then
                self:pressTracks()
            elseif Index == 5 then
                self:pressLink()
            end
            self:refresh()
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
