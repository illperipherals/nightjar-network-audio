# Changelog

## Not released yet
Nightjar Drop is a pre-release with versions of its own. The web installer has it, not ticked.
- **Nightjar Drop 0.18.0, a rainbow instead of a flash:** when a guest's sound plays, their phone and its tags on the big screen drift slowly through solid colors. On the phone, the sun lines of the logo are behind the bird. They no longer flash at each start: the light stays while the sound goes on. Not tried at a show yet.
- **Nightjar Drop 0.17.0, effects in crowd chop:** holding a box now also offers Reverse, Low (half speed), Crush and Tape (a tape that stops), or makes the box silent. One effect for each box, with any note length. Not tried on a Maschine+ or a real phone yet.
- **Nightjar Drop 0.16.0, the QR code on the Maschine+:** while people can send, chop or join, CROWD shows the code of the guests' page on the right display, so a show needs no big screen for it. QR CODE hides it. Not tried on a Maschine+ yet.
- **Nightjar Drop 0.15.0, a new crowd chop page:** a tap on a pad plays its slice alone and shows its waveform large, without changing the beat; a tap on a box puts it there. Holding a box gives it a note length, from 1/8 to 1/64, with triplets. Red, yellow, blue and green on black, and icons on the buttons. Not tried on a Maschine+ or a real phone yet.
- **[Nightjar Drop](docs/DROP.md)** (`drop/`, a mod for the shared mod loader): people on the same network send samples from their phones, with tags and a live tag cloud. They record with the phone's microphone or pick a file, on a page made for dark rooms. Recordings are trimmed and brought to an even level. The sounds wait in a list on the Maschine+, where knobs scroll through sounds and tags, and LOAD puts one on a pad. When it plays, the phone that sent it and its tags on the big screen light up. The big screen also shows a QR code for the phones. A crowd call asks everyone for the same thing at once: phones and big screen count down, and all recordings become one sound. With crowd chop, a loop goes out to the phones as 16 slices, and people send it back in their own order, at exactly the same length. You change the list of calls on the Maschine+ itself. Every sound is saved on the card, and stays in the list to load again, also after a restart. Phones keep their own recordings too. A Nightjar Send on the pad stays. Tried only briefly on a Maschine+: see [Testing](docs/TESTING.md). The web installer has it as a pre-release, not ticked.

## 0.10.0 (January 2027)
- **Network mixer, see what goes out:** the meter of a Send shows what it sends, after Send Level, and not the sound's output. A word says who gets it: LIVE, ONLY YOU or MUTED. **Muting a sound or its Group now mutes its Sends too**, on every page, and so does SOLO for the others. If you muted sounds to hear them only in Live, turn the sound's level down instead. Needs the new Send and the new mixer together. One short try on the Maschine+.
- **From a fader to its plug-in:** in the network mixer, touch or turn a strip's knob and press PLUG-IN. The front panel of that Send or Receive opens, and its first button, MIXER, goes back. Needs the new mixer and the new front panels. Tried briefly on a Maschine+.
- **Receive sets itself up.** Turning Channel switches it on. Delay sets itself: down to the suggestion once a minute has been measured, and up when there are gaps that a longer delay covers. Suggested Delay then says Auto. Turning Delay makes it yours again, and turning Suggested Delay gives it back. Several Receives on Auto share one delay, so they stay in time with each other. Projects saved with 0.9.0 or older keep their Delay as it is. Tried briefly on a Maschine+.
- The script for Live stays at 0.8.0.

## 0.9.0 (December 2026)
- **One page with three views:** the network mixer and Nightjar Drop now look like one page. Buttons 1 to 3 are LIVE, SOUNDS and CROWD on both, and the last button does the main thing. Tried briefly on a Maschine+.
- Network mixer: its buttons no longer need SHIFT. **A1 TO LIVE** puts a Send on every sound of the Group and then asks Live for the tracks, with one press. **CATCH** loops the last bars of every Receive that is on and saves them for Drop. The switches of the strips are now with SHIFT, and UNSEND is now REMOVE, once those Sends are off.
- Receive's front panel: CATCH also saves the loop. KEEP is for loops caught with a pad or the knob.
- Nightjar Drop 0.14.2: one list for new and saved sounds, with "new", "all" and the tags on the knobs. OPEN, CALL and CHOP are now one list in CROWD with one button, START or STOP. A chop no longer needs uploads to be open.
- **Keep a caught loop:** Receive's new switch Keep, and CATCH in its front panel and in the mixer save the loop to the card. Nightjar Drop lists it with its length and tempo, ready for a pad. Tried briefly on a Maschine+. In a saved project, Keep appears after you remove and add Receive; until then the mixer and the front panel say NOT SAVED.
- Send has no changes in what it does. The script for Live stays at 0.8.0.

## 0.8.1 (December 2026)
- **Bold solid colours** in the front panels, the network mixer, Drop and the web installer: no more gradients or soft glows, also in the logo's sun. Not tried on a Maschine+ yet.
- **The plug-ins and the script for Live have no changes.** They stay at 0.7.0 and 0.8.0. Only the front panels and the network mixer are new.

## 0.8.0 (December 2026)
- **The plug-ins have no changes.** They stay at 0.7.0, so there is nothing to replace on the card if you have them. New are the scripts: network mixer, front panels and Live.
- **[Web installer](https://illperipherals.github.io/nightjar-network-audio/)** (`installer/`): a page that puts the plug-ins, the front panels and the network mixer on the SD card from Chrome or Edge, with a backup first, and the script for Live in the User Library. Tried once with a real card, in Chrome on a Mac: it updated the front panels, and every file arrived intact.
- **Tracks in Live with one button:** SHIFT and the fourth button in the network mixer make an audio track in Live for each Send of the Group, with its input, name and colour, armed for recording. It turns on Link in Live if it is off. It needs the new script for Live. Tried with seven tracks.
- Network mixer: with SHIFT, buttons for all Sends on or off, Record Stems, and Maschine's Link. Tried briefly on a Maschine+.
- Receive's front panel: buttons for Suggested Delay and Catch, on every page. Tried briefly on a Maschine+.

## 0.7.0 (December 2026)
- **Colours in Live:** a track in Live can take the colour of the Maschine+ sound that it listens to. It needs this Send, this network mixer and a small script for Live, which is a download of its own. Tried with five tracks on a Mac.
- Send: when a channel leaves the network, other listeners no longer go silent for up to 2 seconds. This could happen when any Send or other Link Audio device was switched off.
- Both: two plug-ins on the Maschine+ can no longer be given the same network port. It was rare; one of them then found no channels or no listeners.
- Receive: audio that it can't play no longer counts as good audio for a moment. Before, Status could show Receiving briefly and a fresh connection could come too early.
- Tests: the recovery test now waits until its senders have found each other, and notes how late its own loop runs.
- Network mixer: a long name has two lines. Before, its middle was cut out, so different sounds could look the same.
- User guide: a screenshot of the mixer from a Maschine+ in place of the drawing.

## 0.6.0 (December 2026)
- Receive: **Catch and chop.** Receive remembers the last 21 seconds. Catch loops the last 1, 2, 4 or 8 bars at once, on the bar, and goes on if the network fails. With Pads on Slices, 16 pads play slices of it. On a new third page, with **Memory** on the second. Tried briefly on a Maschine+. In a project saved with an older version the page appears after removing and adding the plug-in. Each Receive uses 8.4 MB more memory once it is on.
- Panels: a third page for Receive.
- Send: **Record Stems** records every Send in the project to the SD card, each to a WAV file of its own. The files start and end on the same sample. It needs no network and no computer. The front panel has a second page for it.
- Send: **Sound Name**, on the second page: 51 more channel names, for single drums. Off by default, and then nothing changes. In a project saved with an older version it appears after removing and adding the plug-in.
- **Network mixer** (a script mod for the shared mod loader): SHIFT + MIXER shows all Nightjar Sends and Receives on one page, with level, meter and status. The buttons switch them on and off.
- Network mixer: hold SHIFT and press the first button to put a Send on every sound of the selected Group, each with the exact name of the sound. Press it again to take them off. Tried on a Maschine+ with one kit of 16 sounds.
- Docs: how to play into Live over [one USB cable](docs/USB.md), without Wi-Fi. The plug-ins have no changes for this.

## 0.5.6 (December 2026)
- Receive: lighter. Its network thread wakes about a third as often, its resampling takes a little over half the time, and its playback memory falls from 14.5 to 8.5 MB. The sound, the settings and the longest Delay stay the same. Measured on a Linux computer; the saving on the Maschine+ is not measured.
- User guide: Receive that is silent at a short Delay, and the setting in Live that causes it.
- Send: no changes.

## 0.5.5 (December 2026)
- Receive: after turning Suggested Delay, the Delay knob goes on from the new value. Before, it went on from the old one, so Delay could refuse to go lower until it was turned up first.
- Send: no changes.
- User guide: how to sample and slice what Receive plays.

## 0.5.4 (December 2026)
- Receive: a packet that comes after a newer one now plays, as long as it comes before its time to be played, whatever the sizes of the packets. Before, it was dropped and its audio faded out. Over Wi-Fi this has not been seen yet; a network that reorders packets no longer breaks the sound up. No extra latency: Delay is the window.
- Receive: **Lost** now counts only packets that never came in time. A packet sent twice no longer counts, and one that came late but in time neither. The log adds `recovered` and `missed`.
- Panels: a new look. Brass is what you can change and the network, cream is a reading, and green, yellow and red are only for lamps and the meter. A small drawing shows where the sound goes, and the level meter is wider.
- Panels: they now work next to other people's panels that are made from NI's example, such as those of CreativeCave's instruments. Before, whichever was installed last removed the PANEL button of the other.
- Send: the plug-in itself has no changes.

## 0.5.3 (December 2026)
- Receive: connects afresh also when a channel has never delivered usable audio. Before, it did so only if audio had played. The first time after 12 seconds, then every 60.
- Receive: a channel that comes back after more than 12 seconds no longer loses its new connection at once. It gets the whole wait to itself.
- Receive: **Left Out** on the second page: how much audio the sender skipped in the last minute, although no packet is missing. In a project saved with an older version it appears after removing and adding the plug-in.
- Receive: the log counts rejected packets, packets out of order, new requests and fresh connections. **Lost** means the same as before; a swapped pair of packets counts twice in it.
- Tests: recovery, the counts, and that the audio code never allocates memory, takes a lock or waits.
- Send: no changes.

## 0.5.2 (December 2026)
- Receive: Suggested Delay is steadier. One bad stall no longer pushes it up to 2,000 ms for a minute: it leaves out the 3 worst seconds of a minute, and stalls too long for any sensible delay.
- Send: no changes.

## 0.5.1 (December 2026)
- Send: opening a project again no longer leaves a Send as "Drums 2" when it should be "Drums". Live lost such a channel until Enable was switched off and on.

## 0.5.0 (December 2026)
- **New names: Nightjar Send and Nightjar Receive.**
- The files are now `NightjarSend.vst3` and `NightjarReceive.vst3`.
- The thumbnails show the Nightjar logo in place of Ableton's badge.

## 0.4.0 (December 2026)

**Plug-ins**
- Send: a choice of 20 channel names. A name that is taken becomes "Drums 2". Shows Devices, Link Tempo and Skipped.
- Several Sends and Receives at once.
- Receive: a second page with Devices, Link Tempo, Lost, Gaps, Reserve and Stream Rate. Turning Suggested Delay uses it. Connects afresh after 12 seconds without audio.
- Link: one lost request no longer silences a stream for seconds. Fixed a crash when a peer closes during Link's network rescan (0.3.0 has it).

**Panels**
- Number, name and CPU load in the format of Maschine's own top bar.
- The arrow buttons turn the pages.
- A larger level meter that says whether it shows the sound, the group or the master.
- The Nightjar logo.

## 0.3.0
- Signal and Suggested Delay, front panels with the Link badge, CPU load on the panel.

## 0.2.0
- Status in Receive. The vendor is now Nightjar Solutions.

## 0.1.0
- First Send and Receive, one channel each.
