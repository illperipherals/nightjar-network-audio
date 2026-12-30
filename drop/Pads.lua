-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Which sent sound is on which pad, and when it plays: "That's you!" on the phone that sent it.
--
-- A script is not told about the notes of a pattern, or about pads of a group that is not in focus. What it can read for every
-- sound at any time is the level at its output, as Maschine's mixer does. A sound that gets loud has started, whatever
-- played it, and a muted one stays quiet. mod.lua calls tick() from the controller's timer, whichever page shows.
--
-- As on the page, no object of Maschine is kept from one step to the next.
------------------------------------------------------------------------------------------------------------------------

NightjarDropPads = { trace = function() end, Places = {}, Ticks = 0 }

local Pads = NightjarDropPads
local LOOK_TICKS = 2            -- the controller timer runs at 50 ticks a second
local FLOOR = 0.01              -- -40 dB
local RISE = 1.5                -- from one look to the next: a new note over the rest of the last one
local GAP_LOOKS = 12            -- about half a second between two starts of the same sound
local MOST = 64                 -- pads to follow

local function getSound(Place)

    local Song = NI.DATA.StateHelper.getFocusSong(App)
    local Groups = Song and Song:getGroups()
    local Group = Groups and Place.Group < Groups:size() and Groups:at(Place.Group)
    local Sounds = Group and Group:getSounds()
    return Sounds and Place.Sound < Sounds:size() and Sounds:at(Place.Sound) or nil

end

-- What is in the sound's Sampler: false without a Sampler or sample, a name, or "" when Maschine doesn't tell
local function getSampleName(Sound)

    local Sampler = NI.DATA.StateHelper.getFocusSampler(App, Sound)
    local Zones = Sampler and Sampler:getZones()
    if not Zones or Zones:size() == 0 then
        return false
    end
    local Zone = Zones:getFocusObject()
    local Ok, Name = pcall(function() return Zone and Zone:getName() end)
    return Ok and type(Name) == "string" and string.gsub(Name, "%c", " ") or ""

end

-- The list also goes to a file, for after a RELOAD: the server keeps running and so do the pads
local function save()

    local File = Pads.File and io.open(Pads.File, "w")
    if File then
        for _, Place in ipairs(Pads.Places) do
            File:write(table.concat({ Place.Id, Place.Group, Place.Sound, Place.Name }, "\t"), "\n")
        end
        File:close()
    end

end

function Pads.start(FileName, Send)

    Pads.File, Pads.send, Pads.Places = FileName, Send, {}
    local File = io.open(FileName, "r")
    if File then
        for Line in File:lines() do
            local Id, Group, Sound, Name = string.match(Line, "^(%d+)\t(%d+)\t(%d+)\t(.*)$")
            if Id then
                Pads.Places[#Pads.Places + 1] = { Id = Id, Group = tonumber(Group), Sound = tonumber(Sound), Name = Name, Level = 0, Quiet = 0 }
            end
        end
        File:close()
    end

end

-- A new server counts its sounds from 1 again
function Pads.clear()

    Pads.Places = {}
    save()

end

-- One sound can be on several pads: it is off when the last of them has lost it
local function remove(Index)

    local Id = table.remove(Pads.Places, Index).Id
    for _, Place in ipairs(Pads.Places) do
        if Place.Id == Id then
            return
        end
    end
    Pads.send("off", Id)

end

-- After LOAD: Id is on this pad now, in place of what was there
function Pads.add(Id, Group, Sound)

    for Index = #Pads.Places, 1, -1 do
        local Place = Pads.Places[Index]
        if Place.Group == Group and Place.Sound == Sound then
            if Place.Id == Id then
                table.remove(Pads.Places, Index)
            else
                remove(Index)
            end
        end
    end
    if #Pads.Places >= MOST then
        remove(1)
    end
    local Place = { Id = Id, Group = Group, Sound = Sound, Name = "", Level = 0, Quiet = 0 }
    local Object = getSound(Place)
    Place.Name = Object and getSampleName(Object) or ""
    Pads.Places[#Pads.Places + 1] = Place
    Pads.trace("drop follows "..Id..", sample "..Place.Name)
    save()

end

-- Whether the pad still has the sound that was loaded: not after UNDO, in another project, or with another sample
local function isStillThere(Place, Sound)

    local Name = getSampleName(Sound)
    return Name and (Name == Place.Name or Name == "" or Place.Name == "")

end

function Pads.tick()

    Pads.Ticks = Pads.Ticks + 1
    if #Pads.Places == 0 or Pads.Ticks % LOOK_TICKS ~= 0 then
        return
    end
    local Started, Gone = {}, false
    for Index = #Pads.Places, 1, -1 do
        local Place = Pads.Places[Index]
        local Sound = getSound(Place)
        local Level = Sound and math.max(Sound:getLevel(0), Sound:getLevel(1)) or 0
        local Starts = Level >= FLOOR and (Place.Level < FLOOR or Level > Place.Level * RISE) and Place.Quiet == 0
        Place.Level, Place.Quiet = Level, math.max(0, Place.Quiet - 1)
        if Starts and not isStillThere(Place, Sound) then
            Pads.trace("drop: "..Place.Id.." is no longer on its pad")
            remove(Index)
            Gone = true
        elseif Starts then
            Place.Quiet = GAP_LOOKS
            Started[#Started + 1] = Place.Id
            if not Place.Heard then         -- once: the loader's log is short
                Place.Heard = true
                Pads.trace("drop hears "..Place.Id)
            end
        end
    end
    if Gone then
        save()
    end
    if #Started > 0 then
        Pads.send("played", table.concat(Started, " "))
    end

end
