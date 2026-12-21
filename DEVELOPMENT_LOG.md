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
