# Testing

Version 0.5.6, December 2026. It differs from 0.5.5 only in how much work and memory Receive needs (first two rows below). 0.5.5 differed from 0.5.4 only in how Receive passes on Suggested Delay (see "Open"). Neither has been through the whole listening test. 0.5.6 played clean on the Maschine+ in a shorter check. **The Receive of 0.5.4 has passed the simulations and a run over real Link traffic on the Mac, and played on the Maschine+ on 22 December 2026, in a build still labelled 0.5.3.** [The listening test](#listening-test-for-054) on 23 December passed all seven steps, with one small fault (see "Open"). The final build of 0.5.4 has passed the validator and all the Mac tests (its row is below). The other checks marked 0.5.4 were done with builds from before the version number changed. 0.5.3 ran for 11 minutes on the Maschine+, and a build just before it for 10 (both marked 0.5.3); its recovery works there too, with a test sender. The checks marked 0.5.2 were done with that version. The other checks there are from 0.5.1 or earlier. Maschine+ 2.4.0, Maschine 3.7.3, 48 kHz, 128 samples, Ableton Live 12 Lite 12.4.17. **Almost everything over the network was tested on Wi-Fi.** Four checks on 22 December 2026 had the Maschine+ on a cable and the Mac on Wi-Fi. One check on 23 December used only a USB cable between the two. Nothing was tested with a network cable at both ends.

## On the Mac

| Test | Result |
|---|---|
| **0.5.6, the final build of 23 December 2026** (commit `e670f3e`) | Validator 47 of 47 for both plug-ins. Playout (41 cases), counts, status logic, Link's own tests, names, features, recovery, safety and both plug-ins in a host pass at the first try, with no forbidden call in the audio code. Two playout cases are new: audio a day old stays silent, and the audio thread stands still for 1 s. The first fails without the new check in `valid()`. On a Linux computer the playout cases also pass without SSE2, and the memory checker finds nothing in them. **Not run:** the thread checker. Played on the Maschine+, see below |
| 0.5.6, what it saves, on a Linux computer (12 s, twice) | Network thread of one Receive: 2.1 to 1.0% of a core, 1,265 to 447 wakes a second. `Playout::render()`: 4.6 to 2.7 µs a block of 128 frames. Memory of `Playout`: 14.5 to 8.5 MB |
| **0.5.5, the final build of 23 December 2026** (commit `ca41604`) | Validator 47 of 47 for both plug-ins. Both files are identical to the test build (commit `546bacc`) that was tried on the Maschine+. Playout, counts, status logic, names, features, recovery, safety and Link's own tests pass, with no forbidden call in the audio code. **The test of both plug-ins in a host failed once, then passed six times in a row.** In the failed run Suggested Delay rose from 30 to 40 ms during the test and Delay took 40, as it should, but the last check still expected 30. That looks like a fault of the test, which is not corrected yet. Not run again: the thread and memory checkers |
| **0.5.4, the final build of 23 December 2026** (commit `c56cbea`) | All pass. Validator 47 of 47 for both plug-ins, and both report 0.5.4. Playout 39 cases, counts 29, Link's own tests 65, names 8 checks, features 36, status logic, recovery, both plug-ins in a host. No forbidden call in the audio code, and nothing from the thread and memory checkers. The panel check passes with a full export of 3.7.3. The panels changed after this build, the plug-ins did not |
| VST3 validator | 47 of 47 for both plug-ins |
| Link's unit tests with our changes | 65 test cases pass |
| 0.5.3, playout simulation | 23 cases pass |
| 0.5.4, late packets: jitter of 15 and 50 ms in order, and the same with packets overtaking each other, with 1% loss, sent twice, a new stream, the timeline moving, and a Delay too short for them; all again with packets of 128 and 32 frames in turn, and of any size from 16 to 640 | 39 of 39 playout cases pass. Before the change the 12 cases with overtaking failed: at 15 ms the level fell to 0.1–26% with 1,326 dropouts in 20 s. A first version kept a place for each missing packet, guessing its size from the one before; with sizes that vary it recovered 0 to 2 of thousands. Now no dropouts and every late packet played |
| 0.5.4, counts of late packets: one 40 places late (played; missed with Delay 60 ms), every 50th 3 places late, a swapped pair; with sizes of 125 and 31 frames in turn: a swapped pair, three in reverse, one 40 places late, one of two missing never coming | 29 cases pass |
| 0.5.4, late packets over real Link traffic: a Send and two Receives on the Mac, every packet delayed independently by a test harness, 30 s, Delay 200 ms, after 30 s without delays as a control | About 4,560 packets came out of order in each Receive; all of them were played, none missed. The few gaps, jumps and left-out audio were as many as in the control, where the harness itself fell behind, so they came from the Mac's scheduling and not the delays. The Mac could not meet the harness's strict timing check, so this measures recovery, not the network |
| Opening a project again: the new Sends take over the names, in order | Pass |
| Suggested Delay: single stalls, 35 seconds of them, and a connection that is always late | Pass |
| 0.5.3, what is counted: lost, out of order, sent twice, left out by the sender, and not a jump of the session's time or a stall of the network | 22 cases pass |
| 0.5.3, recovery, with the waits shortened from 12 and 60 s to 3 and 8: a channel that never sends, that sends what can't be used, that stops, that leaves and returns (once for longer than the first wait, once with late audio, once three times in a row), and silence | Pass. With the old rule the same test fails for the first two and for a returning channel |
| 0.5.3, audio code: three Sends and two Receives on five threads, switched, renamed and restarted quickly; both plug-ins in a host | No allocation, lock, wait or write in 35,000 blocks. The thread and memory checkers find nothing in the same test |
| 0.5.3, a project state of 0.5.2 | Loads with its settings and channel |
| Features: names, two Sends, two Receives, details, reconnecting | Pass |
| As a plug-in host sees them | Pass. Send changes none of the local audio |
| Longest pause after a lost request | 4.02 s with Link's own timing, 0.10 to 0.15 s with ours |
| Memory checker | Nothing found |
| Thread checker | One warning, judged a false alarm |
| Closing 48 peers during Link's rescan | No crash in 5 runs. 2 of 4 crashed without the fix |

## On the Maschine+

| Check | Result |
|---|---|
| Two Sends at once, two Receives at once | Work |
| Writing to the SD card from a plug-in, 26 December 2026, with a test plug-in (`tests/device/cardtest`) on two sounds: takes of 2, 9 and 11 s, the last with 16 files at once | All saved, no audio lost. Slowest write 507 ms, queue at most 9% full. |
| Record Stems in Send on the Maschine+, 26 December 2026: seven takes, the longest 5 min 4 s with two Sends, one of 39 s with three | In each take all files have the same length. No dropouts found in the three longest. Two Sends in a row on one sound gave identical files, byte for byte (the 39 s take). Not tested yet: many Sends at once, a full card, taking the card out |
| Opening a project again with 0.5.1 | Send became "Drums 2" for a moment, then took back "Drums" |
| Time Send takes | At most 0.3 ms of the 2.7 ms available, over 4.5 hours |
| Live and Maschine+, both directions | Work |
| Maschine+ on a cable, Mac on Wi-Fi, 22 December 2026: Send into Live, a looped pattern, planned for 5 minutes | Pass by ear: Status Sending, Skipped 0, no dropouts heard. The recording was not checked. For this row and the next four: router GL.iNet Opal, adapter TP-Link UE306 on the Maschine+, and the build of 20 December, labelled 0.5.3 but with the plug-in code of 0.5.4 (checked by its checksum) |
| The same setup: Receive from Live for about 15 minutes at Delay 20 ms, the lowest setting | Pass. Lost, Gaps and Left Out 0 and Reserve 20 ms at the last reading, which covers one minute. Suggested Delay was 20 to 30 ms, with one jump to 150 ms; the counts during it were not read, so a short dropout then is possible |
| The same setup: network cable pulled for 20 seconds while Receive ran | Pass. The sound came back by itself after 4 seconds, with the same address |
| A real change of address while Receive ran: from the cable to the router's Wi-Fi | Pass. Receive was back within a few seconds |
| Wi-Fi at both ends, as a control: Receive for about 5 minutes at Delay 20 ms | Lost, Gaps and Left Out 0. So the cable made no difference that could be measured on this network |
| Over one USB cable, 23 December 2026: Send into Live on the Mac, the Maschine+ in standalone with Wi-Fi not connected and no Ethernet adapter | Pass by ear, for a few minutes: Status Sending, Skipped 0, sounded good. USB networking was already on (`usb otg: midi ethernet`), and 5 of 5 pings came back in about 0.7 ms. One Send only. The plug-in version, the exact time and a recording are not noted. How to: [USB](USB.md) |
| Panels with 0.5.1, both pages of Receive | Work on a group and on a sound |
| 0.5.3, Send and Receive together in a new project, over Wi-Fi, about 10 minutes | Both load and connect to Live, no restart. Receive took at most 83 µs of the 2,667 µs a block lasts. 118 packets lost, 126 gaps. Page 2 of the panel shows Left Out |
| 0.5.3, Left Out in that run | **Wrong once:** within 12 seconds it added 16.5 s that nobody had left out. The time stamps of Live's audio jumped back and forward again while packets kept arriving: Live was sending old audio (next row but one). Fixed since |
| 0.5.3 with that fix, 11 minutes on the Maschine+ | Left Out stayed at 0, although Live sent audio that was 20 and 31 s old. No restart, no fresh connection |
| 0.5.6: Receive from Live on the Maschine+, Delay 50 ms, 23 December 2026 | Pass by ear: clean. At a Delay of 20 ms it was silent at first, with Suggested Delay at 280 ms: Live's Sync to Incoming Audio was on. With that off it plays at 20 ms, and Suggested Delay says 30 ms. How long it ran, and Lost and Gaps, are not noted |
| 0.5.4, the new Receive installed on the Maschine+ | Scans and is listed, no restart of Maschine. Played there on 22 December, see above. Over Wi-Fi no packet has come out of order so far (1.8 million packets), so the change matters on networks that reorder |
| 0.5.3, recovery on the Maschine+, with a test sender on the Mac over Wi-Fi | Pass. Channel that sends nothing: fresh connection after 12 s and again 60 s later, then sound as soon as the sender began. Same channel sending a rate Receive can't play: fresh connection after 12 s, then sound again. No restart. Not seen: a connection that is really stuck, which only a fresh one cures |
| Old audio from Live, measured on the Mac: five to eight subscriptions each to three channels of Live 12.4 | Two channels, returns A and B, began with audio from before the last unsubscribe every time, for up to 1.49 s, the length of 128 buffers of 512 frames. Main never did. In a simulation with Delay at 500 ms or less, Receive plays none of it and stays silent until the new audio comes |
| The same with our own sender on Link 5.0b4 | One old packet of up to 120 frames, then new audio: 7 of 7 times |
| Opening a saved project with 0.5.2 | Same settings, both directions connect. Suggested Delay rose to 150 ms after a stall and was back at 80 ms about 27 seconds later |
| Send and Receive for an hour with 0.5.1, playing | No crash or restart, steady memory, 36 to 39 °C, CPU load 48% on average. 3 audio overloads, 2 of them while files on the device were being searched |
| Audio from Live in that hour, Delay 240 ms | Gaps in 291 of 3,602 seconds; 115 of 1.26 million packets lost. Most gaps are probably audio that Live left out (see DESIGN.md). About 35 seconds came up to 3 seconds late |
| Live's Buffer Size, 0.5.2 at Delay 60 ms, about 7 minutes each while playing | 512 samples: 85 gaps. 1024: 150 gaps. Most of them in one bad minute each. Live left out about as much audio both times (0.3 and 0.4%), so the larger buffer did not help |
| Receive for 10 minutes (an earlier version) | 41 very short gaps |

## Listening test for 0.5.4

**Run on 23 December 2026: all seven steps passed, with one small fault.** It was run with the final build. About 20 minutes. It checks that the new Receive still plays well, and that the new panels work. It can't show that late packets are recovered: none had come out of order over Wi-Fi before this test. That needs a sender that delays packets on purpose, or a network that reorders them.

Before you start: use the original power supply, a new project and a low volume. Install the plug-ins and the panels of this version. Set Maschine's tempo, then turn on Link on both devices, and Link Audio in Live. Turn every Send off until step 6, so that nothing feeds back.

Network: both devices go through a GL.iNet Opal router. The earlier results are not marked with a router, so compare them with care. Note whether each device is on the Opal's Wi-Fi (2.4 or 5 GHz) or on a cable. On 23 December both were on Wi-Fi at first, then the Maschine+ went on a cable; the band is not noted.

| | Do this | What should happen | Result |
|---|---|---|---|
| 1 | Put Receive on an empty sound, turn Enable on, choose Main - Live, set Delay to 200 ms. Play steady music in Live for 10 minutes. Look at page 2 every few minutes | Clean sound apart from rare short gaps. Status says Receiving. Note the highest Lost, Gaps and Left Out, and the lowest Reserve | **Pass**, in about 5 minutes instead of 10. 23 December, the Mac on Wi-Fi, the Maschine+ on a cable: clean sound apart from one short bad patch, with Lost 25 and Gaps 4. Left Out 0, Reserve 200 ms at the last reading. An earlier run, both on Wi-Fi, had Live's Sync to Incoming Audio on by mistake, which made Live send about 200 ms late and used up the Delay: Reserve 0 ms, and Lost 30 and Gaps 62 when the Wi-Fi menu was opened on the Mac |
| 2 | Set Delay to 20 ms for half a minute, then turn Suggested Delay | At 20 ms there may be gaps, though a run on 22 December had none. No loud clicks and no old audio. Clean within a few seconds of the longer Delay, and Gaps falls back within about a minute | **Pass.** 23 December, the Mac on Wi-Fi, the Maschine+ on a cable: Suggested Delay was 30 ms and Delay took it. No loud clicks, clean again almost at once |
| 3 | Choose another of Live's channels and go back to Main, three times. Turn Enable off and on, three times | The right channel comes back each time, after up to 1.5 seconds of silence, or about 5 when it joins. Nothing of the old channel plays later | **Pass.** 23 December, the Mac on Wi-Fi, the Maschine+ on a cable, Delay 30 ms: the sound came back almost at once every time |
| 4 | Save, open another project, then open this one again | Same channel, Delay and Level, and the sound comes back by itself | **Pass.** 23 December, the Mac on Wi-Fi, the Maschine+ on a cable: same settings, and the sound came back by itself. Also stopped Live for 10 seconds and played again, three times: the level came back each time without touching Enable, unlike once on 22 December |
| 5 | Open Receive's panel while music plays, both pages. Turn every knob, and turn Enable off and on | The meter moves with the sound. The lamps match the text below them: grey for Off, green for Receiving and Good. Nothing is cut off or overlaps | **Pass, with one fault.** 23 December: the panel looked right, its lamps matched and its meter moved. Delay's knob stuck at 30 ms after Suggested Delay was used, see "Open" |
| 6 | Turn Receive off. Put Send on a drum group, turn Enable on, and choose it in Live. Open its panel. Then try it on a sound and on the master | You hear the group in Live. The title says which group, sound or master it is on, and the meter's title does too. The meter moves | **Pass.** 23 December, the Mac on Wi-Fi, the Maschine+ on a cable: group, sound and master all sounded good in Live. The meter moved, and its title said GROUP OUTPUT and MASTER OUTPUT; the title for a sound was not noted |
| 7 | All through the test | No crash, no restart, no switch-off. CPU on the panel stays below 90% | **Pass.** 23 December: no crash, restart or switch-off. CPU about 25% at most, from memory |

## Open

The [test plan](TEST-PLAN.md) has the steps for the first point and for the main untested setups.

- **The Maschine+ switched off once** while an early Receive ran on USB-C power. A 10-minute repeat on the original supply was fine. The cause is unknown.
- On the test network, audio from Live sometimes stalled for up to half a second. The Maschine+ also changed its network address often. The Wi-Fi is the likely cause, not proven.
- Maschine counted audio overloads while plug-ins were being added. None were linked to Send or Receive, and the cause is unknown.
- 0.5.4: the recovery of late packets has not been seen on the device at all.
- **Seen once on 22 December 2026, cause unknown:** after playback started in Live, Receive showed no output level until Enable was turned off and on. At a later start the level came by itself.
- **Seen once the same day, cause unknown:** the new panel of Receive drew Enable's switch as on while the text below it said Off. After turning it off and on by hand, both agreed.
- **23 December 2026, cause found:** the PANEL button was missing on the Maschine+. An installer for other instruments had replaced the panel files, which had the same names. Nightjar's now have names of their own. With the new files the button is back on the Maschine+, and the other instruments' panels open too.
- **23 December 2026, fixed in 0.5.5:** after Suggested Delay had set Delay to 40 ms, turning Delay down stopped at 30 ms until it was turned up a little first. The likely cause, not proven: Maschine showed the new Delay but its knob went on from the value it had before. Receive now also passes the new Delay to Maschine as an edit. The plug-in test imitates such a knob: it fails with 0.5.4 and passes now. On the Maschine+ the same day, with Delay at about 200 ms and a suggestion of 20 ms, the knob went on from the suggestion as it should. Not repeated there: turning Delay down after a higher suggestion, as in the first report.
- `plugin_test.cpp` can fail when Suggested Delay changes while it runs (row of 0.5.5 in the first table). The check should compare Delay with the suggestion taken last.
- Not tested over USB: Receive, more than one Send, long runs, Windows.
- Not tested: a cable at both ends, Live on Windows, how Send sounds in Live over an hour, Push, Move and Note, other versions of Maschine.
