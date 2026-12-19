# The CD-ROM drive (CD0)

Since v1.42 Pi4000's Amiga has a CD-ROM drive, as an A4000 with a CD drive on
its SCSI bus would. The disc is an image file on the SD card; you change it
in the F11 menu at any time, as on a real drive.

## Discs

Put the images into **`amiga/iso`** on the card (drive PI4000, network share
or file page), also one folder deeper:

| File | What it is |
|---|---|
| `.iso` | 2048-byte sectors (the usual CD image) |
| `.cue` + `.bin` | a cue sheet with its `.bin` file(s): data and audio tracks, one or several files (Redump style). Keep them in one folder |
| `.bin` alone | 2352-byte raw sectors (MODE1 or MODE2/XA) or 2048-byte sectors |

**F11 → Drives → CD0**, Enter: a list of the images, Enter puts one in,
"Empty" takes the disc out. A `.bin` that has its own `.cue` next to it is only
listed as the `.cue`. The choice is kept in the `.uae` (`cdimage0=`, as in
WinUAE), so the disc is still in after a restart.

Audio tracks are listed in the disc's table of contents but are not played
(no CD audio yet).

## On the Amiga

The drive is **unit 4 of `bmhd.device`** (DH0–DH3 are units 0–3). The Amiga
needs a CD file system and a mount entry for it, as for any CD drive. Pi4000
does not write onto your Amiga disks, so this is done once by you.

### AmigaOS 3.9 (and 3.5)

Its CD file system is already there (`L:CDFileSystem`), and so is the mount
entry `CD0` in `SYS:Storage/DOSDrivers`, made for `scsi.device` unit 2.

1. Copy `SYS:Storage/DOSDrivers/CD0` and `CD0.info` to `DEVS:DOSDrivers`.
2. Edit `DEVS:DOSDrivers/CD0` (e.g. `ed DEVS:DOSDrivers/CD0`) and change two
   lines:
   ```
   Device = bmhd.device
   Unit   = 4
   ```
   (If the icon has `DEVICE` / `UNIT` tool types, change those the same way.)
3. Restart. `CD0:` appears on the Workbench once a disc is in.

### AmigaOS 3.1 / 3.0

3.1 has no CD file system of its own. Free ones from Aminet:

- **ODFileSystem** (Aminet `disk/cdrom/ODFileSystem`), current: ISO 9660,
  Rock Ridge, Joliet and more, Kickstart 2.04 and up
- **AmiCDFS** (Aminet `disk/cdrom`), the classic one

1. Get the file system onto the Amiga, e.g. put it into a folder under
   `amiga/hdd` (network share or file page) – the Amiga sees that folder as a
   hard disk.
2. Copy it to `L:`. For ODFileSystem the archive also has
   `ODFileSystem020` for 68020 and up (fits Pi4000's 68040): copy that one as
   `L:ODFileSystem`, so the name matches the mount entry below.
3. Make the mount entry `DEVS:DOSDrivers/CD0` (e.g. `ed DEVS:DOSDrivers/CD0`)
   with the text below (for AmiCDFS: its own name in `FileSystem`).
4. Give it an icon, so it is mounted at every start: copy any icon of that
   drawer, e.g. `copy DEVS:DOSDrivers/PIPE.info DEVS:DOSDrivers/CD0.info`.
5. Restart, or type `Mount CD0:` in a Shell. With a disc in (F11 → Drives →
   CD0), `CD0:` appears on the Workbench.

The mount entry:

```
FileSystem     = L:ODFileSystem
Device         = bmhd.device
Unit           = 4
Flags          = 0
Surfaces       = 1
BlocksPerTrack = 1
SectorSize     = 2048
Reserved       = 0
LowCyl         = 0
HighCyl        = 0
Buffers        = 32
BufMemType     = 1
StackSize      = 4096
Priority       = 5
GlobVec        = -1
Mask           = 0x7FFFFFFE
MaxTransfer    = 0x100000
Activate       = 1
```

## What the drive does

- SCSI commands (`HD_SCSICMD`): INQUIRY (a removable CD-ROM drive "PI4000
  CD-ROM"), TEST UNIT READY, REQUEST SENSE, READ CAPACITY, READ (6), (10),
  (12), READ CD (user data), READ TOC (tracks, MSF, sessions), READ
  SUB-CHANNEL, MODE SENSE / SELECT, START STOP, PREVENT ALLOW. A disc
  change is reported once as UNIT ATTENTION, as a real drive does; an empty
  drive answers NOT READY / MEDIUM NOT PRESENT.
- Trackdisk commands: `CMD_READ`, `TD_READ64`, `NSCMD_TD_READ64` at any byte
  offset, `TD_CHANGENUM`, `TD_CHANGESTATE`, `TD_PROTSTATUS` (always
  write-protected), `TD_GETGEOMETRY` (2048-byte sectors, CD-ROM, removable),
  `TD_ADDCHANGEINT` / `TD_REMCHANGEINT` (the file system hears of a disc
  change at once).
- Not there: playing audio tracks, writing, CD32/CDTV (`cd.device`).

While a disc is in, its files cannot be deleted or overwritten over the
network (as with mounted hard disks and inserted floppies).
