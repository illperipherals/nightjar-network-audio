-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- What the mixer and the Sends tell each other (plugins/linksend/SendBoard.h). A plug-in can't see that its sound is
-- muted, and a script can't see what a Send sends, so they talk through two files in memory. Nothing goes to the card.
------------------------------------------------------------------------------------------------------------------------

NightjarSendBoard = {}

NightjarSendBoard.trace = function() end        -- the loader's log, set by mod.lua

local OUT, IN = "/tmp/nightjar-mixer.txt", "/tmp/nightjar-levels.txt"
local AGAIN_TICKS = 50          -- the Sends forget a mute that isn't repeated: then these scripts are gone
local OLD_READS = 8             -- a file that stays the same for so many reads is from Sends that are gone

-- Tells the Sends which channels are muted, and whether to write their levels. It writes when something changes, and
-- again every second while there is something to say
function NightjarSendBoard.tell(Muted, Levels, Ticks)

    local Lines = {}
    for _, Channel in ipairs(Muted) do
        Lines[#Lines + 1] = "muted "..string.gsub(Channel, "%c", " ").."\n"
    end
    table.sort(Lines)
    local Text = (Levels and "levels\n" or "")..table.concat(Lines).."end\n"
    if Text == NightjarSendBoard.Said and (Text == "end\n" or Ticks - NightjarSendBoard.SaidAt < AGAIN_TICKS) then
        return
    end
    NightjarSendBoard.Said, NightjarSendBoard.SaidAt = Text, Ticks
    -- The time makes it differ from the count of the scripts before a RELOAD
    NightjarSendBoard.Count = (NightjarSendBoard.Count or os.time() % 1000000 * 1000) + 1
    local Ok, Error = pcall(function()
        local File = assert(io.open(OUT..".new", "w"))
        File:write("nightjar 1 ", string.format("%d", NightjarSendBoard.Count), "\n", Text)
        File:close()
        assert(os.rename(OUT..".new", OUT))
    end)
    if not Ok and not NightjarSendBoard.Failed then
        NightjarSendBoard.Failed = true         -- once is enough for the log
        NightjarSendBoard.trace("mute file: "..tostring(Error))
    end

end

-- The levels of the Sends that are on, by channel: {left, right} in dB. Empty when there are none or they are old
function NightjarSendBoard.read()

    local File = io.open(IN, "r")
    local Text = File and File:read("*a") or ""
    if File then
        File:close()
    end
    local Count = string.match(Text, "^(%d+)\n")
    if not Count or not string.find(Text, "\nend\n$") then
        NightjarSendBoard.Levels = {}
    elseif Count ~= NightjarSendBoard.Seen then
        NightjarSendBoard.Seen, NightjarSendBoard.Same, NightjarSendBoard.Levels = Count, 0, {}
        for Left, Right, Channel in string.gmatch(Text, "(%d+) (%d+) ([^\n]+)") do
            NightjarSendBoard.Levels[Channel] = { -Left / 10, -Right / 10 }
        end
    else
        NightjarSendBoard.Same = NightjarSendBoard.Same + 1
        if NightjarSendBoard.Same >= OLD_READS then
            NightjarSendBoard.Levels = {}
        end
    end
    return NightjarSendBoard.Levels

end
