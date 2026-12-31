# Pi4000 2.02-mcgurk-cd32-01

Experimental stages 1–3 of [CD32 research](CD32-RESEARCH.md). Baseline f62383ba9fb8df406ae507d697029e51479159ab, kernel source b25c8cd2bf91ea11701437bdd4185239819977e4. No external emulator code or firmware imported.

## Pi 4 / 400 setup

Start with a working, already initialised Pi4000 2.02 card. Back it up. Replace only PI4000-BOOT/kernel-pi4.img with the prototype for the first ordinary Amiga smoke test. Keep initramfs, config.txt, firmware and other kernels. Check the original boot, F11, video, audio, input and drives. Power down from the menu.

Place the following raw user dumps on the PI4000 data volume. These are deliberately below the ordinary ROM scanner. Both must be exactly 524288 bytes in normal big-endian order.

| Path | CRC32 | Guest mapping |
|---|---|---|
| amiga/rom/cd32/kick.rom | 1E62D4A5 | F80000–FFFFFF, also 000000–07FFFF at reset |
| amiga/rom/cd32/ext.rom | 87746BE2 | E00000–E7FFFF |

Merge these keys into amiga/dat/bm-amiga.ini, avoiding duplicates.

~~~ini
machine=cd32
cd32_video=pal
cd32_trace=on
log=on
~~~

PAL is the default. Set cd32_video=ntsc for NTSC. The existing display synchronisation can update config.txt and reboot once. No selector in the OSD. Save-and-restart is blocked in console mode to protect the ordinary .uae. Missing, reversed, wrong-sized or incorrect ROMs fall back to ordinary Amiga boot. A combined image is unsupported. Remove machine=cd32 and restore the old logging settings to return to the ordinary machine. Restore the backed-up kernel and configuration for complete rollback.

## Implementation and limits

- bm_cfg.c loads the two files directly, validates CRCs and the even Kickstart PC range, and requests AGA, 2048 KiB Chip RAM, shared bus timing, the existing 020-14 limiter and CD32 pad mode. The initial SP is logged verbatim as ROM reset words may double as executable instructions. The built-in CPU remains Emu68. Input uses existing Pi4000 pad selection including the mouse/first-port handoff.
- aarch64/start.c uses the existing 1 MiB loader in extension-first order, omits the F00000 mirror for CD32 and retains the CIA overlay path. The console skips floppy and bmhd boot, selects zero drives, disables IDE and Zorro enumeration and bypasses Pi-specific display control ports. Z2 and Z3 sizes are zero. frf_z2ram.c reuses the established removal of guest identity mappings above 16 MiB to avoid Kickstart finding motherboard Fast RAM. Private kernel, chipset, USB, framebuffer and JIT allocations are retained. The generic board chain can be reset internally but guest autoconfiguration remains disabled.
- The 64 KiB B80000 bank is left unmapped for the existing AArch64 data fault decoder. vectors.c routes it under the chipset trap guard. cd32_akiko.h implements the ID and a scalar transpose. Lower 32 KiB mirrors at 64 bytes. Unknown reads return zero and writes have no effect. Transfer widths are 1, 2 and 4 bytes within one register. Partial C2P lane semantics are provisional. Warm guest reset clears the converter.
- No drive controller, DMA, disc boot, CDDA commands or EEPROM. A black screen or firmware polling loop is possible. No changes to the JIT generator or general address mask. The host bus test shows that all 255 nonzero high-byte tags miss direct Akiko dispatch. For example ABB80038 and 00B80038 differ here. The generic unmapped Z3 read path returns a pattern above 16 MiB. Whether firmware relies on such aliases is unknown. If a trace proves it, first test console-only routing for faulting tagged accesses. Direct RAM and code aliases would still need separate translation and invalidation tests. Never apply a global mask to host mappings.

## Diagnostics

cd32_trace=on requests the normal log even without an existing file. Archive any old amiga/sys/log.txt before testing. Allow 30–60 seconds even without video. Core 2 services the log independently of bmhd. The first file write is normally around seven seconds after service starts. A stop before core 2 or the filesystem is running may leave no log. Use F11 power-off if available. Preserve the file before the next boot. Record standard, elapsed time, last visible image, controller and whether F11 and warm reset work. Check logs for private data before sharing.

Look for CD32 followed by file names and CRCs, mapped CRCs, overlay SP/PC, MMU phys (FFFFFFFF means no direct translation), overlay value zero and ext translation. The latter records up to sixteen newly translated extension blocks via aga_diag_jit_new, without trapping direct data reads. MMU samples compare low and tagged addresses before execution. They do not execute guest bus cycles. R/W include saved guest PC, address, byte width and value in hex. A question mark denotes an unsupported port. The saved PC can be a translated block position. Tagged Akiko faults and unhandled core 0 exceptions include ESR. This is not a full 68k exception tracer.

cd32.c keeps 128 initial records plus 64 rolling records. Capture never waits for the reader, and can drop events during a snapshot. Core 2 formats up to 120 non-empty batches into the existing size-limited log. No trap performs SD I/O. Compare the ROM CRCs before and after mapping, then seek the first unsupported access or repeating poll. Disable cd32_trace and restore log settings after testing.

## Build and verification

On this host both Pi 4 Release builds used AArch64 GCC 13 and the same linker alias to resolve bundled Capstone diagnostic calls to the existing kernel printer. The original source otherwise failed to link with an undefined printf. The reference worktree stayed clean.

~~~sh
LDFLAGS="-Wl,--defsym,printf=kprintf" PI=4 bash scripts/build-kernel.sh
bash scripts/run-host-tests.sh
~~~

| Kernel | SHA-256 |
|---|---|
| 2.02 | e84209586826c2148f1bd9a5dc6957cd2941ee65374c4d2cf27aa59afa7f7bd9 |
| 2.02-mcgurk-cd32-01 | da2194cb846da0589c01f7e177863662e7e2035e228657ab69b37e3b24d50835 |

The five test_cd32_* host tests cover ID widths, mirrors, unsupported registers, reset, all 256 one-hot and 1024 deterministic pseudo-random C2P blocks, 32-bit bank decoding, actual disk drive probes, the startup mapping calls with mock memory and the configuration loader with a mock FAT volume. Synthetic data uses a test-only validator for the successful path. Production validation is checked independently. The profile test exercises trace overflow and fallback. Physical ROMs and a Pi were unavailable. Real reset, extension execution, fault PC accuracy, absence of all expansions, PAL/NTSC timing, ordinary Amiga boot and performance still need hardware confirmation.

Final host suite result: 101 passed, one known failure, zero unexpected failures. test_rc13_drive_id still assumes two connected drives where 2.02 defaults to four. test_cd32_drives independently checks all four ordinary drives and zero console drives. The five CD32 tests also passed with AddressSanitizer and UndefinedBehaviorSanitizer. On this host the initial baseline and prototype runs shared five environment-related failures. The final run used a disk-backed TMPDIR for the large disk images, ASAN_OPTIONS=detect_leaks=0 because LeakSanitizer cannot operate under the sandbox tracer, and GCC 14 with -Wno-error=implicit-function-declaration only for test_many_drives.c (upstream missing bm_hd_status prototype). The optional QEMU-m68k half of hdkeep and Python Bumble integration were unavailable. Both kernel builds emitted the existing custom.c fallthrough, aga_hvs.c string operation and linker RWX warnings.

## Physical follow-up (tag 2.02-mcgurk-cd32-01)

The tester confirmed the original animation with picture and sound and a working F11 menu on Raspberry Pi 400. The supplied PAL trace identifies 2.02-mcgurk-cd32-01, both expected CRCs before and after mapping, overlay PC 00F800D2, ID word CAFE, and a 55550000 C2P pattern yielding alternating CCCCCCCC and zero. The extension touched I²C at B80030. Drive setup selected data base 00010000, ring base 001FE400, flags 79000000 and TX limits 03 then 05. Repeated interrupt reads at E59450 coexist with a running animation. The old trace has a gap and no ring contents, so it cannot identify packet bytes or prove a hang. Do not infer disc playback from the animation audio. The private log is excluded. The original delivery archive retains the kernel and example settings. The actual SD card configuration was not supplied.
