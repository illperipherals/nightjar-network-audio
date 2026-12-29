# Nightjar Drop

People in the room send sounds from their phones, and you put them on your pads. The Maschine+ receives them itself: no computer, no account and no internet.

> **A pre-release, version 0.7.1.** On one Maschine+, sounds sent from a phone were loaded on pads. Not confirmed there yet: recordings made on a phone, the tags on the knobs, several phones at once, and UNDO after LOAD ([Testing](TESTING.md)). It has not been used at a show. Save your project before you try it.

## What it needs

- The [shared mod loader](https://github.com/illperipherals/maschine-mod-loader). Drop is one of its mods, like the network mixer.
- A Wi-Fi network that the Maschine+ and the phones are both on. Use a router of your own rather than the venue's network, which often keeps phones from reaching other devices. It needs no internet.

You don't need MCP Server. Drop finds the file through Maschine's own file browser, out of sight, and hands it to the Sampler. If that fails while MCP Server is on, it asks MCP Server instead.

> **MCP Server lets everyone on the network control your Maschine+**, without a password, so leave it off with an audience on the same network. While it is on, the page says so and shows the address in red.

## Install

The [web installer](https://illperipherals.github.io/nightjar-network-audio/) has Drop as a pre-release. Tick it there; it is never installed without that. Then press RELOAD on the Maschine+ (Settings > SYSTEM > ADVANCED > Custom Resources). The same page updates and removes it. Removing it leaves the sounds that people sent.

By hand, into the folder `Native Instruments/Maschine Resources/Custom/3.7.3` on the card:

1. Copy `mod.lua`, `NightjarDropPage.lua`, `FindPath.lua`, `server.py` and the folder `web` from `drop/` to `Scripts/Mods/nightjar-drop`.
2. Copy `style.txt` to `stylesheets/Maschine/HW/MaschineMH1071/Mods/nightjar-drop.txt`, and the pictures to `pictures/Maschine/HW/MH1071/Mods/nightjar-drop`.
3. Add `"nightjar-drop",` to `Scripts/Mods/enabled.lua`, and the stylesheet to the list at the top of `ExpandYourSoundPage.txt`, like those of the other mods there.
4. Press RELOAD on the Maschine+.

The mod loader's `modtool.py` leaves out files that end in `.py`, so it can't install Drop as it is.

## On the Maschine+

**SHIFT + SAMPLE** opens the page and closes it again. Uploads go on while it is closed.

![Drawing of the page: the waiting sounds with the tag vocal on the left; the picked one, its tags, the pad, the strip of tags with vocal picked, and the address on the right](images/drop-page.png)

*A drawing, not a photo.*

| Control | What it does |
|---|---|
| OPEN / CLOSE | Lets people send sounds, or stops them. Closed after every start |
| 4-D encoder or knobs 1 to 4 | Pick a sound |
| Knobs 5 to 8 | Scroll through the tags above them. The list shows only the sounds with the picked tag |
| ALL TAGS | Shows all sounds again |
| Pads | Pick the pad, and play as always. A press never loads anything |
| SKIP | Takes the sound off the list |
| LOAD | Puts the sound on the pad, and the next one is picked |

## With Nightjar Send and Receive

- **Send stays.** LOAD changes only the Sampler of a pad. Its Nightjar Send and its effects stay, so a new sound goes straight on to Live on the same channel.
- **Receive is left alone.** LOAD refuses a pad with a Nightjar Receive, and one with an instrument other than the Sampler.
- **An older sample is replaced.** UNDO should bring it back.

## For the audience

The address is at the bottom of the page, such as `maschine-plus.local:3030`. Type `http://` in front of it. Some phones can't find that name. The number next to it does not depend on the name, so give the Maschine+ a fixed address in the router and make a QR code of that one: `http://192.168.8.50:3030`, for example.

![The page on a phone: a big sun to record, the recording with a glow, the sound with tags to tap, "Sent!", and the note about the phone's warning](images/drop-guest.png)

The page is made for a dark, loud room: black, with big buttons, and everything that happens can be seen. People tap the sun to record with the microphone, or pick a sound file. Then they tap up to five tags and send. A name is optional. The phone trims both ends, brings the loudest point to -1 dB (by 18 dB at most) and keeps the first 30 seconds. It measures how loud the room is and trims to what stands out from it, so it also works where it is never silent. It says so under the waveform. Sounds sent from a program stay as they are. The **tag cloud** shows what others used and updates itself every few seconds.

### The tag cloud

`/cloud` at the same address, such as `http://192.168.8.50:3030/cloud`, shows the cloud on a big screen, with the address below it.

**Tags you don't want to see:** write them in a text file named `Hidden tags.txt`, one a line, in the folder `Native Instruments/Nightjar Drop` on the card. It is read each time you press OPEN or CLOSE. The names of sounds are not filtered, but only you see them.

### Recording, and the phone's warning

Browsers give a page the microphone only over a secure connection (HTTPS), and nobody on the internet can vouch for a Maschine+ in a club. So the first tap on Record explains that the phone will warn that the connection is not private, and how to go on. Most phones ask only once. One phone has been past it so far. Picking a file needs none of that. The connection is encrypted, but the phone can't check who is at the other end.

**Without the warning:** you need a domain of your own. Get a certificate for a name in it, such as `drop.example.com`, and put it on the card in `Native Instruments/Nightjar Drop` as `certificate.pem` (with the whole chain) and `key.pem`. Let your router answer that name with the address of the Maschine+, and give people `https://drop.example.com:3030`. Never share `key.pem`. This has only been tried on a computer.

## Limits

30 seconds and 12 MB a sound, 5 waiting sounds for each phone, 64 in all. Uploads stop when the card has less than 200 MB free.

Every sound is saved on the card in `Native Instruments/Nightjar Drop/<date>`, skipped ones in `Skipped` below that. They stay there until you delete them, and a project that uses one needs it there. The list itself is empty after a restart.

There is no password: everyone on the network can send while it is open. Your audience needs to know that their sounds may be played and recorded; the page says so.

## Send from a program

The web page uses this address, and anything else can too:

```sh
curl --data-binary @door.wav "http://maschine-plus.local:3030/api/samples?name=Door&from=Ana&tags=door,loud"
```

The body is a WAV file: mono or stereo, 16 or 24 bit or 32 bit float, 8 to 96 kHz. `name`, `from` and `tags` are optional. The answer is JSON: `id`, `name`, `tags` and `seconds`, or `error` with a sentence that says why. `GET /api/state` tells whether uploads are open, how many sounds wait, and the tags with their counts.

## If something isn't right

`Scripts/Mods/loader-log.txt` on the card has lines that start with `drop`, among them which way of loading was used. `Native Instruments/Nightjar Drop/Last load.txt` has the steps of the last LOAD, also after a crash. The server's own log is lost when the device is switched off.
