# Third-party parts and marks

| Part | Where | Terms |
|---|---|---|
| Ableton Link | Fetched by `scripts/setup.sh`. `patches/link-5.0b4.patch` and two changed headers in `tests/mac/local-only/` are here | GPL 2 or later, or a commercial licence from Ableton |
| NI's Maschine+ plug-in examples | Fetched by `scripts/setup.sh`. `patches/ni-examples.patch` is here. Send is based on the structure of their Spur example | MIT, Copyright (c) 2026 inMusic NI GmbH |
| NI's panel example | `panel/NightjarPanelPage.lua` and `panel/make_overlay.py` are changed versions of it | Apache License 2.0 |
| VST3 SDK | Fetched during the build | MIT, Steinberg Media Technologies GmbH |
| Espressif's port of asio, and sock_utils | Fetched by `esp32/setup.sh`, only for the ESP32-S3 receiver | Boost Software License 1.0, Apache License 2.0 |
| ESP-IDF | Installed separately, only for the ESP32-S3 receiver | Mostly Apache License 2.0. Its Wi-Fi libraries come without source, so check the GPL before you hand out built firmware |
| Ableton Link badge | `panel/ableton-link-badge-black.png`, and inside the panel pictures | A mark of Ableton AG, not covered by this project's licences. Ableton's guidelines apply |
| Nightjar logo | `panel/nightjar-logo.png` and `panel/nightjar-logo-flat.png`, its bird in `drop/web/bird.png` and `drop/web/index.html`, and inside the pictures of the panels, the mixer and Drop | Nightjar Solutions, all rights reserved, not covered by this project's licences |

**Not in this repository:** Maschine's own scripts and stylesheets. `panel/make_overlay.py` makes changed copies of three of them from an export of your own device. Those copies stay NI's: don't publish them.

## Before making this public

Checked in December 2026. This is a reading of the published rules, not legal advice.

- **Names.** [Ableton's guidelines](https://www.ableton.com/en/legal/branding-trademark-guidelines/) don't allow its word marks in a product name, and "Link" is one of them. So the plug-ins are called Nightjar Send and Nightjar Receive. A phrase that states compatibility is allowed, such as "for use with Ableton Link", if it is less prominent than the product name. No trademark search was done for "Nightjar".
- **Name the technology in full.** In text, write "Ableton Link", as two words and not in capitals.
- **The badge may stay.** The guidelines that come with Link recommend it for promoting the integration. Don't change it, keep its outline, don't use it in place of text, and keep it away from the Ableton logo. Don't use it as the plug-in's own logo.
- **"M+" and "Maschine+":** no public rules from Native Instruments were found. Maschine is a trademark of inMusic NI GmbH. Use "for Maschine+" as a description only, and ask them about anything more.
- **Source:** a published plug-in must come with its complete source under the GPL, including the patched Link, unless Ableton grants another licence.
