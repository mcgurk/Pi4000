# Pi4000 GPIO Atari joystick implementation report

## gpio03 update

The [gpio03 release notes](RELEASE-gpio03.md) cover both connectors, installation and the Pi 400 hardware result. The original single-stick report below describes gpio01. Its port reservations and line references apply to that tag.

In gpio03, core 2 decodes both connectors from one GPLEV0 sample. Connector 1 uses Amiga port 2. Connector 2 shares port 1 with the USB mouse through [bm_port1.h](../machine/arm/bm_port1.h). One atomic word contains JOY0DAT, the visible buttons, ownership and a generation counter. Core 2 publishes stick changes. Core 1 conditionally publishes mouse reports against the previously observed state. Stale reports are discarded. The two low bits of each counter carry joystick direction near the previous mouse position. See [the development log](../DEVELOPMENT_LOG.md) for counter alignment, button suppression and tests.

Relative to 756a6a1 the GPIO driver adds 117 physical lines, the port manager 83 and integration 68 (including four CMake lines). Twelve integration lines were removed. The net increase is 256 lines, counting comments and blank lines and excluding version metadata, tests, scripts and documentation.

## Historical gpio01 report

Version `v1.50-mcgurk-gpio01` • Pi4000 v1.50 fork • Raspberry Pi 4 and 400 (BCM2711)

The first hardware test on a Pi 400 confirmed in-game control with a passive Atari joystick. Bluetooth pairing succeeded, but the paired pad did not control the game. This build reserves Amiga port 2 for GPIO throughout the session. A Pi 4 board has not been tested separately.

## Scope and change size

Relative to `756a6a1`, the driver adds 90 physical lines, integration adds 18 and host tests add 29. These counts include comments and blank lines. The two version files each replace one line. The development documents, this report and release notes are separate from the 108 lines of production code.

| File | Change | Responsibility |
|---|---:|---|
| [bm_gpio_joy.c](../machine/arm/bm_gpio_joy.c#L6-L61) | +61 | GPIO setup, deadlines, change detection and publication |
| [bm_gpio_joy.h](../machine/arm/bm_gpio_joy.h#L8-L28) | +29 | Pin numbers, decoded state and pure decoder |
| [CMakeLists.txt](../machine/Emu68/CMakeLists.txt#L619-L625) | +4 | Compile BM_GPIO_JOY for standalone Pi 4/400 without FRF_USB_HOST |
| [start.c](../machine/Emu68/src/aarch64/start.c#L563-L605) | +9 | Header at 448–450, initialization at 577–579 and service at 581–583 |
| [bm_bt.c](../machine/arm/bm_bt.c#L656-L666) | +5 | Reserve port 2 before Bluetooth publishes input |
| [test_pi4_gpio_joy.c](../tests/test_pi4_gpio_joy.c) | +29 | Independent truth table for all switch states |

The version generator reads VERSION and produces machine/arm/bm_version.h. The emulator's chipset, mouse, keyboard and virtual input implementations remain unchanged.

## Wiring and ownership

Use the first BMC64 joystick layout from db9_gpio_rpi. The numbers in the driver are BCM numbers. Each passive switch closes to common ground (DB9 pin 8). Connect with power off. Use 3.3 V GPIO only and leave the DB9 supply disconnected. Check other hardware and overlays before use.

| Switch | DB9 | BCM | Header pin |
|---|---:|---:|---:|
| Up | 1 | 17 | 11 |
| Down | 2 | 18 | 12 |
| Left | 3 | 27 | 13 |
| Right | 4 | 22 | 15 |
| Fire | 6 | 23 | 16 |

The stock configuration uses other pins for serial (14–15), Bluetooth (30–33), WLAN (34–39), PWM audio (40–41) and SDHOST (48–53). Standalone virtual AGA bypasses the physical PiStorm bus setup and suppresses physical IPL reads. The audit covers the stock configuration only. Pin assignments are fixed in this build.

## MMU and register access

[BCM2711 ARM Peripherals, chapter 5](https://datasheets.raspberrypi.com/bcm2711/bcm2711-peripherals.pdf) specifies the GPIO offsets. GPIO bus address 0x7e200000 normally corresponds to physical 0xfe200000 on Pi 4. Emu68 maps /soc first at 0xf2000000 with device attributes. See [map_peripheral_ranges](../machine/Emu68/src/raspi/start_rpi64.c#L1519-L1574) and [mapping order](../machine/Emu68/src/raspi/start_rpi64.c#L1690-L1698). The GPIO virtual base is 0xf2200000, consistent with bm_bt.c.

| Register | Offset | Operation |
|---|---|---|
| GPFSEL1 / GPFSEL2 | 0x04 / 0x08 | Set the five three-bit function fields to 000 (input) |
| GPIO_PUP_PDN_CNTRL_REG1 | 0xe8 | Set each two-bit pull field to 01 (pull-up) |
| GPLEV0 | 0x34 | Read all five pins in one 32-bit sample |

At startup configure() reads three registers, preserves unrelated fields and writes only changed values, with a dsb sy barrier after each write. These read-modify-write sequences assume no concurrent reconfiguration of the same registers. [support.h](../machine/Emu68/include/support.h#L72-L94) supplies rd32le and wr32le for the big-endian kernel. The tested ELF contains one GPIO load from 0xf2200034 and a byte reversal per due sample. Polling performs no GPIO writes.

## Scheduling, cost and latency

Core 2 calls bm_gpio_joy_init() once inside secondary_boot(), then bm_gpio_joy_service() at the head of the existing display, audio, disk and network service loop. Core 1 continues to run VL805 xHCI. The driver adds no interrupt handler, allocation, spin loop or private lock. The loop retains [aga_nap()](../machine/arm/aga_glue.h#L247-L266).

The interval in timer ticks is floor(CNTFRQ_EL0 / 1000). Each call compares CNTVCT_EL0 against a deadline. An early call returns immediately. A due call advances the previous deadline by one period. If that deadline has also elapsed, the next one is set one period after the current time. Missed samples are dropped. Long storage or network work may delay polling. There is no hard 1 ms guarantee.

At exactly 1 kHz, uniformly phased switch edges wait an average of 0.5 ms and up to one period for sampling. This excludes scheduling delays, game reads, rendering and display latency. No debounce is implemented. A short pulse between samples can be missed.

The existing Release ELF contains 11 instructions on the early return path and 40 for an unchanged due sample, excluding the caller. A state change also calls aga_virtual_joy_set(). Instruction counts do not measure elapsed cycles. For illustration, 50,000–150,000 checks/s at 20–60 cycles plus 1,000 samples/s at 100–500 extra cycles would cost about 0.06–0.53% of one 1.8 GHz core. All rates and cycle costs in this example are assumptions. Sleep settings and MMIO latency matter. No CPU utilization, jitter, audio underrun or frame timing measurements have been taken.

## Amiga encoding and concurrency

bm_gpio_decode() inverts GPLEV0 and extracts the five active-low signals. The inverse mapping matches [joy1_with_keys()](../machine/arm/aga_glue.c#L218-L225). JOY1DAT bits 9, 8, 1 and 0 respectively contain L, L XOR U, R and R XOR D. Fire is separate.

| Position | Left | Center | Right |
|---|---|---|---|
| Up | 0x0200 | 0x0100 | 0x0103 |
| Center | 0x0300 | 0x0000 | 0x0003 |
| Down | 0x0301 | 0x0001 | 0x0002 |

Core 2 owns period, deadline and last. An initial fire sentinel of -1 forces the first sample through, including neutral. Later samples publish only changes via [aga_virtual_joy_set(1, joydat, fire)](../machine/arm/aga_glue.c#L268-L280). Direction uses a release store and an [acquire read](../machine/arm/aga_glue.c#L360-L363). Atomic OR/AND updates bit 1 of the shared fire byte while preserving port 1. A press clears CIA-A PRA bit 7 via [frf_virtual_ciaa_buttons_value()](../machine/arm/aga_glue.c#L252-L267) and [vectors.c](../machine/Emu68/src/aarch64/vectors.c#L1003).

Direction and fire are separate updates. A reader can see different sample generations. The existing CIA helper uses volatile reads of the fire byte alongside atomic writes. Review that consistency before upstream submission. A reset that clears shared state while a switch stays held could require explicit republication. The keyboard joystick overlay still combines with the GPIO direction and fire state.

## Controller arbitration and Bluetooth finding

pad_out() returns before publishing direction, autofire or menu buttons for index 1. This also avoids the [menu clear path](../machine/arm/aga_glue.c#L298-L305). The reservation applies even when the DB9 is unplugged. A released passive stick and an empty connector present identical levels. Bluetooth pairing is independent of this guard. The guard explains missing input if the paired controller targeted port 2. Its actual port was not recorded. Compare the same game and controller on the baseline before attributing the result to an earlier fault.

Bluetooth index 0 remains possible but shares port 1 with [mouse updates](../machine/arm/aga_glue.c#L311-L332). Simultaneous gamepad support is outside scope. [build-kernel.sh](../scripts/build-kernel.sh#L62-L65) disables generic USB host and TinyUSB for Pi 4. [bm_xhci.c](../machine/arm/bm_xhci.c#L801-L822) handles keyboard and mouse. The tested ELF's two joystick setter call sites pass 0 from Bluetooth and 1 from GPIO.

## Build and verification

Follow [BUILDING.md](BUILDING.md) for tool prerequisites. The tested host used Debian 13.8 x86_64, cross GCC/G++ 13.3, binutils 2.44, CMake 3.31.6, Make 4.4.1, Python 3.13.5 and dtc 1.7.2. Both aarch64-linux-gnu-gcc and the versioned gcc-13 and g++-13 commands must resolve. Local work/env.sh only sets search paths for locally extracted tools and is excluded from Git. With system tools on PATH it is unnecessary.

From the repository root run the stock build first.

```sh
PI=4 scripts/build-kernel.sh
```

On this Debian host Capstone Mapping.c referenced printf in four diagnostics during the bare-metal Release link. Only for that failure, after the first configuration, the tested local workaround was

```sh
cmake -S machine/Emu68 -B work/build/cmake-build-pi4 -DCMAKE_EXE_LINKER_FLAGS_RELEASE=-Wl,--defsym,printf=kprintf
PI=4 scripts/build-kernel.sh
```

The alias persists in this build cache and relies on callers ignoring the return value. It is separate from the driver. Review any new callers and use a clean cache for stock comparisons. The build produced work/build/Emu68-pi4.img. See [development log](../DEVELOPMENT_LOG.md) for warnings and the [release notes](RELEASE-gpio01.md) for the archived binary hash. Rebuilds may differ.

Run `scripts/run-host-tests.sh` with its host dependencies. The recorded result was 34 passes, the known test_rc13_drive_id failure and no unexpected failures. The new decoder test checks 32 switch combinations twice with unrelated pins all high or all low, for 128 assertions. It covers opposite directions as well as diagonals and fire. It does not exercise MMIO, timer scheduling or port arbitration.

## Remaining work

1. Make GPIO opt-in and preserve original pin and Bluetooth behavior when disabled. Centralize port ownership and define reset and snapshot behavior.
2. Test masked register updates, missed deadlines, change suppression and Bluetooth routing. Check Pi 3 and Pi 500 builds and the standard upstream toolchain.
3. On hardware check unplugged neutral, every direction and diagonal, fire while moving, keyboard and mouse, switch bounce and sustained audio/video during disk and network load. Record poll interval percentiles, missed deadlines and CPU cost with lightweight counters.
4. A second joystick could reuse one GPLEV0 sample if all ten pins are below 32. Parameterize the decoder and cache per-port state. Verify wiring first and arbitrate port 1 with the mouse. No second layout is assumed here.
