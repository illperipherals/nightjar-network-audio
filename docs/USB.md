# Nightjar over one USB cable

You can play a standalone Maschine+ into Ableton Live with only a USB cable between it and the computer: no Wi-Fi, no router, no Ethernet adapter. The Maschine+ shows up on the computer as a network connection, and Nightjar uses it like any other network.

**This is new.** It has worked once, on 23 December 2026: one Nightjar Send into Live on a Mac, for a few minutes, with no audio skipped or dropouts heard. See [what isn't tested](#what-isnt-tested).

## You need

- An unlocked Maschine+ with system 2.4.0 and the Nightjar plug-ins ([how to install them](TESTERS.md#install))
- Ableton Live 12.4 or later on a Mac
- A USB cable from the USB B socket on the back of the Maschine+ to the Mac
- The original Maschine+ power supply

## Check that USB networking is on

You only need to do this once. The Maschine+ must be on the same network as the Mac for it, for example on Wi-Fi.

1. On the Maschine+, switch on SSH Access under Settings > SYSTEM > ADVANCED, and note the password it shows.
2. In Terminal on the Mac, run this. It only reads the state and changes nothing:

   ```
   ssh root@maschine-plus.local 'ni-system-tools-cli status'
   ```

3. Look at the line `usb otg`. It should contain `ethernet`:

   ```
   usb otg:       midi ethernet
   ```

That is what the Maschine+ we tested said, without us having set it. We don't know whether every Maschine+ starts out that way. You can switch SSH Access off again afterwards.

**If `ethernet` is missing:** [Native Instruments' documentation](https://docs.native-instruments.com/online-guides/maschine-plus-manual/en/maschine-plus-lab) gives the command `ni-system-tools-cli otg set ethernet`, to be run over SSH in the same way. We have not needed or tried it. It may switch off USB MIDI, so note what `usb otg` says first.

## Connect

1. Keep the Maschine+ in standalone. Don't switch to Controller Mode, which restarts it, or to Storage Mode: **never enter Storage Mode while a project with these plug-ins is open**, because Maschine can crash.
2. Connect the cable. If macOS asks, allow the accessory.
3. Wait about 10 seconds. Then open Terminal on the Mac and check the connection:

   ```
   ping -c 5 192.168.99.1
   ```

   You should see five replies. `192.168.99.1` is the Maschine+'s own address on the USB cable. If there are none, see [No replies](#no-replies-to-the-ping).
4. Turn Wi-Fi off on the Maschine+, and unplug its Ethernet adapter if it has one. The audio can then only go over USB.

## Play into Live

1. Set Maschine's tempo, then turn on Link on both devices. In Live, under Settings > Link, turn on Link Audio and turn off Sync to Incoming Audio.
2. Put Nightjar Send on a sound or group, and turn **Enable** on.
3. In Live, set an audio track's input to Link Audio, choose the Maschine+ and the Send's name, and set Monitor to In. The channel can take 5 to 10 seconds to appear.
4. Play. Status on the Maschine+ should say **Sending**, and Skipped should stay at 0.

To record, arm the track in Live. The [user guide](USER-GUIDE.md) explains every setting.

When you are done, turn Wi-Fi back on if you use it.

## If something isn't right

### No replies to the ping

- Try another USB cable or another port on the Mac. Some cables only carry power.
- Check that the Maschine+ is in standalone, not in Controller or Storage Mode.
- [Check that USB networking is on](#check-that-usb-networking-is-on), if you skipped that.

### The ping works, but Live doesn't show the channel

- Check that Link and Link Audio are on in Live, and Link on the Maschine+.
- Turn the Send's Enable off and on, and wait 10 seconds.
- On the Mac, look under System Settings > Privacy & Security > Local Network, and allow Live.

## What isn't tested

- Windows. Native Instruments' documentation gives the Maschine+ the address `192.168.199.1` there.
- Nightjar Receive, from Live to the Maschine+, over USB
- More than one Send over USB, and long runs
- Wi-Fi and USB on at the same time

If you try one of these, [tell us how it went](TESTERS.md#tell-us).
