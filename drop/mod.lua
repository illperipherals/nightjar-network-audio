-- SPDX-License-Identifier: Apache-2.0
-- Nightjar Drop as a mod for the shared loader (github.com/illperipherals/maschine-mod-loader): people on the network
-- send samples to a queue, and SHIFT + SAMPLE opens and closes the page that puts them on pads.
return { id = "nightjar-drop", name = "Nightjar Drop", version = "0.7.1", api = 1, setup = function(mods)
    local page = mods.page{ module = "Scripts/Mods/nightjar-drop/NightjarDropPage", class = "NightjarDropPage",
                            ready = function() NightjarDropPage.trace, NightjarFindPath.trace = mods.trace, mods.trace end }
    mods.shiftButton("BUTTON_SAMPLE", function(pressed)
        if not pressed then return end
        local top = NHLController:getPageStack():getTopPage()
        if top == page.id and NightjarDropPage.Showing then page.close() else page.open() end
    end)
end }
