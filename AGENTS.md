# Pi4000 GPIO Atari Joystick Development

This fork is used for an incremental, bare-metal GPIO Atari-style joystick implementation for Raspberry Pi 400 (BCM2711).

## Scope
- First version: **one** standard Atari-compatible DB9 joystick, **four directions and one fire button**, connected to Raspberry Pi GPIO.
- The Amiga should see the joystick on **joystick port 2** (verified internal index 1, JOY1DAT).
- No Linux kernel modules, Linux GPIO APIs, userspace or OS dependencies: Pi4000 is bare metal.
- Coexistence with USB/Bluetooth game controllers is **out of scope** for this first version. Preserve existing USB keyboard and mouse functionality.
- Do not implement Genesis/Saturn/CD32/multi-button protocols, menus, button mapping UI or Pi 3/500 GPIO support in this iteration.
- Confirmed db9_gpio_rpi BMC64 joystick 1 uses BCM 17 Up, 18 Down, 27 Left, 22 Right and 23 Fire. Use active-low inputs with internal pull-ups.
- GPIO is 3.3V only. Do not drive the joystick connector with 5V. Avoid pin conflicts with existing Pi4000 peripherals.
- Keep bm_gpio_joy isolated to standalone Pi 4/400. Core 2 owns polling (~1 kHz via CNTVCT) and publishes changes through aga_virtual_joy_set(1, ...). Preserve XOR direction encoding, exclude competing port-2 pad writers and run tests/test_pi4_gpio_joy.c.
- Use Emu68 device VA 0xf2200000 and little-endian accessors. Preserve all unrelated pin fields. See DEVELOPMENT_LOG.md for the pin audit.

## Working method
1. Inspect upstream README.md, docs/BUILDING.md, hardware initialization and virtual joystick handling.
2. First build the unmodified Pi 4/400 kernel as a baseline.
3. Produce a small proposed patch with clear test instructions and diagnostics.
4. Use development branch feature/gpio-atari-joystick; do not commit experimental GPIO functionality directly to main.
5. Keep changes minimal and reversible; preserve original input code unless necessary.
6. Run available host tests and build checks; state what has not been tested on hardware.
7. Do not commit proprietary Kickstart ROMs, disk images containing licensed software, credentials, or personal environment details.
8. Keep DEVELOPMENT_PLAN.md and DEVELOPMENT_LOG.md updated with findings and test results. Never claim hardware tests passed without the user's confirmation.

## Reference
- Original Pi4000: https://github.com/simplemusic-repo/Pi4000
- User fork: https://github.com/mcgurk/Pi4000
- Existing Linux joystick driver (reference for wiring/pin mapping and active-low logic only): https://github.com/marqs85/db9_gpio_rpi
