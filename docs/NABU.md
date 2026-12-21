# How to load and play on the Nabu

These games are built to run on the Nabu Personal Computer.  Generally, the latest releases are hosted on the following internet adapters:

* nabu.ca Internet Adapter
    * as standalone games selectable on the main menu under the Games section.
    * within Cloud CP/M on A drive user area 3.
* nabunetwork.com Internet Adapter (Subject to change - the updated version of this internet adapter has not been released yet.)
    * Selectable in the drop down menus as standalone games
    * within Ishkur CP/M on A drive user area 3.

## Manually loading the games into Cloud CP/M

If you decide to compile the games yourself (see [BUILD.md](./BUILD.md); libnabu must be built first), the NABU build compiles each game twice: once as a native NABU program (`000001.nabu`) and once as a CP/M program (`.com`), using libnabu's `nabu_hb` and `nabu_cpm` libraries.  The games built for the NABU are `snake`, `tetris`, `tetrismp`, `chess`, `othello`, `invaders` and `imagui`.

The Makefile in `build/nabu` then copies every `.com` file, with its name upper-cased, into the Internet Adapter Store folder.  You will need to configure the path to your Store folder by creating a `Make.local` file in the root of this project.

Here is how mine looks - I use Windows Sub System For Linux for development, and I am running the Windows version of the internet adapter.

```
cat Make.local 
STOREDIR = "/mnt/c/dev/nabu/Nabu Internet Adapter/Store/"
```

```text
cd build/nabu
make clean
make
...
... compilation output ...
...
cp -fv ./snake/snake.com "/mnt/c/dev/nabu/Nabu Internet Adapter/Store/CPM/C/0/SNAKE.COM"
cp -fv ./tetris/tetris.com "/mnt/c/dev/nabu/Nabu Internet Adapter/Store/CPM/C/0/TETRIS.COM"
...
```

The native `000001.nabu` files are written next to each game's `.com` file in `build/nabu/<game>/`.  A copy of the files for a release is made with `make release`, which needs the commit to be tagged.

Once the files are in the Store folder you should be able to navigate to the drive they were copied to and do a directory listing with `dir`.  To play the games just type `invaders`, `snake` or `tetris`.
