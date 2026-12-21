# Build Instructions

These games can be built for both John Winan's Z80_Retro board (with the VDP Daughter Board) and the Nabu.

In the case of the Nabu, it will produce binaries for both CP/M and Native Nabu (000001.nabu).

## Notes on cross compilation

All targets are built against [libnabu](https://github.com/productiondave/libnabu), a multi-object z88dk library generated from DJ Sures' [NABU-LIB](https://github.com/DJSures/NABU-LIB).  libnabu builds three libraries from the same upstream source:

| Target | Library | Headers |
|---|---|---|
| NABU native (`000001.nabu`) | `libnabu/build/nabu/nabu_hb.lib` | `libnabu/gen/include` |
| NABU CP/M (`.com`) | `libnabu/build/cpm/nabu_cpm.lib` | `libnabu/gen/include` |
| Z80-Retro CP/M (`.com`) | `libnabu/build/retro/nabu_retro.lib` | `libnabu/gen/retro/include` |

The Retro library has the same API as the NABU one, so the game code is shared between both targets.  Where the Retro hardware cannot do something the function is still present and returns a sensible default.  The biggest example is sound: the Z80-Retro has no audio hardware, so the AY calls write to ports 0xB0/0xB1, which do nothing on a stock board.  RetroNET, HCCA and the 80 column text mode are not available on the Retro.  The full list of differences, and why, is in `libnabu/retro/DELTA.md`.

The Retro build defines `TARGET_RETRO` (set in `build/retro/Make.rules`), which game code can use for the few places that need to behave differently.

## Prerequsites

1. Z88DK 2.5 with SDCC
    * Located next to this project as `z88dk-2.5/z88dk`, **OR** override the `Z88DIR` variable in a `Make.local` file saved here.
    * For detailed instructions on how to install Z88DK - see: https://github.com/z88dk/z88dk/wiki/installation
2. NABU-LIB (upstream)
    * Clone DJ Sures' upstream project (https://github.com/DJSures/NABU-LIB.git) into a folder next to libnabu.  libnabu generates its library sources from it, so it is needed to build libnabu, not to build the games.  The game builds do not read it directly.
3. libnabu
    * Clone https://github.com/productiondave/libnabu next to this project and run `make` in it.  It needs Python 3 with PyYAML.  This produces all three libraries and the headers listed above.  Run `make check` and `make smoke` there if you want to confirm the libraries are complete.
    * The location is the `LIBNABU` variable in `Make.default`.  Override it in `Make.local` if your libnabu is somewhere else (the default is `$(HOME)/dev/z80/libnabu`).
4. cpmtools (`mkfs.cpm`, `cpmcp`, `cpmls`) for the Retro disk image.

## Example project layout

```text
development $ tree -L 1
.
├── NABU-LIB        (upstream, read by libnabu)
├── libnabu
├── nabu-games
└── z88dk-2.5
```

If you keep libnabu anywhere other than `~/dev/z80/libnabu`, set `LIBNABU` in `Make.local`:

```make
LIBNABU = /path/to/libnabu
```

## Which games are built where

| Game | NABU | Z80-Retro |
|---|---|---|
| snake | yes | yes |
| tetris | yes | yes |
| invaders | yes | yes |
| tetrismp | yes | yes (single player only, multiplayer needs RetroNET) |
| chess | yes | yes (against the computer only, online play needs RetroNET) |
| othello | yes | yes |
| imagui | yes | no |

## Building

The make files are designed to be run on Linux.  They are tested to run on Ubuntu and Windows Subsystem For Linux (WSL2) and on a Raspberry Pi.

Execute the `make` command from the root of this project or from the build directory.  As you descend into the build directory, executions of Make will produce only the items from where you are and below.

For example, to build everything:

```shell
cd nabu-games
make world
```

This will delete all the binary objects, disk images and other artifacts from within the build directory structure and compile everything from scratch.

All the binary outputs will be in the relevant `build/` subfolders.

### Nabu Build Resources
For you Nabuers. the varous .nabu and .COM files along with a c.dsk for use with the nabu.ca Internet Adapter will be written out to the `build/nabu` folders.  There is a detailed description here: [NABU.md](./NABU.md)

**Rebuild libnabu first** whenever you update libnabu or the upstream NABU-LIB, then rebuild the games with `make world`.  Changing a library does not on its own make `make` rebuild an up to date `.com` file.

### Z80-Retro! Build Resources
You will find a `drive.img` which you can write on to your SD Card in `build/retro/drive.img`.  See: [RETRO.md](./RETRO.md) for details.

At this point you can go ahead and use the makefile rules in `build/retro` to burn to your SD Drive.  Just make sure you have the appropriate overrides configured in `Make.local`.  For more inforamtion checkout John Winan's YouTube video: [https://www.youtube.com/watch?v=H4XypSs2wRA](https://www.youtube.com/watch?v=H4XypSs2wRA)  Again - for more detailed instructions of the Makefile in `build/retro` see: [RETRO.md](./RETRO.md)

## Z80-Retro - Download the Pre-Compiled Binaries

If you don't want to combile the sources but would rather just download the 
pre-compiled binaries, you can do the following steps:

1. Make sure you `Make.local` has the correct overrides for `SD_HOSTNAME` and 
    `SD_DEV`
2. cd into the `bulid/retro` directory.
3. `make g.img`
4. `make g_burn`

This will download the latest binaries published on the nabu-games github releases
extract them, make a g.img disk image and burn it into SLOT 7 of your SD Card.

Of course this all will only work on your retro if you are running the version
of the ROM and Filesystem that supports multiple dives.  Currently the `dev` branch
of https://github.com/Z80-Retro/2063-Z80-cpm
