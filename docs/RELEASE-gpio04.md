# Pi4000 v1.52-mcgurk-gpio04 — Dual GPIO joysticks on upstream v1.52

The gpio03 dual-joystick and automatic mouse switching code is unchanged. This fork build merges upstream v1.52, including direct SCSI support for hard disks, improved partition logging and the CPUSpeed interface. The user confirmed the build worked on a Raspberry Pi 400. A separate Pi 4 test and CPUSpeed hardware checks were not reported.

## Controls

Use two passive single-fire Atari joysticks with the BMC64 layout. BCM GPIO numbers in Up, Down, Left, Right, Fire order are 17, 18, 27, 22, 23 for joystick 1 and 5, 6, 12, 13, 19 for joystick 2. Connect switches to common ground with power off. Internal pull-ups are enabled. Leave the DB9 supply disconnected and keep 5 V away from GPIO.

Joystick 1 controls Amiga port 2. Port 1 starts with the USB mouse. Move joystick 2 or press Fire to take over. Release the stick and Fire, then move the mouse or press a mouse button to return. Bluetooth gamepad input and keyboard joystick emulation remain disabled. Regular keyboard input remains available.

## Installation

Download both assets and run `sha256sum -c SHA256SUMS`. Back up your kernel on a compatible Pi4000 installation. For the stock Pi 4/400 configuration, copy the verified image to the boot partition as `kernel-pi4.img`. Check F11 for `v1.52-mcgurk-gpio04`. This is a kernel-only release. The upstream Amiga Shell utility is separate. Copy the [cpuspeed folder and its icon](https://github.com/mcgurk/Pi4000/tree/v1.52-mcgurk-gpio04/image/hdd/tools) to `amiga/hdd/tools` on the data volume if needed.

```text
a55391ed03a10ed21211cbfed11afd7db3c1fd8f3040ab2f1ab04025f5fb77a6  Emu68-pi4-1.52-mcgurk-gpio04.img
```

The archived Pi 400 test kernel was built using the Debian-local Capstone linker alias documented in DEVELOPMENT_LOG.md. The host suite recorded 36 passes, the known test_rc13_drive_id failure and no unexpected failures.
