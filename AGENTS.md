# Pi4000 GPIO Atari Joystick Development

This fork is used for an incremental, bare-metal GPIO Atari-style joystick implementation for Raspberry Pi 400 (BCM2711).

## Scope
- First version: **one** standard Atari-compatible DB9 joystick, **four directions and one fire button**, connected to Raspberry Pi GPIO.
- The Amiga should see the joystick on **joystick port 2** (Pi4000 internal port index 1, subject to source verification).
- No Linux kernel modules, Linux GPIO APIs, userspace or OS dependencies: Pi4000 is bare metal.
- Coexistence with USB/Bluetooth game controllers is **out of scope** for this first version. Preserve existing USB keyboard and mouse functionality.
- Do not implement Genesis/Saturn/CD32/multi-button protocols, menus, button mapping UI or Pi 3/500 GPIO support in this iteration.
- Confirm the actual BCM GPIO pin mapping with the user before hard-coding it. The user's existing db9_gpio_rpi setup supports multiple layouts; do not assume one.
- GPIO is 3.3V only. Do not drive the joystick connector with 5V. Avoid pin conflicts with existing Pi4000 peripherals.
- Prefer a small isolated driver, simple polling, and integration into the existing virtual joystick interface **after verifying the symbol definition, call context, and memory/core ownership**.
- Do not assume Linux GPIO memory mapping works unchanged under Pi4000's MMU.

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
