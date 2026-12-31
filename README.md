# Einhänder — PC recompilation

A static recompilation of **Einhänder** (PlayStation, USA, SCUS-94243) to native PC code. The game's MIPS code is
translated to C and built together with a small runtime that stands in for the PlayStation's hardware. The runtime
comes from the Dave Mirra Freestyle BMX and N2O: Nitrous Oxide recompilations.

**No game data is in this repository.** You need your own copy of the game: the translated code is made on your PC,
from your disc image.

## Status

Early. In scripted runs the whole game plays from the title to the ending, and a data file saves and loads. A first test by
hand passed. [NOTES.md](NOTES.md) lists what is checked and what is open.

## How to play

1. Add Einhänder in [RecompLauncher](https://recomplauncher.com) with this repository's release zip.
2. Pick your disc image and let the setup build the game. It downloads a compiler (about 200 MB) once.
3. Press Play.

## Two versions

One build, two ways to start it. Both use the same memory cards. Each keeps settings of its own.
Enhanced is not tested by hand yet, so the release offers only Original.

| | Original | Enhanced |
|---|---|---|
| Start | `einrecomp.exe disc.img` | `einrecomp.exe --enhanced disc.img` |
| Picture | 4:3, the console's own resolution | 16:9, 4 times as sharp, drawn on the graphics card |
| Speed | the console's own timing | without slowdowns in busy scenes |
| Movies | as on the console | without block edges, enlarged with FSR |
| Settings file | `einrecomp.ini` | `einrecomp-enhanced.ini` |

Both show 60 pictures a second in play. In 16:9, menus and movies keep their shape. In a few scenes the scenery ends
before the picture's edge, because the game has none there: a dark strip shows at the side.

## Disc image

A CloneCD image (`.img` with its `.ccd` and `.sub` beside it). A `.cue` with its `.bin` works too.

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

Settings are in the settings file in the working folder (written on the first start), or `--set name=value`.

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
