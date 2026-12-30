# Native CD32 on Pi4000

Source audit and proposed experiments for [Pi4000 2.02, f62383b](https://github.com/simplemusic-repo/Pi4000/tree/f62383ba9fb8df406ae507d697029e51479159ab). No emulator changes. The existing CD32 pad host test passed with the configuration stubs from scripts/run-host-tests.sh. No ROM, disc, hardware trace or Pi benchmark was used. All milestones below are prospective.

**Recommendation.** Build a console profile and an independently testable Akiko device. First prove reset, execution in both ROMs and memory-mapped I/O with an empty drive. Native boot looks feasible. The largest unknowns are the timing of the drive protocol, visibility of DMA to translated code and 24-bit bus behaviour. A boot screen alone proves very little about these.

## Target and evidence

- [Commodore developer notes, mirrored](https://cd32.amiga32.com/tech/amigacd32developernotes-p1.htm) (indexed extract), [rev 4 schematics, especially U9](https://www.amigawiki.org/dnl/schematics/CD32_R4.pdf), [ESOCOP specifications](https://www.esocop.org/model.php?id=15) and [Motorola CPU manual](https://www.nxp.com/docs/en/reference-manual/M68020UM.pdf) describe the hardware baseline. Like the stock A1200, use AGA, 2 MiB shared Chip RAM and a 68EC020 at about 14.18 MHz PAL or 14.32 MHz NTSC. The CPU has 32-bit registers and a 24-bit external address bus. Model console-specific Akiko, double-speed drive, CD audio, EEPROM and firmware. Remove A1200 assumptions about IDE, floppy, PCMCIA and keyboard. Leave expansions, FMV, Fast RAM, RTG and guest storage boards out of the first profile.
- [WinUAE Akiko](https://github.com/tonioni/WinUAE/blob/905dbea1393deb411c19475c02a23786483bdbfb/akiko.cpp), [memory](https://github.com/tonioni/WinUAE/blob/905dbea1393deb411c19475c02a23786483bdbfb/memory.cpp), [ROM database](https://github.com/tonioni/WinUAE/blob/905dbea1393deb411c19475c02a23786483bdbfb/rommgr.cpp), [bip_cd32](https://github.com/tonioni/WinUAE/blob/905dbea1393deb411c19475c02a23786483bdbfb/cfgfile.cpp) and [Amiberry Akiko](https://github.com/BlitterStudio/amiberry/blob/e78cc762634b718f93f586c0a8ba76e329125bbf/src/akiko.cpp) provide executable hypotheses. Comparison shows shared UAE code, including C2P, DMA and drive state. Agreement is weak independent evidence. Prefer measured hardware behaviour when it differs.
- Intended boot path to trace: reset overlay supplies initial SP and PC from Kickstart, ROM initialisation releases overlay, discovers extended residents and initialises console devices. Let firmware probe the drive, show its idle animation, enter the audio player or recognise a bootable data disc and execute its startup path. Check order with PC and bus traces. [ISOCD authoring notes](https://cd32-allianz.de/entwickler/compilations/) explain the trademark option. Use a known bootable user disc and a plain ISO as a negative control. Do not patch checks, inject a filesystem, redistribute ROMs or require Workbench, WHDLoad or IDEfix.

## Source audit and integration points

Paths below are relative to the pinned tree. ARM files are under machine/arm, CPU files under machine/Emu68/src.

| Area | Evidence and consequence |
|---|---|
| AGA | machine/core/src/custom.c handles FMODE, eight bitplane pointer pairs and INTREQ_write. playfield.c, sprites.c, copper.c, blitter.c and audio.c supply the display and sound paths. aga_glue.c synchronises aga_trap_* with aga_chipset_main and includes the A1200 Chip RAM governor. Reuse these and verify fetch contention, raster waits and Paula timing on console workloads. |
| CPU | bm_cfg.c cpu_speeds maps cpu=020-14 to 2,800,000 approximate instructions/s. M68k_Translator.c emits a THROTTLE check. This controls throughput. It establishes neither EC020 exception semantics nor bus cycles. Check CPU identification, unaligned transfers, unsupported instructions, VBR, cache and FPU probes separately. |
| Pads | frf_cd32pad.h and aga_glue.c implement POTGO selection, serial button reads and fire lines. aarch64/vectors.c forwards CIA-A PRA/DDRA changes to aga_virtual_cd32_cia. Enable both console ports explicitly, test red, blue, green, yellow, rewind, forward and play together with directions. Check port 1 activation and OSD shortcuts. |
| ROM | bm_cfg.c rom_cb accepts 256/512 KiB and 1/2 MiB, handles keyed files and uses kick_resolve for selection. load_rom already assembles an AROS pair. aarch64/start.c takes bm_boot_rom and maps a 1 MiB image first half at E00000 and F00000, second half at F80000. vectors.c frf_vcia_overlay_recalc_locked handles overlay. Size alone cannot select CD32. |
| Media | bm_cd.c bm_cd_boot reads cdimage0 under amiga/iso. probe, parse_cue, load, publish and file_read support ISO, BIN and multi-file CUE with AUDIO, MODE1/2048 or /2352 and MODE2/2048, /2336 or /2352. INDEX 01 and PREGAP do not preserve full index or subchannel history. bm_cd_read strips data to 2048 bytes and stops music. bm_cd_raw rejects data tracks and also stops music. Neither is an Akiko sector provider. |
| Guest interface | tools/bmhd/bmhd.c translates guest requests including HD_SCSICMD through cd_ask. bm_hd.c bm_hd_service dispatches shared BMHD_CD_* requests and polls media. bm_cd_attach publishes to the guest page. This is a separate guest protocol. No Akiko implementation was found in the CPU, ARM or chipset sources. The B80000 additions in vectors.c translate addresses in another memory window. |
| Audio | bm_cdda.h implements read-ahead, playback state and sample consumption. aga_hdmi.c and aga_pwm.c use bm_cdda_begin/next. bm_hd_service returns before bm_cdda_service and bm_cd_poll if its shared page is absent. cdda_publish uses that page. Give console mode an independent service call and state sink even when no bmhd board is created. |

### ROM and address routing

Require explicit machine selection, restart to change profiles and accept separate user ROMs first. WinUAE IDs 18 and 19 identify 3.1 rev 40.60, each 524288 bytes, CRC32 1e62d4a5 (Kickstart) and 87746be2 (extended). Validate after decoding, reject missing or swapped components with diagnostics. Map Kickstart read-only at F80000–FFFFFF and extension at E00000–E7FFFF. Verify the extra F00000 mirror against console probes before enabling it. Later handle combined ID 64 (f5d4f3c8) and physical dump 391640-03 (a4fbc94a) separately. Identify the normalised halves before mapping. Never assume every combined dump matches Pi4000's order.

Check actual page tables after startup, reset and autoconfiguration. Reserve B80000–B8FFFF from RAM and board mappings in console mode. Route faults through the active SYSReadValFromAddr / SYSWriteValToAddr paths in aarch64/vectors.c before generic fallbacks. Test raw AArch64 load/store byte order, signed reads, paired and unaligned operations, and instruction restarts. A fault must consume a register exactly once. First try this without changing the translator.

A fault-only mask misses direct mapped RAM and instruction fetches. Compare 00000400 with AB000400, tagged ROM jumps and tagged MMIO, then transfers across FFFFFF. Preserve upper register bits. Audit guest Fast RAM, host service windows, exception vectors, translator lookup keys and invalidation on writes through aliases. If necessary use a separate guest translation map with repeated low 16 MiB regions where safe, or specialise generated effective addresses and PC lookup at translation time for this profile alone. Never alias privileged host mappings. Flush translations on profile changes and test code loaded by DMA over previously executed RAM.

## Akiko working specification

Derived from WinUAE akiko_bget2, akiko_bput2, access wrappers and command handlers. Hex offsets from B80000, big-endian. UAE maps a 64 KiB bank, mirrors 64 bytes below offset 8000 and returns zero/ignores writes above that threshold. Confirm mirrors on hardware. Start with the primary window.

| Offset | Behaviour to test |
|---|---|
| 00–03 | ID C0 CA CA FE. Check byte, word and long reads. |
| 04 / 08 | Pending sources / enable mask. Bits 31 through 25 are subcode, PIO transmit, PIO receive, RX DMA done, TX DMA done, PBX and overflow. Recompute level 2 PORTS on pending AND enabled, including enable changes. Share with CIA-A without clearing its request. See irq() and WinUAE custom.cpp irq2 path. |
| 10 / 14 | Data and miscellaneous DMA base writes masked by 00FFF000 and 00FFFC00. Reads alias status bytes in UAE. |
| 18 / 1D / 1E / 1F | Read subcode offset, TX cursor, RX cursor and zero respectively. Write 18 to acknowledge subcode, 1D and 1F to set TX and RX limits and clear corresponding done bits. Wrap cursors modulo 256. |
| 20 | PBX word. OR supplied free slots when enabled, acknowledge PBX even on zero write. Clear slot after transfer. |
| 24 / 28 | Flags bits 31..23 cover subcode, TX, RX, CAS, PBX, enable, raw, MSB and NTSC. Rising enable resets sector count and clears overflow. Byte PIO at 28 when corresponding DMA disabled. Verify poorly understood flags separately. |
| 30 / 32 | I²C lines and direction, bit 7 SCL and 6 SDA. Release input lines high and honour device pull-down. |
| 38–3B | C2P port. Eight long writes supply 32 chunky bytes. Read eight plane longs, least significant plane first, first pixel at bit 31. First read triggers conversion, reads reset write position, writes invalidate results. Test partial accesses and wrap with check_read_c2p semantics. |

**DMA ambiguity worth testing first.** The header comment reverses the rings relative to executable code. cdrom transmit fetches from cdtx_address at misc + 200 hex, responses go to cdrx_address at +000, subcode uses +100 (two 128-byte halves). Put distinct sentinels in each and trace the ROM's first INFO. The comment calls for 64 KiB data alignment but the write mask allows 4 KiB. Try both. Follow actual handlers for done bits and lengths too.

**Packets.** High nibble is a tag, low nibble the opcode. Echo the command byte for solicited replies. Sum including trailing checksum equals FF modulo 256. Test fragmented packets, bad checksum, illegal opcodes, delayed replies and asynchronous media events. UAE command_lengths before checksum for 0–7 are 1, 2, 1, 1, 12, 2, 1, 1. In particular test STOP against the differing one-byte comment. Implement 7 INFO (20-byte response before checksum), 0 echo, 1 stop, 2 pause, 3 resume, 5 LED (optional reply), 6 sub-Q (15 bytes) and 4 multi. Common two-byte replies carry status including error bit 7 and playing bit 3. Verify door/no-disc semantics per command. In cdrom_command_multi bytes 1–3 and 4–6 encode BCD start/end MSF, byte 7 bit 7 selects data, byte 8 bit 6 requests double speed. Negative start in the audio path requests TOC. Treat seek delay as a measured parameter.

**Disc model.** Keep immutable track descriptors with file offsets, sector format, control/ADR, INDEX 00/01, gaps and lead-out. Convert absolute MSF to LBA by subtracting 150 frames at 75 frames/s. Keep relative times separate. Generate A0/A1/A2 and track points, compare UAE cdrom_return_toc_entry (three repeats), position Q, CRC and subcode interrupts. Distinguish synthetic Q from captured 96-byte subchannel data. ISO cannot recover missing audio or original subchannels. Defer unusual indices, XA Form 2 and raw subchannel extensions until tested, reject unsupported combinations clearly.

Read original 2352-byte data from BIN or reconstruct Mode 1 sync, BCD header, mode, payload at offset 16, EDC, reserved bytes and ECC for ISO. Compare with a paired raw fixture. Preserve XA subheaders (Form 1 payload at 24). For PBX use highest offered slot first, 16 slots at 4096-byte stride. UAE replaces bytes 0–2 with zero, byte 3 with the transfer counter modulo 32, retains 4–2351 and zeros 146 bytes at C00 hex. Treat the latter as provisional. Validate guest Chip RAM bounds before writes, publish data before status and IRQ, and test starvation and reset mid-transfer.

**NVRAM.** U9 is a 24C08, 1024 bytes. Model START, repeated START, control byte block selection, byte address, ACK/NACK, sequential read, page wrap, STOP and write busy polling. Verify page geometry and busy time against the fitted part. Start erased at FF. Keep a console-wide image across discs and warm reset. Snapshot dirty generations on core 2, use two checksummed save slots with sequence numbers and verify after write. Recover newest valid copy, surface write errors and retry. Never write SD from a line transition.

## Execution and isolation

- Core 0 owns synchronous MMIO on the JIT fault path. Use the existing short chipset lock for common register state with core 3. No allocation, waiting for media or file I/O under it.
- Core 1 retains USB/input. Reuse pad sampling. Core 2 services mount, seek requests, bounded read-ahead, CDDA refill and saves alongside the service loop in aarch64/start.c. Split media operations below both guest interfaces. One drive owner per profile. Tag queued work with media/reset generations and discard stale completions.
- Core 3 advances device deadlines with chipset time and commits ready sectors to Chip RAM before raising interrupts. Budget the copy on Pi 3. Use bounded queues with release/acquire publication. Schedule 75/150 data sectors per second with fractional accumulation across PAL/NTSC lines. Audio stays 44100 stereo frames/s (588 per sector). Report played position from consumption, never from prefetch. Measure seek, response, IRQ and beam timing under SD stalls.
- Default off. Select dispatch and service functions at boot. Allocate buffers only in console mode. Preserve existing config, ROM heuristics, CD0 and JIT output elsewhere. Keep a compile-time exclusion for comparison. Compare identical Pi 3/4 builds and settings over repeated runs against the pinned base, checking generated blocks, free memory, frame-time percentiles, missed deadlines, audio underruns and disk throughput. Reject reproducible regressions beyond baseline variation.

## Independently testable milestones

| Step | Difficulty | Acceptance gate |
|---|---|---|
| 1. Profile and ROMs | Medium | Host tests for sizes, pair order and missing files. On Pi record SP, PC, overlay release and extension fetch. No injected boards. |
| 2. ID and bus | Medium | Tiny 68k diagnostic reads ID at all widths, tests aliases and confirms no response change in ordinary mode. Trace first unsupported ROM access. |
| 3. C2P | Low | Compare all 256 one-hot inputs and random blocks with scalar transpose. First pixel 01 gives plane 0 value 80000000 hex. |
| 4. EEPROM | Medium | Replay bus transactions, page crossing, interrupted saves, corrupt slot and power cycle. |
| 5. Empty drive | High | Fake clock and RAM exercise INFO, masks, simultaneous CIA IRQ, wrap and door changes. Run unmodified firmware to stable idle animation and warm reset. |
| 6. Media and player | High | Fixture TOC and Q then audio-only CUE. Use ROM player to seek, pause, resume, skip and reach lead-out. |
| 7. Data boot | Very high | Compare raw/cooked sectors, PBX ordering and guard bytes. Boot a known good user image to its own code with no HD, floppy or guest add-ons. Repeat after eject. |
| 8. Mixed mode | High | Trace data/audio transitions, two pads and persistent saves across cold boots. Check both audio outputs. |
| 9. Compatibility | Very high | Test PAL/NTSC, tagged pointers, self-modifying code, raster-heavy software, slow media and normal Amiga controls. Change JIT only for demonstrated failures. |

Record emulated timestamp, PC, address, width, value, IRQ state, packet tag, LBA and slot in a bounded trace. Compare first divergence against the same ROM and media in UAE and where possible a real console. Open questions include exact reset defaults, IRQ reassertion, subcode packing, shadow ROM decode, required CPU fidelity and available core 3 time. Keep these separate from confirmed behaviour.

## Reuse and licensing review

Reuse Pi4000's own components under their current terms. Write portable C for packet parsing, C2P, I²C and the drive scheduler with mockable RAM, clock and media interfaces. UAE register logic and test cases are useful behavioural references. UAE memory banks, host threads, semaphores, filesystem, audio callbacks and preferences would need replacement. No external implementation was incorporated.

Read [machine/LICENSE](../machine/LICENSE), [Emu68 LICENSE](../machine/Emu68/LICENSE), [FRF scope](../LICENSE-FRF.md) and [third-party notices](../THIRD_PARTY_NOTICES.md) per file. The chipset states GPL-2.0-only, identified FRF originals GPL-2.0-or-later, Emu68 MPL-2.0. [WinUAE COPYING](https://github.com/tonioni/WinUAE/blob/905dbea1393deb411c19475c02a23786483bdbfb/COPYING) contains GPLv2. Confirm individual grants, contributor provenance and dependencies before any port, including the separately credited optimised converter. Preserve notices and provide corresponding source when required. [Amiberry LICENSE](https://github.com/BlitterStudio/amiberry/blob/e78cc762634b718f93f586c0a8ba76e329125bbf/LICENSE) contains GPLv3. Avoid GPLv3-only changes in a GPLv2-only combination. Check [GNU compatibility guidance](https://www.gnu.org/licenses/gpl-faq.html#AllCompatibility) and [Mozilla MPL FAQ](https://www.mozilla.org/en-US/MPL/2.0/FAQ/) on section 3.3 and secondary-license exclusions. Keep MPL edits in their own files. This is a review checklist, not clearance for importing code.
