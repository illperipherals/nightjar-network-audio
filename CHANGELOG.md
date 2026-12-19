# Changelog

## 0.5.2 (December 2026)
- Receive: Suggested Delay is steadier. One bad stall no longer pushes it up to 2,000 ms for a minute: it leaves out the 3 worst seconds of a minute, and stalls too long for any sensible delay.
- Send: no changes.

## 0.5.1 (December 2026)
- Send: opening a project again no longer leaves a Send as "Drums 2" when it should be "Drums". Live lost such a channel until Enable was switched off and on.

## 0.5.0 (December 2026)
- **New names: Nightjar Send and Nightjar Receive.**
- The files are now `NightjarSend.vst3` and `NightjarReceive.vst3`. Delete the old ones from the card.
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
- Status in Receive. The vendor is now Nightjar Solutions, so projects saved with 0.1.0 may not find the plug-ins.

## 0.1.0
- First Send and Receive, one channel each.
