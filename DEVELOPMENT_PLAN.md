# Pi4000: dual Atari joysticks over GPIO — development plan

## Objective
Test two passive single-fire Atari joysticks simultaneously on Pi 400, with active-low inputs and internal pull-ups. BMC64 pins in Up, Down, Left, Right, Fire order:

| Connector | BCM GPIO | Amiga | Guest registers |
|---|---|---|---|
| 1 | 17, 18, 27, 22, 23 | Port 2 (index 1) | JOY1DAT, CIA-A PRA bit 7 |
| 2 | 5, 6, 12, 13, 19 | Port 1 (index 0) | JOY0DAT, CIA-A PRA bit 6 |

## Current milestone — 1.56-mcgurk-gpio04

- [x] Integrate the exact v1.56 tag, preserve the v1.52 hardware test build and check the isolated upstream patch against a clean baseline.
- [x] Verify default LED inactivity and non-overlapping pin assignments with simulated registers. [Wiring and configuration](docs/GPIO_ATARI.md).
- [x] Tester confirmed the v1.56 GPIO kernel works on a Raspberry Pi 400. Detailed checks below remain unconfirmed.
- [ ] Before power-up inspect the existing card's LED settings. First test without LEDs, then optionally with free GPIO 10, 9 and 11. Never test a conflict on hardware.
- [ ] Check F11, both players, Fire, diagonals, keyboard, mouse at boot and Workbench return. Repeat under disk/WLAN load, after resets and with NTSC on 50 Hz HDMI. Record any timing or audio regressions.
- [ ] Before proposing upstream, agree on pin conflict reporting and whether always-on GPIO with disabled Bluetooth gamepad and keyboard joystick routes is acceptable. No new UI or layouts.

## Previous milestone — 1.52-mcgurk-gpio04

- [x] Branch from tested gpio03, merge exactly upstream v1.52 and verify gpio03 input sources and tests are unchanged.
- [x] Check a clean Pi 4 build, confirm the local Capstone workaround is still needed on this host and run the host, SCSI and CPU speed tests.
- [x] User confirmed gpio04 worked on Pi 400. Detailed checks below remain individually unconfirmed. See [release notes](docs/RELEASE-gpio04.md).
- [ ] On Pi 400 verify the F11 version, keyboard, mouse at startup, both sticks in a two-player game, and automatic return to Workbench mouse control without a port setting change. Repeat with disk activity and check audio/video.
- [ ] For optional CPUSpeed testing copy image/hdd/tools/cpuspeed and cpuspeed.info to amiga/hdd/tools on the data volume. Test LIST, A1200 and RESTORE. Replacing the kernel alone does not install this Amiga-side command.

## Previous milestone — 1.50-mcgurk-gpio03

- [x] Preserve tested gpio02 at local commit d9e1dc2 and in work/backups.
- [x] Share Amiga port 1 automatically. Core 1 publishes mouse motion and buttons. Core 2 publishes stick 2 through the same atomic state. Port 2 remains independent.
- [x] Check priority, held and released buttons, counter wrap, scaling, simultaneous writers and original GPIO/keyboard tests on the host.
- [x] Pi 400 hardware validation confirmed both sticks in two-player games, automatic switching and normal Workbench mouse use afterwards without manual port changes.
- Normal use alternates devices on port 1. Simultaneous active use of the mouse and stick 2 requires no further arbitration work. Timing under load and individual button edge cases remain unmeasured on hardware.
- [Release notes and wiring](docs/RELEASE-gpio03.md)

## Previous milestone — 1.50-mcgurk-gpio02

The user confirmed both sticks working on Pi 400. Detailed checks below were not individually reported.

- [x] Preserve gpio01 tag and binary. One Core 2 sample at each nominal 1 ms deadline drives independent state caches. Guard mouse, keyboard joystick and Bluetooth input.
- [x] Test all 1024 combinations, masks, timing, port assignment, unchanged samples and keyboard events on the host.
- [ ] Verify on Pi 400 with both sticks detached, then one at a time and together. Check opposing diagonals, both fires held, release one at a time and move/click the mouse while each stick is held. Check neutral, F11, keyboard navigation, audio and video during disk activity.
- [ ] Check the actual cadence and latency under load. This is a cooperative service, with no hard deadline guarantee.

The build sets BM_GPIO_JOY=2. A future CMake cache setting could expose validated counts 1 and 2. A boot-time selection could instead read one immutable mode before input cores start. Use that mode consistently for pin setup, polling, Bluetooth port ownership, keyboard mapping and mouse forwarding. A live switch would require clearing old fire, direction, button and cached state, restoring pin functions and synchronizing writers. No live switch or new menu is included. For mouse control in a previously tested build use gpio01. The tested gpio03 build adds automatic switching.

## Historical gpio01 plan

## Why this is a separate driver
The reference project `db9_gpio_rpi` is a Linux kernel driver and cannot be loaded by bare-metal Pi4000. Reuse its **electrical conventions, Raspberry Pi BCM GPIO pin selection and active-low switch decoding** where appropriate, not its Linux APIs.

## Preconditions
- [x] Fork exists: `mcgurk/Pi4000`
- [x] Dedicated branch exists: `feature/gpio-atari-joystick`
- [x] User confirmed BMC64 joystick 1, BCM 17 Up / 18 Down / 27 Left / 22 Right / 23 Fire.
- [ ] Verify the user's joystick is a passive single-fire Atari-compatible DB9 joystick and is wired safely for 3.3V GPIO.
- [x] Confirm GPIO pin ownership, alternate functions, SoC GPIO numbering, pull-up setup and memory mapping for Pi4000 running on BCM2711.
- [x] Find the actual implementation and active call sites of `aga_virtual_joy_set()`; determine core/thread ownership and whether the path is active on Pi 4/400.
- [x] Confirm build environment on the user's Debian development host.

## Status — 1.50-mcgurk-gpio01
- Milestone 1 passed on the user’s Pi 400 with v1.50-mcgurk-base. Preserve work/backups/Emu68-pi4-1.50-mcgurk-base.img.
- Milestones 2 and 3 have a test build. Core 2 samples active-low pulled-up inputs via Emu68 device VA 0xf2200000. CNTVCT deadlines target 1 kHz. Publish JOY1DAT (L, L XOR U, R, R XOR D in bits 9,8,1,0) and Fire through index 1 on changes. Bluetooth cannot publish on index 1. USB keyboard and mouse remain on core 1.
- Host decoder tests passed. The Pi 400 in-game test passed. Bluetooth paired but did not control the game. Port 2 is reserved even when GPIO is idle. Remaining milestone 4 checks are pending. Check external wiring and any custom overlays before hardware testing. Actual cadence under load remains unmeasured.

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
- Use the existing joystick state and write counters for diagnostics. Avoid per-sample logging.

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

## Out of scope for gpio01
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

## gpio01 references

See the [technical report](docs/GPIO_ATARI_JOYSTICK.md) for wiring, scheduling, build commands, the local Capstone workaround and pending tests. See [release notes](docs/RELEASE-gpio01.md) for the tested kernel checksum and Bluetooth limitation.
