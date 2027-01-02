# Nightjar Send and Nightjar Receive: user guide

Version 0.10.0, prototype, by Nightjar Solutions. For Maschine+ system 2.4.0 with Custom VSTs switched on.

These two plug-ins carry audio between a Maschine+ and other devices on your network, using Ableton Link Audio.

| Plug-in | Type | What it does |
|---|---|---|
| **Nightjar Send** | Effect | Sends a sound to the network. The sound still plays on the Maschine+ as usual |
| **Nightjar Receive** | Instrument | Plays audio from the network in a Maschine sound |

> **Before you rely on them:** these are prototypes. The Maschine+ switched off once while Receive was running on USB-C power. A 10-minute repeat on the original supply was fine, but the cause is not confirmed. Save your work first, and don't rely on Receive for real projects or on stage yet. Both plug-ins have had a first short test with Ableton Live 12 Lite. Push, Move and Note are untested.

**New in 0.10.0:** in the [network mixer](#the-network-mixer), a Send shows what it sends and who gets it: LIVE, ONLY YOU or MUTED. **Muting a sound now mutes its Send too.** PLUG-IN opens the front panel of the strip in your hand. Receive turns on when you choose a Channel, and sets its own Delay. Update Send, Receive, the mixer and the front panels together.

**New in 0.9.0:** [one page with three views](#the-buttons), LIVE, SOUNDS and CROWD, for the network mixer and [Nightjar Drop](DROP.md). One press [puts a Group into Live](#send-a-whole-group-each-drum-on-its-own-channel), and CATCH [keeps the loop](#keep-a-loop-for-nightjar-drop) for your pads. For Keep, update Receive, and remove and add it again in saved projects.

**New in 0.8.1:** the front panels and the network mixer have bold solid colours. Nothing works differently.

**New in 0.8.0:** [tracks in Live with one button](#tracks-in-live-with-one-button), [more buttons in the network mixer](#the-buttons), [two buttons for Receive](#the-front-panel) on its panel, and a [web installer](https://illperipherals.github.io/nightjar-network-audio/). The plug-ins are those of 0.7.0, unchanged. Update the mixer, the front panels and the script for Live.

**New in 0.7.0:** [the colours of your sounds in Live](#the-colours-of-your-sounds-in-live), and full names in the network mixer. For the colours, update Send and the mixer, and install the script for Live.

**New in 0.6.0:** [the network mixer](#the-network-mixer), [Send a whole Group](#send-a-whole-group-each-drum-on-its-own-channel), [Record stems to the SD card](#record-stems-to-the-sd-card) and [Catch and chop](#catch-and-chop). They have been tried only briefly on a Maschine+. In a project saved with an older version, remove the plug-in from the sound and add it again to see the new settings.

**Not in a release yet:** [Nightjar Drop](DROP.md) lets people send sounds from their phones to your pads, or make one big sound together. It has a guide of its own, and the web installer has it as a pre-release.

**In this guide:** [Send a sound](#send-a-sound) · [Network mixer](#the-network-mixer) · [Send a Group](#send-a-whole-group-each-drum-on-its-own-channel) · [Record stems](#record-stems-to-the-sd-card) · [Receive audio](#receive-audio) · [Catch and chop](#catch-and-chop) · [Sample and slice](#sample-and-slice-what-you-receive) · [The front panel](#the-front-panel) · [Ableton Live](#use-with-ableton-live) · [If something isn't right](#if-something-isnt-right) · [Install, update and remove](#install-update-and-remove)

## Before you start

1. Put the Maschine+ and the other device on the same network. Wi-Fi works. A cable is worth trying if Wi-Fi gives you gaps. The Maschine+ needs a USB Ethernet adapter for it: a TP-Link UE306 worked in our test, but not every adapter may. Turn the Maschine+'s Wi-Fi off while you use the cable. We have not tested a cable at both ends. With a Mac, a single USB cable between the two can also do it: see [Nightjar over one USB cable](USB.md).
2. Use the original Maschine+ power supply.
3. **Set Maschine to the tempo you want first.** In testing, turning on its Link changed Live's tempo to Maschine's.
4. Turn on **Link** on the Maschine+ and on the other device. Without it, Maschine can run at a different tempo and the audio won't line up.

**Never remove the SD card or enter USB storage mode while either plug-in is loaded.** The plug-ins run from the card, and Maschine can crash.

## Send a sound

1. Select the sound and add **Nightjar Send** (vendor: Nightjar Solutions) after its instrument.
2. Turn **Enable** on.
3. Turn **Channel Name** to say what it is: Drums, Bass, Vocals and so on.
4. On the other device, choose that channel from **Maschine+**.

Add a Send to each sound or group you want to send. Each one is a channel of its own. If a name is taken, the next one becomes "Drums 2".

![The plug-in page on the Maschine+: Nightjar Send selected after Perform FX and a Limiter on the group Adder Kit, with Enable On, Send Level -0.2 dB, Status Sending, Signal Good, Channel Name Maschine+ Send in short form, Devices 2, Link Tempo 120.0 and Skipped 0](images/send-plugin-page.png)

*Nightjar Send on a group, after its other effects. Maschine shortens long channel names here: Maschine+ Send shows as "MschnSnd".*

| Setting | Range | Default | What it does |
|---|---|---|---|
| Enable | Off, On | Off | Starts and stops sending |
| Send Level | -inf to 0 dB | 0 dB | Level of the sent copy only. What you hear on the Maschine+ doesn't change |
| Status | Display only | Off | Shows what Send is doing (see below) |
| Signal | Display only | None | Level of what is sent, after Send Level (see "Signal") |
| Channel Name | 20 names | Maschine+ Send | The name that other devices see. Maschine doesn't tell plug-ins the name of their sound, so you choose one here |
| Devices | Display only | 0 | Other devices connected over Link |
| Link Tempo | Display only | -- | Tempo of the Link session in BPM |
| Skipped | Display only | 0 | Blocks of audio not sent in the last minute while a device was listening. A few right after a device joins are normal |

| Send's Status | Meaning | What to do |
|---|---|---|
| Off | Send is switched off | Turn Enable on |
| Waiting | Ready, but no device is listening | Choose the channel on the other device |
| Sending | A device is receiving the audio | Nothing |
| Tempo differs | A device is listening, but Maschine and the Link session have different tempos | See "Tempo differs" below |

Send keeps running when you press Stop. Effects placed after it are not in the sent audio. To stop sending, turn Enable off.

**Muting the sound** stops what is sent too, if you have the [network mixer](#the-network-mixer) and the Send of 0.10.0 or later. So does muting its Group, and SOLO, which mutes the others. With older versions, or without the mixer, a muted sound keeps sending.

## The network mixer

*New in 0.6.0. Tried on a Maschine+ with up to 16 Sends in one Group.* One page with every Nightjar Send and Receive in your project: on the master, on groups and on sounds. It is an add-on of its own: see [Install the network mixer](#install-the-network-mixer).

**SHIFT + MIXER** opens it, and closes it again.

*The buttons are new in 0.9.0, and tried only briefly on a Maschine+.* Before, they switched the strips, and the others needed SHIFT.

![Drawing of the network mixer with eight strips. The buttons above are LIVE, SOUNDS, CROWD, LINK, ALL OFF, REC STEMS, CATCH and A1 TO LIVE; below, the same with CAUGHT lit in place of CATCH](images/mixer-live.png)

*Drawings, not photos.*

![The network mixer on the Maschine+ with eight Sends of a drum kit: seven say Waiting, the snare is Off, and the meters show their levels](images/mixer.png)

*On the Maschine+. Nobody listens yet, so the Sends are waiting.*

| On the page | What it does |
|---|---|
| Buttons above the screen | See [The buttons](#the-buttons). Hold **SHIFT**, and each switches the Send or Receive below it on and off, like Enable on its own page |
| Knobs below the screen | Turn its level: Send Level or Receive's Level. Hold SHIFT for small steps |
| Arrow buttons | Show the next eight, when there are more |
| **PLUG-IN**, with a hand on a knob | Opens the front panel of the plug-in on that strip: see [From a strip to its front panel](#from-a-strip-to-its-front-panel) |
| Orange strip, arrows to the right | A Send. The arrows move while audio goes out |
| Blue strip, arrows to the left | A Receive. The arrows move while audio comes in |
| Name and colour at the top | The sound, group or master that the plug-in is on, and where it is: A1 : 3 is sound 3 of Group A1 |
| Fader and number | The level that the knob turns |
| Meter of a Send | What goes out to Live, after Send Level. It is grey while nobody listens, and empty while the Send is off or muted |
| Meter of a Receive | The output of that sound, group or master on the Maschine+ |
| LIVE, on a Send | A track in Live, or another device, is getting it |
| ONLY YOU | It plays on the Maschine+, but nobody else gets it: the Send is off (its fader is grey), or no track listens |
| MUTED | The sound or its Group is muted on the Maschine+, so nobody gets it |
| TEMPO DIFFERS | It goes out, but see [Tempo differs](#if-something-isnt-right) |
| Lamp and text, on a Receive | The status, with the same words as on the plug-in's page |

- A plug-in that you add or remove shows up here after a moment.
- **To hear a sound before the others do,** switch its Send off. It goes on playing on the Maschine+. Switch it on when it is ready.
- **Mute works for both:** while a sound or its Group is muted on the Maschine+, its Sends are silent. This works on every page, also with the mixer closed. The channel stays in Live. **SOLO mutes all the others, so Live loses them too.** It isn't for listening in secret.
- The mixer can't see what Live does with a track: LIVE stays when somebody mutes the track there or pulls its fader down.
- *LIVE, ONLY YOU, MUTED, the Send's meter and the shared mute are not in a release yet, and had one short try on the Maschine+. They need the new Send and the new mixer.*
- With no Send or Receive in the project, the page says "All quiet out there".

### The buttons

| Button | What it does |
|---|---|
| LIVE | This page |
| SOUNDS, CROWD | The page of [Nightjar Drop](DROP.md), if you have it. Its first button brings you back |
| LINK | Switches Maschine's own Link on and off, the same switch as in its settings. Lit is on. Set the tempo first, because Link can change it for everyone |
| ALL OFF, ALL ON | Switches every Send in the project off or on, also the ones on other pages. ALL ON also switches on those that were off before |
| REC STEMS | Starts to [record stems](#record-stems-to-the-sd-card) with all Sends, at once and also when nothing plays: then it records silence. While it records, the button shows the time and stops it |
| CATCH | Loops the last bars of every Receive that is on, all at the same moment, and [saves the loops](#keep-a-loop-for-nightjar-drop) for Nightjar Drop. It says CAUGHT when they are on the card. Press it again for the live audio. LISTENING means that there isn't a whole bar yet. NOT SAVED means that the loop plays, but that Receive comes from a project saved before 0.9.0: [remove it and add it again](#if-something-isnt-right) |
| A1 TO LIVE | Puts the Group into Ableton Live, each drum on a track of its own: see [Send a whole Group](#send-a-whole-group-each-drum-on-its-own-channel) |

A button is empty when there is nothing for it to do.

### From a strip to its front panel

*New in 0.10.0, and tried only briefly on a Maschine+.*

1. Touch or turn the knob of a strip.
2. Press **PLUG-IN** on the Maschine+ while you hold the knob, or up to two seconds after you let go.
3. The [front panel](#the-front-panel) of that Send or Receive opens. Its first button says **MIXER** and brings you back to the same strips.

This also selects the sound, group or master that the plug-in is on, as if you had gone there by hand, so the pads and the plug-in page follow. Without a hand on a knob, PLUG-IN opens Maschine's own plug-in page, as everywhere. It also does that for the strip if the front panels aren't installed.

## Send a whole Group, each drum on its own channel

*Sending a Group was tried on a Maschine+ with one kit of 16 sounds. The one button for all of it is new in 0.9.0, and was tried there once.* One button in the [network mixer](#the-network-mixer) puts a Send on every sound of a Group, and then asks Live for a track for each, so that each drum of a kit has a track of its own. For the names it needs Send 0.6.0 or later. For the tracks, Live needs [Nightjar's script](#tracks-in-live-with-one-button); without it, choose the channels yourself.

**Send the Group**
1. Select the Group, then press **SHIFT + MIXER**.
2. Press the last button above the screen. It says **A1 TO LIVE**, or whichever Group it is.
3. The button counts the sounds. Stay on the page and leave the pads alone meanwhile, because it selects one sound after the other.
4. Then it says **ASKING** and counts down from 20, and the tracks come in Live. Without the script, choose the channels as the inputs of your tracks: see [Use with Ableton Live](#use-with-ableton-live).

To stop it halfway, press the button again. The Sends that are there already stay, and no tracks are made.

If you have put a Send on some of the sounds by hand, the button leaves it at those, and only asks for their tracks.

**Take the Sends off again:** switch them off first, with **ALL OFF**. The button now says **REMOVE A1**. Press it. It removes the Sends that this button added, and any other Send in the Group whose Sound Name isn't Off.

**Channel names**
- Each channel has the full name of its sound, such as "TomRoll[71] Resonate", up to 60 characters. If two sounds have the same name, the second one gets a number.
- The name stays as it was when the Send was added. After you rename a sound, take the Sends off and add them again.
- To choose another name, turn **Sound Name** on Send's second page.
- If a channel is just called **Kick** or **Sound 5**, the full name couldn't be passed on. Then Send uses the drum it finds in the name, or the number of the pad.

**Good to know**
- Empty sounds, and sounds that have a Nightjar plug-in already, are left alone.
- The Send comes last on each sound, so the sound's own effects are in its channel. Effects on the Group, such as a bus compressor, are not.
- You still hear the kit on the Maschine+. If Live plays the channels too, you hear it twice: turn one of them down.
- To play the pads while Live is listening, see [Playing the pads through Live](#playing-the-pads-through-live).
- Sixteen channels need about 25 Mbit/s when Live listens to all of them. Use a cable: [Ethernet or USB](USB.md). On the Maschine+'s CPU display, 37 Sends added only 1 to 2 points while Live listened to five of them. With more in use it may be more, so watch it.

| The button says | Meaning | What to do |
|---|---|---|
| STOP 3/16 | It is working on the third of 16 sounds | Wait, or press it to stop |
| DONE | All sounds are done | Nothing. The tracks follow by themselves |
| ASKING 20 | It asks Live for the tracks, for 20 seconds | Wait, or press it to stop |
| DONE 14/16 | Some sounds were left out, because they changed meanwhile | Press the button again |
| STOPPED | You stopped it, left the page or selected another Group | Start it again: it goes on with the sounds that have no Send |
| FAILED | A Send didn't arrive, came to the wrong place or didn't switch on. It leaves the other sounds alone | Look at the plug-ins of the selected sound and remove a Send that is off. Then try again |
| CHECK 3 | Sound 3 lost a plug-in. It leaves the other sounds alone | Press UNDO until the plug-in is back |
| NO PLUG-IN | Maschine doesn't know Nightjar Send | Install it, and press RESCAN |

## Record stems to the SD card

*New in 0.6.0.* Every Nightjar Send in the project can record to the SD card at the same time, each to a file of its own. It needs no computer or network, and it works with Enable off.

1. Add a Send to each sound or group you want as a stem, and choose its **Channel Name**: the file is named after it.
2. On Send's second page (the arrow buttons turn the pages, also on the front panel), turn **Record Stems** on, on any of the Sends. It starts all of them.
3. Turn it off again, on any of them. Wait until **Stems** says Saved before you take the card out or switch off.

| Setting | What it does |
|---|---|
| Record Stems | Starts and ends the recording of all Sends. A project never starts to record by itself when it opens |
| Stems | Display only: Ready, Recording, Saving, Saved, No card, Can't write or Card full |
| Stems Length | Display only: the length of the recording |
| Sound Name | Off, or one of 51 names such as Kick, Snare or Sound 5. The mixer's button puts the exact name of the sound in place of one of them. Unless it is Off, it is used instead of Channel Name, also for the stem's file |

Each recording is a folder in `Native Instruments/Nightjar Stems` on the card, named after the date, the time and Maschine's tempo. The files are stereo, 24-bit, after Send Level, and hold about 17 MB a minute each at 48 kHz. All of them start and end on the same sample, so they line up when you put them at the same place in another program. As with sending, effects after Send aren't in the file, and muting the sound doesn't mute it in the file.

The recording ends by itself when the card has less than 200 MB left, when a file comes near 4 GB (almost four hours), or when you open another project. The files are saved every few seconds, so if the power goes, most of the recording should still be there.

If you update from 0.5.6 or older, remove the Send from the sound and add it again to see these settings.

## Receive audio

1. Select an empty sound and add **Nightjar Receive** (vendor: Nightjar Solutions). On a sound that already has an instrument, it replaces that instrument.
2. Start the channel on the other device.
3. Turn **Enable** on. Audio normally starts within a second or two.
4. Turn **Channel** to pick a source, or leave it on Auto.

*Since 0.10.0* turning **Channel** also turns Enable on, so step 3 is not needed. The names of the channels appear a moment later.

![The plug-in page on the Maschine+ with Nightjar Receive on sound 1: Enable On, Level 0.0 dB, Channel Main - Live, Delay 254 ms, Align Time, Status Receiving, Suggested Delay 70 ms, Signal Good](images/receive-plugin-page.png)

*Nightjar Receive playing Live's Main channel.*

| Setting | Range | Default | What it does |
|---|---|---|---|
| Enable | Off, On | Off | Starts and stops receiving |
| Level | -inf to 0 dB | 0 dB | Volume of the received audio |
| Channel | Auto, then the channels found | Auto | Auto takes the first channel that doesn't come from Nightjar Send. The list repeats as you keep turning |
| Delay | 20 to 2000 ms | 200 ms | How far behind the session the audio plays |
| Align | Time, Beat, Bar | Time | How the delay is rounded (see below) |
| Status | Display only | Off | Shows what Receive is doing (see below). Turning its knob changes nothing |
| Suggested Delay | Turn it to use it | -- | A Delay that covers nearly all audio of the last minute, plus a margin. Turning it sets Delay to that value (see "Choosing a delay") |
| Signal | Display only | None | Level of the arriving audio, before Level (see "Signal") |

The second page has the details. Press the **right arrow** page button to see it and the **left arrow** to go back, as with any plug-in. This works in the front panel too, which shows "PAGE 1/3" below the CPU load. The third page is [Catch](#catch-and-chop).

| Detail | What it shows |
|---|---|
| Devices | Other devices connected over Link |
| Link Tempo | Tempo of the Link session in BPM |
| Lost | Packets that were lost or came too late to be played, in the last minute. Packets that came out of order but in time don't count |
| Gaps | Dropouts in the last minute |
| Reserve | Lowest amount of audio in hand. Near 0 means Delay is too short |
| Stream Rate | Sample rate of the sender |
| Left Out | How much audio the sender skipped in the last minute, in ms. Nothing was lost on the network, so a longer Delay doesn't help. |
| Memory | How many seconds of the received audio Catch can loop, up to 21 |

You can use several Receives at once, one for each channel you want to hear. Receive plays without any notes or patterns (they are only for Catch), and keeps playing when you press Stop. Your project remembers the chosen channel by name, so it reconnects when that device comes back. Until then the channel shows as **Offline:** and its name.

### Status

| Status | Meaning | What to do |
|---|---|---|
| Off | Receive is switched off | Turn Enable on |
| Searching | It can't find the channel. A sender that vanishes can show Connecting for several seconds first | Start the sender, and check that both devices are on the same network |
| Connecting | It found the channel, but no usable audio is arriving | Wait a few seconds. If it stays, turn Maschine's Link on and restart the sender |
| Receiving | Audio is arriving, even if it's silent | If you hear nothing, check the sender and the levels |
| Gaps | Audio was lost or late in the last 3 seconds | See "Gaps or crackles" below |
| Tempo differs | Audio is arriving, but Maschine and the Link session have different tempos | See "Tempo differs" below |

Gaps is shown first when both Gaps and Tempo differs apply.

### Tempo differs

Audio still plays, but it won't line up with your pattern. Agree on one tempo, set Maschine to it, then turn on Maschine's **Link**. Turning on Link can change the tempo for everyone in the session, so set it first.

### Signal

| Signal | Meaning |
|---|---|
| None | Silence, or below -60 dB |
| Low | Between -60 and -30 dB |
| Good | -30 dB or louder |
| Clipping | The audio reaches full scale, so it may be distorted. Turn the source down |

Signal holds its highest reading for about 2 seconds. On Receive, None means silence is arriving: check the sender. If it says Good and you hear nothing, check Level and the sound's own level and mute.

### Choosing a delay

Network audio arrives unevenly, so Receive holds some back to stay smooth. A longer delay is safer; a shorter one is closer to live.

**Suggested Delay** measures this for you. Let Receive run for **at least a minute**, then turn **Suggested Delay** to set Delay to the suggestion, or set Delay higher yourself. It starts with a value after about 10 seconds and can rise as slower audio arrives: in one test it went from 240 to 310 ms. It leaves out the few worst moments of a minute, so a rare short gap can remain. It changes Delay only when you turn it, and it can't fix audio that the network loses or that Live leaves out.

*Since 0.10.0* Delay does this by itself, and Suggested Delay says **Auto**.

- It starts at 200 ms and goes down once, after about a minute of audio. After that it only goes up, when there are gaps that a longer delay covers. Each change is a short jump in the sound, so let it settle before you record or sample.
- Several Receives on Auto share one delay, so they stay in time with each other.
- Turn **Delay** to set it yourself. Turn **Suggested Delay**, or press USE in the front panel, to go back to Auto.
- Projects saved with 0.9.0 or older keep the Delay they have.

| Situation | Try |
|---|---|
| Wi-Fi | 200 ms. On the first Wi-Fi used for testing, less than about 120 ms would drop out. On another router, 20 ms ran for about 5 minutes without gaps |
| Gaps that come and go with network traffic | 300 to 500 ms |
| Maschine+ on a cable | Start at 200 ms and lower it until you hear gaps, then go back up. In one test, with the Mac on Wi-Fi, 20 ms worked for about 15 minutes, but the suggestion once jumped to 150 ms for a moment. A cable at both ends is not tested yet |

### Align

- **Time:** plays exactly as late as Delay says. Best for checking a signal or for audio that doesn't need to match your pattern.
- **Beat:** rounds the delay up to whole beats. At 120 BPM, 200 ms becomes one beat (500 ms). Best for steady loops, which then land on your beat.
- **Bar:** rounds up to whole bars of four beats, so a one-bar loop starts on your downbeat.

## Catch and chop

*New in 0.6.0, and tried only briefly on a Maschine+.* Receive remembers the last 21 seconds it played. **Catch** makes a loop of the last bars at once, in time, so you can keep something good after you heard it. **Chop** means playing slices of that loop from the pads. For example: Live plays a drum break, you catch one bar of it, and play its hits in a new order.

1. Turn on Maschine's Link, and let Receive play until **Loop** says Ready.
2. On Receive's third page, choose a **Length**.
3. When you hear something you want to keep, turn **Catch** on. The last bars now loop.
4. To chop, set **Pads** to Slices, press **KEYBOARD** and play the pads.
5. Turn **Catch** off to go back to the live audio.

![Drawing of the third page of Receive's front panel: Catch On, Length 4 bars, Pads Slices, Loop Slice 5, Keep On, Kept Saved](images/receive-panel-catch.png)

*The Catch page of the front panel, while slice 5 plays (a drawing, not a photo).*

| Setting | Range | Default | What it does |
|---|---|---|---|
| Catch | Off, On | Off | On loops the last bars that you heard. Off goes back to the live audio |
| Length | 1, 2, 4, 8 bars | 4 bars | How much to catch. If there isn't that much yet, or it is longer than 21 seconds, you get half of it, a quarter and so on |
| Pads | Catch, Slices | Catch | What the pads do |
| Loop | Display only | -- | **Filling**: less than one bar is there. **Ready**: you can catch. Then the length of the loop, or the slice that plays |
| Keep | Off, On | Off | On saves the loop for Nightjar Drop: [see below](#keep-a-loop-for-nightjar-drop). New in 0.9.0 |
| Kept | Display only | -- | Whether the loop is on the card |

**With one pad (Pads on Catch).** Press Receive's own pad to catch, and again to go back to live. Each catch takes the newest bars.

**With 16 pads (Pads on Slices).** Select Receive's sound and press **KEYBOARD** to play it from all pads. The loop is cut into 16 equal slices: a one-bar loop into sixteenth notes, a four-bar loop into quarter notes. Note C3 is slice 1, which starts on the first bar line in the loop; the next notes up are the slices after it. In keyboard mode choose the chromatic scale, or some slices are missing.

- Hold a pad and the audio plays on from there. Release it and the loop is back where it would have been, in time.
- One slice plays at a time. A new pad cuts off the last one.
- If nothing is caught yet, the first pad catches.
- For newer bars, turn Catch off and on again.
- You can record the pads in a pattern like any others.

**Good to know**
- Turn on Maschine's Link, so that the loop's bars are those of your pattern. The loop goes on the bar by itself, whatever Delay and Align say. So with Align on Time, the sound jumps ahead by the Delay when you catch.
- 8 bars fit into the memory from about 90 BPM up. At slower tempos you get 4.
- A new Length counts from the next catch.
- The loop goes on if the sender stops or the network fails. Turning Enable off ends it.
- A new tempo changes the loop's speed and, like a record, its pitch.
- **A loop isn't saved with the project.** Keep it with Nightjar Drop, or sample it: see below.
- In a project saved with an older version, the third page and Keep appear after you remove and add Receive.

### Keep a loop for Nightjar Drop

*New in 0.9.0, and tried only briefly on a Maschine+.* While a loop plays, turn **Keep** on, or press **CATCH** in the front panel or the mixer, which does both. The front panel's **KEEP** is for a loop that you caught with a pad or the knob. The loop goes to the SD card, and [Nightjar Drop](DROP.md#loops-from-nightjar-receive) (0.12.0 or later) has it in its list, with its length and tempo. LOAD puts it on a pad.

- The whole loop is saved as it came in, from its first bar line on, without Receive's Level. Slices that you play are not in it.
- Keep stays on for as long as that loop plays, and goes off with it. **Kept** says how it stands: Saving, Saved, or No card, Can't write or Card full. After one of the last three, Keep is off and you can turn it on again.
- Without Drop you find the loops on the card in `Native Instruments/Nightjar Drop/Kept loops`. They are WAV files with 16 bit. Maschine's own Sampler may show "Missing Sample" for these files, as it did on one Maschine+. Drop (0.14.1 or later) saves them anew, so load them through Drop.

## Sample and slice what you receive

You can record Receive into Maschine's own Sampler and play the pieces from the pads. After that, the samples need neither the network nor the other device. We have done this on a Maschine+, but have not tried every setting and slicing mode below. The buttons and knobs are Maschine's own; see [its manual](https://docs.native-instruments.com/online-guides/maschine-plus-manual/en/sampling-and-sample-mapping) for more.

**Prepare**
1. Put Receive in a group where nothing else plays. Maschine samples the output of a whole group or the master, not of a single sound.
2. For loops, turn on Maschine's Link and set Receive's **Align** to **Bar**, so that a bar starts on your downbeat.
3. Select an **empty sound in a different group**. The recording goes there. Don't select the sound Receive is on: recording removes the plug-ins of the selected sound.

**Record**
1. Press **SAMPLING**, then **RECORD** (button 1).
2. On page 1, set **MODE**. For loops, choose **Sync**, which starts on the next bar, and a **LENGTH** such as 4 bars. For single sounds, choose **Detect**, which starts when sound comes in.
3. On page 2, set **SOURCE** to **Internal** and **INPUT** to the group Receive is in.
4. For Sync, start the sender and Maschine, wait until you hear the audio, then press **Start** (button 5). For Detect, press **Start** first, then play the sound on the sender.

**Slice**
1. To trim the recording first, press **EDIT** (button 2), set the start and end, and use **TRUNCATE**. Without it, slicing ignores the trim.
2. Press **SLICE** (button 3) and choose a **MODE**: **Detect** cuts at the hits, which suits drums. **Split** makes equal pieces, **Grid** cuts by note value, and **Manual** lets you set the cuts with the pads.
3. Play the pads to hear the slices. Keep to 16 or fewer: a group has 16 sounds, and Maschine leaves out the rest.

**Put each slice on its own pad**
1. Press **APPLY** (button 8). Leave **SINGLE** off: it places only the selected slice.
2. Press the button of an **empty group** (A to H). Don't choose the group Receive is in, because the slices would go onto its sounds.
3. Press **OK** (button 8).

If you press OK without choosing a group, all slices stay together on one sound, and you play them in keyboard mode. When you have your slices, you can turn Receive's Enable off.

## The front panel

With either plug-in selected, press **PANEL** (button 4 above the screens) to see its front panel. The knobs under the screens work the same as on the plug-in page. **BACK** closes it. If you came [from the network mixer](#from-a-strip-to-its-front-panel), the button says **MIXER** and goes back there.

![The front panel of Nightjar Send on the Maschine+: Enable On, Level 0.0 dB, a white lamp for Status Waiting and a green one for Signal Good, Channel Name Maschine+ Send, Devices 1, Link Tempo 88.0, Skipped 0. At the top are the number and name of the sound, Snare AllOfMe, the CPU load, a drawing of the signal path and the Nightjar logo, and below them the Sound Output meter](images/send-panel.png)

*Nightjar Send on a snare. It waits until another device listens to its channel; then Status says Sending.*

![The front panel of Nightjar Receive on the Maschine+, its first page: Enable On, Level 0.0 dB, Channel Guitar Rig - Live, Delay 40 ms, Align Time, green lamps for Status Receiving and Signal Good, Suggested 40 ms, and the Sound Output meter](images/receive-panel.png)

*Nightjar Receive, playing a track from Live in sound 1.*

![The second page of the same panel, the details: Devices 2, Link Tempo 88.0, Lost 0, Gaps 0, Reserve 40 ms, Stream Rate 44.1k, Left Out 0 ms, Memory 21 s](images/receive-panel-details.png)

*Its second page: nothing lost in the last minute. Over Wi-Fi, Lost and Gaps often go up for a while.*

Each panel has these pages:

| Panel | Pages, with the arrow buttons |
|---|---|
| Send | 1: sending. 2: [stems to the SD card](#record-stems-to-the-sd-card) |
| Receive | 1: receiving. 2: details. 3: [Catch](#catch-and-chop) |

![Drawing of the second page of Send's front panel: Record Stems On, a red lamp for Stems Recording, Length 2:35, Sound Name Kick](images/send-panel-stems.png)

*Send's stems page while it records (a drawing, not a photo).*

**Two buttons for Receive** (new in 0.8.0, tried briefly on a Maschine+), above the right screen on every page of its panel:

- **USE 70 ms** sets Delay to the Suggested Delay, whatever that is now. It is there once Receive has a suggestion.
- **CATCH** catches the last bars, and goes back to the live audio when you press it again. It is lit while the loop plays. Since 0.9.0 it also saves the loop, as with KEEP.
- **KEEP** (since 0.9.0) is there while a loop plays. It [saves the loop for Nightjar Drop](#keep-a-loop-for-nightjar-drop), and is lit and says KEPT when it is on the card. NOT SAVED means that this Receive comes from a project saved before 0.9.0: remove it and add it again.

**The colours:** brass is what you can change, and the network. Cream is a reading, and the sound on the Maschine+. The small drawing at the top shows where the sound goes.

The bar on the right, **SOUND OUTPUT**, **GROUP OUTPUT** or **MASTER OUTPUT**, shows the output level of the sound, group or master the plug-in is on. It is not the level on the network; that is Signal.

**CPU** at the top of the left screen is Maschine's own CPU load. It turns red above 90%, when audio may start to break up.

| Lamp | Send's Status | Receive's Status | Signal |
|---|---|---|---|
| Grey | Off | Off | None |
| White | Waiting | Searching | Low |
| Green | Sending | Receiving | Good |
| Yellow | Tempo differs | Connecting, Tempo differs | |
| Orange | | Gaps | |
| Red | In use | In use | Clipping |

The **Stems** lamp on Send's second page is white for Ready, red for Recording, yellow for Saving and green for Saved. Orange means that it can't record: No card, Can't write or Card full.

The panel, thumbnail and name are a separate add-on for **Custom Resources** on Maschine 3.7.3. The [web installer](https://illperipherals.github.io/nightjar-network-audio/) puts it on your card. [Building](BUILDING.md) says how to make it yourself. The plug-ins work without it. After a Maschine update, the add-on has to be made again for the new version.

## Use with Ableton Live

You need Live 12.4 or later. Live 12 Lite works.

**Set up Live:** turn on Link, then turn on Link Audio under Settings > Link. Leave **Sync to Incoming Audio** off at first. On Wi-Fi, start with **Latency** at 300 ms. Raise it if the audio from the Maschine+ drops out, or lower it step by step for less delay.

**Maschine+ to Live**
1. Turn on Enable in Nightjar Send.
2. On an audio track in Live (or let [one button](#tracks-in-live-with-one-button) make the tracks), set the input to **Link Audio**, then choose **Maschine+** and the name of the Send.
3. Set the track's Monitor to **In**, or arm the track.

**Live to Maschine+**
1. Turn on Enable in Nightjar Receive.
2. Set Channel to **Main - Live**, or to one of Live's tracks.

**Avoid feedback:** don't put Send and Receive on the same sound while Live plays the Maschine+ through Main.

**Live sounds late:** Bluetooth headphones can add around 200 ms. Use speakers or wired headphones to judge timing.

### The colours of your sounds in Live

*New in 0.7.0. Tried on a Maschine+ with five tracks in Live on a Mac; Windows is untested.* A track in Live takes the colour of the sound that it listens to. You need Send and the [network mixer](#install-the-network-mixer) from 0.7.0 or later, and a script for Live.

**Install the script** with the [web installer](https://illperipherals.github.io/nightjar-network-audio/) (then go on with step 2), or by hand:
1. Download `nightjar-live-0.8.0.zip` from [Releases](https://github.com/illperipherals/nightjar-network-audio/releases) and unzip it. Copy the folder `Nightjar` in it to `Remote Scripts` in Live's User Library, and keep its name. It is the same as `live/Nightjar` in the source. Make that folder if it isn't there.
   - Mac: `~/Music/Ableton/User Library/Remote Scripts`
   - Windows: `Documents\Ableton\User Library\Remote Scripts`
2. Quit Live and open it again.
3. Choose **Nightjar** under Control Surface in Live's settings for MIDI. Leave its input and output on None.

**Use it**
1. On the Maschine+, open the [network mixer](#the-network-mixer) for a few seconds. It passes the colours on only while it is open, so open it again after you change a colour.
2. In Live, choose the Sends as the inputs of your tracks. Each track takes its colour within a few seconds. After you open a Set it can take a minute or two, until Live has found the channels again.

- Live has a fixed set of colours for tracks. Each of Maschine's 16 gets the closest one that no other has. Most look alike; orange-red, the deep blues and the purples are duller in Live.
- A colour that you pick in Live stays, until the track gets another input or the colour of the sound changes. After you open Live again, the tracks take the colours of their sounds again.
- The colours travel over the local network on UDP port 47852. If they don't arrive, a firewall on the computer may block it. The audio doesn't need this port.
- The script writes what it sees to `last-seen.txt` in its own folder.

### Tracks in Live with one button

*New in 0.8.0. Tried on a Maschine+ with Live 12 Lite on a Mac, up to seven tracks.* The network mixer can ask Live for an audio track for each Send of a Group, with its input, name and colour set. You need the [network mixer](#install-the-network-mixer) and the [script for Live](#the-colours-of-your-sounds-in-live) from 0.8.0 or later, and Send 0.7.0 or later. After replacing the script, quit Live and open it again.

1. In Live, open your Set. **Link Audio** must be on under Settings > Link. Link itself comes on with the button, and Live's tempo may change to that of the session.
2. On the Maschine+, select the Group and open the mixer. Its Sends must be on.
3. Press **A1 TO LIVE**. Stay in the mixer while the button counts down from 20.
4. The tracks come one after the other at the end of the Set, in the order of the sounds.

- A Send that a track listens to already gets no second one, so you can press the button again after you add sounds.
- The new tracks are armed, so Live's record button records the whole kit. Your other tracks stay as they are.
- The new tracks have Monitor on **In**, so you hear the kit from Live and from the Maschine+. Turn one of them down.
- To take a track away again, delete it or use Undo in Live.
- Live Lite allows only 8 tracks, and those of a template count too. The script stops when Live makes no more.
- If no tracks come, `last-seen.txt` in the script's folder says why in its line "tracks".

### Playing the pads through Live

Pads that you hear through Live sound late, because the audio goes over the network and Live holds it back by the **Latency** under Settings > Link. At 300 ms that is far too late to play with. The Sends don't delay what the Maschine+ itself plays.

- **To play or record a part:** listen to the Maschine+, on its own headphones or speakers. In Live, turn down the tracks that play its channels. They still record.
- **To hear it through Live with less delay:** lower Latency step by step until the audio breaks up, then go back up a little. A cable should allow less than Wi-Fi. Some delay always stays.

## If something isn't right

| Problem | What to check |
|---|---|
| The other device doesn't list the Send | Enable is on, and both devices are on the same network |
| Receive is silent | Look at Status, then Signal. None: check the sender. Good: check Level and the sound's own level and mute |
| A channel shows "Offline: ..." | That device isn't sending now. Start it, or choose another channel or Auto |
| Audio stops and Receive says Connecting | The Maschine+ may have got a new network address. Receive finds the sender again by itself, in one test within a few seconds. If nothing usable comes for about 12 seconds it connects afresh, then tries every minute. If it doesn't, turn Enable off and on. If it happens often, use a cable, or reserve a fixed address for the Maschine+ in your router |
| Status looks out of date on the plug-in page | Press PANEL. If it differs there, the panel is right |
| Status says Tempo differs | See "Tempo differs" above |
| The channel list looks out of date | Names only appear while Enable is on. If they still look old, try leaving the plug-in's page and opening it again (not confirmed on the device) |
| Gaps or crackles | Move closer to the router or use a cable. Let it run a minute and set Delay to Suggested Delay or higher. That helps when audio arrives late, but not when Wi-Fi loses it. On a bad connection, sending itself can pause, and no delay covers that |
| Gaps, though Lost stays at 0 and Reserve stays well above 0. Left Out shows how much | The sender left audio out, so a longer Delay does not help. Closing other busy programs on that computer may help (not confirmed). A larger Buffer Size in Live made no difference in one test |
| Live's Link button turns red and the Maschine+ breaks up in Live | Live is missing audio. Under Settings > Link, raise Latency to 300 ms or more. If that doesn't help, or Buffered stays at 0 ms for the Maschine+, Live itself may be overloaded. Open an empty Live Set with only the Maschine+ track. If that is clean, look for a heavy plug-in in your own Set: in one test, closing a single instrument plug-in fixed it. Freezing its track can help too |
| A Mac is in the session and needs a long Delay on Wi-Fi | AirDrop, AirPlay and similar features can pause the Mac's Wi-Fi about twice a second. Connect the Mac by cable. To test on Wi-Fi, run `sudo ifconfig awdl0 down` in Terminal; `up` instead of `down` switches it back. AirDrop, AirPlay and Sidecar may not work meanwhile |
| Delay won't go down after you used Suggested Delay (0.5.4 and older) | Turn Delay up a little first, then down. Maschine's knob probably still starts from the value before the suggestion. Fixed in 0.5.5 |
| Receive is silent at a short Delay, or Reserve stays near 0, and Suggested Delay is much higher than usual, on every channel from Live | In Live, turn off **Sync to Incoming Audio** under Settings > Link. It holds back Live's own playback by the Latency set there, and what Live sends comes later too: about 200 ms in one test |
| A burst of gaps when you open the Wi-Fi menu on a Mac | The Mac probably looks for other networks then, and its Wi-Fi pauses. Seen once, with 62 gaps in a minute, when Reserve was near 0. Keep the menu closed while you play, or connect the Mac by cable |
| The audio is steady but off the beat | Turn on Maschine's Link, and set Align to Beat or Bar |
| Up to 1.5 seconds of silence after choosing one of Live's channels | Live can first send old audio from its queue, which Receive leaves out. Wait a moment |
| Audio takes about 5 seconds to appear on the other device | A known Link delay on joining. Wait, or pick the channel again |
| Catch turns itself off again, or Loop stays on Filling | Less than one bar is in the memory. Check that Enable is on and Status says Receiving, and wait a few seconds |
| Catch gives a shorter loop than Length says | There wasn't that much in the memory yet, or it is longer than 21 seconds at this tempo |
| Some slices are missing on the pads, or they all just catch and release | In keyboard mode, choose the chromatic scale. Set Pads to Slices, not Catch |
| The caught loop is off the beat | Turn on Maschine's Link, then catch again |
| The Catch or stems settings are missing | The version is 0.5.6 or older, or the project was saved with one. Remove the plug-in from the sound and add it again |
| Keep and Kept are missing, or CATCH says NOT SAVED | The Receive is older than 0.9.0, or the project was saved with an older one. Remove Receive from the sound and add it again |
| A kept loop shows "Missing Sample" | Load it through Nightjar Drop 0.14.1 or later, not straight from the card: see [Keep a loop](#keep-a-loop-for-nightjar-drop) |
| Stems or Kept says No card, Can't write or Card full | Check the card and its free space: at least 200 MB must be left |
| The pads sound late in Live | That is mostly Live's Latency. See [Playing the pads through Live](#playing-the-pads-through-live) |
| SHIFT + MIXER doesn't open the network mixer | It isn't installed, or Custom Resources need a RELOAD: see [Install the network mixer](#install-the-network-mixer) |
| Sound Name is missing on Send's second page | The version is 0.5.6 or older, or the project was saved with one. Remove the Send from the sound and add it again |
| Feedback or a growing echo | The sound goes round in a circle. Two common ways: a Receive plays a channel from the Maschine+ that contains that same Receive; or a Receive plays Live's Main while Live plays a Send that contains that Receive. Turn off the Send on the group the Receive is in, or put the Receive in a group without a Send. Or choose a single Live track that doesn't play the Maschine+ |

## Limits

- On Wi-Fi, expect an occasional very short gap. In a 10-minute test there were 41, each faded so it doesn't click.
- Each Send and Receive carries one stereo channel, 16-bit. Up to 37 Sends, for three kits, and two Receives have been tried at once, with Live listening to five of the Sends. More use more CPU and Wi-Fi. The 37 Sends added 1 to 2 points on the CPU display.
- The plug-ins follow the session's tempo and never set it. They don't send or follow Start and Stop.
- Receive keeps one loop at a time, and forgets it when you turn Enable off or close the project.
- With Maschine's Link also on, the Maschine+ shows up as more than one Link device. That is normal.

## Install, update and remove

**Unlock first.** Plug-ins from others need an unlocked Maschine+ (Settings > SYSTEM > ADVANCED). Its unlock page warns that changes to the system are not supported and may void the warranty.

**The easy way:** open the [web installer](https://illperipherals.github.io/nightjar-network-audio/) in Chrome or Edge on a computer. It puts the plug-ins, the front panels and the network mixer on the SD card, updates and removes them, and backs up what it replaces. [Nightjar Drop](DROP.md) is there too, as a pre-release: tick it if you want it. It also installs the [script for Live](#the-colours-of-your-sounds-in-live). Nothing on your card is uploaded. It has been tried on one card, from a Mac; Windows is untested. The rest of this section is for doing it by hand.

**Install:** copy `NightjarSend.vst3` and `NightjarReceive.vst3` to `Native Instruments/VST` on the SD card. [For testers](TESTERS.md#open-the-sd-card-on-your-computer) says how to open the card on a computer. Then go to Settings > SYSTEM > ADVANCED > VST and press RESCAN.

**Update:** open a project that doesn't use the plug-ins, replace the files, then press RESCAN.

**Remove:** take the plug-ins out of your projects first. Then delete the two `.vst3` folders from `Native Instruments/VST` and press RESCAN.

### Install the network mixer

The mixer is a script mod for **Custom Resources** on Maschine 3.7.3. The plug-ins work without it. The [web installer](https://illperipherals.github.io/nightjar-network-audio/) does all of this for you. By hand, you need `nightjar-mixer-0.9.0.zip` from [Releases](https://github.com/illperipherals/nightjar-network-audio/releases), the [mod loader](https://github.com/illperipherals/maschine-mod-loader), Python 3 and the SD card on your computer.

1. On the Maschine+, press EXPORT once in Settings > SYSTEM > ADVANCED > Custom Resources.
2. Connect the card, and make a copy of `Native Instruments/Maschine Resources/Custom`.
3. Unzip the download. It holds a folder `nightjar-mixer`. Keep that name, the tool needs it. It is the same as `panel/mixer` in the source.
4. In the mod loader's folder, run this with the paths on your computer:

       python3 modtool.py install "<card>/Native Instruments/Maschine Resources/Custom/3.7.3" "<path to>/nightjar-mixer"

5. Put the card back and press RELOAD in the same place in Settings.

To remove it, run `python3 modtool.py remove "<card>/Native Instruments/Maschine Resources/Custom/3.7.3" nightjar-mixer` and press RELOAD. To update it, do the steps above with the new download. After a Maschine update, install it again once it supports the new version.

The plug-ins contain Ableton Link, so they are licensed under GPLv2 or later. They are not made or supported by Native Instruments or Ableton.

Ableton, Live and Link are trademarks of Ableton AG. Maschine is a trademark of inMusic NI GmbH. These plug-ins are not made, supported or endorsed by Ableton.
