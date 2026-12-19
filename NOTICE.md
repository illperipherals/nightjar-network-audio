# Third-party parts and marks

| Part | Where | Terms |
|---|---|---|
| Ableton Link | Fetched by `scripts/setup.sh`. `patches/link-5.0b4.patch` and two changed headers in `tests/mac/local-only/` are here | GPL 2 or later, or a commercial licence from Ableton |
| NI's Maschine+ plug-in examples | Fetched by `scripts/setup.sh`. `patches/ni-examples.patch` is here. Send is based on the structure of their Spur example | MIT, Copyright (c) 2026 inMusic NI GmbH |
| NI's panel example | `panel/PanelPage.lua` and `panel/make_overlay.py` are changed versions of it | Apache License 2.0 |
| VST3 SDK | Fetched during the build | MIT, Steinberg Media Technologies GmbH |
| Ableton Link badge | `panel/ableton-link-badge-black.png`, and inside the panel pictures | A mark of Ableton AG, not covered by this project's licences. Ableton's guidelines apply |
| Nightjar logo | `panel/nightjar-logo.png`, and inside the panel pictures | Nightjar Solutions, all rights reserved, not covered by this project's licences |

**Not in this repository:** Maschine's own scripts and stylesheets. `panel/make_overlay.py` makes changed copies of three of them from an export of your own device. Those copies stay NI's: don't publish them.

## Before making this public

- Ableton's trademark guidelines may not allow "Link" in a product's name. Check them, and the terms for the badge.
- "M+" and "Maschine+" refer to NI's product. Check how they may be used.
- A published plug-in must come with its source under the GPL, unless Ableton grants another licence.
