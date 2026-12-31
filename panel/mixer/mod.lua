-- SPDX-License-Identifier: Apache-2.0
-- Nightjar's network mixer as a mod for the shared loader (github.com/illperipherals/maschine-mod-loader).
-- SHIFT + MIXER opens and closes it. It is the view LIVE of the Nightjar page; Nightjar Drop has SOUNDS and CROWD.
return { id = "nightjar-mixer", name = "Nightjar mixer", version = "0.9.0", api = 1, setup = function(mods)
    local page = mods.page{ module = "Scripts/Mods/nightjar-mixer/NightjarMixerPage", class = "NightjarMixerPage",
                            ready = function()
                                NightjarMixerPage.trace, NightjarSendGroup.trace = mods.trace, mods.trace
                                NightjarSoundColors.trace = mods.trace
                                NightjarMixerPage.Views = mods.nightjar
                            end }
    mods.nightjar = mods.nightjar or {}         -- how to open each view, for the buttons 1 to 3 of all of them
    mods.nightjar.live = function() if page.instance then page.open() end end
    mods.shiftButton("BUTTON_MIX", function(pressed)
        if not pressed then return end
        local top = NHLController:getPageStack():getTopPage()
        if top == page.id and NightjarMixerPage.Showing then page.close() else page.open() end
    end)
end }
