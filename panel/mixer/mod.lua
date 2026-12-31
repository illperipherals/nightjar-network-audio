-- SPDX-License-Identifier: Apache-2.0
-- Nightjar's network mixer as a mod for the shared loader (github.com/illperipherals/maschine-mod-loader).
-- SHIFT + MIXER opens and closes it. In it, SHIFT and the first five buttons: send every sound of the focused group, all
-- Sends on or off, record stems, tracks in Live for the focused group, and Link.
return { id = "nightjar-mixer", name = "Nightjar mixer", version = "0.8.1", api = 1, setup = function(mods)
    local page = mods.page{ module = "Scripts/Mods/nightjar-mixer/NightjarMixerPage", class = "NightjarMixerPage",
                            ready = function()
                                NightjarMixerPage.trace, NightjarSendGroup.trace = mods.trace, mods.trace
                                NightjarSoundColors.trace = mods.trace
                            end }
    mods.shiftButton("BUTTON_MIX", function(pressed)
        if not pressed then return end
        local top = NHLController:getPageStack():getTopPage()
        if top == page.id and NightjarMixerPage.Showing then page.close() else page.open() end
    end)
end }
