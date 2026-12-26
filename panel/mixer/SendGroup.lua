-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- "Send this Group": puts a Nightjar Send at the end of every sound of a group that holds something, so that each
-- drum of a kit arrives in Live on a channel of its own. And takes them off again.
--
-- It works through the sounds in steps of the controller timer, one plug-in at a time: a script that runs too long
-- restarts Maschine, and so many plug-ins at once would be heard. As in the mixer page, no slot or parameter object
-- is kept from one step to the next.
--
-- Each sound gets the focus while it is worked on, and its last plug-in too. On a sound without them the device put
-- the Send in front of the instrument, and Enable did not turn. What was in the sound is compared before and after.
--
-- The plug-in carries the mark of what was added here: a Sound Name other than Off. Only those come off again.
------------------------------------------------------------------------------------------------------------------------

NightjarSendGroup = {}

NightjarSendGroup.trace = function() end    -- the loader's log, set by mod.lua

local WAIT_STEPS = 30       -- for a plug-in to appear, at ten steps a second
local SETTLE_STEPS = 2      -- between two plug-ins, so that Maschine can draw and play
local TURNS_PER_STEP = 8    -- of the Sound Name knob
local MOST_TURNS = 240
local MOST_FOCUS = 20       -- times a sound gets the focus back, when the pads take it away
local ON_STEPS = 10         -- for Enable to show On
local MESSAGE_STEPS = 40

-- As kSoundNames in plugins/linksend/LinkSender.h: append only, in the same order
local NAMES = {
    "Off", "Kick", "Snare", "Rim", "Clap", "Snap", "Hi-Hat", "Closed Hat", "Open Hat", "Ride", "Crash", "Cymbal", "Tom",
    "Low Tom", "Mid Tom", "High Tom", "Shaker", "Tambourine", "Cowbell", "Conga", "Bongo", "Clave", "Woodblock", "Triangle",
    "Perc", "Bass", "Synth", "Chord", "Lead", "Vocal", "FX", "Loop", "Sound 1", "Sound 2", "Sound 3", "Sound 4", "Sound 5",
    "Sound 6", "Sound 7", "Sound 8", "Sound 9", "Sound 10", "Sound 11", "Sound 12", "Sound 13", "Sound 14", "Sound 15",
    "Sound 16", "Snare Roll", "Tom Roll", "Organ", "Guitar",
}

-- The drum in a sound's name, first match first: parts it has when the spaces are taken out, or whole words
local DRUMS = {
    { "Snare Roll", Parts = { "snareroll" } },
    { "Tom Roll", Parts = { "tomroll" } },
    { "Kick", Parts = { "kick", "bassdrum" }, Words = { "bd" } },
    { "Snare", Parts = { "snare" }, Words = { "sd", "snr" } },
    { "Rim", Parts = { "rimshot", "sidestick" }, Words = { "rim" } },
    { "Clap", Parts = { "clap" }, Words = { "clp" } },
    { "Snap", Words = { "snap", "snaps" } },
    { "Open Hat", Parts = { "openhat", "openhihat", "openhh", "hatopen", "hhopen" }, Words = { "oh", "ohh" } },
    { "Closed Hat", Parts = { "closedhat", "closedhihat", "closedhh", "hatclosed", "hhclosed" }, Words = { "ch", "chh" } },
    { "Hi-Hat", Parts = { "hihat" }, Words = { "hat", "hats", "hh" } },
    { "Ride", Words = { "ride" } },
    { "Crash", Parts = { "crash" } },
    { "Cymbal", Parts = { "cymbal" }, Words = { "cym" } },
    { "Low Tom", Words = { "low tom", "lowtom", "tom low", "tom lo" } },
    { "Mid Tom", Words = { "mid tom", "midtom", "tom mid" } },
    { "High Tom", Words = { "high tom", "hi tom", "hightom", "hitom", "tom high", "tom hi" } },
    { "Tom", Words = { "tom", "toms" } },
    { "Shaker", Parts = { "shaker" }, Words = { "shk" } },
    { "Tambourine", Parts = { "tambourine" }, Words = { "tamb" } },
    { "Cowbell", Parts = { "cowbell" } },
    { "Conga", Words = { "conga", "congas" } },
    { "Bongo", Words = { "bongo", "bongos" } },
    { "Clave", Words = { "clave", "claves" } },
    { "Woodblock", Parts = { "woodblock" } },
    { "Triangle", Words = { "triangle" } },
    { "Perc", Parts = { "percussion" }, Words = { "perc" } },
    { "Bass", Words = { "bass" } },
    { "Organ", Words = { "organ" } },
    { "Guitar", Parts = { "guitar" }, Words = { "gtr" } },
    { "Synth", Words = { "synth" } },
    { "Chord", Words = { "chord", "chords" } },
    { "Lead", Words = { "lead" } },
    { "Vocal", Words = { "vocal", "vocals", "vox" } },
    { "FX", Words = { "fx", "sfx" } },
    { "Loop", Words = { "loop" } },
}

------------------------------------------------------------------------------------------------------------------------

-- The channel name for a sound: the drum in its own name, or else its number, which counts from 0 here
function NightjarSendGroup.nameFor(Name, Number)

    local Split = string.gsub(Name or "", "(%l)(%u)", "%1 %2")      -- "TomRoll" is two words
    local Words = " "..string.gsub(string.lower(Split), "%A+", " ").." "
    local Joined = string.gsub(Words, " ", "")
    Words = string.gsub(Words, " +", " ")
    for _, Drum in ipairs(DRUMS) do
        for _, Part in ipairs(Drum.Parts or {}) do
            if string.find(Joined, Part, 1, true) then
                return Drum[1]
            end
        end
        for _, Word in ipairs(Drum.Words or {}) do
            if string.find(Words, " "..Word.." ", 1, true) then
                return Drum[1]
            end
        end
    end
    return "Sound "..(Number + 1)

end

------------------------------------------------------------------------------------------------------------------------
-- Looking things up. Each function starts from the song again: nothing it returns may be kept.
------------------------------------------------------------------------------------------------------------------------

local function getGroup(Index)

    local Song = NI.DATA.StateHelper.getFocusSong(App)
    local Groups = Song and Song:getGroups()
    return Groups and Index and Index < Groups:size() and Groups:at(Index) or nil

end

local function getSound(GroupIndex, SoundIndex)

    local Group = getGroup(GroupIndex)
    local Sounds = Group and Group:getSounds()
    return Sounds and SoundIndex < Sounds:size() and Sounds:at(SoundIndex) or nil

end

local function getSlots(Sound)

    local Chain = Sound and Sound:getChain()
    return Chain and Chain:getSlots()

end

-- "nightjarsend" for a plug-in called "Nightjar Send"
local function keyOf(Name)

    return (string.gsub(string.lower(Name or ""), "%A", ""))

end

local function getKey(Slot)

    local Module = Slot and Slot:getModule()
    local Info = Module and Module:getInfo()
    if not Info or Info:getId() ~= NI.DATA.ModuleInfo.ID_PLUGINHOST then
        return nil
    end
    return keyOf(NI.DATA.SlotAlgorithms.getDisplayName(Slot))

end

-- The slot of the first Send of a sound and its index, and whether the sound has any Nightjar plug-in
local function findSend(Slots)

    local HasAny = false
    for Index = 0, (Slots and Slots:size() or 0) - 1 do
        local Slot = Slots:at(Index)
        local Key = getKey(Slot)
        if Key == "nightjarsend" then
            return Slot, Index, true
        end
        HasAny = HasAny or Key == "nightjarreceive"
    end
    return nil, nil, HasAny

end

local function getText(Param)

    return Param and NI.GUI.ParameterWidgetHelper.getValueString(Param, false) or ""

end

-- What is in a sound, in order: "Sampler, Nightjar Send". Without leaves out one index.
local function listSlots(Slots, Without)

    local Names = {}
    for Index = 0, Slots:size() - 1 do
        if Index ~= Without then
            Names[#Names + 1] = NI.DATA.SlotAlgorithms.getDisplayName(Slots:at(Index)) or "?"
        end
    end
    return table.concat(Names, ", ")

end

-- The Enable or the Sound Name of a Send. A Send from before Sound Name has none.
local function getEnable(Slot)

    return Slot:getModule():getParameter(0, 0, 0)

end

local function getSoundName(Slot)

    local Module = Slot:getModule()
    if Module:getNumPages(0) < 2 then
        return nil
    end
    local Param = Module:getParameter(0, 1, 3)
    return Param and string.find(keyOf(NI.GUI.ParameterWidgetHelper.getParameterName(Param)), "sound", 1, true) and Param or nil

end

local function isMarked(Slot)

    local Param = getSoundName(Slot)
    return Param ~= nil and getText(Param) ~= "Off"

end

-- Where a Sound Name is in NAMES. A second Kick shows as "Kick 2", and "Sound 1" must not pass for "Sound 1 2".
local function getNameIndex(Text)

    local Found = nil
    for Index, Name in ipairs(NAMES) do
        if Text == Name then
            return Index
        end
        if string.match(Text, "^"..string.gsub(Name, "%-", "%%-").." %d+$") then
            Found = Index
        end
    end
    return Found

end

-- The Nightjar Send among the installed plug-ins, as Maschine's own plug-in page finds what it loads
local function findDescriptor()

    local Skip = NI.HOSTING.PluginFilter
    local Filter = Skip.SKIP_NOT_EFFECT_PLUGINS | Skip.SKIP_NOT_VST3_PLUGINS
    local Plugins = NI.DATA.PluginHelper
    local Vendors = Plugins.getVendors(Filter)
    for Number = 0, Vendors:size() - 1 do
        local Vendor = Vendors:at(Number)
        for Index = 0, Plugins.getValidPluginDescriptorsByVendorSize(Vendor, Filter) - 1 do
            if keyOf(Plugins.getValidPluginDescriptorByVendorName(Vendor, Filter, Index)) == "nightjarsend" then
                return Plugins.getValidPluginDescriptorByVendor(Vendor, Filter, Index)
            end
        end
    end

end

------------------------------------------------------------------------------------------------------------------------
-- The exact name. A plug-in takes only numbers, so the name goes into a file that a new Send looks for when it starts
-- (plugins/linksend/SoundName.h). It shows in place of the name from the list, which stays when this does not work.
------------------------------------------------------------------------------------------------------------------------

local NAME_FILE = "/run/media/mmcblk0p1/Native Instruments/Nightjar Sound Name.txt"

-- Writes the name, or takes the file away without one
local function setNameFile(Name, Exact)

    local Ok, Error = pcall(function()
        if not Name then
            local File = io.open(NAME_FILE, "r")
            if File then
                File:close()
                if not os.remove(NAME_FILE) then
                    File = assert(io.open(NAME_FILE, "w"))      -- empty does as well
                    File:close()
                end
            end
            return
        end
        local File = assert(io.open(NAME_FILE, "w"))
        File:write(Name, "\n", (string.gsub(Exact, "%c", " ")), "\n")
        File:close()
    end)
    if not Ok then
        NightjarSendGroup.trace("  name file: "..tostring(Error))
    end

end

------------------------------------------------------------------------------------------------------------------------
-- What the button can do
------------------------------------------------------------------------------------------------------------------------

-- For the focused group: its index, the sounds that lack a Send, and those with one that was added here
local function look()

    local GroupIndex = NI.DATA.StateHelper.getFocusGroupIndex(App)
    local Group = getGroup(GroupIndex)
    local Sounds = Group and Group:getSounds()
    local Lacking, Added = {}, {}
    for Index = 0, (Sounds and Sounds:size() or 0) - 1 do
        local Slots = getSlots(Sounds:at(Index))
        if Slots and Slots:size() > 0 then
            local Send, _, HasAny = findSend(Slots)
            if Send and isMarked(Send) then
                Added[#Added + 1] = Index
            elseif not HasAny then
                Lacking[#Lacking + 1] = Index
            end
        end
    end
    return Group and GroupIndex, Lacking, Added

end

-- The text of the button, and whether it is lit. Shown with SHIFT, and always while it works or has something to say.
function NightjarSendGroup.getButton(Shift)

    local Run = NightjarSendGroup.Run
    if Run then
        return "STOP "..Run.At.."/"..#Run.Sounds, true
    end
    if NightjarSendGroup.Message then
        return NightjarSendGroup.Message, false
    end
    if not Shift then
        return nil
    end
    local GroupIndex, Lacking, Added = look()
    if not GroupIndex or #Lacking + #Added == 0 then
        return "", false
    end
    local Label = NI.DATA.Group.getLabel(GroupIndex)
    return (#Lacking > 0 and "SEND " or "UNSEND ")..Label, #Lacking == 0

end

local function setFocusSound(GroupIndex, SoundIndex)

    local Group, Sound = getGroup(GroupIndex), getSound(GroupIndex, SoundIndex)
    if Sound then
        NI.DATA.GroupAccess.setFocusSound(App, Group, Sound, false)
    end

end

local function finish(Message)

    local Run = NightjarSendGroup.Run
    NightjarSendGroup.Run = nil
    if Run and Run.Adding then
        setNameFile(nil)
    end
    if Run and Run.FocusSound and NI.DATA.StateHelper.getFocusGroupIndex(App) == Run.Group then
        local Ok, Error = pcall(setFocusSound, Run.Group, Run.FocusSound)
        if not Ok then
            NightjarSendGroup.trace("  focus: "..tostring(Error))
        end
    end
    NightjarSendGroup.Message, NightjarSendGroup.MessageSteps = Message, MESSAGE_STEPS
    if Run then
        NightjarSendGroup.trace("send group ended: "..Message..", "..Run.Done.." of "..#Run.Sounds.." sounds")
    end

end

-- Starts, or stops what runs. What was done before a stop stays.
function NightjarSendGroup.press()

    if NightjarSendGroup.Run then
        finish("STOPPED")
        return
    end
    NightjarSendGroup.Message = nil
    local GroupIndex, Lacking, Added = look()
    if not GroupIndex or #Lacking + #Added == 0 then
        return
    end
    local Adding = #Lacking > 0
    NightjarSendGroup.Run = { Group = GroupIndex, Adding = Adding, Sounds = Adding and Lacking or Added, At = 1, Done = 0,
                              Step = "start", Wait = 0, Focused = 0,
                              FocusSound = NI.DATA.StateHelper.getFocusSoundIndex(App) }
    NightjarSendGroup.trace("send group "..NI.DATA.Group.getLabel(GroupIndex)..": "..(Adding and "add to " or "remove from ")
        ..#NightjarSendGroup.Run.Sounds.." sounds")
    if Adding and not findDescriptor() then
        finish("NO PLUG-IN")
    end

end

function NightjarSendGroup.stop()

    if NightjarSendGroup.Run then
        finish("STOPPED")
    end
    NightjarSendGroup.Message = nil

end

------------------------------------------------------------------------------------------------------------------------
-- The work
------------------------------------------------------------------------------------------------------------------------

local function nextSound(Run, Done)

    Run.Done = Run.Done + (Done and 1 or 0)
    if Run.At >= #Run.Sounds then
        finish(Run.Done == #Run.Sounds and "DONE" or "DONE "..Run.Done.."/"..#Run.Sounds)
        return
    end
    Run.At, Run.Step, Run.Wait, Run.Focused = Run.At + 1, "start", SETTLE_STEPS, 0

end

local STEPS = {}

function STEPS.start(Run, Sound, Slots)

    local Send, Index, HasAny = findSend(Slots)
    if not Run.Adding then
        if Send and isMarked(Send) then
            NI.DATA.ChainAccess.removeSlot(App, Slots, Send)
            NightjarSendGroup.trace("  removed slot "..Index.." from sound "..(Run.Sounds[Run.At] + 1))
            nextSound(Run, true)
        else
            nextSound(Run, false)
        end
        return
    end

    if HasAny or Slots:size() == 0 then
        nextSound(Run, false)       -- it changed since the button was pressed
        return
    end
    -- As Maschine's plug-in page adds one: no slot to replace, and the last argument asks for a new one, which comes
    -- after the plug-in in focus
    local Focus = Slots:getFocusObject()
    Run.Focus = Focus and Slots:calcIndex(Focus) or nil
    Run.Before = listSlots(Slots)
    NightjarSendGroup.trace("  sound "..(Run.Sounds[Run.At] + 1).." \""..(Sound:getDisplayName() or "").."\" has "..Run.Before
        ..", focus "..tostring(Run.Focus))
    NI.DATA.ChainAccess.setFocusSlot(App, Slots, Slots:at(Slots:size() - 1), false)
    Run.Name = NightjarSendGroup.nameFor(Sound:getDisplayName(), Run.Sounds[Run.At])
    Run.Exact = Sound:getDisplayName() or ""
    setNameFile(Run.Name, Run.Exact ~= "Off" and Run.Exact or "")       -- a Send that says Off is not marked
    NI.DATA.PluginHelper.createPluginModule(App, findDescriptor(), Sound:getChain(), nil, false, true)
    Run.Step, Run.Waited = "appear", 0

end

function STEPS.appear(Run, Sound, Slots)

    local Send, Index = findSend(Slots)
    if not Send then
        Run.Waited = Run.Waited + 1
        if Run.Waited > WAIT_STEPS then
            finish("FAILED")
        end
        return
    end
    NightjarSendGroup.trace("  now "..listSlots(Slots)..", after "..Run.Waited.." steps")
    if listSlots(Slots, Index) ~= Run.Before then
        NightjarSendGroup.trace("  the sound lost something")
        finish("CHECK "..(Run.Sounds[Run.At] + 1))
        return
    end
    if Index ~= Slots:size() - 1 then
        NightjarSendGroup.trace("  not at the end: taken off again")
        NI.DATA.ChainAccess.removeSlot(App, Slots, Send)
        finish("FAILED")
        return
    end
    -- The sound shows its instrument again, not the new Send
    if Run.Focus and Run.Focus < Index then
        NI.DATA.ChainAccess.setFocusSlot(App, Slots, Slots:at(Run.Focus), false)
    end
    Run.Turns, Run.Fine, Run.Way = 0, false, nil
    Run.Step = "name"

end

-- Turns Sound Name until it shows the name. The knob's steps are Maschine's, so it goes by the text and not by a count.
function STEPS.name(Run, Sound, Slots)

    local Send = findSend(Slots)
    local Param = Send and getSoundName(Send)
    if not Param then
        NightjarSendGroup.trace("  no Sound Name: this Send is older")
        Run.Step = "enable"
        return
    end
    local Want = getNameIndex(Run.Name)
    for _ = 1, TURNS_PER_STEP do
        local Text = getText(Param)
        local Now = getNameIndex(Text)
        if not Now or Text == Run.Exact and Text ~= "Off" or Now == Want or Run.Turns >= MOST_TURNS then
            NightjarSendGroup.trace("  named "..Text..", wanted "..Run.Exact.." or "..Run.Name..", "..Run.Turns.." turns")
            Run.Step = "enable"
            return
        end
        local Way = Now < Want and 1 or -1
        Run.Fine = Run.Fine or Run.Way ~= nil and Way ~= Run.Way      -- it went past the name: smaller steps
        Run.Way, Run.Turns = Way, Run.Turns + 1
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, Way, Run.Fine, false)
    end

end

-- On last, so that others see the channel with its name from the start
function STEPS.enable(Run, Sound, Slots)

    local Send = findSend(Slots)
    local Param = Send and getEnable(Send)
    if Param then
        NI.DATA.ParameterAccess.addParameterWheelDelta(App, Param, 200, true, false)
    end
    Run.Step, Run.Waited = "check", 0

end

function STEPS.check(Run, Sound, Slots)

    local Send = findSend(Slots)
    local Text = Send and getText(getEnable(Send)) or "missing"
    Run.Waited = Run.Waited + 1
    if Text == "On" or Run.Waited > ON_STEPS then
        NightjarSendGroup.trace("  Enable is "..Text)
        if Text == "On" then
            nextSound(Run, true)
        else
            finish("FAILED")        -- the next ones would not come on either
        end
    end

end

-- One step, about ten times a second
function NightjarSendGroup.step()

    local Run = NightjarSendGroup.Run
    if not Run then
        if NightjarSendGroup.Message then
            NightjarSendGroup.MessageSteps = NightjarSendGroup.MessageSteps - 1
            if NightjarSendGroup.MessageSteps <= 0 then
                NightjarSendGroup.Message = nil
            end
        end
        return
    end
    if Run.Wait > 0 then
        Run.Wait = Run.Wait - 1
        return
    end
    local Index = Run.Sounds[Run.At]
    local Sound = getSound(Run.Group, Index)
    local Slots = getSlots(Sound)
    if not Slots or NI.DATA.StateHelper.getFocusGroupIndex(App) ~= Run.Group then
        finish("STOPPED")           -- another project or group, or the group is gone
        return
    end
    if NI.DATA.StateHelper.getFocusSoundIndex(App) ~= Index and Run.Focused < MOST_FOCUS then
        Run.Focused = Run.Focused + 1
        local Ok, Error = pcall(setFocusSound, Run.Group, Index)
        if not Ok then
            NightjarSendGroup.trace("  error in focus: "..tostring(Error))
            finish("FAILED")
        end
        return                      -- Maschine takes note of it first
    end
    local Ok, Error = pcall(STEPS[Run.Step], Run, Sound, Slots)
    if not Ok then
        NightjarSendGroup.trace("  error in "..Run.Step..": "..tostring(Error))
        finish("FAILED")
    end

end
