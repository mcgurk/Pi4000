# Pi4000 v1.50-mcgurk-gpio03 — Two Atari joysticks and automatic USB mouse switching

This pre-release of the mcgurk fork supports two passive, single-fire Atari-compatible DB9 joysticks on the Raspberry Pi 4 and Pi 400 (BCM2711). Hardware testing on a **Raspberry Pi 400** confirmed normal two-player gameplay, automatic switching and normal Workbench mouse operation after using both joysticks. A separate Pi 4 board test is pending.

## How to use it

- Joystick 1 controls Amiga port 2.
- Amiga port 1 starts with the USB mouse. Move joystick 2 or press Fire to take control of that port.
- Return joystick 2 to neutral and release Fire. Move the mouse or press a mouse button to switch back. No manual port setting is required.
- An active joystick takes priority. Idle USB reports and releasing the stick alone do not switch devices. A button held across a change must be released and pressed again.

## BMC64 wiring

Use BCM GPIO numbers. Each switch connects to common ground (DB9 pin 8) and uses an internal pull-up.

| Signal | DB9 pin | Joystick 1 BCM | Joystick 2 BCM |
|---|---:|---:|---:|
| Up | 1 | 17 | 5 |
| Down | 2 | 18 | 6 |
| Left | 3 | 27 | 12 |
| Right | 4 | 22 | 13 |
| Fire | 6 | 23 | 19 |

Power down before wiring. Use passive switches only. Leave the DB9 supply disconnected and keep 5 V away from the GPIO inputs. The build configures all ten pins at startup. Check other peripherals for conflicts.

## Limits

Bluetooth gamepad input remains blocked on both ports, even if pairing succeeds. Keyboard joystick emulation stays off. Regular USB keyboard input remains available. The mouse and joystick share hardware counters, so small pointer movements are possible during joystick use. Simultaneous active control of the same port is outside the intended use case. Polling targets 1 kHz. Timing under load has not been measured.

## Install on an existing Pi4000 v1.50 system

Download both assets into one directory and run `sha256sum -c SHA256SUMS`. Back up your existing Pi 4 kernel. With the stock boot configuration, copy the verified image to the boot partition as `kernel-pi4.img`. Confirm `v1.50-mcgurk-gpio03` in F11. Restore your backup to roll back.

```text
81c2819983a227ed327b0bdd540d1c00fc7638f1af11057c9a8cc755adf9ec26  Emu68-pi4-1.50-mcgurk-gpio03.img
```

The 5,328,928-byte kernel is the archived hardware test build. The Debian build used the local Capstone linker alias documented in DEVELOPMENT_LOG.md. The host suite recorded 36 passes, one known drive-ID failure and no unexpected failures. No SD card image or Kickstart ROM is included.
