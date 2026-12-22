# Pi4000 GPIO Atari Joystick Development

This fork is used for an incremental, bare-metal GPIO Atari-style joystick implementation for Raspberry Pi 400 (BCM2711).

## Scope
- gpio03 was tested on a Pi 400 with two-player games and automatic mouse switching. Optimize for normal alternating use of port 1. Simultaneous active control of that port is out of scope. Preserve the gpio01 tag and gpio02 commit d9e1dc2 and their binaries. No Linux APIs, extra layouts or multiple buttons.
- BMC64 only. In Up, Down, Left, Right, Fire order, connector 1 uses BCM 17/18/27/22/23 (Amiga port 2, index 1). Connector 2 uses 5/6/12/13/19 (port 1, index 0). Both are active-low inputs with pull-ups.
- BM_GPIO_JOY=2 keeps port 2 dedicated to stick 1. Port 1 starts with the mouse. Stick 2 takes priority until neutral and then waits for mouse movement or a fresh press. Keep the port state in bm_port1.h atomic across cores. Preserve ordinary USB keyboard, F11 and existing Bluetooth and keyboard joystick restrictions.
- Check amiga/dat/bm-amiga.ini before testing. GPIO 23 is Fire. Never assign LEDs to joystick pins. See docs/GPIO_ATARI.md.
- GPIO is 3.3V only. Do not drive the joystick connector with 5V. Avoid pin conflicts with existing Pi4000 peripherals.
- Keep bm_gpio_joy isolated to standalone Pi 4/400. Core 2 owns polling (~1 kHz via CNTVCT) and reads GPLEV0 once per deadline. Publish each changed state via aga_virtual_joy_set(1 - i, ...). Preserve XOR direction encoding and run all tests/test_pi4_gpio_*.c tests.
- Use Emu68 device VA 0xf2200000 and little-endian accessors. Preserve all unrelated pin fields. See DEVELOPMENT_LOG.md for the pin audit.

## Working method
1. Inspect upstream README.md, docs/BUILDING.md, hardware initialization and virtual joystick handling.
2. First build the unmodified Pi 4/400 kernel as a baseline.
3. Produce a small proposed patch with clear test instructions and diagnostics.
4. Work on feature/gpio-atari-joystick-v156. Preserve the v152 and gpio03 branches, main and the independent CPU-speed worktree.
5. Keep changes minimal and reversible; preserve original input code unless necessary.
6. Run available host tests and build checks; state what has not been tested on hardware.
7. Do not commit proprietary Kickstart ROMs, disk images containing licensed software, credentials, or personal environment details.
8. Keep DEVELOPMENT_PLAN.md and DEVELOPMENT_LOG.md updated with findings and test results. Never claim hardware tests passed without the user's confirmation.

## Reference
- Original Pi4000: https://github.com/simplemusic-repo/Pi4000
- User fork: https://github.com/mcgurk/Pi4000
- Existing Linux joystick driver (reference for wiring/pin mapping and active-low logic only): https://github.com/marqs85/db9_gpio_rpi
