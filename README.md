# Collection of games written for the Nabu

## Published on DJ Sures Cloud CP/M

* Snake
* Tetris
* Tetris Multiplayer (multiplayer is NABU only)
* Invaders

## Snake

Control the snake to get it to eat the apples.  Each time you eat an apple, you
grow.  Every 5 apples you eat, the game speeds up.

Do not crash into your own tail or the walls.  The goal is to stay alive as long
as possible.  You get 1 point for each apple you eat.

## Tetris

Fairly typical tetris clone.  Every 10 lines completed advances your level.  The
game speeds up every time you level up.  If you clear 4 lines at once, you earn
10 bonus points.

Controls:

z rotate counter clockwise
x rotate clockwise
, move left
. move right
SPACE drop

Or use the Joystick

Note: Fast drop only.  Once you drop, you can't change the location or rotation
of the piece.

## Tetris Multiplayer (multiplayer is NABU only)

An upgrade to the existing version with correct Tetris Guideline SRS system and
multiplayer support for the NABU.

Controls:

z rotate counter clockwise
x rotate clockwise
, move left
. move right
SPACE drop

Or use the Joystick

Note: Fast drop only.  Once you drop, you can't change the location or rotation
of the piece.

## Invaders

A standard Space Invaders Clone.  You have 3 lives, and gain one extra life when
you pass 1500 points.

Points are scored for shooting down the invaders which are marching across the
screen.  When they reach the edge of the screen the drop down one line.
When the invaders reach the ground the game is over.

A UFO will appear occasionally which grants more points if you are able to shoot
it down.

Use the joystick to play.  LEFT AND RIGHT AND FIRE TO SHOOT.  That's it.

## libnabu

The NABU builds of the games in this repo depend on libnabu, which is used to
compile them: [https://github.com/productiondave/libnabu](https://github.com/productiondave/libnabu)

libnabu is derived from NABU-LIB developed by DJSures
([https://github.com/DJSures/NABU-LIB](https://github.com/DJSures/NABU-LIB)).

## Z80-Retro build

The Z80_Retro builds are compiled against the `retro` target of [libnabu](https://github.com/productiondave/libnabu) (`nabu_retro.lib`), which is NABU-LIB regenerated for the Retro: VDP on ports 0x80/0x81, joystick on 0xA8/0xA9, polled VDP frame sync, no AY chip and no RetroNET.
It replaces the older standalone port, [z80retro-lib](https://github.com/linuxplayground/z80retro-lib), which is no longer used here.
For more information on the Z80_Retro board see: [https://github.com/Z80-Retro](https://github.com/Z80-Retro)

## Development Guides

More inforamtion on how to set up your development environment and how to build and load the games into the NABU and Z80 Retro platforms can be found in the [docs](docs) folder.

* [docs/BUILD.md](./docs/BUILD.md) - General setup and build guide
* [docs/NABU.md](./docs/NABU.md) - How to load the games into the NABU platform
* [docs/RETRO.md](./docs/RETRO.md) - How to load the games into the Z80-Retro platform.
