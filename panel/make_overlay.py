#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Based on the panel example in Native Instruments' maschine-plus skills; changed by Nightjar Solutions.
"""Adds the PANEL page to a Custom Resources overlay:

    python3 make_overlay.py <Built-in/version> <Custom/version>

Writes NightjarPanelPage.lua, the stylesheet NightjarPanelPage.txt and the pictures, and patches three built-in files
(taken from Custom if it already has them, else from Built-in):

- the controller registers the page on a page id that nothing else uses;
- the plug-in page (ControlPageMK3.lua) shows PANEL on button 4 for a plug-in that has a panel;
- the skin's root imports the stylesheet.

Other people's panels stay. NI's example, and instruments made from it, call their page PanelPage and replace each other's
files. So everything here has a name of its own, and the plug-in page is not rewritten: a block at its end wraps what is
there, factory or changed, and steps in only for our plug-ins. If another installer replaces ControlPageMK3.lua or the
skin's root afterwards, run this script again on the Custom folder as it is then.

The pictures come from the folder `pictures` next to this script; design.py draws them. Run the script again
after each EXPORT of a new Maschine version. It needs Python 3 only.

To add a panel, add an entry to PANELS and its pictures to `pictures`.
"""
import re
import shutil
import sys
from pathlib import Path

if len(sys.argv) != 3:
    sys.exit(__doc__)
here, builtin, custom = Path(__file__).resolve().parent, Path(sys.argv[1]), Path(sys.argv[2])

FRAMES, FRAME = 64, 66      # frames of a knob strip, and the size of one frame in pixels
PICTURES = "Maschine/HW/MH1071/Panel/"
PAGES = "Scripts/Maschine/MaschineMH1071/Pages/"
STYLES = "stylesheets/Maschine/HW/MaschineMH1071/"
CONTROLLER = "Scripts/Maschine/MaschineMH1071/MaschineControllerMH1071.lua"
CONTROL_PAGE = "Scripts/Maschine/MaschineMK3/Pages/ControlPageMK3.lua"

# The panels. The key is the plug-in's name as Maschine shows it, in lower case, letters and digits only.
#   background: <name>-left.png and <name>-right.png, 480 x 237 each
#   knobs:      the strip of each of the eight knobs, FRAMES frames of FRAME x FRAME pixels
#   turn:       the numbers of the knobs that change something. Their values are brass, readings are cream
PANELS = {
    "nightjarsend": {"background": "link-send",
                  "knobs": ["link-switch", "link-knob", "link-send-lamp", "link-signal", "link-knob"]
                           + ["link-none"] * 3,
                  "turn": {1, 2, 5}},
    # The second page of Send's parameters (LATER in NightjarPanelPage.lua), not a plug-in of its own
    "nightjarsendstems": {"background": "link-send-stems",
                          "knobs": ["link-switch", "link-stems-lamp", "link-none", "link-knob"] + ["link-none"] * 4, "turn": {1, 4}, "page": True},
    "nightjarreceive": {"background": "link-receive",
                     "knobs": ["link-switch"] + ["link-knob"] * 4
                              + ["link-receive-lamp", "link-none", "link-signal"],
                     "turn": {1, 2, 3, 4, 5, 7}},
    # Later pages of a plug-in's parameters (LATER in NightjarPanelPage.lua), not plug-ins of their own
    "nightjarreceivedetails": {"background": "link-receive-details", "knobs": ["link-none"] * 8,
                            "turn": set(), "page": True},
    "nightjarreceivecatch": {"background": "link-receive-catch",
                             "knobs": ["link-switch", "link-knob", "link-switch", "link-none", "link-switch", "link-stems-lamp"]
                                      + ["link-none"] * 2,
                             "turn": {1, 2, 3, 5}, "page": True},
}

BRASS, CREAM, LABEL = "rgb(255, 195, 106)", "rgb(241, 231, 204)", "rgb(193, 195, 173)"   # as in design.py

# Page ids that exist in Maschine and that no page of Maschine+ uses. The first one that the controller script does
# not register yet is taken, so the PANEL page works next to other added pages.
PAGE_IDS = ["PAGE_DEMO", "PAGE_TAP_TEMPO", "PAGE_ARPEGGIATOR"]


def source(name):
    return (custom / name if (custom / name).exists() else builtin / name).read_text(encoding="utf-8")


def write(name, text):
    (custom / name).parent.mkdir(parents=True, exist_ok=True)
    (custom / name).write_text(text, encoding="utf-8")


def patch(name, edits):
    text = source(name)
    for old, new in edits:
        if new in text:
            continue
        if text.count(old) != 1:
            sys.exit(f"{name}: expected once: {old!r}")
        text = text.replace(old, new)
    write(name, text)


# ---------------------------------------------------------------------------------------------------------------------
# The page, its stylesheet and its pictures

write(PAGES + "NightjarPanelPage.lua", (here / "NightjarPanelPage.lua").read_text(encoding="utf-8"))

RULE = "/" * 120
css = [RULE, "// NIGHTJAR PANEL PAGE (written by make_overlay.py)", RULE, "",
       "// The plug-ins that have a panel: one property panel-<key> each. The key is the plug-in's name in lower case,",
       "// letters and digits only. NightjarPanelPage.lua reads this table; the value only has to be there.",
       "Bar#NightjarPanelTable", "{", "    width: 0;", "    height: 0;"]
css += [f'    panel-{key}: url("{PICTURES}{panel["background"]}-left.png");' for key, panel in PANELS.items()]
for kind in ("icon", "logo"):
    plugins = {key: panel for key, panel in PANELS.items() if not panel.get("page")}
    css += [f'    {kind}-{key}: url("{PICTURES}{panel["background"]}-{kind}.png");' for key, panel in plugins.items()]
    extra = [f"{panel['background']}-{kind}.png" for panel in plugins.values()]
    (custom / "pictures" / PICTURES).mkdir(parents=True, exist_ok=True)
    for file in extra:
        shutil.copy(here / "pictures" / file, custom / "pictures" / PICTURES / file)
css += ["}", "",
        "Label.NightjarPanelBackground", "{", "    width: 480;", "    height: 237;", "}", "",
        "Label.NightjarPanelKnob", "{", f"    width: {FRAME};", f"    height: {FRAME};", "}", "",
        "Label.NightjarPanelValue", "{", "    width: 108;", "    height: 24;", "    font-name: $fontPragmatica;",
        "    font-size: 15;", "    foreground-color: " + CREAM + ";", "    horizontal-alignment: center;",
        "    vertical-alignment: center;", "}", ""]
css += ["Label.NightjarPanelMeter", "{", "    width: 330;", "    height: 15;", f'    image: url("{PICTURES}link-meter.png");',
        f"    animations: {FRAMES};", "}", ""]
# the row in the format of Maschine's own info bar: the values of stylesheets/Shared/HW/MaschineStudio/Panels/InfoBar.txt
def info(name, width, height, size, align, vertical, *colors):
    return [f"Label.{name}", "{", f"    width: {width};", f"    height: {height};", "    font-name: $fontPragmatica;",
            f"    font-size: {size};", f"    horizontal-alignment: {align};", f"    vertical-alignment: {vertical};",
            *(f"    {color};" for color in colors), "}", ""]
css += info("NightjarPanelWhereNumber", 24, 24, 13, "center", "center", "background-color-palette: 2", "foreground-color: $colorBlack")
css += info("NightjarPanelWhereName", 118, 18, 14, "left", "bottom", "foreground-color-palette: 1", "foreground-color: $colorWhite")
css += info("NightjarPanelCpu", 46, 18, 14, "right", "bottom", "foreground-color: $colorWhite")
css += info("NightjarPanelCpuTitle", 28, 16, 11, "right", "bottom", "foreground-color: $colorWhite50")
css += info("NightjarPanelPageNumber", 60, 16, 11, "right", "bottom", f"foreground-color: {LABEL}")
css += info("NightjarPanelMeterTitle", 112, 16, 11, "left", "bottom", f"foreground-color: {LABEL}")
css += ["Label.NightjarPanelCpu[high=yes] { foreground-color: rgb(240, 76, 64); }", "",
        "// Long values in a smaller size, so that they fit the value window",
        "// (a rule with a font size needs the font name too, or Maschine falls back to a pixel font)",
        "Label.NightjarPanelValue[size=medium] { font-name: $fontPragmatica; font-size: 13; }",
        "Label.NightjarPanelValue[size=small] { font-name: $fontPragmatica; font-size: 11; }", ""]
pictures = {"link-meter.png"}
for key, panel in PANELS.items():
    if not re.fullmatch(r"[a-z][a-z0-9]*", key):
        sys.exit(f"{key}: a panel key starts with a letter and has lower-case letters and digits only")
    for side in ("Left", "Right"):
        file = f"{panel['background']}-{side.lower()}.png"
        pictures.add(file)
        css += [f"Label#NightjarPanelBackground{side}[panel={key}]", "{", f'    image: url("{PICTURES}{file}");', "}", ""]
    for index, strip in enumerate(panel["knobs"], 1):
        pictures.add(strip + ".png")
        # no animation-index here: a rule this specific would win over the [frame=...] rules below
        css += [f"Label#NightjarPanelKnob{index}[panel={key}]", "{", f'    image: url("{PICTURES}{strip}.png");',
                f"    animations: {FRAMES};", "}", ""]
    css += [f"Label#NightjarPanelValue{n}[panel={key}] {{ foreground-color: {BRASS if n in panel['turn'] else CREAM}; }}"
            for n in range(1, 9)] + [""]
css += ["// One rule per frame. Attribute values must be identifiers, hence f0 .. f63."]
css += [f"Label.NightjarPanelKnob[frame=f{n}] {{ animation-index: {n}; }}" for n in range(FRAMES)]
css += [f"Label.NightjarPanelMeter[frame=f{n}] {{ animation-index: {n}; }}" for n in range(FRAMES)]
write(STYLES + "NightjarPanelPage.txt", "\n".join(css) + "\n")

(custom / "pictures" / PICTURES).mkdir(parents=True, exist_ok=True)
for file in sorted(pictures):
    shutil.copy(here / "pictures" / file, custom / "pictures" / PICTURES / file)

# ---------------------------------------------------------------------------------------------------------------------
# Controller: register the page

controller = source(CONTROLLER)
found = re.search(r'register\(NI\.HW\.(\w+), MaschineMH1071\.\."NightjarPanelPage"', controller)
if found:
    page_id = found.group(1)
else:
    free = [name for name in PAGE_IDS if f"NI.HW.{name}" not in controller]
    if not free:
        sys.exit(f"{CONTROLLER}: the page ids {', '.join(PAGE_IDS)} are all in use")
    page_id = free[0]

REGISTER = '    self.PageManager:register(NI.HW.PAGE_POWER, MaschineMH1071.."PowerPage", "PowerPage", true)\n'
patch(CONTROLLER, [(REGISTER, REGISTER + f"""
    -- Nightjar's PANEL page, on a page id that no page of this controller uses. Guarded: a script error
    -- while the scripts load makes Maschine drop the whole Custom folder.
    if NI.HW.{page_id} then
        local PanelOk, PanelError = pcall(function()
            self.PageManager:register(NI.HW.{page_id}, MaschineMH1071.."NightjarPanelPage", "NightjarPanelPage", true)
            NightjarPanelPage.PageID = NI.HW.{page_id}
        end)
        if not PanelOk then
            print("NightjarPanelPage did not load: "..tostring(PanelError))
            self.PageManager.Pages[NI.HW.{page_id}] = nil
        end
    end
""")])

# ---------------------------------------------------------------------------------------------------------------------
# Plug-in page: PANEL on button 4, in a block at the end that wraps the functions before it

BEGIN, END = "-- NIGHTJAR PANELS BEGIN (written by make_overlay.py)", "-- NIGHTJAR PANELS END"
BLOCK = BEGIN + '''
do

-- The key of the focus plug-in's Nightjar panel (NightjarPanelPage.lua), or nil: another plug-in, channel mode, no page
local function getFocusPanel()

    local Panel = rawget(_G, "NightjarPanelPage")
    if not Panel or not MaschineHelper:isShowingPlugins() then
        return nil
    end

    local Ok, Key = pcall(Panel.getFocusPanel)
    return Ok and Key or nil

end

-- What the page did before: Maschine's own functions, or those of somebody else's panels
local setupScreenButton4 = ControlPageMK3.setupScreenButton4 or ControlPageStudio.setupScreenButton4
local onScreenButtonDefault = ControlPageMK3.onScreenButtonDefault or ControlPageStudio.onScreenButtonDefault
local onControllerTimer = ControlPageMK3.onControllerTimer or ControlPageStudio.onControllerTimer
local getFocusPluginLogoAndColor = ControlPageMK3.getFocusPluginLogoAndColor
    or ControlPageStudio.getFocusPluginLogoAndColor

------------------------------------------------------------------------------------------------------------------------

-- Button 4 is PANEL for a Nightjar plug-in, except while SHIFT is held
function ControlPageMK3:setupScreenButton4()

    setupScreenButton4(self)

    if not self.Controller:getShiftPressed() and getFocusPanel() then
        self.Screen.ScreenButton[4]:style("PANEL", "HeadButton")
        self.Screen.ScreenButton[4]:setVisible(true)
        self.Screen.ScreenButton[4]:setEnabled(true)
        self.Screen.ScreenButton[4]:setSelected(false)
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Button 4 without SHIFT opens the PANEL page. The base class would toggle the snapshot lock with it.
function ControlPageMK3:onScreenButtonDefault(ButtonIdx)

    if ButtonIdx == 4 and getFocusPanel() then
        self:hidePresets()
        NightjarPanelPage.open()
        return
    end

    onScreenButtonDefault(self, ButtonIdx)

end

------------------------------------------------------------------------------------------------------------------------

-- Maschine does not announce every text that a plug-in changes by itself (seen with a plug-in on a group), so the
-- page of a plug-in that has a panel looks five times a second and redraws the values when a text changed
function ControlPageMK3:onControllerTimer()

    if onControllerTimer then
        onControllerTimer(self)
    end

    self.NightjarTicks = (self.NightjarTicks or 0) + 1
    if self.NightjarFailed or self.NightjarTicks % 10 ~= 0 or self.SetupParametersFunc or not getFocusPanel() then
        return
    end

    local Ok, Error = pcall(function()
        local Params, Texts = {}, {}
        for Index = 1, 8 do
            -- fresh ones: those of the last update may belong to a plug-in that is gone
            local Param = NI.DATA.ParameterCache.getParameterByPosition(App, Index - 1)
            Params[Index] = Param
            Texts[Index] = Param and NI.GUI.ParameterWidgetHelper.getValueString(Param, MaschineHelper.isAutoWriting()) or ""
        end
        local Seen = table.concat(Texts, "\\n")
        if Seen ~= self.NightjarSeen then
            self.NightjarSeen = Seen
            for Index = 1, 8 do
                self.ParameterHandler.Parameters[Index] = Params[Index]
            end
            self.ParameterHandler:updateParamWidgets()
        end
    end)
    if not Ok then
        self.NightjarFailed = true -- an error must not repeat on every timer tick
        print("Nightjar polling stopped: "..tostring(Error))
    end

end

------------------------------------------------------------------------------------------------------------------------

-- Thumbnail and name of a Nightjar plug-in come from the skin; every other plug-in keeps what it had
local function getPanelPicture(Kind, SlotIndex)

    local Panel = rawget(_G, "NightjarPanelPage")
    if not Panel then
        return nil
    end

    local Ok, Picture = pcall(Panel.getPicture, Kind, SlotIndex)
    return Ok and Picture or nil

end

require "Scripts/Shared/Components/SlotStackStudio"

local getPluginPicture = SlotStackStudio.getPluginPicture

function SlotStackStudio:getPluginPicture(Index)

    return getPanelPicture("icon", Index) or getPluginPicture(self, Index)

end

function ControlPageMK3:getFocusPluginLogoAndColor()

    local Logo = getPanelPicture("logo", NI.DATA.StateHelper.getFocusSlotIndex(App))
    if Logo then
        return Logo, nil, ""
    end

    return getFocusPluginLogoAndColor(self)

end

end
''' + END + "\n"

text = source(CONTROL_PAGE)
if BEGIN in text:
    text = text[:text.index(BEGIN)] + text[text.index(END) + len(END):].lstrip("\n")
write(CONTROL_PAGE, text.rstrip("\n") + "\n\n" + BLOCK)

# ---------------------------------------------------------------------------------------------------------------------
# Skin root: import the stylesheet

IMPORT = '@import url("Maschine/HW/MaschineMH1071/PowerPage.txt");\n'
patch(STYLES + "MaschineMH1071Styles.txt", [
    (IMPORT, IMPORT + '@import url("Maschine/HW/MaschineMH1071/NightjarPanelPage.txt");\n')])

print(f"PANEL page added to {custom}: {', '.join(PANELS)}; page id NI.HW.{page_id}")
