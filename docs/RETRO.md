# How to load and play on the Z80-Retro SBC

## Hardware you need

* A Z80-Retro SBC running CP/M (from the Z80-Retro [2063-Z80-cpm](https://github.com/Z80-Retro/2063-Z80-cpm) project).
* The TMS9118A video daughter board, **revision 2**.  The games wait for the video frame by polling the VDP interrupt line, which the rev 2 board exposes on joystick port 0 (bit 1).  On a rev 1 board that wait never returns.
* A joystick on port 0 or 1 (I/O ports 0xA8 / 0xA9), or a serial terminal for keyboard input.  There is no sound: the Retro has no sound chip, so sound calls do nothing.

Only `snake`, `tetris`, `invaders`, `tetrismp`, `chess` and `othello` are built for the Z80-Retro.  `tetrismp` and `chess` are single player only: selecting 2UP (online) shows "MULTIPLAYER NOT SUPPORTED".

## How it is built

The games are compiled against the `retro` target of [libnabu](https://github.com/productiondave/libnabu) (`nabu_retro.lib`), which is NABU-LIB regenerated for the Retro.  It replaces the older standalone z80retro-lib.  Differences from the NABU build are:

* the VDP is on ports 0x80 / 0x81 instead of 0xA0 / 0xA1
* joysticks are read from ports 0xA8 / 0xA9
* there are no interrupts, so the frame sync is a poll of the VDP interrupt line
* VRAM writes are slowed down for the faster 10 MHz CPU, except for `vdp_refreshViewPort()`, which is deliberately as fast as possible so it fits inside the blanking window and holds 60 frames per second
* no RetroNET, no `vdp_initTextMode80`

See [BUILD.md](./BUILD.md) to configure your build environment, and `libnabu/retro/DELTA.md` for the full list.

When you run `make world`, binaries for both the Nabu and the Z80-Retro will be made.  You will find the Retro ones in the `build/retro` directory: `snake/SNAKE.COM`, `tetris/TETRIS.COM`, `invaders/INVADERS.COM`, `tetrismp/TETRISMP.COM`, `chess/CHESS.COM`, `othello/OTHELLO.COM` and the `drive.img` disk image containing them.

If the games show garbled patterns or text on your board, the VRAM write spacing is the first thing to adjust.  It is set by `vram_pad` in libnabu's `manifest.yaml` (see `libnabu/AGENT.md`, "Z80-Retro target"); rebuild libnabu and then the games after changing it.

## Loading the games onto the Z80 Retro

There are actually a couple of different ways to do this.  

### Burn to SD Card

The recommended way is to copy the `drive.img` file into one of the "slots" on your SD card.  For details on how this works, see the documentation here: [https://github.com/Z80-Retro/example-filesystem/tree/main](https://github.com/Z80-Retro/example-filesystem/tree/main)

Something like this will put the drive image on to slot 1 of the SD Card.  This will appear inside CP/M as drive B:.  To use another slot, change `seek=01x16384` (the first number is the slot).  `DISK_SLOT` in `Make.default` sets the slot used by `make burn`.

This assumes you have compiled the Retro CP/M project to support multiple drives.  At the time of writing this document, this support is only available in one of the development branches.  JW has made a video on how this works.

```
cd build/retro
sudo dd if=drive.img of=<DEVICE NAME OF YOUR SD CARD PARTITION> bs=512 seek=01x16384 conv=fsync
```

### Using XMODEM

If you have the XMODEM utility installed, you can use it to transfer the files directly.

```
a> xr snake.com
```
Then use Minicom or Terraterm or whatever you would use to send a file using Xmodem.

You can find XMODEM here: [https://github.com/Z80-Retro/xmodem80](https://github.com/Z80-Retro/xmodem80) and it's also linked to on the home page of the Z80-Retro org in GitHub [https://github.com/Z80-Retro](https://github.com/Z80-Retro)
