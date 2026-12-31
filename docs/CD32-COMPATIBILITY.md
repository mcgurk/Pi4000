# CD32 compatibility on physical Raspberry Pi 400

Record the build, media layout, visible result and unverified features separately. A boot alone does not establish CDDA, pad or save compatibility.

| Title | Version | Media | Observation |
| --- | --- | --- | --- |
| International Karate + | 2.02-mcgurk-cd32-04 | CUE + BIN, one data track, 620 sectors of 2048 bytes | Boots and is playable. Lower edge flickers during gameplay. |
| Pinball Fantasies CD32 | 2.02-mcgurk-cd32-05b | CD audio | Pi 400 tester reports working gameplay with CD audio. |
| Brian the Lion | 2.02-mcgurk-cd32-06 | Supplied CUE describes ISO + WAV | Reported working. Standalone ISO also worked before 06. |
| Super Stardust | 2.02-mcgurk-cd32-06 | Supplied CUE describes a mixed-size single BIN | Reported working after the earlier mount failure. |
| Xenon 2 | 2.02-mcgurk-cd32-06 | Unspecified | Reported working. |

The 06 report did not separately specify the selected files, CD audio playback or track timing for these three games.

## IK+ lower-edge flicker (open, deferred)

The Pi 400 tester reports flicker at the bottom of the picture in the CD32 release. Their WHDLoad version runs normally on the same Pi4000. Similar symptoms have been seen in other emulators. The cause and any role of WHDLoad patches are unconfirmed. The tester identifies this title as a direct Amiga 500 conversion. Keep it as a data boot regression case. Use other native mixed-mode releases to assess typical CD32 behaviour. No video or game-specific workaround in 05.

The 04 hardware trace recorded DMA for LBAs 16 through 19 and 161, and 36 PBX interrupt assertions. Gaps prevent a complete reconstruction. No CD read or DMA error was recorded. No user media or private log is included.
