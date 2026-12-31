# Einhänder — PC recompilation

A static recompilation of **Einhänder** (PlayStation, USA, SCUS-94243) to native PC code. The game's MIPS code is
translated to C and built together with a small runtime that stands in for the PlayStation's hardware. The runtime
comes from the Dave Mirra Freestyle BMX and N2O: Nitrous Oxide recompilations.

**No game data is in this repository.** You need your own copy of the game: the translated code is made on your PC,
from your disc image.

## Status

Early. In scripted runs the whole game plays from the title to the ending, and a data file saves and loads. A first test by
hand passed. [NOTES.md](NOTES.md) lists what is checked and what is open. There is no release, and the
launcher files here are still those of N2O.

## Disc image

A CloneCD image (`.img` with its `.ccd` and `.sub` beside it). A `.cue` with its `.bin` should work too but is untested.

## Building by hand (Windows)

Needs Python 3, CMake, Ninja and a MinGW gcc (for example WinLibs).

```
python -I tools/extract_iso.py "Einhander.img" ../disc
python -I tools/regen.py --game ein ../disc gen
cmake -S . -B build -G Ninja
cmake --build build
build/einrecomp.exe "path/to/Einhander.img"
```

Do not use "MinGW Makefiles" when the folder's path has a letter such as "ä": that build fails.

Settings are in `einrecomp.ini` in the working folder (written on the first start), or `--set name=value`.

## Controls

| Game button | Keyboard | Gamepad (Xbox names) |
|---|---|---|
| D-pad | arrow keys | d-pad |
| Cross | Z or K | A |
| Circle | X or L | B |
| Square | A or J | X |
| Triangle | S or I | Y |
| L1, R1 | Q, W | LB, RB |
| L2, R2 | 1, 3 | LT, RT |
| Start | Enter | Start |
| Select | Backspace | Back |

Escape opens the in-game menu. On a gamepad hold Select and Start.

To save, make a data file first: title > File Option > Create data file. The game does not save without a name.

## Crash reports

When the game crashes it makes a folder `crash-YYYYMMDD-HHMMSS` in the folder it runs in. Nothing is sent anywhere.

## Licence

MIT, see [LICENSE](LICENSE). `third_party/` keeps its own licences.
Einhänder is © 1997, 1998 Square. This project is not affiliated with them.
