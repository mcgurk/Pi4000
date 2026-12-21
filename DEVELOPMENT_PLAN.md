# Pi4000: single Atari joystick over GPIO — development plan

## Objective
Add one directly GPIO-connected, standard Atari-compatible DB9 joystick to **Pi4000 bare metal on Raspberry Pi 400**. Support Up, Down, Left, Right, diagonals and one Fire button. Amiga software should see it in **Amiga joystick port 2**. No USB/Bluetooth gamepad interoperability required in v1.

## Why this is a separate driver
The reference project `db9_gpio_rpi` is a Linux kernel driver and cannot be loaded by bare-metal Pi4000. Reuse its **electrical conventions, Raspberry Pi BCM GPIO pin selection and active-low switch decoding** where appropriate, not its Linux APIs.

## Preconditions
- [x] Fork exists: `mcgurk/Pi4000`
- [x] Dedicated branch exists: `feature/gpio-atari-joystick`
- [ ] Verify which exact pin mapping is wired on the user's Pi 400 (RetroPie/BMC64/custom).
- [ ] Verify the user's joystick is a passive single-fire Atari-compatible DB9 joystick and is wired safely for 3.3V GPIO.
- [ ] Confirm GPIO pin ownership, alternate functions, SoC GPIO numbering, pull-up setup and memory mapping for Pi4000 running on BCM2711.
- [ ] Find the actual implementation and active call sites of `aga_virtual_joy_set()`; determine core/thread ownership and whether the path is active on Pi 4/400.
- [ ] Confirm build environment on the user's Debian development host.

## Milestone 1 — clean baseline
- Clone fork on the Debian build host.
- Check out the `feature/gpio-atari-joystick` branch.
- Build the stock Pi 4/400 kernel with `PI=4 scripts/build-kernel.sh` (see `docs/BUILDING.md`).
- Verify output `work/build/Emu68-pi4.img`, and ideally test a stock boot.
- Record toolchain version and baseline commit in DEVELOPMENT_LOG.md.

## Milestone 2 — source research and GPIO diagnostic
- Map Pi4000 BCM2711 GPIO register access: peripheral base, GPIO function-select registers, pull configuration and input-level reads. Respect Pi4000's MMU mappings.
- Inspect existing bare-metal initialization, scheduling/timers, device ownership and virtual joystick interface.
- Create a small v1 driver with clearly named GPIO input pins and a 5-bit active-low state.
- Initially report transitions through a suitable diagnostic mechanism without disturbing emulation timing.

## Milestone 3 — Amiga port integration
- Translate direction switches into the joystick state format expected by Pi4000's emulated Amiga hardware; verify correct handling of diagonal inputs.
- Translate Fire into the active-low/active-high semantics expected by the target API.
- Publish to joystick port 2 through the validated existing virtual joystick interface.
- Design polling frequency based on the actual task/interrupt integration (initial target 1 kHz; measure rather than assume).

## Milestone 4 — real-hardware acceptance tests
- Pi 400 boots consistently with GPIO joystick attached and detached.
- Directions and fire work in an Amiga joystick test/game; diagonals work.
- Neutral input does not drift or trigger presses.
- USB keyboard/mouse keep working.
- No observable audio crackles or video stutter caused by input polling.
- Record failure logs and fixes; no hardware success claim until tested by user.

## Out of scope for v1
- Second joystick, multiple fire buttons, joystick menu control.
- USB/Bluetooth gamepad coexistence.
- Pi 3/500 support.
- Linux driver/Kbuild/DKMS integration.
- Mega Drive/Genesis, CD32, Saturn or other multiplexed joystick protocols.

## Guardrails
- Only edit experimental driver code on the dedicated feature branch.
- Do not include copyrighted Kickstart ROMs in Git.
- Prefer small reviewable commits and retain ability to return to a clean baseline.
- Treat the base branch `main` as protected by working convention.

## Build and test references
- `docs/BUILDING.md`: `PI=4 scripts/build-kernel.sh` creates `work/build/Emu68-pi4.img`.
- Project build may require aarch64 cross-compiler and related tools on Debian.
- A complete SD-card image also needs the image setup steps from upstream instructions.
