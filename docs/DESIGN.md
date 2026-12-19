# How it works

## Send

- Passes its input through unchanged, bit for bit, and gives a 16-bit stereo copy to Link.
- The audio callback allocates nothing, takes no locks and does no I/O in our code. A thread of normal priority opens and closes Link and writes a log line once a second.
- All Sends in a project share one Link peer, "Maschine+".

## Receive

- Each Receive has a Link peer of its own.
- `Playout.h` plays the audio at a fixed delay behind the session's time, follows small clock differences by resampling, and fades in and out around gaps.
- Suggested Delay comes from the slowest audio of the last minute plus a margin. The audio stalls first and the suggestion follows; raising Delay doesn't raise it.

Neither plug-in ever sets the session's tempo, start or stop.

## What we learned about Maschine

- It never tells a plug-in the name of its sound or group. That is why Send has a fixed list of names.
- It sends displayed values back to the plug-in late, as if the user had turned the knob. `Readouts.h` remembers the last 64 values it sent and ignores them.
- It keeps the knob layout that a project was saved with. New parameters only show after removing and adding the plug-in.
- It shortens texts that are too wide: "120.0 BPM" became "1200BPM". Keep texts short.
- It has a copy of Link of its own in the same process. Our copy hides all its symbols (`exports.map`), so that the two can't mix.
- In a panel's stylesheet, a rule with a font size needs the font's name too.

## Our changes to Link 5.0b4

In `patches/link-5.0b4.patch`, with unit tests:

- **Receiver ID:** a peer that resets takes a new ID but keeps its address. 5.0b4 kept the old ID and refused valid audio for seconds.
- **Lost requests:** asking for audio is repeated sooner, so one lost packet no longer causes a pause of about 4 seconds.
- **Closing during a rescan:** destroying a peer while Link looks for network interfaces, which it does every 5 seconds, could crash.

Known and not fixed: joining sometimes takes about 5 seconds, when Link waits for its own retry.

## Compared with VOID Ableton Link Audio

We read [VOID's open source connectors](https://github.com/gluon/Void-LinkAudio) (Structure Void, GPL 2 or later, commit `6054c86`) in December 2026. No code was taken. Their VST3 plug-ins aren't in that repository, so this is about the shared core and the VCV Rack and TouchDesigner connectors.

| | VOID | Ours |
|---|---|---|
| Playing received audio | As it arrives, from a buffer | At a fixed delay behind the session's time |
| Different sample rates and clocks | Not corrected | Resampled |
| Lost audio | Drops to silence | Faded |
| A channel that disappears | Not checked after connecting | Looks for it by name and connects again |
| Time stamps when sending | The clock at the moment of sending | Filtered clock plus the host's latency |
| Link peers | One for everything in a plug-in | One for all Sends, one for each Receive |
| Tempo and transport | Can be read and set | Read only, on purpose |

Ideas, none of them built:

- **Larger packets.** Link sends 125 stereo frames in each packet, about 384 packets a second at 48 kHz. Its own limit allows 281 frames, about 171 packets a second. Fewer packets may help on Wi-Fi, but a lost one then costs more audio. Live has to accept them, which is not tested.
- **One Link peer for all Receives**, as VOID does: fewer devices in the list and fewer threads. Connecting afresh would then have to work for one Receive without disturbing the others.
