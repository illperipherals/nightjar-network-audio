-- SPDX-License-Identifier: Apache-2.0
------------------------------------------------------------------------------------------------------------------------
-- A path as Maschine's functions want it, for a file on the card.
--
-- A script can't make an NI.UTILS.Path from a text: NI.UTILS.Path(text) was tried on a Maschine+ and loads nothing. But
-- the entries of Maschine's own file browser carry one. So this walks that browser, which stays out of sight, folder by
-- folder to the file, a few entries at a time: a script that takes long holds up the controller.
------------------------------------------------------------------------------------------------------------------------

NightjarFindPath = { trace = function() end, note = function() end }

local CARD = "SD Card"          -- the browser's root holds this one entry on a Maschine+, for the folder where the card is mounted
local MOVES = 12                -- entries in one step
local WAIT_STEPS = 10           -- for a folder to show its first entry
local MAX_MOVES = 4000          -- in one folder

local function getName(Browser)

    if not Browser:hasValidSelectedItem() and not Browser:canGoToSelectedItem() then
        return nil
    end
    local Entry = Browser:getSelectedItem()
    return Entry and tostring(Entry:getName()) or nil

end

local function start(Controller, File)

    NightjarFindPath.note("file browser")
    local Page = Controller:getPage(NI.HW.PAGE_FILE_BROWSER_DIALOG)
    local Browser = Page.ColumnFileBrowser
    local Search = { Browser = Browser, Parts = {}, Seen = {}, Known = {} }
    for Part in string.gmatch(File, "[^/]+") do
        Search.Parts[#Search.Parts + 1] = Part
    end
    Browser:setDirectoriesOnly(false)       -- the dialog sets this itself each time that it opens
    NightjarFindPath.note("to the root")
    Browser:goToRoot()
    return Search

end

-- The part that an entry stands for. The first one may lie anywhere on the way: the browser shows the card by a name of
-- its own, and not the folders above it
local function match(Search, Name)

    local From, To = Search.At or 1, Search.At or #Search.Parts
    for Index = To, From, -1 do
        local Part = Search.Parts[Index]
        if Name == Part or Index == #Search.Parts and Name..".wav" == Part then
            return Index
        end
    end

end

local function enter(Search, Index)

    NightjarFindPath.note("into "..tostring(Index and Search.Parts[Index] or CARD))
    Search.Browser:goToSelectedItem()
    Search.At = Index and Index + 1
    Search.First, Search.Last, Search.Down, Search.Waited, Search.Moves = nil, nil, nil, nil, nil
    Search.Seen, Search.Known = {}, {}

end

local function fail(Search)

    local Where = Search.At and Search.Parts[Search.At] or "the card"
    NightjarFindPath.trace("  file browser: no "..Where.." among "..table.concat(Search.Seen, ", "))
    return true, nil, "No "..Where.." in "..(#Search.Seen > 0 and table.concat(Search.Seen, ", ") or "an empty list")

end

local function step(Search)

    local Browser = Search.Browser
    for _ = 1, MOVES do
        local Name = getName(Browser)
        if not Name then
            Search.Waited = (Search.Waited or 0) + 1
            if Search.Waited > WAIT_STEPS then
                return fail(Search)
            end
            return false
        end
        local Index = match(Search, Name)
        if Index == #Search.Parts then
            NightjarFindPath.note("path of "..Name)
            return true, Browser:getSelectedItem():getPath()
        elseif (Index or Name == CARD and not Search.OnCard) and Browser:canGoToSelectedItem() then
            Search.OnCard = true
            enter(Search, Index)
            return false
        end
        -- Up to the first entry, then down to the last. At an end the name stays; a list that goes round comes back to its start
        Search.Moves = (Search.Moves or 0) + 1
        if Name == Search.Last and not Search.Down then
            Search.Down, Search.Last = true, nil
        elseif Name == Search.Last or Name == Search.First and not Search.Down and Search.Moves > 1 or Search.Moves > MAX_MOVES then
            return fail(Search)
        else
            Search.First, Search.Last = Search.First or Name, Name
            if #Search.Seen < 30 and not Search.Known[Name] then
                Search.Known[Name] = true
                Search.Seen[#Search.Seen + 1] = Name
            end
        end
        Browser:selectPrevNextItem(Search.Down or false)
    end
    return false

end

-- Begins a search, for NightjarFindPath.step until that says that it is over
function NightjarFindPath.start(Controller, File)

    local Ok, Search = pcall(start, Controller, File)
    return Ok and Search or { Error = tostring(Search) }

end

-- One step: whether the search is over, then the path or nil, then why there is none
function NightjarFindPath.step(Search)

    local Ok, Over, Path, Why = not Search.Error, Search.Error, nil, nil
    if Ok then
        Ok, Over, Path, Why = pcall(step, Search)
    end
    if not Ok then
        NightjarFindPath.trace("  file browser: "..tostring(Over))
        return true, nil, "Maschine's browser can't be used"
    end
    return Over, Path, Why

end
