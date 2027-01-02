# Nightjar Drop

People in the room send sounds from their phones, and you put them on your pads. When a sound plays, the phone that sent it lights up. With a crowd call, the whole room makes one sound together. And with crowd chop, people put a loop of yours in their own order. The Maschine+ receives them itself: no computer, no account and no internet.

> **A pre-release, version 0.18.0.** On one Maschine+, each of these has worked briefly: sounds sent from a phone on pads, the views LIVE, SOUNDS and CROWD, a loop from Nightjar Receive on a pad, and crowd chop with one phone, which lit up when its beat played. Not confirmed there yet: the QR code on its own display, the new crowd chop page with its large waveform, note lengths and effects, recordings made on a phone, the tags on the knobs, several phones at once, crowd calls, changing the calls on the device, the list of all sounds after a restart, sounds kept on the phone, and UNDO after LOAD ([Testing](TESTING.md)). It has not been used at a show. Save your project before you try it.

## What it needs

- The [shared mod loader](https://github.com/illperipherals/maschine-mod-loader). Drop is one of its mods, like the network mixer.
- A Wi-Fi network that the Maschine+ and the phones are both on. Use a router of your own rather than the venue's network, which often keeps phones from reaching other devices. It needs no internet.

You don't need MCP Server. Drop finds the file through Maschine's own file browser, out of sight, and hands it to the Sampler. If that fails while MCP Server is on, it asks MCP Server instead.

> **MCP Server lets everyone on the network control your Maschine+**, without a password, so leave it off with an audience on the same network. While it is on, the page says so and shows the address in red.

## Install

The [web installer](https://illperipherals.github.io/nightjar-network-audio/) has Drop as a pre-release. Tick it there; it is never installed without that. Then press RELOAD on the Maschine+ (Settings > SYSTEM > ADVANCED > Custom Resources). The same page updates and removes it. Removing it leaves the sounds that people sent.

By hand, into the folder `Native Instruments/Maschine Resources/Custom/3.7.3` on the card:

1. Copy `mod.lua`, `NightjarDropPage.lua`, `FindPath.lua`, `Pads.lua`, `server.py` and the folder `web` from `drop/` to `Scripts/Mods/nightjar-drop`.
2. Copy `style.txt` to `stylesheets/Maschine/HW/MaschineMH1071/Mods/nightjar-drop.txt`, and the pictures to `pictures/Maschine/HW/MH1071/Mods/nightjar-drop`.
3. Add `"nightjar-drop",` to `Scripts/Mods/enabled.lua`, and the stylesheet to the list at the top of `ExpandYourSoundPage.txt`, like those of the other mods there.
4. Press RELOAD on the Maschine+.

The mod loader's `modtool.py` leaves out files that end in `.py`, so it can't install Drop as it is.

## On the Maschine+

**SHIFT + SAMPLE** opens the page and closes it again. Uploads go on while it is closed. The first three buttons are the same everywhere, and the last one does the main thing:

| View | What it is for |
|---|---|
| LIVE | The [network mixer](USER-GUIDE.md#the-network-mixer), from 0.9.0 on. It is a mod of its own |
| SOUNDS | Put a sound on a pad |
| CROWD | Ask the room for something |

### Sounds

![Drawing of the page: the two new sounds on the left; the picked one, its tags, the pad, the strip with "new 2" picked, and the address on the right](images/drop-page.png)

*A drawing, not a photo.*

| Control | What it does |
|---|---|
| 4-D encoder or knobs 1 to 4 | Pick a sound |
| Knobs 5 to 8 | Choose what the list shows: the **new** sounds, **all** sounds, or those with one tag |
| Pads | Pick the pad, and play as always. A press never loads anything |
| SKIP | Takes a new sound off the list |
| LOAD | Puts the sound on the pad, and the next one is picked |

### All sounds

Every sound is saved on the card as it arrives, with its name, sender and tags. You don't have to do anything for it. **all** has them, the newest first, also those from other nights and those that you have loaded before. A loaded sound stays there.

- The list has the newest 500. Skipped sounds are not in it.
- The files are in `Native Instruments/Nightjar Drop/<date>`, skipped ones in `Skipped` below that. The names, senders and tags are in `Sounds.txt` beside them. Everything stays until you delete it on a computer, and a project that uses a sound needs its file there.

### Crowd

![Drawings of the page: the list of what to ask for, with "Everybody clap!" picked and the START button; "Send us any sound" while it is on, with a large QR code and "Scan to send"; the countdown with "37 phones are in" and the code; and "Chop a loop" while it is on, with the code and 6 beats that came back](images/drop-call-page.png)

*Drawings, not photos.*

Pick what you want from the room, and press **START**. **STOP** ends it. What is on says **on now** in the list, and what comes back is in SOUNDS.

**The QR code:** while what you picked is on, the right display shows a code of the guests' page, for people near the stage. **QR CODE** hides it, to see the details, and brings it back. The phones must be on the same Wi-Fi: the code doesn't bring them onto it. For the whole room there is [the big screen](#the-big-screen).

| In the list | What happens |
|---|---|
| Send us any sound | People can send sounds from their phones until you stop it. It is off after every start of the Maschine+ |
| Chop a loop | The phones get a loop of yours to put in a new order: see [Crowd chop](#crowd-chop) |
| Everybody clap!, and the others | Everyone makes one sound at the same moment: see [Crowd calls](#crowd-calls) |
| Write a new call... | Adds a call of your own: see [Change the calls](#change-the-calls) |

## With Nightjar Send and Receive

- **Send stays.** LOAD changes only the Sampler of a pad. Its Nightjar Send and its effects stay, so a new sound goes straight on to Live on the same channel.
- **Receive is left alone.** LOAD refuses a pad with a Nightjar Receive, and one with an instrument other than the Sampler.
- **An older sample is replaced.** UNDO should bring it back.

### Loops from Nightjar Receive

Receive can [catch a loop](USER-GUIDE.md#catch-and-chop) of what comes from Live or another device. CATCH also puts that loop into Drop's list, with the tag `loop`, and the page shows its length in bars and its tempo. Open the page, and the newest loop is picked: choose a pad and press LOAD. This needs Receive 0.9.0 or later.

- It works while nobody can send. If Drop isn't running yet, opening its page starts it, and that fetches the loops.
- The loop starts on a bar line and is a whole number of bars long. It keeps the tempo it was caught at.
- Loops are yours: guests neither see their tag in the cloud nor hear of them when they play, and loops take no place in the list from the guests.

## For the audience

The address is at the bottom of the page, such as `maschine-plus.local:3030`. Type `http://` in front of it. Some phones can't find that name. The number next to it does not depend on the name, so give the Maschine+ a fixed address in the router. The [big screen](#the-big-screen) shows a QR code of it.

![The page on a phone: a big sun to record, the recording with a ring, the sound with tags to tap, "Sent!" with the hint to keep the page open, and the note about the phone's warning](images/drop-guest.png)

The page is made for a dark, loud room: black, with big buttons, and everything that happens can be seen. People tap the sun to record with the microphone, or pick a sound file. Then they tap up to five tags and send. A name is optional. The phone trims both ends, brings the loudest point to -1 dB (by 18 dB at most) and keeps the first 30 seconds. It measures how loud the room is and trims to what stands out from it, so it also works where it is never silent. It says so under the waveform. Sounds sent from a program stay as they are. The **tag cloud** shows what others used and updates itself every few seconds.

### Sounds stay on the phone

Each recording also stays on the phone that made it, by itself, even if it was never sent. **My sounds** on the first page has them: send one again, save it as a file, or delete it. After sending, **Save it to my phone** makes a file right away.

![The first page with "My sounds (1)", "Sent!" with "Save it to my phone", and the list with Use, Save and Delete](images/drop-kept.png)

- The phone's browser keeps the last 30, for this address only. It may clear them after some days, and the page can only be reached at the show. So people should save as a file what they want to keep.
- A private window forgets them when it is closed. The recordings that a phone makes in a crowd call are not kept.

### The big screen

A page for everyone in the room to look at: `/cloud` at the same address, such as `http://192.168.8.50:3030/cloud`. Open it in a browser on a laptop with a projector or a TV, or on a tablet at the bar, on the same network as the Maschine+.

![The big screen: the tag cloud on the left, a QR code with "Scan to send" on the right, and the address below](images/drop-screen.png)

It shows a QR code of the guests' page, the tag cloud, and the countdown of a crowd call. The code is there while people can send, chop a loop or join a call. It holds the number of the Maschine+, because some phones can't find its name, or your own domain if you have [a certificate for it](#recording-and-the-phones-warning).

**Without a screen:** people can scan the code on the Maschine+ itself. Or open this page before the show and print the code. It works as long as the Maschine+ keeps its address, so fix that in the router first. The phones must be on the same Wi-Fi: the code doesn't bring them onto it.

**Tags you don't want to see:** write them in a text file named `Hidden tags.txt`, one a line, in the folder `Native Instruments/Nightjar Drop` on the card. It is read each time you start or stop "Send us any sound". The names of sounds are not filtered, but only you see them.

### Crowd calls

You ask, everyone does it at the same moment, and all phones together make one big sound for a pad.

![A phone with "Everybody clap!" and a countdown, the same phone after "I'm in", at the moment itself with "NOW!", and after it; below, the big screen with the countdown and with "NOW!"](images/drop-call.png)

1. In **CROWD**, pick what to ask for with the encoder, and press **START**.
2. Every phone that has the page open, and the big screen, count down from 20. People tap **I'm in** and allow the microphone. Your page shows how many are in, and STOP calls it off.
3. **Turn the music down for the moment itself.** The phones hear everything in the room.
4. At zero everything says NOW!, and the phones record 4 seconds by themselves and send them.
5. Drop lines the takes up, spreads them from left to right and mixes them. The sound is then picked in your list, with the tag `crowd`. LOAD puts it on a pad, and when it plays, every phone that took part lights up.

- **Your own calls:** change the list on the device: see [Change the calls](#change-the-calls).
- **Ask people to open the page and record something early in the night.** The first time, a phone shows its warning about the connection, and 20 seconds are short for that.
- Up to 150 phones can join one call. Only the mix is saved, not the single takes.
- A phone that is slow to send holds the mix up for 25 seconds, or up to a minute more if it has begun to send.

### Change the calls

In **CROWD**, EDIT changes the picked call, and DELETE asks once more before it deletes. **Write a new call...** at the end of the list adds one. Writing opens a keyboard, much like Maschine's own for names:

![Drawing of the keyboard page on the Maschine+: "New call" on the left; on the right the text "Bark like a dog", three rows of letters, digits and signs, and the buttons CLEAR, SPACE, BACKSPACE, CANCEL and SAVE](images/drop-call-edit.png)

*A drawing, not a photo.*

| Control | What it does |
|---|---|
| 4-D encoder, or knobs 5 to 8 | Turn to a letter, sign or digit. Tilting the encoder moves over the keyboard |
| Press the 4-D encoder | Types it |
| Knobs 1 to 4 | Move the cursor in the text |
| SPACE, BACKSPACE, CLEAR | Type a space, take away the character before the cursor, or empty the text |
| SAVE, CANCEL | Keep the call on the card, or leave without a change |

A call has at most 60 characters. When you delete the last one, the built-in calls come back.

You can also write the list on a computer: it is the text file `Crowd calls.txt`, one call a line, in the folder `Native Instruments/Nightjar Drop` on the card. It is read each time you open the page.

### Crowd chop

You give the crowd a loop, and they send it back in an order of their own.

![The phones: the invitation "Chop the beat"; slice 14 picked, with its large waveform, the 16 boxes of the beat and the 16 colored pads; the lengths and effects of a box; and "Sent!"](images/drop-chop.png)

1. In **CROWD**, pick **Chop a loop**. It takes the sound that is picked in SOUNDS, or else your newest [loop from Nightjar Receive](#loops-from-nightjar-receive). Knobs 5 to 8 choose another one.
2. Press **START**. People need nothing else to be on.
3. Every open page shows **Chop the beat**, within a few seconds. Who says "Not now", or is recording, finds a button for it on the first page.
4. On the phone the loop is cut into 16 equal slices, and plays. The 16 boxes are the beat, and the 16 pads are the slices:
   - **Tap a pad** to hear its slice by itself and see its waveform large. This changes nothing in the beat.
   - **Tap a box** to put that slice there. With no slice picked, a box plays its own.
   - **Hold a box** to choose how long its sound is: 1/8, 1/16, 1/16 triplet, 1/32, 1/32 triplet or 1/64. Short ones repeat the start of the slice. 1/8 and the 1/16 triplet fill two boxes.
   - **Below the lengths are the effects:** Reverse, Low (half as fast, so an octave lower), Crush (rough, like an old sampler) and Tape (slows down until it stands still). Silent leaves a gap. A box has one of them, with any length. Tap it again to take it off, and tap beside the menu to close it.
   - The buttons between them play or stop the beat, mix it up, and undo. The small waveform at the top goes back to the whole loop. The paper plane sends the beat. A name is optional.
5. The new beats arrive in your list with the tag `chop`. Load them like any other sound. When one plays, its phone lights up.
6. **STOP** takes the loop back. Beats that people are still making count for 2 minutes more.

- **A beat that comes back has exactly the loop's length**, so it stays in time with it. The phone sends only the order, the lengths and the effects, and the Maschine+ cuts the new sound from its own file. So the quality is that of your loop.
- **Use a loop of whole bars.** The slices are equal parts: a loop of one bar gives sixteenth notes, one of four bars quarter notes. The lengths of the boxes are named to match, when the loop comes from Nightjar Receive. Other sounds work too, from 1 to 30 seconds; there the lengths say how often the slice plays.
- People hear the loop from their phone, which is hard in a loud room. The lit box shows where it is.
- Each phone can have 5 sounds waiting, beats included. Pick or skip some to let more in.
- Everyone who has the page open can get the loop while it is offered.

### "That's you!"

When a sound plays, the phone that sent it lights up, and its tags light up on the big screen. The light drifts slowly through the rainbow, one solid color at a time.

![A phone that says the sound is on a pad, the same phone with "That's you!" and the sun lines of the logo on a green screen, and the big screen with the tag voice lit](images/drop-you.png)

- **It listens to the pad's output**, on every page of the Maschine+ and in every group. So it should work for pads, patterns and scenes alike. A sound that is muted or very quiet lights nothing.
- **It never flashes.** The light comes up in about half a second, stays while the sound keeps starting, and goes out slowly 4 seconds after its last start. So a loop is one calm light, however fast you play. A whole rainbow takes 24 seconds. On phones set to reduce motion, it is one color that stands still.
- **The page has to be open on the phone.** Over HTTPS the page also keeps the screen on, for 20 minutes after the last sound that was sent or played. Over plain HTTP the phone locks as always. A phone that was locked shows afterwards that its sound is in the show.
- **It stops** when you load another sample on the pad, move the pad to another place, or open another project.
- **No names go out.** Everyone's page hears only the number and the tags of a sound that plays.

### Recording, and the phone's warning

Browsers give a page the microphone only over a secure connection (HTTPS), and nobody on the internet can vouch for a Maschine+ in a club. So the first tap on Record explains that the phone will warn that the connection is not private, and how to go on. Most phones ask only once. One phone has been past it so far. Picking a file needs none of that. The connection is encrypted, but the phone can't check who is at the other end.

**Without the warning:** you need a domain of your own. Get a certificate for a name in it, such as `drop.example.com`, and put it on the card in `Native Instruments/Nightjar Drop` as `certificate.pem` (with the whole chain) and `key.pem`. Let your router answer that name with the address of the Maschine+, and give people `https://drop.example.com:3030`. Never share `key.pem`. This has only been tried on a computer.

## Limits

30 seconds and 12 MB a sound, 5 waiting sounds for each phone, 64 in all. Uploads stop when the card has less than 200 MB free.

After a restart no sound is new any more; they are under [all](#all-sounds).

There is no password: everyone on the network can send while "Send us any sound" is on. Your audience needs to know that their sounds may be played and recorded; the page says so.

## Send from a program

The web page uses this address, and anything else can too:

```sh
curl --data-binary @door.wav "http://maschine-plus.local:3030/api/samples?name=Door&from=Ana&tags=door,loud"
```

The body is a WAV file: mono or stereo, 16 or 24 bit or 32 bit float, 8 to 96 kHz. `name`, `from` and `tags` are optional. The answer is JSON: `id`, `name`, `tags` and `seconds`, or `error` with a sentence that says why. `GET /api/state` tells whether uploads are open, how many sounds wait, and the tags with their counts. `GET /api/live` stays open and sends an event whenever a sound starts (server-sent events): `run`, `ids` and `tags`. `run` changes when the server starts again, and the numbers then begin at 1.

## If something isn't right

`Scripts/Mods/loader-log.txt` on the card has lines that start with `drop`, among them which way of loading was used. `Native Instruments/Nightjar Drop/Last load.txt` has the steps of the last LOAD, also after a crash. The server's own log is lost when the device is switched off.
