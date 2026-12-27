# How it works

## Send

- Passes its input through unchanged, bit for bit, and gives a 16-bit stereo copy to Link.
- The audio callback allocates nothing, takes no locks and does no I/O in our code. A thread of normal priority opens and closes Link and writes a log line once a second.
- All Sends in a project share one Link peer, "Maschine+".

## Receive

- Each Receive has a Link peer of its own.
- `Playout.h` plays the audio at a fixed delay behind the session's time, follows small clock differences by resampling, and fades in and out around gaps.
- **Late packets:** packets are placed strictly in the order of their numbers. One that comes after a gap waits (up to 256 packets) until the missing one comes, or until the audio is about to reach the gap; then the gap is given up and the waiting packets are placed. So the sizes of the packets don't matter (Link's chunks can vary), the pool is reserved once (about 0.7 MB for each Receive), and nothing is added to the latency: the Delay is the reorder window. A missing packet that comes after its gap was given up is dropped, and so are packets sent twice and packets from an older stream.
- Suggested Delay comes from the slowest audio of each of the last 60 seconds plus a margin. It leaves out the 3 worst seconds, and those over 500 ms unless there is hardly anything else. The audio stalls first and the suggestion follows; raising Delay doesn't raise it.

- What the counts mean:

| Count | Meaning |
|---|---|
| Lost | Packets that never came in time to be played: missing, or later than the Delay allows. One that came late but in time doesn't count, nor one sent twice |
| Left Out | Time the sender skipped although the packet numbers go on. Steps under 10 ms are taken for jitter. A jump of the session's time doesn't count: after a real hole a packet comes as long after its time stamp as before, after a jump it comes sooner |
| Gaps | Times the sound faded out because audio was missing |
| `lost` (log) | Packets taken for missing when a newer one came |
| `reordered` (log) | Of those, packets that came after all, up to 63 places late |
| `recovered` (log) | Of those, packets that came in time and were played |
| `missed` (log) | Packets that never came in time; counted when their gap is given up. This is Lost on the panel |
| `late` (log) | Packets that came but weren't used: sent twice, too late, or from an older stream |
| `rejected` (log) | Packets in a format that Receive can't play, or from another session |
| `reconnects` (log) | Audio asked for again on the same peer |
| `peer_resets` (log) | Fresh Link peers |

- **Fresh connection:** if the chosen channel is there but nothing usable has come for 12 seconds, Receive opens a new Link peer, then again every 60 seconds. Each channel that appears, returns or is newly chosen has the first wait to itself. Silence is audio, so it never triggers this.

Neither plug-in ever sets the session's tempo, start or stop.

## What we learned about Maschine

- It never tells a plug-in the name of its sound or group. That is why Send has a fixed list of names.
- It sends displayed values back to the plug-in late, as if the user had turned the knob. `Readouts.h` remembers the last 64 values it sent and ignores them.
- It keeps the knob layout that a project was saved with. New parameters only show after removing and adding the plug-in.
- It shortens texts that are too wide: "120.0 BPM" became "1200BPM". Keep texts short.
- It has a copy of Link of its own in the same process. Our copy hides all its symbols (`exports.map`), so that the two can't mix.
- In a panel's stylesheet, a rule with a font size needs the font's name too.

## Our changes to Link 5.0b4

In `patches/link-5.0b4.patch`. All have unit tests except the third, which has a stress test, `tests/mac/stress_close.cpp`, that is run by hand:

- **Receiver ID:** a peer that resets takes a new ID but keeps its address. 5.0b4 kept the old ID and refused valid audio for seconds.
- **Lost requests:** asking for audio is repeated sooner, so one lost packet no longer causes a pause of about 4 seconds.
- **Closing during a rescan:** destroying a peer while Link looks for network interfaces, which it does every 5 seconds, could crash.
- **Fewer wakeups:** Link woke its thread every millisecond to look for audio to send, also in a peer that only receives. Such a peer now looks every 20 ms.
- **A channel leaves, another listener goes silent:** when any channel went away, a listener that had asked for audio at an unlucky moment got none for up to 2 seconds. The sender now keeps the listener's address. This works in our Send; Live as the sender has Link's own behaviour.
- **Two peers on one port:** on Linux two peers on the same computer could be given the same network port, and one of them then heard nothing. With 42 sockets open this happened in 2 of 100 tries. A few plug-ins have fewer sockets, so it is much rarer there.

Known and not fixed: when Receive returns to a channel of Live, Live can first send up to 1.5 seconds of old audio from its queue. It belongs to a time long past, so Receive stays silent until the new audio comes. Link itself does this with one packet: `Resizer` keeps the part that was collected when the last listener left. Also joining sometimes takes about 5 seconds, when Link waits for its own retry.

Also known and not fixed: peers that start at the same moment can stay apart. Of two sessions the older one wins, but below half a second of difference the lower ID wins. Among three sessions of about the same age that can go in a circle, and Link doesn't compare again. In a test with 14 peers started at once, 1 of 201 starts ended like that. With an older peer around, such as Live that is already running, none of 119 did.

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

Tried and not adopted:

- **Larger packets.** Link sends up to 125 stereo frames in a packet, although its receivers take 281. Packets of that size work, also with Live, but made no difference on good Wi-Fi, add about 3 ms of delay, and lose more audio with each lost packet.

Not built:

- **One Link peer for all Receives**, as VOID does: fewer devices in the list and fewer threads. Connecting afresh would then have to work for one Receive without disturbing the others.

## Pauses on a Mac's Wi-Fi

In December 2026 audio from the Maschine+ reached the test Mac with a pause of about 95 ms every 0.524 s, whatever the packet size. Pings from the Mac to the router paused in the same way (up to 96 ms), while the Maschine+ reached the router in 3.3 ms at worst. So the pauses are on the Mac's side. The period fits AWDL, Apple's direct Wi-Fi link for AirDrop, AirPlay and similar features, which was active.

Switching it off (`sudo ifconfig awdl0 down`) confirmed it: the regular pauses stopped, the slowest reply from the router fell from 94 to 14 ms, and 99% of the audio arrived within 15 ms instead of 95 ms.

## Stalls in Live's own audio

With that link off, Live's audio still stalled at times: up to about 110 ms over Wi-Fi, and up to 100 ms when received on the same Mac, where Wi-Fi plays no part. A control tone sent beside it stayed within 38 ms, and within 18 ms on the Mac. So these stalls start in Live or in how the Mac runs it.

- **They come and go.** Three later runs of about a minute had none over 35 ms.
- **The window in front is not the cause.** Live was as steady behind another app as in front.
- **They may follow other activity on the Mac.** Of 20 stalls in 50 minutes, 9 came within 3 seconds of activity in the app used for this work, which covered 14% of the time. That is a hint, not proof.

Once, audio from Live fell several seconds behind for about 7 seconds, without lost packets. No control tone was running, so its origin is unknown.

In an hour-long run on 19 December 2026 the same happened for about 35 seconds, up to 3 seconds late.

## Holes in Live's own audio

Live sometimes leaves audio out. The next packet's time is then 13 to 93 ms later than it should be, while the packet numbers go on without a break, so nothing was lost on the way. Recordings of Live's Main show such holes; a control tone sent by another program on the same Mac has none. Receive fades out and in around a hole.

In the hour-long run about 0.8% of Live's audio never came, and only 115 packets of it were lost on the network. 213 of the 291 seconds with gaps had no lost packet and about 200 ms still in reserve, so holes are the likely cause of those. No delay can fill them. The reason Live does it is not known. Its audio engine missing its time would look like this, but doubling Live's Buffer Size to 1024 did not reduce it (one test of 7 minutes each).

## Names when a project opens again

Maschine starts the plug-ins of the new project before it ends those of the old one. A new Send then finds its name taken and becomes "Drums 2". So for 5 seconds after it takes a name, a Send moves up to one that has become free, and Sends with the same name keep their order. After that it keeps its name, because others may listen to it.
