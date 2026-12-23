# Test plan for the open gaps

Written 22 December 2026, against version 0.5.3 and the "Open" list in [Testing](TESTING.md) as it was then. Ordered by what matters most. The pass limits are proposals: nothing in the project set them before.

| | Gap | You need | Time | Result |
|---|---|---|---|---|
| 1 | The switch-off on USB-C power | Facts about the supply used. For the repeat: the same USB-C supply, cable and adapter | 5 minutes, then 1 hour | Not run. The supply used is not recorded yet |
| 2 | How Send sounds in Live over an hour | Maschine+, Live 12.4 or later | 1 hour 10 minutes | Not run, put off on 22 December 2026 |
| 3 | Wired Ethernet | A USB-A Ethernet adapter for the Maschine+, the router, two cables, and Ethernet on the computer | 30 minutes | Passed with only the Maschine+ on a cable, see [Results](#results). Fully wired: needs an Ethernet adapter for the computer |
| 4 | Live on Windows | A Windows computer with Live 12.4 or later | 30 minutes | Not run |

## Before every test

- Save the project that is open on the Maschine+ first: opening another one can lose unsaved changes. Then back up the SD card, and work in a new project or a copy.
- Connect everything through the same router, a GL.iNet Opal (GL-SFT1200), on Wi-Fi and by cable. Check that the computer hasn't gone back to its usual Wi-Fi by itself: it then loses the Maschine+.
- Use the original power supply, except in the second half of test 1.
- Never take out the SD card or enter USB storage mode while a project with these plug-ins is open.
- Write down: the plug-in version (0.5.3, or the build after it), Maschine+ system and Maschine version, the computer, its system and its Live version, the router and its firmware, Wi-Fi or cable at each end, the power supply, and the start time.

A **reading** below means Receive's Status, Delay, Suggested Delay, Lost, Gaps, Reserve and Left Out, and Send's Status and Skipped. Lost, Gaps, Left Out and Skipped cover only the last minute, so read them once a minute, or film the display.

## 1. The switch-off on USB-C power

NI gives [15 V and at least 2.66 A](https://support.native-instruments.com/support/solutions/articles/69000879594-maschine-what-power-bank-should-i-use-with-my-maschine-) for a power bank, about 40 W. A USB-C supply that can't hold that is a possible cause, but nothing shows it yet.

**First, without the device.** Record the make and model of the USB-C supply, its printed outputs (look for 15 V and the amps beside it), the cable or adapter between it and the Maschine+, what else was plugged into either, whether the screen went dark at once or shut down normally, and how long it had been on.

**Stop here if the supply doesn't offer 15 V at 2.66 A or more.** Don't repeat the test with it: record it as unsuitable. That makes the supply the likely cause, not the proven one.

**Then, only if its owner agrees.** A sudden switch-off can damage the project or the card, so use a backed-up card and an empty project.
1. On the USB-C supply, play a project without the plug-ins for 30 minutes, with display and lights at full brightness.
2. The same project and supply with Send and Receive running, for 30 minutes.
3. If it switches off, stop. Note the minute and the step, and go back to the original supply.

**Pass:** no switch-off in either step. That is recorded as "did not happen again", not as solved. **Off in step 1:** the plug-ins are not needed for it. **Off only in step 2:** the plug-ins, or the load they add, may play a part; repeat once before saying so.

## 2. An hour of Send into Live

1. On the Maschine+, put a long, steady sound that never pauses on a sound of its own, and Nightjar Send after it. A held note without tremolo is best: any hole then shows in the recording.
2. In Live, set an audio track's input to Link Audio and that Send, Monitor to In, and Latency under Settings > Link to 300 ms.
3. Record the track for 60 minutes. Listen for the first and last 5 minutes, and now and then between.
4. Every 10 minutes, note Send's reading, and Live's Buffered value for the Maschine+.
5. Search the recording for silence and clicks, and compare the first 10 minutes with the last.

**Record:** the number, length and time of the holes, anything heard, restarts, and Live's Latency.

**Pass on Wi-Fi:** no crash or restart, Status stays on Sending, at most 60 holes in the hour, none longer than 0.5 s, and the last 10 minutes no worse than the first.

## 3. Wired Ethernet

The Maschine+ has no Ethernet socket. NI's support has called a USB adapter [plug and play](https://community.native-instruments.com/discussion/comment/85526), and users report that [some adapters don't work](https://community.native-instruments.com/discussion/comment/30574).

1. On Wi-Fi, run Receive on Main - Live for 10 minutes at Delay 200 ms, as a control.
2. Plug the adapter into the Maschine+, and connect both devices to the router's LAN ports. Turn Wi-Fi off on both, so that nothing goes over it unnoticed.
3. Turn Enable off and on, and check that Status says Receiving.
4. Run 10 minutes at Delay 200 ms. Then lower Delay to 100, 50 and 20 ms, 2 minutes each, until there are gaps.
5. Set Delay back to 200 ms and send from the Maschine+ to Live for 5 minutes.
6. Pull the cable for 20 seconds and put it back. Note how long the sound takes to return. If the address changed, this also covers the open point about a change of address.

**Record:** the adapter's model, a reading each minute, the lowest Delay without gaps, and the seconds until the sound returns.

**Pass:** both directions work with Wi-Fi off, Lost stays at 0 for the 10 minutes, there are no more gaps than in the control, and the sound returns by itself within 90 seconds. Gaps with Lost at 0 and Left Out rising come from Live, not from the cable.

**With only the Maschine+ on a cable:** leave the computer on the router's Wi-Fi, turn Wi-Fi off on the Maschine+ only, and skip the runs below 200 ms. Record it as "Maschine+ on cable, computer on Wi-Fi". Lost packets and gaps can then still come from the computer's Wi-Fi, so it passes if both directions work, there are no more gaps than in the control, and the sound returns by itself. The fully wired test stays open.

## 4. Live on Windows

1. Put both devices on the same network. If Windows asks, allow Live on private networks.
2. Do tests 1 to 4 of [For testers](TESTERS.md#what-to-try).
3. Run both directions for 10 minutes, on different sounds and without feedback.

**Record:** the Windows and Live versions, the audio driver and its buffer size, any firewall question, which of the tests worked, and a reading each minute.

**Pass:** each side lists the other's channels, tests 1 to 4 work, there is no crash or restart, and the gaps are in the range already seen with Live on a Mac.

A virtual machine on a Mac can show whether the two find each other and connect. It says little about gaps, so record it as a virtual machine, and leave this gap open.

## Results

**22 December 2026, Maschine+ on cable, Mac on Wi-Fi.** Router GL.iNet Opal, adapter TP-Link UE306, Wi-Fi off on the Maschine+. Nightjar version not noted yet.

| Check | Result |
|---|---|
| The adapter on the Maschine+ | Works: it got an address from the router |
| Send into Live, a looped pattern, planned for 5 minutes | Pass by ear. Status Sending, Skipped 0, no dropouts heard. The recording has not been checked |
| Receive from Live, about 15 minutes (estimated) at Delay 20 ms, the lowest setting, instead of 10 at 200 ms | Pass. Lost, Gaps and Left Out 0 and Reserve 20 ms at the last reading, which covers one minute. Suggested Delay 20 to 30 ms, with one jump to 150 ms that was gone within a minute. The counts during that jump were not read, so a short dropout then is possible |
| Pulling the cable for 20 seconds, Receive running | Pass. The sound returned by itself after 4 seconds. Status went from Gaps to Connecting, Searching and Receiving. The address stayed the same |
| A change of address: from the cable to the router's Wi-Fi, Receive running | Pass. The Maschine+ got a different address, and Receive was back within a few seconds |
| Receive on the router's Wi-Fi at both ends, as a control: about 5 minutes at Delay 20 ms | Lost, Gaps and Left Out 0. No difference from the cable could be measured on this network |

Seen along the way, both with an unknown cause:

- Once, starting playback in Live gave no level in Receive until Enable was turned off and on. At a later start the level came by itself. Status and Delay at that moment were not noted.
- Once, the panel of Receive showed Enable as "Off" while its switch was drawn as on. Afterwards both agreed when turned off and on by hand, and nothing changed by itself while a pattern played.

## Not in this plan

Also open in [Testing](TESTING.md): Push, Move and Note, other versions of Maschine, the audio overloads while plug-ins are added, and playing the new, unreleased Receive on the Maschine+.
