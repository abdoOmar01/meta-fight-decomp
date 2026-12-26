# MetaFight Decompilation

An unofficial decompilation of the NES game *Chou-Wakusei Senki MetaFight*, with the English translation, that runs as
a native Windows program: true widescreen, a steady 60 frames per second, no flicker. (The game was changed for other
countries and sold there as *Blaster Master*. This is the original, with its own story.)

| | |
|---|---|
| ![The tank between hills in front of mountains](docs/screenshots/forest.png) | ![On foot between hedges, shooting at robots](docs/screenshots/garden.png) |
| ![An ice cave with frozen platforms](docs/screenshots/ice.png) | ![On foot among blocks of ice](docs/screenshots/snow.png) |
| ![The tank dives through a flooded cave](docs/screenshots/water.png) | ![The tank between red pipes](docs/screenshots/pipes.png) |
| ![A green cave with a barrel-shaped door](docs/screenshots/cave.png) | ![A fight with a giant monster in its arena](docs/screenshots/boss.png) |

**You need your own copy of the ROM.** There is no ROM and no game data in this repository, and the game cannot be
built without it. A finished exe contains data from your ROM, so please don't share it.

> **State of the project:** the game is playable, and all of its code is C that people can read (`src/`). Maps, graphics
> and music still come straight from the ROM. See [What comes next](#what-comes-next).

## What is different from the NES

- **Widescreen without black bars or stretching.** Rooms, enemies and objects continue to both sides, in whatever
  shape the window has, up to 8:3. Only the boss fights stay as wide as they were: their arena is one old screen.
- **Scenery beside the rooms.** Where a wall ends the room, the landscape goes on as decoration, put together from the
  way the area's own blocks fit each other. The title and the story continue in the same way.
- **Enemies come from the edge of the wide picture**, on all four sides, and not out of nowhere in the middle of it.
  One that went away comes back only when the place where it begins is out of sight.
- **No flicker.** The limits of 64 sprites, and 8 per line, are gone. Blinking that the game does on purpose stays.
- **No slowdown** when much is going on.
- **No wrong columns.** In some rooms the original leaves stray blocks behind when the picture moves.
- Full screen, keyboard and gamepad settings, and a quick save. The game itself cannot save.

With `aspect = original` and `smooth = no` in `meta-fight.ini` you get the picture and timing of the NES.

## Building

You need [MSYS2](https://www.msys2.org/) with these packages, in its UCRT64 shell:

```sh
pacman -S mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,SDL2,python,python-yaml}
```

Put the ROM into this folder, under any name that ends in `.nes`. Only this version works, because every address in
the code belongs to it:

| | |
|---|---|
| Version | *Chou-Wakusei Senki - MetaFight*, with the English translation v1.0 applied |
| Size | 262,160 bytes (mapper 1, 128 KB PRG, 128 KB CHR) |
| SHA-1 | `ac014704a5f580af5202471ce4b613817254bcd7` |

```sh
cmake -B build/release -G Ninja
cmake --build build/release
```

The game is `build/release/meta-fight.exe`. It is a single file that needs nothing else.

## Playing

| | Keyboard | Gamepad |
|---|---|---|
| Move | Arrow keys | D-pad, left stick |
| A | X | A |
| B | Z | B, X |
| Start | Enter | Start |
| Select | Right Shift, Backspace | Back |
| Full screen | F11, Alt+Enter | |
| Quick save, load | F5, F7 | |
| Quit | Esc | |

The first start writes `meta-fight.ini` next to the exe, with all settings explained: keys, picture shape, volume.

## How it works

1. `tools/recomp.py` translates the 6502 machine code in the ROM into C (`gen/`, never committed). It follows the code
   from known places, and `tests/coverage.txt` lists what only turned up while the game was running.
2. `runtime/` is the machine around it: processor state, picture, sound, input, quick save. Code that was never
   translated still runs, in a small interpreter.
3. `runtime/wide.c` draws the wide picture. It does not stretch or guess from the finished picture: it reads the map
   from the ROM and collects every sprite before the game throws away what does not fit.
4. `src/` is the game in readable C. Each function names the address of its original, which is still in the exe:
   `--original` plays the old code, and `--verify` runs both at every call and compares what they did.
5. `tools/scenery.py` makes the scenery behind the walls while building, and `runtime/grow.c` does it for the title
   and the story while playing.

`config/meta-fight.yaml` holds names, entry points and the places where the wide picture steps into the game's code.

## How it is checked

- `meta-fight.exe --original --exact` plays exactly like the NES version, and `--interp` runs it in the interpreter
  instead. Both must give the same memory, timing and pictures.
- `tools/explore.py` plays all 571 screens of the 16 areas with random buttons: with `--diff` it makes that comparison,
  with `--wide 426` it looks for crashes, late frames, and differences between the middle of the wide picture and the
  original one.

The console version, and a save state that the tools start from:

```sh
cmake -B build/cmake -G Ninja -DWIN32_GUI=OFF
cmake --build build/cmake
mkdir -p build/play
build/cmake/meta-fight.exe --headless --replay tests/replays/stage.txt --frames 1204 --save-at 1200 build/play/stage.state

python tools/explore.py --diff --frames 500        # recompiled code against the interpreter
python tools/explore.py --wide 426 --frames 600    # the wide picture, on every screen
python tools/flicker.py                            # does anything vanish for a moment?
python tools/appear.py                             # does an enemy appear suddenly inside the picture?
python tools/regress.py --diff                     # 55 fixed cases against stored logs and the interpreter
python tools/regress.py --verify                   # ...every call of a C function against the original
python tools/regress.py --steps                    # ...whole runs of the C code against the original
python tools/explore.py --verify --crowd           # the same on every screen, crowded with random objects
python tools/tested.py                             # which lines of src/ did none of these reach?
python tools/gallery.py build/gallery.png          # one picture of every room
python tools/asm.py                                # does the disassembly still build the same ROM?
```

`meta-fight.exe --developer` switches on what the developers left in the game: a choice of the area after the title, and
an editor that places enemies (hold select, press up; B places one, A and a direction change its type).

## What comes next

| Part | State |
|---|---|
| Playable game, widescreen, 60 FPS, no flicker | done |
| Readable C in place of the generated code | done, see `tools/progress.py` |
| Maps, graphics, texts and music as files that can be edited | not started |

Found a room where the scenery looks wrong, or an enemy that behaves strangely? Please open an issue with a screenshot.

The same runtime also drives the [MOTHER Decompilation](https://github.com/abdoOmar01/maternal-decomp), where maps, texts
and music can be edited already, and the [Kirby's Adventure Decompilation](https://github.com/abdoOmar01/star-rod-decomp).

## Legal

This is a fan project for study and for playing a game you own. It is not connected with Sunsoft or Tokai Engineering.
*Chou-Wakusei Senki MetaFight* and everything in it belong to their owners.
