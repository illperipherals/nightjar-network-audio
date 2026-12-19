# Testing

Version 0.5.0, December 2026. 0.5.0 only changes names and thumbnails: the Mac tests were repeated with it, and **everything under "On the Maschine+" was done with 0.4.0 or earlier**. Maschine+ 2.4.0, Maschine 3.7.3, 48 kHz, 128 samples, Ableton Live 12 Lite 12.4.17. **Everything over the network was tested on Wi-Fi only.**

## On the Mac

| Test | Result |
|---|---|
| VST3 validator | 47 of 47 for both plug-ins |
| Link's unit tests with our changes | 65 test cases pass |
| Playout simulation | 23 cases pass |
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
| Time Send takes | At most 0.3 ms of the 2.7 ms available, over 4.5 hours |
| Live and Maschine+, both directions | Work |
| Panels | Work on a group and on a sound |
| Receive for 10 minutes (an earlier version) | 41 very short gaps |

## Open

- **0.5.0 has not run on a Maschine+ yet.** Saved projects store the plug-ins' internal IDs, which are unchanged, and also their old names. Whether Maschine opens them with the renamed plug-ins is not tested.
- **The Maschine+ switched off once** while an early Receive ran on USB-C power. A 10-minute repeat on the original supply was fine. The cause is unknown.
- On the test network, audio from Live sometimes stalled for up to half a second. The Maschine+ also changed its network address often. The Wi-Fi is the likely cause, not proven.
- Maschine counted audio overloads while plug-ins were being added. None were linked to Send or Receive, and the cause is unknown.
- Not tested: wired Ethernet, an hour or longer with Receive, reconnecting after a real change of address, Push, Move and Note, other versions of Maschine.
