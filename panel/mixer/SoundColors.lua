-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- Hands the colours of the sounds to the Sends, which tell them to a script in Live (plugins/linksend/SoundColor.h).
-- A plug-in doesn't know the sound it is on, so they go through a file with a line "RRGGBB channel" for each Send.
-- Only the mixer page finds the Sends, so the file is as new as the last look at the mixer.
-- A wish for a track in Live goes the same way: 01, the place in the group and the number of the colour, in place of it.
------------------------------------------------------------------------------------------------------------------------

NightjarSoundColors = {}

NightjarSoundColors.trace = function() end      -- the loader's log, set by mod.lua

local FILE = "/run/media/mmcblk0p1/Native Instruments/Nightjar Colors.txt"

-- A name for each of the 16 colours of Maschine's palette. The displays show stronger ones, and the script for Live knows
-- which of Live's colours comes closest to those. 0 is white, for no colour
local PALETTE = {
    "FF2D29", "FF652E", "FC8D0D", "FFD900", "FFFF00", "99FF00", "40FF40", "00E899", "00E8E9", "00C9FF", "3A88FF", "7763FF",
    "AE5EFF", "DB4EFF", "FF40EF", "FF3372",
}

-- Takes a list of {channel, colour index, place of the track to make or nil} and writes it, when it is the same twice in
-- a row and not what the file has. AtOnce does not wait for the second time.
function NightjarSoundColors.update(Channels, AtOnce)

    local Lines = {}
    for _, Channel in ipairs(Channels) do
        local Name, Color = string.gsub(Channel[1], "%c", " "), PALETTE[Channel[2]]
        if Color and Channel[3] then
            Color = string.format("01%02X%02X", math.min(Channel[3], 255), Channel[2] - 1)
        end
        if Name ~= "" and Color then
            Lines[#Lines + 1] = Color.." "..Name.."\n"
        end
    end
    table.sort(Lines)
    local Text = table.concat(Lines).."end\n"
    local Same = AtOnce or Text == NightjarSoundColors.Seen
    NightjarSoundColors.Seen = Text
    if not Same or Text == NightjarSoundColors.Written then
        return
    end
    NightjarSoundColors.Written = Text      -- also when it fails: once is enough for the log
    local Ok, Error = pcall(function()
        local File = assert(io.open(FILE, "w"))
        File:write(Text)
        File:close()
    end)
    NightjarSoundColors.trace(Ok and "mixer wrote the colors of "..#Lines.." channels" or "color file: "..tostring(Error))

end
