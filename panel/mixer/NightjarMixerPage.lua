-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Network mixer: every Nightjar Send and Receive of the project on one page, eight at a time.
--
-- Per column: the button switches the plug-in on and off, the line below names the sound it is on, then its status, and the
-- encoder turns its level. The arrow buttons turn the pages. Drawn with Maschine's own widgets only: no stylesheet.
--
-- A plug-in can be removed at any moment, and a script that uses an object that is gone can take Maschine down. So
-- the page keeps only where a plug-in is (group, sound, slot) and looks it up again each time.
------------------------------------------------------------------------------------------------------------------------

require "Scripts/Shared/Pages/PageMaschine"
require "Scripts/Shared/Components/ScreenMaschine"
require "Scripts/Shared/Helpers/LedHelper"
require "Scripts/Shared/Helpers/MaschineHelper"

local class = require 'Scripts/Shared/Helpers/classy'
NightjarMixerPage = class( 'NightjarMixerPage', PageMaschine )

NightjarMixerPage.trace = function() end    -- the loader's log, set by mod.lua
NightjarMixerPage.Showing = false

local COLUMNS = 8
local POLL_TICKS = 5            -- the controller timer runs at 50 ticks a second

-- By the plug-in's name without anything but letters: its label, and where its parameters are, {page, index} from 0
local KINDS = {
    nightjarsend = { Label = "SEND", Enable = {0, 0}, Level = {0, 1}, Status = {0, 2} },
    nightjarreceive = { Label = "RECEIVE", Enable = {0, 0}, Level = {0, 1}, Status = {0, 5} },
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

-- "A1:3 Kick", "A1 Adder Kit" or "MASTER"
local function getWhere(Place, Object)

    if not Place.Group then
        return "MASTER"
    end
    local Label = NI.DATA.Group.getLabel(Place.Group)
    if Place.Sound then
        Label = Label..":"..(Place.Sound + 1)
    end
    return Label.." "..(Object:getDisplayName() or "")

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
    self.Buttons = {}       -- what the eight buttons show: {Text, On}

    self.Screen = ScreenMaschine(self)
    for _, Screen in ipairs({ self.Screen.ScreenLeft, self.Screen.ScreenRight }) do
        self.Screen:addScreenButtonBar(Screen, {"", "", "", ""}, "HeadButton")
        self.Screen:addParameterBar(Screen)
    end

    self.ParameterHandler.UseNoParamsCaption = false
    self.ParameterHandler.PrevNextPageFunc = function(Inc)
        self.First = self.First + Inc
        self:guarded(function() self:refresh() end)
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
            Lines[#Lines + 1] = "  "..Kind.Label.." on "..getWhere(Place, Object)..", slot "..Place.Slot..": "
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

    local Params, Sections, Names, Values, Buttons, Seen = {}, {}, {}, {}, {}, { NumPages, self.First }
    for Column = 1, COLUMNS do
        local Place = self:getPlace(Column)
        local Kind, Module, Object = lookUp(Place)
        Sections[Column], Names[Column], Values[Column] = "", "", ""
        Buttons[Column] = { Text = "", On = false }
        if Kind then
            local On = isOn(getParam(Kind, Module, "Enable"))
            Params[Column] = getParam(Kind, Module, "Level")
            Sections[Column] = getWhere(Place, Object)
            Names[Column] = getText(getParam(Kind, Module, "Status"))
            Values[Column] = getText(Params[Column])
            Buttons[Column] = { Text = Kind.Label, On = On }
        end
        Seen[#Seen + 1] = table.concat({ Sections[Column], Names[Column], Values[Column], Buttons[Column].Text,
                                         tostring(Buttons[Column].On) }, "\t")
    end
    if #self.Places == 0 then
        Sections[1] = self.Searched and "NO NIGHTJAR PLUG-INS IN THIS PROJECT" or "SEARCHING"
    end
    Seen = table.concat(Seen, "\n")..Sections[1]

    -- not setParameters: it compares with the parameters of the last look, which may belong to a plug-in that is gone
    Handler.Parameters = Params
    Handler:setCustomSections(Sections)
    Handler:setCustomNames(Names)
    Handler:setCustomValues(Values)
    self.Buttons = Buttons

    if Seen ~= self.Seen then
        self.Seen = Seen
        Handler:update(false)
        self:updateScreenButtons()
        LEDHelper.updateLeftRightLEDsWithParameters(self.Controller, NumPages, self.First + 1)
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
        self:guarded(function() self:refresh() end)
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
    if self.Ticks % POLL_TICKS ~= 0 then
        return
    end
    self:guarded(function()
        if self:search() then
            self.Searched = true
            self:logPlaces()
        end
        self:refresh()
    end)

end

------------------------------------------------------------------------------------------------------------------------

-- On and off. The wheel function turns any parameter by steps, and this many go past either end.
function NightjarMixerPage:onScreenButton(Index, Pressed)

    if not Pressed then
        return
    end
    self:guarded(function()
        local Place = self:getPlace(Index)
        local Kind, Module, Object = lookUp(Place)
        local Param = Kind and getParam(Kind, Module, "Enable")
        if not Param then
            return
        end
        local Before = getText(Param)
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, isOn(Param) and -200 or 200, true, true)
        NightjarMixerPage.trace("mixer switched "..Kind.Label.." on "..getWhere(Place, Object)..": "..Before.." to "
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
            NightjarMixerPage.trace("mixer turned "..Kind.Label.." on "..getWhere(Place, Object)..": "..Before.." to "
                ..getText(Param))
        end
        self:refresh()
    end)

end
