-- SPDX-License-Identifier: Apache-2.0
-- Based on the panel example in Native Instruments' maschine-plus skills; changed by Nightjar Solutions.
------------------------------------------------------------------------------------------------------------------------
-- PANEL page: the front panel of the focused plug-in over both displays, below the head row.
--
-- A plug-in has a panel when NightjarPanelPage.txt lists it: Bar#NightjarPanelTable carries one property "panel-<key>" per panel,
-- where <key> is the plug-in's name in lower case without anything but letters and digits. The stylesheet also
-- names the pictures by that key (attribute "panel"), so a new panel needs pictures and stylesheet rules only.
--
-- The page draws three things: a background picture per display, one picture strip of FRAMES frames per knob (the
-- frame follows the parameter's normalised value) and the value text of each parameter. The eight parameters are
-- those of the plug-in page; Maschine itself turns them from the encoders (ENC_MODE_CONTROL), as on that page.
--
-- The plug-in page opens this page from its PANEL button (ControlPageMK3). The page closes itself when the focus
-- moves to a slot without a panel.
--
-- The controller registers the page on a borrowed page id, one that exists in Maschine and that no page of the
-- Maschine+ uses, and stores it in NightjarPanelPage.PageID (make_overlay.py writes that patch).
------------------------------------------------------------------------------------------------------------------------

require "Scripts/Shared/Pages/PageMaschine"
require "Scripts/Shared/Components/ScreenMaschine"
require "Scripts/Shared/Helpers/LedHelper"
require "Scripts/Shared/Helpers/MaschineHelper"

local class = require 'Scripts/Shared/Helpers/classy'
NightjarPanelPage = class( 'NightjarPanelPage', PageMaschine )

-- Set by the controller once the page is registered. Without it no PANEL button shows.
NightjarPanelPage.PageID = nil

-- What BACK does instead of closing the page, until the page is gone. Set by the network mixer when it opened the page.
NightjarPanelPage.Return = nil

-- Geometry, as in NightjarPanelPage.txt and the background pictures. Positions are in the coordinates of one display.
local HEAD_HEIGHT = 35
local COLUMN_WIDTH = 120        -- one encoder
local KNOB_SIZE = 66            -- one frame of a knob strip
local KNOB_Y = 124              -- knob centre, below the head row
local VALUE_WIDTH = 108
local VALUE_Y = 192             -- top of the value window, below the head row
local FRAMES = 64

local BUTTON_INDEX_BACK = 1
local BUTTON_INDEX_KEEP = 6     -- next to CATCH, for a loop that a pad or the knob caught
local BUTTON_INDEX_DELAY = 7    -- above Suggested Delay
local BUTTON_INDEX_CATCH = 8
local POLL_TICKS = 2            -- the controller timer runs at 50 ticks a second
local KEEP_STEPS, KEEP_AGAIN = 75, 15   -- in polls: how long a loop from CATCH is asked to be kept, and how often

-- Where Receive has what the buttons work, on any of its pages: {page, index} from 0
local SUGGESTED, CATCH, KEEP, KEPT = { 0, 6 }, { 2, 0 }, { 2, 4 }, { 2, 5 }

local ATTR_PANEL = NI.UTILS.Symbol("panel")
local ATTR_FRAME = NI.UTILS.Symbol("frame")

-- Lamps: Maschine shows the new text of a display-only parameter at once but keeps its old value, so a lamp goes by
-- the text. The texts in the order of the plug-in, which are equal steps of the strip as design.py draws them.
local SIGNALS = { "None", "Low", "Good", "Clipping" }
local LAMPS = {
    nightjarsend = { [3] = { "Off", "Waiting", "Sending", "Tempo differs", "In use" }, [4] = SIGNALS },
    nightjarsendstems = { [2] = { "Ready", "Recording", "Saving", "Saved", "No card", "Can't write", "Card full" } },
    nightjarreceive = { [6] = { "Off", "Searching", "Connecting", "Receiving", "Gaps", "In use", "Tempo differs" },
                     [8] = SIGNALS },
    -- The strip of the stems' lamp: a loop goes to the card too. The plug-in never says "Recording"
    nightjarreceivecatch = { [6] = { "--", "Recording", "Saving", "Saved", "No card", "Can't write", "Card full" } },
}

-- The look of a panel while a later page of its plug-in's parameters shows. The second page is number 1
local LATER = { nightjarsend = { "nightjarsendstems" }, nightjarreceive = { "nightjarreceivedetails", "nightjarreceivecatch" } }

-- The level meter shows what Maschine measures at the output of the sound, the group or the master the plug-in is on
local METER_X, METER_Y = 136, 67     -- on the right display, below the head row
local METER_TITLE_X, METER_TITLE_Y = 20, 66 -- in front of it: its title says which of the three it is
local METER_RANGE = 60              -- dB

-- One row in the format of Maschine's own info bar (InfoBarStudio.lua, InfoBar.txt): the number of the sound or the
-- group on a tile of its colour, its name in that colour, and the CPU load. On the left display, below the head row.
local INFO_Y = 15
local NUMBER_X, NAME_X = 230, 260
local CPU_X, CPU_TITLE_X = 384, 433
local PAGE_X, PAGE_Y = 402, 66      -- at the end of the subtitle's row, for a plug-in with more than one page
local CPU_TICKS = 24                -- about twice a second; a multiple of POLL_TICKS
local ATTR_HIGH = NI.UTILS.Symbol("high")

local ATTR_SIZE = NI.UTILS.Symbol("size")

local Table = nil               -- the widget that carries the panel-<key> properties
local Known = {}                -- key -> whether the stylesheet lists it

------------------------------------------------------------------------------------------------------------------------

-- The panel key of a plug-in name, or nil when the stylesheet has no panel for it
local function keyOf(Name)

    local Key = string.gsub(string.lower(Name or ""), "[^%l%d]", "")
    if not Table or not string.match(Key, "^%l") then
        return nil -- attribute values must be identifiers
    end

    if Known[Key] == nil then
        Known[Key] = Table:getStringProperty("panel-"..Key, "no") ~= "no"
    end

    return Known[Key] and Key or nil

end

-- The picture ("icon" or "logo") of the plug-in in a slot of the plug-in page, or nil: use Maschine's own
function NightjarPanelPage.getPicture(Kind, SlotIndex)

    local Id, Name = SlotStackStudio.getPluginInfo(SlotIndex)
    local Key = Id == NI.DATA.ModuleInfo.ID_PLUGINHOST and keyOf(Name)
    local Path = Key and Table:getStringProperty(Kind.."-"..Key, "no") or "no"

    return Path ~= "no" and NI.UTILS.PictureManager.getPictureOrLoadFromDisk(Path, true) or nil

end

------------------------------------------------------------------------------------------------------------------------

-- The strip's frame for a lamp's text, or nil: not a lamp, or a text it does not know
local function getLampFrame(Key, Index, Text)

    local Names = LAMPS[Key] and LAMPS[Key][Index]
    for Step, Name in ipairs(Names or {}) do
        if Name == Text then
            return math.floor((Step - 1) * (FRAMES - 1) / (#Names - 1) + 0.5)
        end
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The meter's frame for the louder channel of the sound, the group or the master the plug-in is on
local function getMeterFrame()

    local Ok, Level = pcall(function()
        local Tab, Source = MaschineHelper.getLevelTab(), nil
        if Tab == NI.DATA.LEVEL_TAB_SOUND then
            Source = NI.DATA.StateHelper.getFocusSound(App)
        elseif Tab == NI.DATA.LEVEL_TAB_GROUP then
            Source = NI.DATA.StateHelper.getFocusGroup(App)
        elseif Tab == NI.DATA.LEVEL_TAB_SONG then
            Source = NI.DATA.StateHelper.getFocusSong(App)
        end
        return Source and math.max(Source:getLevel(0), Source:getLevel(1)) or 0
    end)
    if not Ok or type(Level) ~= "number" or not (Level > 0) then
        return 0
    end

    local Part = 1 + 20 * math.log(Level) / math.log(10) / METER_RANGE
    return math.floor(math.max(0, math.min(1, Part)) * (FRAMES - 1) + 0.5)

end

------------------------------------------------------------------------------------------------------------------------

-- The look for the plug-in's panel and the page of its parameters that is on the knobs
local function getView(Key)

    return Key and LATER[Key] and LATER[Key][NI.DATA.ParameterCache.getFocusPage(App)] or Key

end

------------------------------------------------------------------------------------------------------------------------

-- The key of the panel of the focus slot's plug-in, or nil: no slot, an internal module, a plug-in without a panel.
function NightjarPanelPage.getFocusPanel()

    if not Table or not NightjarPanelPage.PageID then
        return nil
    end

    local Slot = NI.DATA.StateHelper.getFocusSlot(App)
    local Module = Slot and Slot:getModule()
    local Info = Module and Module:getInfo()
    if not Info or Info:getId() ~= NI.DATA.ModuleInfo.ID_PLUGINHOST then
        return nil
    end

    return keyOf(NI.DATA.SlotAlgorithms.getDisplayName(Slot))

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage.open()

    if NightjarPanelPage.PageID and NightjarPanelPage.getFocusPanel() then
        NHLController:getPageStack():pushPage(NightjarPanelPage.PageID)
    end

end

------------------------------------------------------------------------------------------------------------------------
-- The page
------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:__init(Controller)

    PageMaschine.__init(self, "NightjarPanelPage", Controller)

    self.PageLEDs = { NI.HW.LED_CONTROL }

    self.Panel = nil    -- the key of the panel that shows
    self.Frames = {}    -- per knob, what the widgets show now
    self.Texts = {}
    self.ButtonTexts = {}
    self.Ticks = 0

    self:setupScreen()

    self.ParameterHandler.PrevNextPageFunc = function(Inc)
        NI.DATA.ParameterCache.advanceFocusPage(App, Inc > 0)
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:setupScreen()

    self.Screen = ScreenMaschine(self)
    self.Screen:addScreenButtonBar(self.Screen.ScreenLeft, {"BACK", "", "", ""}, "HeadButton")
    self.Screen:addScreenButtonBar(self.Screen.ScreenRight, {"", "", "", ""}, "HeadButton")

    self.Backgrounds = {}
    self.Knobs = {}
    self.Values = {}

    -- inserted in drawing order: background, then knobs, then texts
    for Side, Screen in ipairs({ self.Screen.ScreenLeft, self.Screen.ScreenRight }) do

        self.Backgrounds[Side] = NI.GUI.insertLabel(Screen, Side == 1 and "NightjarPanelBackgroundLeft" or "NightjarPanelBackgroundRight")
        self.Backgrounds[Side]:style("", "NightjarPanelBackground")
        self.Backgrounds[Side]:setNoAlign(true)

        for Column = 1, 4 do
            local Index = (Side - 1) * 4 + Column
            self.Knobs[Index] = NI.GUI.insertLabel(Screen, "NightjarPanelKnob"..Index)
            self.Knobs[Index]:style("", "NightjarPanelKnob")
            self.Knobs[Index]:setNoAlign(true)
        end

        for Column = 1, 4 do
            local Index = (Side - 1) * 4 + Column
            self.Values[Index] = NI.GUI.insertLabel(Screen, "NightjarPanelValue"..Index)
            self.Values[Index]:style("", "NightjarPanelValue")
            self.Values[Index]:setNoAlign(true)
        end

    end

    self.Meter = NI.GUI.insertLabel(self.Screen.ScreenRight, "NightjarPanelMeter")
    self.Meter:style("", "NightjarPanelMeter")
    self.Meter:setNoAlign(true)

    self.MeterTitle = NI.GUI.insertLabel(self.Screen.ScreenRight, "NightjarPanelMeterTitle")
    self.MeterTitle:style("", "NightjarPanelMeterTitle")
    self.MeterTitle:setNoAlign(true)

    self.Cpu = NI.GUI.insertLabel(self.Screen.ScreenLeft, "NightjarPanelCpu")
    self.Cpu:style("", "NightjarPanelCpu")
    self.Cpu:setNoAlign(true)

    self.CpuTitle = NI.GUI.insertLabel(self.Screen.ScreenLeft, "NightjarPanelCpuTitle")
    self.CpuTitle:style("CPU", "NightjarPanelCpuTitle")
    self.CpuTitle:setNoAlign(true)

    self.PageNumber = NI.GUI.insertLabel(self.Screen.ScreenLeft, "NightjarPanelPageNumber")
    self.PageNumber:style("", "NightjarPanelPageNumber")
    self.PageNumber:setNoAlign(true)

    self.WhereNumber = NI.GUI.insertLabel(self.Screen.ScreenLeft, "NightjarPanelWhereNumber")
    self.WhereNumber:style("", "NightjarPanelWhereNumber")
    self.WhereNumber:setNoAlign(true)

    self.WhereName = NI.GUI.insertLabel(self.Screen.ScreenLeft, "NightjarPanelWhereName")
    self.WhereName:style("", "NightjarPanelWhereName")
    self.WhereName:setNoAlign(true)
    NI.GUI.enableCropModeForLabel(self.WhereName)

    Table = NI.GUI.insertBar(self.Screen.ScreenLeft, "NightjarPanelTable")
    Table:style(NI.GUI.ALIGN_WIDGET_DOWN, "")
    Table:setNoAlign(true)
    Table:setVisible(false)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:placeWidgets()

    for Side = 1, 2 do
        self.Backgrounds[Side]:setPos(0, HEAD_HEIGHT)
    end

    self.Meter:setPos(METER_X, HEAD_HEIGHT + METER_Y)
    self.MeterTitle:setPos(METER_TITLE_X, HEAD_HEIGHT + METER_TITLE_Y)
    self.PageNumber:setPos(PAGE_X, HEAD_HEIGHT + PAGE_Y)
    self.WhereNumber:setPos(NUMBER_X, HEAD_HEIGHT + INFO_Y)
    self.WhereName:setPos(NAME_X, HEAD_HEIGHT + INFO_Y + 3)
    self.Cpu:setPos(CPU_X, HEAD_HEIGHT + INFO_Y + 3)
    self.CpuTitle:setPos(CPU_TITLE_X, HEAD_HEIGHT + INFO_Y + 4)

    for Index = 1, 8 do
        local X = COLUMN_WIDTH * ((Index - 1) % 4) + COLUMN_WIDTH / 2
        self.Knobs[Index]:setPos(X - KNOB_SIZE / 2, HEAD_HEIGHT + KNOB_Y - KNOB_SIZE / 2)
        self.Values[Index]:setPos(X - VALUE_WIDTH / 2, HEAD_HEIGHT + VALUE_Y)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Runs Function unless an earlier call failed: an error must not repeat on every timer tick
function NightjarPanelPage:guarded(Function)

    if self.Failed then
        return
    end

    local Ok, Error = pcall(Function)
    if not Ok then
        self.Failed = true
        print("NightjarPanelPage stopped: "..tostring(Error))
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:setPanel(Key)

    if Key == self.Panel or not Key then
        return
    end

    self.Panel = Key
    self.Frames = {}
    self.Texts = {}

    for Side = 1, 2 do
        self.Backgrounds[Side]:setAttribute(ATTR_PANEL, Key)
    end
    for Index = 1, 8 do
        self.Knobs[Index]:setAttribute(ATTR_PANEL, Key)
        self.Values[Index]:setAttribute(ATTR_PANEL, Key)
    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:onShow(Show)

    if Show then

        self.Failed, self.Keeping = false, nil
        self:guarded(function()
            self.Screen.ScreenButton[BUTTON_INDEX_BACK]:setText(NightjarPanelPage.Return and "MIXER" or "BACK")
            self:placeWidgets()
            self:updateCpu()
            self:updateWhere()
            self:updateMeter()
            self:setPanel(getView(NightjarPanelPage.getFocusPanel()))
            self:updateReceiveButtons()
        end)
        NHLController:setEncoderMode(NI.HW.ENC_MODE_CONTROL)
        -- Maschine gives a page id it has no pad mode for no pads at all: play the sounds as on the plug-in page.
        -- Maschine turns this into Keyboard or 16 Velocity mode when one of them is on. The base class restores
        -- the page default when the page hides.
        if NI.HW.FEATURE.PADS then
            NHLController:setPadMode(NI.HW.PAD_MODE_SOUND)
        end

    else

        NHLController:setEncoderMode(NI.HW.ENC_MODE_NONE)
        -- Maschine's busy page and the pages of held buttons only cover this one
        local Id = self.Controller.PageManager:getPageID(self)
        if not Id or not NHLController:getPageStack():isPageInStack(Id) then
            NightjarPanelPage.Return = nil
        end

    end

    PageMaschine.onShow(self, Show)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:updateScreenButtons(ForceUpdate)

    -- not the base class: on a modifier page id it makes button 1 the pin button
    self.Screen.ScreenButton[BUTTON_INDEX_BACK]:setSelected(false)
    self.Controller:updateScreenButtonLEDs(self.Screen.ScreenButton)

end

------------------------------------------------------------------------------------------------------------------------

-- A parameter of the focused plug-in if it is a Receive that has it, whatever page is on the knobs
local function getReceiveParam(At)

    if NightjarPanelPage.getFocusPanel() ~= "nightjarreceive" then
        return nil
    end
    local Module = NI.DATA.StateHelper.getFocusSlot(App):getModule()
    return At[1] < Module:getNumPages(0) and Module:getParameter(0, At[1], At[2]) or nil

end

local function getText(Param)

    return Param and NI.GUI.ParameterWidgetHelper.getValueString(Param, false) or ""

end

-- Receive's buttons: "USE 70 ms" takes the suggested delay, CATCH is lit while a loop plays, and saves it for Nightjar
-- Drop. KEEP does that for a loop that a pad or the knob caught, and is lit once it is on the card. Send has none.
function NightjarPanelPage:updateReceiveButtons()

    local Suggested, Catch = getText(getReceiveParam(SUGGESTED)), getText(getReceiveParam(CATCH))
    local Changed = false
    local function set(Index, Text, On)
        local Key = Text..(On and "+" or "")
        if Key ~= self.ButtonTexts[Index] then
            self.ButtonTexts[Index], Changed = Key, true
            local Button = self.Screen.ScreenButton[Index]
            Button:setText(Text)
            Button:setVisible(Text ~= "")
            Button:setEnabled(Text ~= "")
            Button:setSelected(On)
        end
    end
    set(BUTTON_INDEX_DELAY, string.find(Suggested, "%d") and "USE "..Suggested or "", false)
    set(BUTTON_INDEX_CATCH, Catch ~= "" and "CATCH" or "", Catch == "On")
    local Keep, Kept = getText(getReceiveParam(KEEP)), getText(getReceiveParam(KEPT))
    -- a Receive that a project saved before 0.9.0 has no Keep until it is removed and added again
    set(BUTTON_INDEX_KEEP, Catch ~= "On" and "" or Keep == "" and "NOT SAVED" or Kept == "Saving" and "SAVING"
        or Kept == "Saved" and "KEPT" or "KEEP",
        Kept == "Saved")
    if Changed then
        self:updateScreenButtons()
    end

end

-- When it went off by itself, Maschine may still have the old value and a turn to it would be none
local function switchOn(Param)

    if (MaschineHelper.getModulatedValueNormalized(Param) or 0) >= 0.5 then
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, -200, true, true)
    end
    NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, 200, true, true)

end

local function keepLoop()

    local Keep = getReceiveParam(KEEP)
    if getText(Keep) == "Off" and getText(getReceiveParam(CATCH)) == "On" then
        switchOn(Keep)
    end

end

-- After the button CATCH. Receive ignores Keep for half a second after it let go of a loop, so it is asked again until it
-- saves, but not when the card refused.
function NightjarPanelPage:keepCaught()

    if self.Keeping then
        self.Keeping = self.Keeping > 1 and self.Keeping - 1 or nil
        if (self.Keeping or 0) % KEEP_AGAIN == KEEP_AGAIN - 1 and getText(getReceiveParam(KEPT)) == "--" then
            keepLoop()
        end
    end

end

-- Turns the parameter as its knob would. Any turn of Suggested Delay takes it, except to a value that it showed a while
-- ago, which the plug-in holds for an echo: so the turn goes far up. Maschine then keeps that value, though it shows the
-- suggestion again, and the next turn has to go down a part of it.
function NightjarPanelPage:pressReceiveButton(Index)

    if Index == BUTTON_INDEX_KEEP then
        keepLoop()
        return
    end
    local Param = getReceiveParam(Index == BUTTON_INDEX_CATCH and CATCH or SUGGESTED)
    local Text = getText(Param)
    if Param and Index == BUTTON_INDEX_CATCH then
        if Text == "On" then
            NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, -200, true, true)
        else
            switchOn(Param)
        end
        self.Keeping = Text ~= "On" and KEEP_STEPS or nil
    elseif Param and string.find(Text, "%d") then
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param,
            (MaschineHelper.getModulatedValueNormalized(Param) or 0) > 0.9 and -50 or 200, true, true)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The left and right page buttons turn the pages of parameters, as on the plug-in page: the base class calls this and
-- lights the buttons. Both follow the page here too, because it can change without an update of the parameters.
function NightjarPanelPage:updatePageNumber()

    local Pages, Page = NI.DATA.ParameterCache.getNumPages(App), NI.DATA.ParameterCache.getFocusPage(App) + 1
    self.ParameterHandler.NumPages, self.ParameterHandler.PageIndex = Pages, Page

    local Text = Pages > 1 and "PAGE "..Page.."/"..Pages or ""
    if Text ~= self.PageText then
        self.PageText = Text
        self.PageNumber:setText(Text)
        LEDHelper.updateLeftRightLEDsWithParameters(self.Controller, Pages, Page)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The eight parameters of the focus slot's page, as the plug-in page collects them
function NightjarPanelPage:updateParameters(ForceUpdate)

    local Params = {}
    for Index = 1, 8 do
        Params[Index] = NI.DATA.ParameterCache.getParameterByPosition(App, Index - 1)
    end

    self.ParameterHandler.NumPages = NI.DATA.ParameterCache.getNumPages(App)
    self.ParameterHandler.PageIndex = NI.DATA.ParameterCache.getFocusPage(App) + 1
    self.ParameterHandler:setParameters(Params, true)
    self.Controller.CapacitiveList:assignParametersToCaps(Params)

    self:guarded(function() self:updateKnobs() end)

    PageMaschine.updateParameters(self, ForceUpdate)

end

------------------------------------------------------------------------------------------------------------------------

-- Knob frames and value texts from the parameters; touches a widget only when what it shows changes
function NightjarPanelPage:updateKnobs()

    for Index = 1, 8 do

        local Param = self.ParameterHandler.Parameters[Index]
        local Frame = 0
        local Text = ""

        if Param then
            local Value = MaschineHelper.getModulatedValueNormalized(Param) or 0
            Frame = math.floor(math.max(0, math.min(1, Value)) * (FRAMES - 1) + 0.5)
            Text = NI.GUI.ParameterWidgetHelper.getValueString(Param, MaschineHelper.isAutoWriting())
            Frame = getLampFrame(self.Panel, Index, Text) or Frame
        end

        if Frame ~= self.Frames[Index] then
            self.Frames[Index] = Frame
            self.Knobs[Index]:setAttribute(ATTR_FRAME, "f"..Frame)
        end

        if Text ~= self.Texts[Index] then
            self.Texts[Index] = Text
            self.Values[Index]:setText(Text)
            self.Values[Index]:setAttribute(ATTR_SIZE, #Text > 14 and "small" or #Text > 12 and "medium" or "normal")
        end

    end

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:updateMeter()

    local Ok, Title = pcall(function()
        local Tab = MaschineHelper.getLevelTab()
        return Tab == NI.DATA.LEVEL_TAB_SOUND and "SOUND OUTPUT" or Tab == NI.DATA.LEVEL_TAB_GROUP and "GROUP OUTPUT"
            or Tab == NI.DATA.LEVEL_TAB_SONG and "MASTER OUTPUT" or "OUTPUT"
    end)
    Title = Ok and Title or "OUTPUT"
    if Title ~= self.MeterTitleText then
        self.MeterTitleText = Title
        self.MeterTitle:setText(Title)
    end

    local Frame = getMeterFrame()
    if Frame ~= self.MeterFrame then
        self.MeterFrame = Frame
        self.Meter:setAttribute(ATTR_FRAME, "f"..Frame)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The load of Maschine's audio engine; red when Maschine itself would warn. Without a reading the place stays empty.
function NightjarPanelPage:updateCpu()

    local Ok, Text, High = pcall(function()
        return MaschineHelper.getCPULevelString(), MaschineHelper.isCPUTooHigh()
    end)
    Text = Ok and Text or ""
    High = Ok and High and "yes" or "no"

    if Text ~= self.CpuText or High ~= self.CpuHigh then
        self.CpuText, self.CpuHigh = Text, High
        self.Cpu:setText(Text)
        self.Cpu:setAttribute(ATTR_HIGH, High)
        self.CpuTitle:setVisible(Text ~= "")
    end

end

------------------------------------------------------------------------------------------------------------------------

-- The number, the name and the colour of the sound or the group the plug-in is on, as InfoBarStudio shows them:
-- A1 to H8, 1 to 16, or M and the project's name on the master. Without a reading the place stays empty.
function NightjarPanelPage:updateWhere()

    local Ok, Number, Name, Color = pcall(function()
        local Tab = MaschineHelper.getLevelTab()
        local Name = MaschineHelper.getMixingObjectName(Tab, false)
        if Tab == NI.DATA.LEVEL_TAB_GROUP then
            local Index = NI.DATA.StateHelper.getFocusGroupIndex(App)
            return NI.DATA.Group.getLabel(Index), Name, MaschineHelper.getGroupColorByIndex(Index + 1) + 1
        elseif Tab == NI.DATA.LEVEL_TAB_SOUND then
            local Index = NI.DATA.StateHelper.getFocusSoundIndex(App)
            return tostring(Index + 1), Name, MaschineHelper.getSoundColorByIndex(Index + 1) + 1
        end
        return "M", Name, 0 -- white
    end)
    if not Ok or not Number or not Name or not Color then
        Number, Name, Color = "", "", 0
    end

    if Number ~= self.WhereNumberText or Name ~= self.WhereNameText or Color ~= self.WhereColor then
        self.WhereNumberText, self.WhereNameText, self.WhereColor = Number, Name, Color
        self.WhereNumber:setText(Number)
        self.WhereNumber:setVisible(Number ~= "")
        self.WhereName:setText(Name)
        self.WhereNumber:setPaletteColorIndex(Color)
        self.WhereName:setPaletteColorIndex(Color)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Follows the focus and values that change without a model update (automation, modulation)
function NightjarPanelPage:onControllerTimer()

    self.Ticks = self.Ticks + 1
    if self.Ticks % POLL_TICKS ~= 0 then
        return
    end

    self:guarded(function()

        local Key = NightjarPanelPage.getFocusPanel()

        if not Key or not MaschineHelper:isShowingPlugins() then
            if NHLController:getPageStack():getTopPage() == NightjarPanelPage.PageID then
                NHLController:getPageStack():popPage()
            end
            return
        end

        self:setPanel(getView(Key))
        self:updatePageNumber()

        for Index = 1, 8 do
            self.ParameterHandler.Parameters[Index] = NI.DATA.ParameterCache.getParameterByPosition(App, Index - 1)
        end
        self:updateKnobs()
        self:keepCaught()
        self:updateReceiveButtons()
        self:updateMeter()
        self:updateWhere()
        if self.Ticks % CPU_TICKS == 0 then
            self:updateCpu()
        end

    end)

end

------------------------------------------------------------------------------------------------------------------------

function NightjarPanelPage:onScreenButton(Index, Pressed)

    -- not the base class for BACK: on a modifier page id it toggles the pin state on button 1
    if Index == BUTTON_INDEX_BACK then
        if Pressed and NightjarPanelPage.Return then
            NightjarPanelPage.Return()
        elseif Pressed then
            NHLController:getPageStack():popPage()
        end
        return
    end
    if Index == BUTTON_INDEX_KEEP or Index == BUTTON_INDEX_DELAY or Index == BUTTON_INDEX_CATCH then
        if Pressed then
            self:guarded(function() self:pressReceiveButton(Index) end)
        end
        return
    end

    PageMaschine.onScreenButton(self, Index, Pressed)

end

------------------------------------------------------------------------------------------------------------------------
