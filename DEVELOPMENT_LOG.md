# Pi4000 GPIO Atari joystick — development log

## 2026-12-21 — project setup
- User fork created at https://github.com/mcgurk/Pi4000.
- GitHub read/write access checked through the connected account `mcgurk`.
- Created branch `feature/gpio-atari-joystick` from `main`.
- Initial scope: **one passive Atari-style GPIO joystick, 4 directions + 1 fire, Amiga port 2, Raspberry Pi 400 only**.
- Identified upstream build instruction: `PI=4 scripts/build-kernel.sh`.
- Preliminary input API clue: `machine/Emu68/src/frf_usb/frf_usb.c` declares `aga_virtual_joy_set(int port, uint16_t joydat, int fire)`; need to verify actual implementation and active Pi4 code path.
- **No GPIO implementation written yet. No build or real-hardware test has been performed.**
- Open question: user's actual GPIO pin mapping (BMC64 vs RetroPie vs custom).

## Test result template
- Date:
- Source commit:
- Pi400 model / revision:
- Exact GPIO pin mapping:
- Toolchain / build command:
- Boot result:
- Direction/fire tests:
- Audio/video stability:
- Diagnostics / problems:
- Next action:

## 2026-12-21 — Pi 4/400 baseline (v1.50)

- Existing clean checkout on feature/gpio-atari-joystick matched the fork's remote tip 756a6a1339ed81b1ebff370d2a60d8cfa33bd671. No emulator or GPIO source changes.
- Debian 13.8 x86_64, 4 logical CPUs, host GCC 14.2.0, Make 4.4.1, CMake 3.31.6, Python 3.13.5. Extracted Debian packages locally under ignored work/tools (no sudo). AArch64 GCC/G++ 13.3.0, binutils 2.44, arm64 cross headers, dtc 1.7.2. Local unversioned gcc cross-command points to GCC 13. Added libyaml-0-2 after dtc failed to load libyaml-0.so.2.
- Stock Release build failed at link time. Capstone external/capstone/Mapping.c has four diagnostic printf calls with unused return values. The bare-metal link lacks printf. Local workaround aliases printf to Emu68 kprintf for this Release build only. This is a build option deviation, not a verified stock binary. The setting persists in the Pi 4 CMake cache. Recheck if callers change.
- From the repo root, with the local tools present, reproduce after the first stock configuration by running the last two commands below. The first build on a fresh cache is expected to fail as described above.

```bash
source work/env.sh
PI=4 scripts/build-kernel.sh
cmake -S machine/Emu68 -B work/build/cmake-build-pi4 -DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,--defsym,printf=kprintf
PI=4 scripts/build-kernel.sh
```

- Success with alias. ELF nm shows printf and kprintf at the same address, aga_virtual_joy_set present and no unresolved symbols. work/build/Emu68-pi4.img matches the decompressed Emu68.img.gz, 5341216 bytes, SHA-256 0b679bcf578e2db63e27500e66642aa2a001c726f64659b724b8bfc5666c6c49.
- Warnings include .init section attributes, implicit fallthrough in custom.c:503 and an RWX LOAD segment. See work/baseline.log and work/link.log.
- scripts/run-host-tests.sh (work/tests.log) reported 33 passes including FAT32/exFAT, one known test_rc13_drive_id failure, zero unexpected failures. No SD image or Pi boot, input, audio or video test.

### Input investigation

- scripts/build-kernel.sh disables FRF_USB_HOST and TinyUSB for Pi 4. The build includes machine/arm/bm_xhci.c (core 1, keyboard/mouse HID) and bm_bt.c (Bluetooth service on core 2, joystick setter at line 659). Do not rely on the generic frf_usb.c call as the Pi 4 integration point.
- machine/arm/aga_glue.c:268 publishes atomic direction and fire state. Index 1 feeds JOY1DAT with keyboard overlay (Amiga port 2). Nonzero fire clears CIA-A bit 7. Multiple producers can overwrite each other. Polling context and ownership still need review.
- bm_bt.c uses Emu68 peripheral mapping 0xf2000000 + 0x200000 for GPIO with byte swapping and write barriers. BCM2711 pulls use two bits per pin. UART setup touches GPIO 14/15 and 30–33. Verify pin ownership, MMU access, actual wiring and passive 3.3 V compatibility before driver work. No pins selected.

## 2026-12-21 — identifiable Pi 4/400 baseline

- User reports that the first local v1.50 kernel appeared to run normally on Pi 400. Its identity was not confirmed. Saved it as work/build/Emu68-pi4-1.50.img (hash matches the previous entry).
- Changed VERSION to 1.50-mcgurk-base. scripts/gen-default-cfg.py strips whitespace and writes the string to BM_VERSION in machine/arm/bm_version.h. machine/arm/aga_hvs.c prefixes v and right-aligns the version by text length in the F11 menu and welcome/help screen. No GPIO or emulator logic changes.
- The suffix works with build-kernel.sh and make-image.sh filename construction. Separate caveat for future update packages: make-update.sh assumes digits and dots when parsing previous image names. Do not rely on its automatic selection or previous-version label with suffixed images. No SD image or update package built.
- Ran source work/env.sh then PI=4 scripts/build-kernel.sh with the existing Release printf alias. Build passed with the previous RWX linker warning. Verified the standalone string v1.50-mcgurk-base in the binary and compared it byte-for-byte to the decompressed build output.
- work/build/Emu68-pi4.img and work/build/Emu68-pi4-1.50-mcgurk-base.img share SHA-256 317473d159286e40a6b3b97147de5a3bfd15b63a81431f4a63c45bad3f59ae90. Hardware confirmation pending: boot this kernel and check the upper right of F11 for v1.50-mcgurk-base.

## 2026-12-21 — baseline hardware confirmation
- User confirmed v1.50-mcgurk-base in the menu on a real Pi 400 and normal operation of all basic functions tested. Saved work/backups/Emu68-pi4-1.50-mcgurk-base.img and verified SHA-256 against the previous entry.

## 2026-12-21 — 1.50-mcgurk-gpio01 test build

- User confirmed db9_gpio_rpi BMC64 joystick 1. BCM GPIO 17 Up, 18 Down, 27 Left, 22 Right, 23 Fire. Active low with internal pull-ups. Passive switches to common ground only. Verify external wiring before use.
- Checked the BCM2711 ARM Peripherals manual, section 5 (https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf). GPIO bus 0x7e200000, normal Pi 4 physical 0xfe200000. Emu68 src/raspi/start_rpi64.c maps /soc first from VA 0xf2000000 with MMU_ATTR_DEVICE. Use VA 0xf2200000 as in bm_bt.c. Reused support.h rd32le/wr32le and the write barrier pattern. GPFSEL1/2 (+0x04/08) input 000 and pull register 1 (+0xe8) field 01. Only changed fields written at init. One GPLEV0 (+0x34) read per sample.
- No conflicting use identified in stock Pi 4 configuration. UART 14/15, BT 30–33, WLAN 34–39, PWM 40/41 and SD 48–53 are separate. Shared UART and BT register fields are preserved. Physical PiStorm GPIO bus startup is bypassed by FRF_VIRTUAL_AGA. aga_mode suppresses physical IPL reads. Custom overlays and external circuits were not inspected.
- CMake selects BM_GPIO_JOY for standalone Pi 4/400 in the non-FRF_USB_HOST path. Core 2 calls bm_gpio_joy_init and bm_gpio_joy_service in the existing AGA service loop (aarch64/start.c). CNTFRQ_EL0 / 1000 ticks per deadline, CNTVCT_EL0 for time. No additional spinning or locks. Missed intervals are skipped. Storage and other work can delay samples.
- First sample and changes only go to aga_virtual_joy_set(1, joydat, fire). The direction encoding matches bm_bt.c and aga_glue.c joy1_with_keys. Bits 9/8/1/0 are left, left XOR up, right, right XOR down. Fire true clears CIA-A bit 7. Existing keyboard overlay remains. bm_bt.c skips index 1 including autofire and OSD button writes. Pi 4 VL805 xHCI on core 1 handles keyboard and mouse. TinyUSB and generic USB gamepad stack excluded. ELF disassembly confirms the only calls to the joystick setter pass index 0 from pad_out and 1 from GPIO.
- PI=4 scripts/build-kernel.sh passed using work/env.sh and the previous Release linker alias. Same .init, custom.c fallthrough and RWX warnings. Version string checked and binary compared with decompressed output. work/build/Emu68-pi4.img copied to work/build/Emu68-pi4-1.50-mcgurk-gpio01.img. SHA-256 659d65173d5590b8bea4d0b7281ff3a95c35469e44b8f4b103c8a39cfd1e1d37.
- scripts/run-host-tests.sh reported 34 passed, one known test_rc13_drive_id failure, zero unexpected failures. New test_pi4_gpio_joy checks 32 switch combinations twice with unrelated pins low/high, also passed with -Wall -Wextra -Werror. Logs in work/gpio01.log and work/gpio01-tests.log.
- GPIO build hardware tests pending. Confirm F11 version, neutral with joystick unplugged, then power down before connecting. Check port 2 neutral, each direction, diagonals, held/released fire with motion, keyboard, mouse and audio/video under disk activity. Measure cadence if possible. Roll back using the saved baseline if necessary.

## 2026-12-21 — gpio01 hardware test on Raspberry Pi 400
- User confirmed the Atari GPIO joystick worked in a game. Bluetooth pairing succeeded, but the Bluetooth controller did not control the game.
- In this build bm_bt.c pad_out skips Amiga port 2 even when GPIO is idle. The selected Bluetooth port and same-game baseline behavior are unknown. No pre-existing Bluetooth fault established.
- Individual directions, diagonals, fire, input latency, polling jitter, CPU load and audiovisual continuity were not separately reported or measured in this test.

## 2026-12-21 — 1.50-mcgurk-gpio02 dual BMC64 test build

- Preserved tag v1.50-mcgurk-gpio01 at 8fb1631d0af70f0a0bf457eb4c1932bc56e2d1d0. Verified work/backups/Emu68-pi4-1.50-mcgurk-gpio01.img against published SHA-256 659d65173d5590b8bea4d0b7281ff3a95c35469e44b8f4b103c8a39cfd1e1d37.
- BMC64 connector 1 (17/18/27/22/23) maps to JOY1DAT and CIA-A bit 7. Connector 2 (5/6/12/13/19) maps to JOY0DAT and bit 6. Order is Up/Down/Left/Right/Fire. Both use passive switches to ground with internal pull-ups. Core 2 reads GPLEV0 once per due sample, decodes the same 32 bits twice, then publishes first and changed states independently. Updates are sequential, not an atomic two-port transaction.
- No active stock peripheral found on the five new pins. Checked image/config.txt, PiStorm bypass, UART 14/15, BT 30–33, WLAN 34–39, PWM 40/41 and SD 48–53. GPFSEL0/1/2 and pull registers 0/1 preserve unrelated fields. External wiring and custom overlays need a separate check.
- BM_GPIO_JOY=2 prevents aga_virtual_mouse_update() from writing mouse counters to JOY0DAT, changing Fire via left clicks/releases or publishing POTGOR mouse buttons. USB detection and wheel-to-key translation remain. No independent pointer path was found in the F11 menu. Use keyboard navigation. Both ports stay reserved when unplugged. Bluetooth pad publication (including autofire/menu clearing) is blocked on both ports. Keyboard joystick layout is treated as off so normal keys pass through regardless of saved layout.
- Built with source work/env.sh and PI=4 scripts/build-kernel.sh, retaining the local Capstone linker alias. Same .init, custom.c and RWX warnings. ELF inspection confirmed one GPLEV0 load, only GPIO calls aga_virtual_joy_set (1 then 0), mouse update immediately returns and the weak early-startup override returns zero. No calls to pad auto/buttons found.
- Both GPIO tests passed with -Wall -Wextra -Werror. The first keyboard test link lacked the F12 hook. Added a test stub and reran scripts/run-host-tests.sh (work/gpio02-final-tests.log): 35 passed, known test_rc13_drive_id failure, zero unexpected failures. Mock MMIO checks init masks, redundant writes, timing, missed deadlines and one read per sample. All 1024 switch combinations run with two unrelated pin patterns. Keyboard test checks Ctrl, cursor, keypad and F11 events without directional or fire overlay.
- work/build/Emu68-pi4-1.50-mcgurk-gpio02.img (5328928 bytes) matches the unpacked build result. SHA-256 a1de24f12d5aa28a760f56a8bbb88c58dc860416da2d2d0577b6971ceb426608. Pi 400 hardware tests pending. See DEVELOPMENT_PLAN.md for the two-player checklist and future mode selection.

## 2026-12-21 — gpio02 hardware confirmation and preservation

The user confirmed both Atari joysticks worked on Raspberry Pi 400. Local feature-branch commit d9e1dc23655453822adaff73f9f16e3f8b08145c preserves the tested source. Verified work/backups/Emu68-pi4-1.50-mcgurk-gpio02.img against the original SHA-256 a1de24f12d5aa28a760f56a8bbb88c58dc860416da2d2d0577b6971ceb426608 before and after the next build.

## 2026-12-21 — 1.50-mcgurk-gpio03 automatic port 1

- machine/arm/bm_port1.h centralizes Amiga port 1 ownership for BM_GPIO_JOY=2. Zero state means mouse. Any stick 2 direction or Fire wins on its next GPIO sample. Neutral releases controls but leaves ownership with the stick. Only raw X/Y motion or a fresh left, right or middle press while neutral reclaims the mouse. Wheel-only, held and release-only reports do not reclaim it.
- aga_glue.c routes aga_virtual_joy_set(0, ...) and aga_virtual_mouse_update() through a single 32-bit atomic state. Low 16 bits hold JOY0DAT, bits 16–18 hold Fire/left, right and middle, bit 19 selects the stick and bits 20–31 count stick updates modulo 4096. Core 2 stores with release priority. Core 1 uses compare/exchange against its original sample and drops stale reports. There is one producer per device type. No lock or new polling loop. Each guest read is coherent, though separate guest reads may straddle a switch.
- CIA-A PRA bit 6 reflects Fire or left. Right and middle feed POTGOR bits 10 and 8. Every stick update replaces the mouse buttons. Core 1 remembers physical button levels during suppression and requires a fresh press to restore a previously held button. Shared snapshots use the same button sample for CIA and POTGOR. Port 2 still uses JOY1DAT and PRA bit 7. The existing early-startup override is inactive in this Pi 4 build.
- The two low bits of each counter carry direction. Encode them near the prior mouse counts with offsets 0,+1,+2,-1 around a stable multiple of four. Releasing returns to that neutral base (at most two counts per axis from the pre-stick position modulo 256). Resume from the visible counts, discarding hidden motion and scaling residue. Small pointer movement during joystick play is possible because the Amiga shares these counters. Programs should mask joystick direction bits. Wheel-to-key, USB detection, F11 keyboard navigation, Bluetooth and keyboard joystick policies remain unchanged. No separate F11 pointer path was found.
- BMC64 pins, Core 2 nominal 1 kHz deadline and one GPLEV0 load unchanged. Verified the linked ARM instructions for the GPIO read, both calls, atomic store and mouse compare/exchange. Latency was not measured. See the subsequent hardware confirmation below.
- tests/test_pi4_gpio_port1.c covers neutral startup, priority, button edges and suppression, POTGOR, fractional movement, counter alignment/wrap and two pthread writers. scripts/run-host-tests.sh links this test with -pthread. 36 passes, known test_rc13_drive_id failure, no unexpected failures (work/gpio03-tests.log). New test passed five further runs under UBSan.
- Built with source work/env.sh and PI=4 scripts/build-kernel.sh retaining the local Capstone alias. Existing custom.c fallthrough and RWX segment warnings. Verified version string and decompressed binary. work/build/Emu68-pi4-1.50-mcgurk-gpio03.img, 5328928 bytes, SHA-256 81c2819983a227ed327b0bdd540d1c00fc7638f1af11057c9a8cc755adf9ec26.

## 2026-12-21 — gpio03 hardware confirmation and pre-release

- The user confirmed both Atari GPIO sticks worked on a real Raspberry Pi 400 and two-player joystick games played normally. Port 1 switched automatically. The Workbench mouse worked normally after both sticks had been used. No manual port setting was required.
- Alternating between devices is the intended use. Perfect simultaneous active control of the shared port is outside scope. No functional changes or rebuild were made for publication.
- Compared the versioned kernel with the default kernel and decompressed build output, checked the embedded version and matched the pre-test SHA-256 above. See [English release notes](docs/RELEASE-gpio03.md).

## 1.52-mcgurk-gpio04 — local upstream integration

- Preserved feature/gpio-atari-joystick and v1.50-mcgurk-gpio03 at 5e9a72232f548fdf6940cecf690821adce95fb8f. Verified work/backups/Emu68-pi4-1.50-mcgurk-gpio03.img against the gpio03 hash. Added upstream https://github.com/simplemusic-repo/Pi4000.git and fetched tags.
- On feature/gpio-atari-joystick-v152, merge 8288e199a945ac3e1b67bfc4c6133ec9286b298d combines gpio03 and v1.52 (3f71d8b67ee96672d14987183838eea873ef3f26). The later upstream/main Chip RAM speed commit 1703d3f is excluded. The six commits from v1.50 to v1.52 changed 43 files. Two HDMI documentation commits were already present at the common ancestor e3b4ea4.
- v1.51 adds direct SCSI commands for hard disks including PFS3 PDS\\3, RDB and rejected-request logging, Pi 500 WLAN beta, quieter startup, LED and QEMU changes. v1.52 adds CPUSpeed via bmhd.device control unit 256 and the kernel disk service, Amiga tools in update packages and new tests. See [v1.51](releases/v1.51.md) and [v1.52](releases/v1.52.md).
- Only VERSION and generated machine/arm/bm_version.h conflicted. Set VERSION and regenerated the header using scripts/gen-default-cfg.py. start.c merged automatically. The new network service placement extends it to Pi 500 and preserves Pi 4 ordering. The extra disk service work runs on Core 2 so timing under load remains a hardware check. No GPIO, Bluetooth, mouse or keyboard changes were needed. The v1.52 kernel script changed only a comment.
- Clean CMake cache with PI=4 scripts/build-kernel.sh still failed with four Capstone Mapping.c printf references. Applied the previous local Release alias using cmake -S machine/Emu68 -B work/build/cmake-build-pi4 -DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,--defsym,printf=kprintf and reran the script with work/env.sh sourced. Existing custom.c fallthrough and RWX load warnings remain. No workaround committed to build scripts.
- Host suite: 36 passed including all three GPIO tests, one known test_rc13_drive_id failure, zero unexpected failures. CPUSpeed table matched all ten menu speeds. In an isolated v1.52 source copy, the Musashi (313ebf1) CPUSpeed and HD benches passed 11 and 36 checks. The local m68k GCC 14 test build produced a different bmhd.device binary. The kernel contains the exact 113580-byte device supplied by the upstream tag, verified bytewise. The separately tested CPUSpeed binary matched upstream. Kernel-side hd_test cpu passed 9 checks and an exFAT folder walk read a sample file.
- Verified embedded version, decompressed output, xHCI and keyboard symbols, one GPLEV0 load with both setter calls, and atomic mouse update in the ARM ELF. work/build/Emu68-pi4-1.52-mcgurk-gpio04.img, 5328928 bytes, SHA-256 a55391ed03a10ed21211cbfed11afd7db3c1fd8f3040ab2f1ab04025f5fb77a6. No hardware validation yet.

## 2026-12-22 — gpio04 hardware confirmation

The user confirmed that the v1.52-mcgurk-gpio04 build worked on Raspberry Pi 400. Individual peripherals, CPUSpeed and timing under load were not reported separately. The archived kernel matched the pre-test SHA-256 above. No rebuild or functional changes were made for release. See [release notes](docs/RELEASE-gpio04.md).

## 2026-12-23 — 1.56-mcgurk-gpio04 local integration

- Clean feature/gpio-atari-joystick-v152 at ec75abc9b9cc02deb0853d2cc96453611d4cfb9d matched its release tag. The old named and default kernels retain SHA-256 a55391ed03a10ed21211cbfed11afd7db3c1fd8f3040ab2f1ab04025f5fb77a6. No main, CPU-speed branch or old GPIO branch changes.
- Fetched upstream tags. On feature/gpio-atari-joystick-v156 merge 7a539bf296990d35814fd24b0bae5a2352d9020c combines that parent and v1.56 at 8c60991bcbb0db515528a516366900fa4564b82b. Eight commits since v1.52: 1703d3f Chip RAM speed, 775db7e reset memory reuse, 287667f WaitNet, 86177e4 LEDs, 3fde9c1 WLAN and transfer changes, 108fac7 v1.55 release, 1ccda8b NTSC presentation fix, 8c60991 v1.56 release. Only VERSION and bm_version.h conflicted. Set VERSION and ran python3 scripts/gen-default-cfg.py. Reviewed automatic merges in CMake, start.c, aga_glue.c and the host runner.
- No changes to the joystick, port arbitration, keyboard, mouse, Bluetooth or their tests were needed. Verified unchanged Core 2 deadline, one GPLEV0 load and both setter sites. LED service is later in that loop. No timing measurements on hardware. No upstream LED runtime changes.
- Temporary host harness in work/gpio156/ledsim.c used the INI parser, joystick initialization and LED service with fake registers and clock. Empty and stock INI each gave zero LED GPIO reads/writes over 200 rounds. Pins 10/9/11 changed only mask 0xe00. Each of the ten joystick pins was separately accepted as an output in simulation. Pull fields survived, but an output overrides the input role. GPIO 23 in the original commented example is Fire. Updated only guidance and commented examples. Do not assign any joystick pin. A possible future guard would check the enabled driver's pin table before pin_out, log the rejected LED and leave that LED disabled.
- Isolated build from git checkout-index -a --prefix="$PWD/work/gpio156/src/" at the merge commit. Source work/env.sh from the repository root, then cd work/gpio156/src. PI=4 scripts/build-kernel.sh with a clean cache failed at four Capstone Mapping.c printf references on Debian GCC 13.3.0. Ran cmake -S machine/Emu68 -B work/build/cmake-build-pi4 -DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,--defsym,printf=kprintf then PI=4 scripts/build-kernel.sh. The alias is local only. Existing custom.c fallthrough and RWX segment warnings remain. Verified decompression, version and alias addresses. Archived work/build/Emu68-pi4-1.56-mcgurk-gpio04.img, 5345312 bytes, SHA-256 a619ba95091549f7d4c1c7ba4d0b395d95cdccd21ce15a4419825f257fc66f97.
- scripts/run-host-tests.sh on the integration and clean patch trees: each 38 passed including GPIO, led_test and keeppage, one known test_rc13_drive_id failure, no unexpected failures. Separate Musashi benches passed 39 HD and 9 WaitNet checks. The local WaitNet rebuild differed bytewise so the upstream binary was also run directly and passed all 9. Folder walk and kernel-side control tests passed.
- work/gpio156/gpio-v156.patch applied to a temporary index based on v1.56. Only eight production paths, four test paths and four user documentation/example paths included. Exclude AGENTS.md, DEVELOPMENT_LOG.md, DEVELOPMENT_PLAN.md, docs/GPIO_ATARI_JOYSTICK.md, three fork release notes and both version files. No unrelated CPU-speed changes or local linker flags. Hardware confirmation pending before submission.

## 2026-12-23 — Pi 400 confirmation and upstream review

- The tester confirmed that 1.56-mcgurk-gpio04 works on a Raspberry Pi 400. Rechecked the archived kernel against the build checksum above. No individual stress or LED test results were reported.
- Upstream main 2f6fd81c0e0f2fc4631dc42b6f697142ecfe24da adds packaging and documentation changes including LED examples on 10/9/11. The post-tag commits do not change the kernel. Hardware confirmation covers the v1.56 integration only.
- Submission paused. bm_led_pin_ok still accepts all ten joystick pins before pin_out, allowing a passive switch to ground a driven output. BM_GPIO_JOY=2 also bypasses Bluetooth gamepad and keyboard joystick input on the Pi 4/400 build without an adapter. Resolve both before submission and retest any functional changes.
