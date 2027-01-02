# For testers

Thank you for trying Nightjar Send and Nightjar Receive. They carry audio between a standalone Maschine+ and other devices on your network, for use with Ableton Link. This is a prototype: so far it has run on one Maschine+, with one Mac, mostly on Wi-Fi.

## Before you say yes

- **Your warranty.** Other people's plug-ins need the Maschine+ to be unlocked. Its unlock page warns that changes to the system are not supported, may cause hardware, software or security issues, and may void the warranty. Read it and decide for yourself.
- **Your music.** Back up the SD card, and test with a new project or a copy. Don't use the plug-ins on stage or for work that matters.
- **A switch-off we can't explain.** The Maschine+ once switched itself off with an early version, while on USB-C power. It hasn't happened since, including an hour with both plug-ins. Please use the original power supply.
- **The SD card.** Never take it out, or enter USB storage mode, while a project with these plug-ins is open. Maschine can crash.

## You need

- A Maschine+ with system 2.4.0 and Maschine 3.7.3, unlocked under Settings > SYSTEM > ADVANCED
- Ableton Live 12.4 or later. Live 12 Lite works. Other apps with Link Audio are welcome too, but untested
- Both on the same network

## Open the SD card on your computer

1. Save your project, and open a new, empty one. Never do this while a project with these plug-ins is open: Maschine can crash.
2. Connect the Maschine+ to your computer with a USB cable.
3. On the Maschine+, press SETTINGS, choose SYSTEM and press STORAGE (button 3 above the displays). The card appears on your computer as a drive.
4. Copy or delete what you need.
5. Eject the drive on your computer first. Then press DISCONNECT (button 8) on the Maschine+.

## Install

**The easy way:** open the [web installer](https://illperipherals.github.io/nightjar-network-audio/) in Chrome or Edge and follow it. It has been tried on one card, from a Mac, so tell us how it goes, above all on Windows. By hand:

1. Download `nightjar-send-receive-` with the version number, a `.zip` file, from [Releases](https://github.com/illperipherals/nightjar-network-audio/releases) and unzip it.
2. [Open the SD card](#open-the-sd-card-on-your-computer), and copy `NightjarSend.vst3` and `NightjarReceive.vst3` to `Native Instruments/VST`. If there is no `VST` folder, create it. Then eject the card and press DISCONNECT.
3. On the Maschine+, go to Settings > SYSTEM > ADVANCED > VST, switch it on and press RESCAN.
4. LIST should now show both, from the vendor Nightjar Solutions.

The front panels in the pictures are not part of the download; the web installer has them. Without them you use the plug-ins' normal pages, and everything works the same. The [network mixer](USER-GUIDE.md#install-the-network-mixer) and the [colours in Live](USER-GUIDE.md#the-colours-of-your-sounds-in-live) are downloads of their own, and you can add them later.

## What to try

Set Maschine's tempo first, then turn on Link on both devices. In Live, also turn on Link Audio under Settings > Link, and on Wi-Fi set Latency there to 300 ms. The [user guide](USER-GUIDE.md) explains every setting.

| | Do this | What should happen |
|---|---|---|
| 1 | Put Nightjar Send on a drum group and turn Enable on. In Live, set an audio track's input to Link Audio, choose Maschine+ and the Send's name, and set Monitor to In | You hear the group in Live. Status on the Maschine+ says Sending |
| 2 | Turn Send's Enable off. Put Nightjar Receive on an empty sound, turn Enable on and choose Main - Live | You hear Live on the Maschine+. Status says Receiving |
| 3 | Let Receive run for a minute, then turn Suggested Delay. If you hear gaps, set Delay 50 to 100 ms higher | The gaps become fewer. Some may remain on Wi-Fi |
| 4 | Save the project, open another one, then open it again | Channel, name and levels are as before, and the audio comes back by itself |
| 5 | Play as you normally would, for as long as you like | No crash, no restart |

With the [network mixer](USER-GUIDE.md#the-network-mixer), new in this form since 0.9.0:

| | Do this | What should happen |
|---|---|---|
| 6 | In Live, install the [script](USER-GUIDE.md#the-colours-of-your-sounds-in-live). On the Maschine+, select a drum Group, press SHIFT + MIXER, then the last button, such as A1 TO LIVE | Every sound gets a Send, and then a track in Live with its name and colour. Live Lite allows only 8 tracks |
| 7 | With a Receive that plays, press CATCH in the mixer | The last bars loop, without a crackle. The button says CAUGHT when the loop is on the card. Press it again for the live audio |
| 8 | With Nightjar Drop installed, go on to SOUNDS, choose a pad and press LOAD | The loop is on the pad, and plays |

New in 0.10.0, for the mixer, the front panels and both plug-ins together:

| | Do this | What should happen |
|---|---|---|
| 9 | While Live plays a Send, mute its sound on the Maschine+, then switch it on again | Live goes silent without a click. The strip in the mixer says MUTED, then LIVE |
| 10 | In the mixer, touch a strip's knob and press PLUG-IN | The front panel of that Send or Receive opens. MIXER goes back |
| 11 | Put two new Receives on two different tracks from Live, by turning Channel only. Wait two minutes | Both switch on. Both show the same Delay, Suggested Delay says Auto, and the tracks stay in time with each other |

In a project saved with a version before 0.9.0, remove Receive and add it again first, or the loop isn't kept.

**Especially useful:** Live on Windows, a network cable at both ends, and more than one Send or Receive. We haven't tried the first two at all. With a cable at the Maschine+ only, Send and Receive worked. The Maschine+ needs a USB Ethernet adapter for a cable: tell us which one you use, and whether it works.

### Nightjar Drop

[Nightjar Drop](DROP.md) is a pre-release: people send sounds from their phones, and you put them on pads. Tick it in the web installer, press RELOAD, and open its page with SHIFT + SAMPLE. It works without Live. Most useful to us:

- **Recording on a phone**, iPhone and Android: does the phone let you past its warning, does the recording arrive, and is it trimmed well with music in the room?
- **The QR code** on the Maschine+ and on the big screen: do phones read it, and from how far?
- **Several phones at once** while you play: does anything stutter?
- **LOAD** on a pad that already has a sample: is the old one gone, and does UNDO bring it back?
- **Crowd calls** with a few phones: do they all join and record, and does the mix sound like one crowd? And can you write a call of your own on the device, with EDIT and NEW?
- **Crowd chop:** put a loop out with CROWD > Chop a loop. Do beats come back from several phones, and do they play in time? Do people find out that a box can be held for its note length and effects? How long does a beat with effects take to arrive?
- **"That's you!":** one phone has lit up so far. Does it also work from a pattern, with another group in focus, and with several phones?
- **SOUNDS**, turned to "all", after a restart: are the sounds of the night before there, and does LOAD work?
- **My sounds** on the phone: does Save give you a file that plays, on an iPhone and on Android?
- **The knobs:** 1 to 4 pick a sound, 5 to 8 scroll through the tags.

If LOAD fails or Maschine crashes, send us the two files named at the end of [its guide](DROP.md#if-something-isnt-right). They can hold the names and tags of sounds, so look through them first.

## What we already know

- Wi-Fi gives short gaps now and then, and sometimes a bad minute.
- Live sometimes leaves out a little audio by itself. Then Receive shows gaps although nothing is lost, and a longer Delay doesn't help.
- In 0.9.0 and older, muting a sound doesn't mute what its Send sends. Turn Enable off instead.
- A Receive that plays Live's Main, while Live plays a Send that contains it, makes a feedback loop. Keep the volume low when you try both directions at once.
- Audio can take about 5 seconds to appear on the other device.

## If something goes wrong

- **Sound problems:** see "If something isn't right" in the [user guide](USER-GUIDE.md).
- **Live's Link button turns red and the sound breaks up:** Live is missing audio. Raise Latency under Settings > Link. If that doesn't help, try an empty Live Set with only the Maschine+ track. If that is clean, something in your own Set, such as a heavy plug-in, is overloading Live.
- **Maschine crashes when you open a project:** don't open that project again. Open an empty one and remove the plug-ins as described below.
- **The Maschine+ doesn't start:** switch it off, take out the SD card, and start it again. The plug-ins are on the card, so they can't load without it.

## Remove

1. Take the plug-ins out of every project that uses them, and save.
2. [Open the SD card](#open-the-sd-card-on-your-computer), and delete `NightjarSend.vst3` and `NightjarReceive.vst3` from `Native Instruments/VST`. Then eject the card and press DISCONNECT.
3. Press RESCAN.

## Tell us

Good news helps as much as faults. Open an issue in this project on GitHub, or answer wherever you were invited. Copy this:

```text
Plug-in version (from the download's name):
Nightjar Drop, if you tried it: version, phone and browser
Maschine+ system and Maschine version:
Other device and app (such as Windows 11, Live 12.4 Suite):
Wi-Fi or cable, at which end:
Power supply: original or other

Which tests worked (1 to 11):
What went wrong, and about when:
What you did just before:
Does it happen again?

Receive's readings at that moment
  Delay / Suggested Delay:
  Lost / Gaps / Reserve / Left Out (second page):

Live's Settings > Link at that moment
  Latency / Buffered for the Maschine+:
```

Issues are public, so leave out anything private, such as project names or network addresses.

Ableton, Live and Link are trademarks of Ableton AG. Maschine is a trademark of inMusic NI GmbH. This project is not made, supported or endorsed by either company.
