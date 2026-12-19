# Testing

Version 0.5.2, December 2026. The Mac tests were done with it; on the Maschine+ it opened a saved project and ran for about a minute. The other checks there are from 0.5.1 or earlier. Maschine+ 2.4.0, Maschine 3.7.3, 48 kHz, 128 samples, Ableton Live 12 Lite 12.4.17. **Everything over the network was tested on Wi-Fi only.**

## On the Mac

| Test | Result |
|---|---|
| VST3 validator | 47 of 47 for both plug-ins |
| Link's unit tests with our changes | 65 test cases pass |
| Playout simulation | 23 cases pass |
| Opening a project again: the new Sends take over the names, in order | Pass. Failed before 0.5.1 |
| Suggested Delay: single stalls, 35 seconds of them, and a connection that is always late | Pass. Failed before 0.5.2 |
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
| Opening a project again with 0.5.1 | Send became "Drums 2" for a moment, then took back "Drums" |
| A project saved with 0.4.0, opened with the renamed 0.5.0 | Finds all three plug-ins, with the same settings |
| Time Send takes | At most 0.3 ms of the 2.7 ms available, over 4.5 hours |
| Live and Maschine+, both directions | Work |
| Panels with 0.5.1, both pages of Receive | Work on a group and on a sound |
| A project saved with 0.5.1, opened with 0.5.2 | Same settings, both directions connect. Suggested Delay rose to 150 ms after a stall and was back at 80 ms about 27 seconds later |
| Send and Receive for an hour with 0.5.1, playing | No crash or restart, steady memory, 36 to 39 °C, CPU load 48% on average. 3 audio overloads, 2 of them while files on the device were being searched |
| Audio from Live in that hour, Delay 240 ms | Gaps in 291 of 3,602 seconds; 115 of 1.26 million packets lost. Most gaps are probably audio that Live left out (see DESIGN.md). About 35 seconds came up to 3 seconds late |
| Live's Buffer Size, 0.5.2 at Delay 60 ms, about 7 minutes each while playing | 512 samples: 85 gaps. 1024: 150 gaps. Most of them in one bad minute each. Live left out about as much audio both times (0.3 and 0.4%), so the larger buffer did not help |
| Receive for 10 minutes (an earlier version) | 41 very short gaps |

## Open

- **The Maschine+ switched off once** while an early Receive ran on USB-C power. A 10-minute repeat on the original supply was fine. The cause is unknown.
- On the test network, audio from Live sometimes stalled for up to half a second. The Maschine+ also changed its network address often. The Wi-Fi is the likely cause, not proven.
- Maschine counted audio overloads while plug-ins were being added. None were linked to Send or Receive, and the cause is unknown.
- Not tested: wired Ethernet, how Send sounds in Live over an hour, reconnecting after a real change of address, Push, Move and Note, other versions of Maschine.
