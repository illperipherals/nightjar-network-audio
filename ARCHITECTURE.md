# Nightjar Send / Nightjar Receive: architecture brief for an AI agent

You are reading a self-contained description of a working C++20 project. Use it to understand the design before you read or change code. Where this brief and the code disagree, the code is right.

- **Source:** https://github.com/illperipherals/nightjar-network-audio (public), version 0.10.0, a prototype, January 2027
- **Licence:** plug-ins GPL-2.0-or-later (they contain Ableton Link); `panel/`, `drop/`, `live/` and `installer/` Apache-2.0; logos excluded (`NOTICE.md`)

Statements are marked **[code]** (read from the source), **[measured]** (seen on real hardware, one device and one network) or **[inferred]** where that matters.

## 1. What it is

Two VST3 plug-ins that carry stereo audio over a local network between a standalone Native Instruments **Maschine+** and other **Ableton Link Audio** peers, such as Ableton Live 12.4.

| | Nightjar Send | Nightjar Receive |
|---|---|---|
| VST3 type | Effect (`Fx\|Network`) | Instrument (`Instrument\|Network`); ignores notes |
| Job | Passes audio through unchanged and publishes a copy as a Link Audio channel | Subscribes to one channel and plays it at a fixed delay |
| Class ID | `4C5B59032ADE4E68A790B058C40B0E28` | `9E1D6A2753C84B0F8F42D7A61B7CE530` |
| Link peer name | `Maschine+`, shared by all Sends | `Maschine+ Receive`, one peer for each instance |

**Non-goals, on purpose:** neither plug-in sets the session's tempo, start or stop. Both only read it.

```text
 Maschine+ (Linux x86-64, real-time kernel)               LAN (UDP)         Other peer (Live, ...)

 sound/group audio -> [Nightjar Send] -> local output
                           | 16-bit copy + beat time
                           v
                     shared Link peer "Maschine+"  ------------------->  Link Audio input

 [Nightjar Receive] <- own Link peer  <-------------------------------  Link Audio channel
        |              "Maschine+ Receive"
        v
 Playout (fixed delay, resampling, fades) -> sound's output
```

## 2. Platform constraints

- Target: Maschine+ with system 2.4.0 and Maschine 3.7.3, unlocked by its owner. Intel Atom E3940, 4 cores, glibc 2.35 or older ABI.
- The plug-ins run **inside the Maschine process**. A crash takes Maschine down. They are memory-mapped from the SD card: never replace a file, or remove the card, while a project uses it.
- Usual format: 48 kHz, blocks of 128 frames, so 2.67 ms per block **[measured]**.
- Maschine has its **own copy of Ableton Link in the same process**. Ours is isolated with hidden visibility, `-fno-gnu-unique`, `-Bsymbolic` and a version script (`exports.map`). Keep all of these.
- There is no plug-in window. The user interface is the parameter list, eight to a page, plus an optional Lua front panel (section 8).

## 3. Source map

| Path | Responsibility |
|---|---|
| `plugins/linksend/LinkSendPlugin.cpp` | VST3 shell of Send: parameters, state, pass-through, readouts |
| `plugins/linksend/LinkSender.{h,cpp}` | Send's engine: shared peer, channel names, worker thread, real-time `process()` |
| `plugins/linksend/StemRecorder.{h,cpp}` | Records all Sends to WAV files on the card. Knows nothing of Link or VST3 |
| `plugins/linksend/Stems.h` | What the Sends share: the sample clock, the recorder, the folder, the color teller |
| `plugins/linksend/SoundColor.{h,cpp}` | Tells the network the colors of the sounds |
| `live/Nightjar/` | Script for Live that gives those colors to the tracks, and makes tracks when the mixer asks |
| `plugins/linkreceive/LinkReceivePlugin.cpp` | VST3 shell of Receive: parameters, state with the channel's name, level |
| `plugins/linkreceive/LinkReceiver.{h,cpp}` | Receive's engine: discovery, choice of channel, subscription, recovery, status |
| `plugins/linkreceive/Playout.h` | Jitter buffer, clock-drift correction, resampler, fades. Knows nothing of Link or beats |
| `plugins/linkreceive/Catch.h` | Memory of what was played, the loop and its slices. Knows the session's beat, nothing else of Link |
| `plugins/linkreceive/LoopFile.h` | Writes a kept loop to a WAV file on the card, for Nightjar Drop. Knows nothing of Link or VST3 |
| `plugins/linkreceive/Sinc.h` | The resampling filter that `Playout` and `Catch` share |
| `plugins/linkshared/Watch.h` | Pure logic: `SignalWatch`, `TempoWatch`, `DelayAdvisor`, `MinuteCount` |
| `plugins/linkshared/Card.h` | The path of the card's folder, from the path of the plug-in |
| `plugins/linkshared/Readouts.h` | `Readout`: display-only values shown through ordinary VST3 parameters |
| `patches/link-5.0b4.patch` | Seven local fixes to Ableton Link; unit tests for six, a stress test for the other |
| `patches/ni-examples.patch` | Adds both plug-ins to NI's example build, and `setNormalized()` |
| `panel/` | Front panels for the displays: Lua page, pictures, overlay generator |
| `panel/mixer/` | The network mixer, a mod for the shared mod loader (section 8) |
| `drop/` | Nightjar Drop, another such mod: samples from phones to pads (section 8). Shares no code with the plug-ins |
| `installer/` | Web installer: a static page that writes to the SD card, and `build.py`, which makes it for a release |
| `probe/main.cpp` | Command-line Link Audio peer: list, send, record with timing statistics |
| `scripts/`, `tests/mac/` | Fetch, build, test; headers that keep Mac tests away from real Link sessions |

Not in the repository: NI's SDK and examples (`lab::vst::ParamEffect`, `lab_add_plugin`, ...), the VST3 SDK and Link. `scripts/setup.sh` fetches NI's examples and Link at fixed revisions. NI's SDK installer must be obtained separately. NI's own Maschine scripts must never be committed.

## 4. Threads and ownership

| Thread | Does | Must not |
|---|---|---|
| **Host audio thread** (real-time; Maschine uses several) | `process()`; reads atomics and one engine pointer | Allocate, lock, do I/O, create or destroy Link objects |
| **Worker**, one for each plug-in instance (`nightjar-send`, `nightjar-recv`), normal priority, wakes every 50 ms | Owns the engine: opens and closes Link, renames, chooses channels, recovers, updates status, logs once a second to stderr | |
| **Link's thread** (one for each peer), lowered to normal priority | Network I/O. For Receive it also calls `Engine::receive()` | Touch audio-thread state |
| **Host controller threads** | Parameter text, `getState`/`setState` | |

**Lifetime handshake (both plug-ins)** **[code]**
1. The worker builds the `Engine`, then publishes it with `engine_.store(ptr)`.
2. `process()` sets `inProcess_ = true`, loads `engine_`, uses it, then sets `inProcess_ = false`.
3. To close, the worker stores `nullptr`, waits until `inProcess_` is false, then destroys the engine.

All of these use `seq_cst`; the order matters (set the flag, then load the pointer). Receive first asks for a fade (48 source frames, about 1 ms) and waits 30 ms so that it can finish. Receive has no socket while it is off; Send's shared socket exists until the last Send is off. Both close shortly after Enable changes, not at once. The worker starts at `setActive(true)` and survives deactivation, so peers keep the channel; it ends in `terminate()`.

**Locks:** `mutex_` (worker sleep and quit), `gMutex` (Send's shared peer and names), `names_` (Receive's channel list). None is ever taken on an audio thread.

## 5. Send

**Audio path, each block**
1. The plug-in shell copies input to output bit for bit.
2. `HostTimeFilter` turns the running sample count into a smooth host time, and the host's presentation latency is added. Maschine reported a latency of 0 **[measured]**.
3. Samples are scaled by Send Level and converted to interleaved 16-bit in a buffer from `LinkAudioSink`.
4. `commit()` stamps the buffer with the **session's** beat at that time, quantum 4. The timing comes from Link's tempo, not from Maschine's.

Details:
- Silence is sent as well, so the stream has no holes.
- A pause of more than 100 ms resets the clock filter.
- If no buffer is available (for example, nobody listens) the block counts as `idle`. If the buffer is too small it counts as `oversized` and a larger one is requested.
- Link allows one audio thread at a time to capture the session state. An `atomic_flag` try-lock guards it; a thread that loses reuses its last state.

**One shared peer.** All Sends share a `Peer` through a `weak_ptr`. The last Send to close ends it. One peer each would add tempo participants, threads and duplicate "Maschine+" entries.

**Names.** Maschine never tells a plug-in the name of its sound or group **[measured]**, so there is a fixed list of 20 names. **Sound Name** has a second list (`kSoundNames`) and goes first unless it is Off. It is a parameter of its own because projects save normalized values: a longer first list would rename the channels of saved projects. Duplicates become "Drums 2", "Drums 3". When a project opens, Maschine starts new plug-ins before it ends the old ones, so a new Send may move up to a freed name for 5 seconds; after that its name is stable.

**Many Sends.** Sixteen at once, all listened to by one peer, arrive whole on a Linux computer (`many_test.cpp`). On the Maschine+ no more than three have run.

**Colors.** Link Audio carries no colors, so they go another way. The mixer page writes the channel and color of each Send that is on to `Native Instruments/Nightjar Colors.txt`, but only while it is open, because only then does a script walk through the whole project. Each Send's worker looks its own channel up every 2 seconds and broadcasts `NIGHTJAR1 RRGGBB name` on UDP port 47852 of each IPv4 network. The script in Live sets a track's color when the track starts to listen to a channel or the channel's color changes, and at no other time, so that a color picked by hand stays. It takes only well-formed messages, at most 256 channels: anyone on the network can send such a message. It can do nothing but color tracks and add them.

**Mutes and levels.** A plug-in can't see that its sound is muted, and a script can't see what a Send sends. They tell each other through two files in `/tmp`, which is memory, so nothing goes to the card (`SendBoard.h`, `panel/mixer/SendBoard.lua`).
- The mixer's `watch()` runs on every page, from a wrap around the controller's timer. It looks at the mutes of the sounds and groups that have Sends every 60 ms, and goes through the project slowly to find them. It writes `nightjar-mixer.txt` when something changes, and once a second while something is muted or the mixer shows.
- All Sends share one `SendBoard`. Their workers read that file at most every 40 ms. A muted Send keeps its channel and sends silence, with a ramp of 5 ms. Without a new word for 30 seconds the mute ends: then the scripts are gone, and no Send may stay silent for good.
- While the mixer shows, the Sends write their peaks to `nightjar-levels.txt`. They are not parameters, because Maschine may count each new value as an edit, and because new parameters are missing in saved projects.
- Channels are matched by name, as for the colors. Stems are not muted.

**Tracks in Live.** The mixer's wish for tracks takes the same way, so that Send needs no change: for 20 seconds the file has `01PPCC` in place of the color, with the sound's place in the group and the color's number from 0. No color of Maschine's begins with 01. The script grants a wish once and forgets it when the plain color comes back. It turns on Live's Link and waits up to 20 seconds for the input "Maschine+". It makes one track at a time, sets the input type and then the channel, and takes the track away again if Live doesn't offer that input. It waits while Live has no names for the inputs of a Set that was just opened, because a track may listen to the channel already. The mixer writes the plain colors again when the time is up or the page closes.

**Stems.** The first Send creates one recorder for the process and the last one ends it.
- `process()` copies each block, with its position, to a lock-free queue of 10.9 s (allocated only while a take runs). One thread at normal priority writes all files, so a slow card never holds up audio. The slowest write on the Maschine+ took 507 ms **[measured]**.
- Every block is written at its own position. A gap becomes silence, so the files stay lined up whatever happens to one of them.
- **Position.** Maschine's `continousTimeSamples` isn't valid, and its project time stands at 0 while it is stopped **[measured]**. `StemClock` counts cycles instead: the first Send to run in a cycle moves the clock on, the others find it moved. This relies on Maschine running every plug-in once in each cycle and never overlapping two cycles **[measured with two sounds and a light load]**. While Maschine plays, the project time also tells cycles apart.
- The card's folder comes from the path of the plug-in itself.

## 6. Receive

**Link thread: `Engine::receive()`**
- Rejects bad formats, and audio from another Link session (`beginBeats()` returns nothing).
- Converts the packet's beat to a local host time **at once**. From there on, nothing knows about beats.
- Tells `DelayAdvisor` how late the packet was.
- Splits it into pieces of at most 640 frames, makes mono stereo, and pushes them into a lock-free queue for one producer and one consumer (512 packets, 1.3 s at the usual size). The piece numbering assumes the same number of pieces for every buffer. That holds with Link 5.0b4, whose packets hold at most 281 stereo or 563 mono frames, so there is always one piece. A `static_assert` in `LinkReceiver.cpp` stops the build if Link's packets ever outgrow one piece.

**Audio thread: `Playout::render()`**
- Takes at most 32 packets from the queue for each block, which bounds the work after a stall.
- Places them strictly in the order of their numbers. One that comes after a gap waits in a pool of 256 packets (about 0.7 MB, reserved when the plug-in starts) until the missing one comes, or until the audio is about to reach the gap; then the gap is given up. Nothing is allocated or locked here, and the wait adds no latency: it happens within the Delay.
- Writes them to a ring of 2^19 frames. `tag_` records which absolute frame each slot holds, so stale audio can never be played. It keeps only the low 32 bits, so `valid()` also asks that a frame is among the newest 2^19; without that, old audio could pass for new after 2^32 frames, a day at 48 kHz.
- Plays at `host time - delay`. The position error decides what happens:

| Error | Action |
|---|---|
| Up to 10 ms | Bend the speed by at most 0.3% (about 5 cents) |
| More than 10 ms | Fade out, jump, fade in |
| Missing audio ahead | Fade to silence over about 48 source frames; fade in when enough audio exists |

- Resamples with a 32-tap Kaiser-windowed sinc, 512 phases with linear interpolation, and three cutoff tables: source at the output's rate or below, slightly above it (48 to 44.1 kHz), and about double (96 to 48 kHz). The filter uses SSE2, which every x86-64 processor has, and plain C++ elsewhere.
- Packet time stamps have jitter but frame counts do not, so the stream's clock offset is averaged over a second.

**Align.** *Time* uses the set delay. *Beat* and *Bar* round the delay **up** to whole beats or bars at the session's tempo, so that a loop lands on the local grid. `Playout` limits any delay to the ring's length minus 0.5 s: 10.4 s at 48 kHz, 5.0 s at 96 kHz, 2.2 s at 192 kHz. A longer bar (below 23, 48 or 108 BPM) would not line up.

**Choosing a channel.** Channel IDs don't survive a restart of the peer, so projects store the **peer name and channel name**. The Channel parameter has 17 positions: Auto, then the channels that exist, repeated so that no position is empty. The position in use keeps its meaning while others come and go. Auto skips the peer `Maschine+`, to avoid feedback.

**Catch** (`Catch.h`, audio thread). `LinkReceiver::perform()` runs after `process()` and after the Signal reading, which stays that of the live audio.
- **Memory.** Every block that Receive plays goes into a ring of 2^20 stereo 16-bit frames (21.8 s at 48 kHz). A second buffer of that size holds the loop: 8.4 MB for both, made by the worker when Receive is first enabled. It isn't part of the engine, so a loop survives a fresh connection.
- **A take** is immediate. The loop is the last N bars *up to that moment*, and it plays from the ring at once, while 64 frames are copied out for each one played. The seam is a 5 ms crossfade into what came before the loop.
- **Position from the beat.** Where the loop has to be is computed from the session's beat, less the whole bars of the delay. So it is on the bar without waiting for one. An error up to 10 ms bends the speed as in `Playout`, a larger one jumps with a crossfade. Without a session the beat runs on by itself.
- **Slices** start 48 frames early and fade in over those, so that a hit on the slice's edge stays whole. They run freely; on release the loop comes back at the beat's position.
- **The switch and the pads** both work the loop. After a pad, the plug-in moves the Catch switch itself, and for half a second ignores what Maschine sends back for it.
- **Keep.** Once the loop is copied out of the ring, `Catch` lends it to the worker with one atomic flag. The worker copies it, gives it back and writes the file. Meanwhile a newer loop plays from the ring and is copied later; the ring leaves a third of a second for that. A wish has a number, so a result can't be taken for that of another loop. The file starts on the first bar line, so its 16 equal parts are the pads' slices. Chunk `acid` holds the beats and the tempo, `LIST` the names of the channel and the device. It goes to `Native Instruments/Nightjar Drop/Kept loops` under a second name first, and then an empty file `New` says that it is there. Maschine's Sampler showed "Missing Sample" for such a file, probably because of its chunks after the audio, so Drop writes it anew (section 8).

**Recovery**
- No packets after subscribing: unsubscribe and try again after 400 ms, doubling up to 5 s. Once packets have come, the wait is 2 s. This counts **all** packets, also unusable ones (wrong format or another session).
- Wait 100 ms between unsubscribing and subscribing, because Link sends the stop request late and it could end the new subscription.
- No **usable** audio for 12 s although the channel exists: close the whole Link peer and open a new one. If that doesn't help, try again every 60 s. The wait counts from the last usable audio or from when the channel was found, whichever is later, so a channel that returns or is newly chosen has the first wait to itself. Success clears the history. Up to 0.5.2 this needed audio that had played before. Silence is audio.

**Suggested Delay** (`DelayAdvisor`): the worst lateness of each of the last 60 seconds, leaving out stalls over 500 ms as long as at least 10% of the seconds with audio are *not* such stalls, and then the worst 5% of what remains (3 of 60). Then `(need + host extra) x 1.1 + 20 ms`, rounded up to 10 ms, clamped to 20-2,000 ms. It doesn't depend on the delay in use. Turning the parameter applies it.

**Automatic delay** (`AutoDelay`, since 0.10.0): on until the user turns Delay, and on again when they turn Suggested Delay, which says "Auto" meanwhile. Each change makes the playout jump, so it goes down once, after 50 s with a suggestion and only by 20 ms or more, and up only while Status is Gaps and the suggestion is longer, at most every 10 s. `SharedDelay` holds one delay for all Receives in the process, the longest that any of them needs: two channels of one Live would be out of time with each other otherwise. A new Receive takes the shared delay at once; when the last one leaves, it is forgotten.

## 7. Parameters and saved state

IDs are positions in an enum and are **append-only**: projects store the numbers.

| ID | Send | Receive |
|---|---|---|
| 0-3 | Enable, Send Level, Status, Signal | Enable, Level, Channel, Delay (20-2,000 ms, default 200) |
| 4-7 | Channel Name, Devices, Link Tempo, Skipped | Align, Status, Suggested Delay, Signal |
| 8-14 | 8-11: Record Stems, Stems, Stems Length, Sound Name | Devices, Link Tempo, Lost, Gaps, Reserve, Stream Rate, Left Out (from 0.5.3) |
| 15-21 | | Memory; then Catch, Length, Pads, Loop, Keep, Kept (20 and 21) on a page of their own |

- **Readouts.** Maschine hides read-only parameters, so displays are normal parameters that snap back when turned. Maschine also echoes shown values back later, as if the user had turned the knob. `Readout` remembers the last 64 values it sent and ignores them.
- **Suggested Delay moves Delay's knob.** The likely reason for a knob that stuck: Maschine shows a value that `process()` sends out, but its knob goes on from the value it had. So `process()` also leaves the new Delay in `takenDelay_`, and the next `setParamNormalized()`, which the host calls on its UI thread, passes it on as an edit (`beginEdit`, `performEdit`, `endEdit`). A turn of Delay or a loaded state in between cancels it. **[the knob follows on the device, checked once from 200 down to 20 ms and then up; the cause itself is not proven]**
- **State.** Magic numbers `MPLS` (Send) and `MPLR` (Receive), version 1. Receive appends magic `NAME`, the peer name and the channel name, each with a length and at most 256 bytes. Older states without it still load. Since 0.10.0 the magic `AUTO` and a 0 or 1 follow, for the automatic delay. Without them Delay is the user's own.
- **Channel switches Receive on** (since 0.10.0), if a turn changes the channel. The first block, a loaded state, a value sent again and a host that sends Enable with it don't count. Enable is a `Switch` like Catch, which moves the host's knob too.
- **Status enums are append-only** too. `InUse` is obsolete but keeps its number.

## 8. Front panel (optional)

The network mixer in `panel/mixer/` is separate: a mod for the shared mod loader. Its `SendGroup.lua` puts a Send on every sound of a Group with `NI.DATA.PluginHelper.createPluginModule`, the call that Maschine's own plug-in page uses, one sound at a time from the controller timer, and picks Sound Name by turning it until the text fits. A press of A1 TO LIVE adds the Sends, waits for a whole search to find them, and then asks Live for the tracks. The exact name of the sound goes through a file, `Native Instruments/Nightjar Sound Name.txt`: the script writes it just before it adds a Send, the Send reads it in `initialize()` and shows it in place of one step of Sound Name (`SoundName.h`), and the script takes it away. The Send keeps the name after the parameters in its state. Its list of names must equal `kSoundNames`; `panel/test/sendgroup.lua` checks that.

**One page, two mods.** The mixer and Nightjar Drop look like one page with the views LIVE, SOUNDS and CROWD, on buttons 1 to 3. They stay two mods, so each works alone. In `setup`, each puts functions that open its views into `mods.nightjar`, a table that the loader passes to all; a view that isn't there has no button. The loader gives all mods' pages one page id, so opening one replaces the other.

**From a strip to its panel.** Maschine asks the page that shows before PLUG-IN opens the plug-in page (`onPageButton`), and tells it which encoders are touched (`onCapTouched`). With a strip in hand the mixer takes the press. It then moves the focus one step at a time from the controller timer: level, group, sound, slot, because Maschine takes note of each a moment later and a panel closes itself when the focus is on another plug-in. The panel takes the mixer's place under the shared page id, so `mod.lua` gives it the way back in `NightjarPanelPage.Return`, which the panel forgets when it leaves the page stack.

**CATCH** in the mixer and in Receive's panel turns Catch on and then Keep, by asking again for 3 seconds: Receive ignores Keep for half a second after it let go of a loop.

**Nightjar Drop** in `drop/` is such a mod too, and a pre-release (`docs/DROP.md`). It is no plug-in and uses no Link.

- `NightjarDropPage.lua` is the page on the displays. When it opens, it starts `server.py`, with uploads closed: a separate Python process with only the standard library, on port 3030. The two talk through files in `/tmp`; the server never calls into Maschine, except through MCP Server as a second way to load.
- The server takes WAV files, checks them, and saves them on the card. It answers HTTP and HTTPS at the same port, because browsers give a page the microphone only over HTTPS. It makes its own certificate, or uses the owner's.
- `web/` is the page for phones. Recording, trimming and levelling happen there (`sound.js`), so the server gets a finished WAV.
- LOAD hands the file to the pad's Sampler through Maschine's own file browser (`FindPath.lua`) and leaves the other modules of the sound alone.
- The files on the card are the only store of saved sounds: a folder for each night, with `Sounds.txt` beside the sounds for name, sender and tags. The server reads them once at its start and writes `saved.tsv` for the page. Sounds from before that start have ids with an `s`, so they can't be mistaken for numbers of this run. A phone keeps its recordings in IndexedDB (`kept.js`).
- A loop from Receive comes as a file in `Kept loops`. The server looks for `New` there twice a second, writes them into the night's folder as plain WAV files, without Receive's chunks after the audio (a loop with them loaded as "Missing Sample" on the device **[seen once; plain files load, by the user's word]**) and lists them like any sound, with `loop` set to bars and tempo. The page starts the server when it opens, so loops come in without uploads being open.
- A crowd call lives in the server (`Call`, `Crowd`). The news carries the time that is left, so no clocks have to agree. Each take is lined up by its loudness curve with the sum of those before it, added, and forgotten, so memory does not grow with the crowd. It is plain Python: about 50 ms a take on a computer, more on the device, at the lowest priority.
- `Pads.lua` finds out when a sent sound plays. Scripts are told neither about the notes of a pattern nor about pads outside the focused group, so it reads the level at the sound's output 25 times a second, from the controller's timer. The server passes a start on to the browsers as a server-sent event. Those connections have no thread each: the main loop writes to all of them, and drops one that doesn't take its data at once.
- Playing a file for a pre-listen through Maschine's scripts crashed it **[measured once]**, so there is no such button.

`panel/make_overlay.py` takes an export of Maschine's own UI files from the user's device and writes a *Custom Resources* overlay: a new Lua page (`NightjarPanelPage.lua`), a stylesheet, pictures, and changed copies of three NI files. It shows both plug-ins' parameters as drawn panels.

- Panels are found by the plug-in's **display name** in lower case without spaces (`nightjarsend`, `nightjarreceive`). Renaming a plug-in breaks its panel.
- NI's example and instruments made from it use the names `PanelPage.lua` and `PanelPage.txt`, and replace each other's. Everything here has names and a page id of its own, and the plug-in page is wrapped by a block at its end, so other panels keep working.
- The overlay belongs to one Maschine version. A Lua error while loading can crash Maschine.
- The changed NI files are NI's property. Publish the generator, never its output.

## 9. Local fixes to Ableton Link 5.0b4

1. **`InterfaceScanner`**: a queued timer handler could bring gateways back after shutdown and crash. An enabled flag stops it. It has no unit test; `tests/mac/stress_close.cpp` covers it and is run by hand.
2. **`Receivers`**: the sender keeps every receiver for the longest allowed time (`kMaxTtl`, 10 s), whatever time the peer asked for.
3. **`SourceProcessor`**: requests are repeated every 2 s instead of 5 s. With fix 2, one lost request no longer silences a stream for seconds.
4. **`UdpMessenger`**: a peer that resets its ID but keeps its address is accepted at once.
5. **`MainProcessor`**: a peer without a sink, which is every Receive, runs Link's process timer every 20 ms instead of every 1 ms. The timer only sends audio and removes dropped sources. A peer with a sink, which is Send, keeps 1 ms.
6. **`Receivers`** again: when any channel leaves, Link drops its way of reaching every peer that has no channels of its own, which is every Receive, until that peer's next announcement. A request in between silenced the stream until the next request, 2 s later. The sender now keeps the way it had, and looks again when it has none.
7. **`Context`** (asio): Link opened its sockets with `reuse_address`. With it, Linux can give a new socket a port that another such socket on the same computer already has. One of the two then hears nothing for as long as both are open. It is now set only for a port that was asked for.

Known and not fixed: joining sometimes takes about 5 seconds. Three or more peers that start at the same moment, with no older one around, can stay in separate sessions (`docs/DESIGN.md`).

## 10. Build and test

- `scripts/setup.sh` fetches and patches the sources. `scripts/build.sh` cross-compiles in a Docker image made from NI's SDK and runs the VST3 validator (47 of 47 for each). Output: `dist/*.vst3`.
- `scripts/test-mac.sh [playout auto catching loops counts watch stems names many feature recovery safety plugin link]` runs on macOS: simulated playout, pure logic, real Link peers over an isolated port, recovery with shortened waits, a guard that counts allocations, locks and waits in `process()`, both plug-ins as a host sees them, and Link's own unit tests. Run `stems`, `names`, `many`, `feature`, `recovery`, `safety` and `plugin` alone; they are sensitive to timing.
- `scripts/test-panel.sh <Built-in/3.7.3>` checks the panel without a device.
- `drop/test/run.sh` tests Nightjar Drop: the server, the phone page's audio code, and the Lua page against the real server. `node installer/test/run.mjs <mod loader>` tests the installer. Both run on Linux with every pull request.
- `probe` separates causes: if the probe records a stream intact on the same computer, the fault is in the receiving application.

Both plug-ins log one line a second to stderr, which lands in the device's `maschine` journal. Useful fields: Send `committed`, `idle`, `resets`, `worst_us`; Receive `lost`, `late`, `reordered`, `recovered`, `missed`, `leftout_ms`, `rejected`, `dropouts`, `seeks`, `reconnects`, `peer_resets`, `minfill_ms`, `suggest`, `worst_us`.

## 11. Evidence and known limits

Tested with one Maschine+ and Live 12 Lite 12.4.17 on one Mac, almost always over Wi-Fi.

- An hour with Send and Receive: no crash or restart, steady memory, about 48% CPU for the whole project **[measured]**. Send's `process()` took at most 0.3 ms **[measured]**.
- Live sometimes leaves audio out: time stamps jump while packet numbers go on. No receive delay can fill that **[measured; cause unknown]**.
- An overloaded Live looks like a network fault. With one heavy instrument plug-in loaded, Live's own channel arrived at about half speed while Send's stream was complete. Closing the plug-in fixed it **[measured once]**.
- Apple's AWDL (AirDrop) can pause a Mac's Wi-Fi about every 0.5 s **[measured]**.
- The Maschine+ switched itself off once with an early version on USB-C power. The cause is unknown.
- With the Maschine+ on a cable (TP-Link UE306, a USB adapter) and the Mac on Wi-Fi, Send and Receive worked, Receive at a Delay of 20 ms. It came back by itself 4 seconds after a pulled cable was put back, and within a few seconds after a change of address **[measured once each, plug-in version not confirmed]**.
- Not tested: a cable at both ends, Live on Windows, other Maschine versions, Send's sound in Live over an hour.

## 12. Rules for changes

1. Nothing on the audio thread may allocate, lock, block, log, or create or destroy Link objects.
2. Never change class IDs, parameter order, enum numbers, name order or state magic. Only append.
3. Don't set the session's tempo or transport.
4. Keep Link's symbols hidden, and keep `Playout` before `link` in `Engine`: its callback must not outlive it.
5. Keep `Playout` and `Watch.h` free of Link and VST3, so they can be tested alone. Add a failing test before a fix.
6. A new Link version means checking all seven patches again.
7. Keep display texts short; Maschine squeezes wide ones ("120.0 BPM" became "1200BPM").
8. Maschine keeps the knob layout a project was saved with. New parameters appear only after the plug-in is removed and added again.
9. Don't use "Link" or other Ableton marks in product names. "For use with Ableton Link" is allowed.
10. Don't claim hardware results without running them on the device.

## 13. Open design questions

- **One Link peer for all Receives** would mean fewer threads and devices. Recovery currently replaces the whole peer, so it would need a way that doesn't disturb the other Receives.
- **The occasional 5-second join**, inside Link's own retry.

## 14. Suggested reading order

`docs/DESIGN.md`, `LinkSender.h`, `LinkSender.cpp`, `Watch.h`, `Playout.h`, `LinkReceiver.h`, `LinkReceiver.cpp`, the two `*Plugin.cpp` files, `Readouts.h`, `patches/link-5.0b4.patch`, then the tests.

Ableton, Live and Link are trademarks of Ableton AG. Maschine is a trademark of inMusic NI GmbH. This project is not made, supported or endorsed by either company.
