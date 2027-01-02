-- SPDX-License-Identifier: Apache-2.0
-- Nightjar Drop as a mod for the shared loader (github.com/illperipherals/maschine-mod-loader): people on the network
-- send samples to a queue, and SHIFT + SAMPLE opens and closes the page that puts them on pads. It has the views SOUNDS and
-- CROWD of the Nightjar page. The network mixer has the view LIVE; each mod works without the other.
return { id = "nightjar-drop", name = "Nightjar Drop", version = "0.18.0", api = 1, setup = function(mods)
    local page = mods.page{ module = "Scripts/Mods/nightjar-drop/NightjarDropPage", class = "NightjarDropPage",
                            ready = function() NightjarDropPage.trace, NightjarFindPath.trace = mods.trace, mods.trace
                                               NightjarDropPads.trace = mods.trace
                                               NightjarDropPage.Views = mods.nightjar end }
    mods.nightjar = mods.nightjar or {}         -- how to open each view, for the buttons 1 to 3 of all of them
    for _, view in ipairs({ "sounds", "crowd" }) do
        mods.nightjar[view] = function() if page.instance then page.instance.View = view page.open() end end
    end
    -- On every page, so that a phone lights up when its sound plays
    mods.wrap("Scripts/Maschine/HardwareControllerBase", "onControllerTimer", function(next)
        next()
        local pads = rawget(_G, "NightjarDropPads")
        if pads then pads.tick() end
    end)
    mods.shiftButton("BUTTON_SAMPLE", function(pressed)
        if not pressed then return end
        local top = NHLController:getPageStack():getTopPage()
        if top == page.id and NightjarDropPage.Showing then page.close() else mods.nightjar.sounds() end
    end)
end }
