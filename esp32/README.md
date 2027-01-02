# A Link Audio receiver on an ESP32-S3

Firmware for a Seeed Studio XIAO ESP32S3 with a small DAC board. It finds the Link Audio channels on the network, from Ableton Live 12.4 or a Nightjar Send, and plays one of them in stereo.

**State:** tested on an emulated ESP32-S3 against a real Link Audio sender, at 48 and 44.1 kHz. Not tried on a real board yet, so Wi-Fi, the DAC and the processor load are unproven.

## Wiring

| XIAO | PCM5102 board | MAX98357A board |
|---|---|---|
| D8 | BCK | BCLK |
| D9 | DIN | DIN |
| D10 | LCK | LRC |
| GND | GND, and SCK | GND |
| 5V | VIN | VIN |

- **PCM5102:** SCK must go to GND, or there is noise or no sound. On the common purple board, the four solder bridges on the back must be set: H1L, H2L and H4L to low, H3L to high. High on H3L is what unmutes it.
- **MAX98357A:** it plays left and right mixed to one speaker. Turn the volume down before the first test.
- Connect the antenna that comes with the XIAO. Without it, Wi-Fi is far too weak.

## Use

Open a serial terminal on the board's USB port, for example `screen /dev/cu.usbmodem* 115200` on a Mac, and type:

| Command | |
|---|---|
| `tone` | Plays a quiet test tone for 5 seconds. Checks the DAC without a network |
| `wifi "name" "password"` | Joins this network (2.4 GHz only), now and after every start |
| `channels` | Lists the channels on the network |
| `play 2` | Plays the second one, also after a restart. `play auto`: whichever comes first |
| `delay 150` | Plays this many ms after the sender, 20 to 800. More is safer, less is quicker |
| `volume 100` | 0 to 100 |
| `status`, `watch` | What it is doing. `suggested` is the delay that would fit your network |

Without a terminal, the BOOT button goes to the next channel. The LED blinks fast without Wi-Fi, flashes once a second while it waits for audio, and stays on while it plays.

It plays one channel at a time.

## Build

Needs [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/get-started/) 5.5.1.

```
./setup.sh
idf.py -B work/build -D SDKCONFIG=work/sdkconfig build
idf.py -B work/build -p /dev/cu.usbmodem* flash
```

## Test in the emulator

Linux, as root. Needs [Espressif's QEMU](https://github.com/espressif/qemu/releases) 9.2.2 and Python with NumPy. QEMU has no Wi-Fi and no sound, so this build uses its Ethernet and sends the audio for the DAC to the computer, which checks it.

```
idf.py -B work/build-qemu -D SDKCONFIG=work/sdkconfig-qemu -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.qemu" build
g++ -std=c++20 -O2 -DLINK_PLATFORM_LINUX=1 -DASIO_STANDALONE=1 -DASIO_NO_TYPEID=1 -Iwork/link/include \
    -Iwork/link/modules/asio-standalone/include test/sender.cpp -o work/sender -pthread
test/run.sh /path/to/qemu-system-xtensa 40 48000
```

## How it works

- `main/Receiver.cpp` finds and subscribes to channels. It is Nightjar Receive's logic, made smaller. The playback (`Playout.h`) is the same file as in the plug-in, with 1.4 seconds of memory in place of 11.
- `main/AudioOut.cpp` lets the DAC's clock drive the audio, and works out when each block will be heard. Playout bends the speed slightly to follow the sender's clock.
- `link-esp32.patch` gives Link's thread more stack and a higher priority on the ESP32.
