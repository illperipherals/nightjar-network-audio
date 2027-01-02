# Nightjar Send and Nightjar Receive

For Maschine+ and for use with Ableton Link. Audio over the network between a standalone **Maschine+** and other devices, such as Ableton Live 12.4, using Ableton Link Audio. By Nightjar Solutions.

Nightjar Network Audio brings together two developments in 2026: Ableton Link Audio, released with Live 12.4 on May 5, and Maschine Plus Lab, introduced with system update 2.4.0 on December 16. The former provides synchronized audio transport over a local network; the latter provides documented tools for native third-party plug-ins and hardware interface extensions. Together they make it possible for standalone Maschine+ to send and receive synchronized network audio through its own signal path, without modifying its proprietary audio engine. Nightjar is an independent implementation for use with Ableton Link. Read the [background](docs/BACKGROUND.md).

| Plug-in | Type | What it does |
|---|---|---|
| **Nightjar Send** | VST3 effect | Publishes a sound or group as a Link Audio channel. The sound still plays on the Maschine+ |
| **Nightjar Receive** | VST3 instrument | Plays a Link Audio channel in a Maschine sound |

![The front panels of both plug-ins](panel/preview.png)

Two add-ons for the Maschine+ screens look like one page with three views, and each also works alone:

- **LIVE** (SHIFT + MIXER), the [network mixer](docs/USER-GUIDE.md#the-network-mixer): every Send and Receive on one page. One button puts a whole Group into Ableton Live, each drum on a track of its own. Another catches the last bars of what Receive plays, and keeps them for your pads.
- **SOUNDS** and **CROWD** (SHIFT + SAMPLE), [Nightjar Drop](docs/DROP.md), a pre-release: people send sounds from their phones, and you put them on pads.

![Drawing of the network mixer with eight strips. The buttons above are LIVE, SOUNDS, CROWD, LINK, ALL OFF, REC STEMS, CATCH and A1 TO LIVE; below, the same with CAUGHT lit in place of CATCH](docs/images/mixer-live.png)

*Drawings, not photos.*

**Version 0.10.0, a prototype.** It runs on a Maschine+ with system 2.4.0 and Maschine 3.7.3. Save your work before trying it, and read [what is tested and what isn't](docs/TESTING.md) first.

## Start here

- [Web installer](https://illperipherals.github.io/nightjar-network-audio/): puts everything on the SD card from Chrome or Edge
- [User guide](docs/USER-GUIDE.md): install, use, troubleshooting
- [Nightjar Drop](docs/DROP.md): sounds from people's phones on your pads, crowd calls and crowd chop
- [Over one USB cable](docs/USB.md): a standalone Maschine+ into Live without Wi-Fi
- [For testers](docs/TESTERS.md): what to know first, what to try, how to report
- [Building](docs/BUILDING.md): from source to the device
- [Background](docs/BACKGROUND.md): the history of Ableton Link Audio, Maschine Plus Lab, and the project
- [How it works](docs/DESIGN.md): threads, timing, and what we learned about Maschine and Link
- [Architecture](ARCHITECTURE.md): the whole design in one document, also for AI agents
- [Testing](docs/TESTING.md): results and open questions
- [Changelog](CHANGELOG.md)

## What is in here

| Folder | Contents |
|---|---|
| `plugins/` | The two plug-ins, what they share, and their tests |
| `patches/` | Our changes to Ableton Link 5.0b4 and to NI's plug-in examples |
| `panel/` | The front panels for the Maschine+ displays, and the script that makes them. `panel/mixer` is the network mixer |
| `drop/` | [Nightjar Drop](docs/DROP.md): samples from the audience's phones onto the pads. A pre-release |
| `installer/` | The [web installer](docs/BUILDING.md#the-web-installer), and the script that builds it |
| `live/` | A script for Ableton Live that makes a track for each Send of a Group when the network mixer asks, and gives tracks the colours of their Maschine+ sounds |
| `probe/` | A command-line tool that lists, sends and records Link Audio channels |
| `scripts/` | Fetch, build and test |
| `tests/mac/` | Keeps the Mac tests away from real Link sessions |

## Licence

The plug-ins contain Ableton Link and are under the **GPL, version 2 or later** ([LICENSE](LICENSE)). The front panels, the network mixer, Nightjar Drop, the script for Live and the web installer are under the Apache License 2.0 ([panel/LICENSE](panel/LICENSE)). Logos and third-party parts: see [NOTICE.md](NOTICE.md).

Ableton, Live and Link are trademarks of Ableton AG. Maschine is a trademark of inMusic NI GmbH. This project is not made, supported or endorsed by Ableton or Native Instruments.
