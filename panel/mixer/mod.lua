-- SPDX-License-Identifier: Apache-2.0
-- Nightjar's network mixer as a mod for the shared loader (github.com/illperipherals/maschine-mod-loader).
-- SHIFT + MIXER opens and closes it. It is the view LIVE of the Nightjar page; Nightjar Drop has SOUNDS and CROWD.
return { id = "nightjar-mixer", name = "Nightjar mixer", version = "0.10.0", api = 1, setup = function(mods)
    local page
    -- The focused plug-in's front panel, from the mod nightjar-panel or from make_overlay.py. Its BACK returns here
    local function openPanel()
        local panel, script = mods.focusPanel and mods.focusPanel(), rawget(_G, "NightjarPanelPage")
        if panel then
            panel.open()
        elseif script and script.getFocusPanel() then
            script.open()
        else
            return false
        end
        -- All mods share one page id, so the panel has replaced the mixer. With an id of its own it lies on top of it
        if script and script.PageID == page.id then script.Return = mods.nightjar.live end
        return true
    end
    page = mods.page{ module = "Scripts/Mods/nightjar-mixer/NightjarMixerPage", class = "NightjarMixerPage",
                            ready = function()
                                NightjarMixerPage.trace, NightjarSendGroup.trace = mods.trace, mods.trace
                                NightjarSoundColors.trace, NightjarSendBoard.trace = mods.trace, mods.trace
                                NightjarMixerPage.Views = mods.nightjar
                                NightjarMixerPage.openPanel = openPanel
                            end }
    mods.nightjar = mods.nightjar or {}         -- how to open each view, for the buttons 1 to 3 of all of them
    mods.nightjar.live = function() if page.instance then page.open() end end
    -- On every page: a muted sound mutes its Send
    mods.wrap("Scripts/Maschine/HardwareControllerBase", "onControllerTimer", function(next)
        next()
        if page.instance then page.instance:watch() end
    end)
    mods.shiftButton("BUTTON_MIX", function(pressed)
        if not pressed then return end
        local top = NHLController:getPageStack():getTopPage()
        if top == page.id and NightjarMixerPage.Showing then page.close() else page.open() end
    end)
end }
