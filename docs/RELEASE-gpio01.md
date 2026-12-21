# Pi4000 v1.50-mcgurk-gpio01 — GPIO Atari joystick pre-release

This experimental fork build adds one passive Atari-compatible DB9 joystick on Amiga port 2. It supports four directions, diagonals and one Fire button. It targets BCM2711 Raspberry Pi 4 and Pi 400. In-game control was confirmed on a real Pi 400. A separate Pi 4 test is pending.

## BMC64 joystick 1 wiring

| Function | BCM GPIO | Physical header pin | DB9 pin |
|---|---:|---:|---:|
| Up | 17 | 11 | 1 |
| Down | 18 | 12 | 2 |
| Left | 27 | 13 | 3 |
| Right | 22 | 15 | 4 |
| Fire | 23 | 16 | 6 |
| Common ground | GND | 6 | 8 |

Power down before connecting. Use passive switches to ground with the internal pull-ups. GPIO is 3.3 V only. Leave the DB9 supply disconnected. Check for conflicting peripherals. This build configures the pins automatically.

## Known limitation

GPIO reserves Amiga port 2 even when unplugged. Bluetooth pairing can succeed while game input on port 2 is blocked. This was observed during testing, although the selected Bluetooth port was not recorded. Concurrent gamepads and multi-button protocols are unsupported. USB keyboard and mouse code is unchanged. Polling targets 1 kHz. Actual timing under load has not been measured.

## Kernel verification and installation

The kernel is for an existing compatible Pi4000 v1.50 installation. Keep a backup of your current kernel. Verify the downloaded file with `sha256sum -c SHA256SUMS` in the same directory. With the stock Pi 4 boot configuration, copy the verified file to the boot partition as `kernel-pi4.img`. Confirm `v1.50-mcgurk-gpio01` in F11. Restore your backup to roll back.

```text
659d65173d5590b8bea4d0b7281ff3a95c35469e44b8f4b103c8a39cfd1e1d37  Emu68-pi4-1.50-mcgurk-gpio01.img
```

The original test build used a Debian-local Capstone printf-to-kprintf linker alias. The source tag includes the implementation report in docs/GPIO_ATARI_JOYSTICK.md. No SD card image or Kickstart ROM is included in the kernel package.
