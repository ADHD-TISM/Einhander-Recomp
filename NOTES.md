# Einhänder (PS1, SCUS-94243) static recomp: working notes

Started 2026-12-30 from the N2O runtime (n2orecomp b990d97). The owner's hand test passed 2026-12-31. Local git only, not on GitHub.

## Disc and programs

- Image: `../Einhander (U)/Einhander [U] [SCUS-94243]/*.img` (CloneCD). Extracted files: `../disc`.
- `SCUS_942.43` (module main) starts `SYS.EXE` (module sys) with LoadExec (BIOS A(51h)).
- The rest of the code is in `BINPACK*.BIN` chunks, loaded to fixed addresses: 31 overlay modules in games/ein.json,
  as [pack, chunk, address]. sys keeps the address table at 80011590 and the loader queue at 80081170.
- 7 of the chunks are packed ("lz" in ein.json). Format: big-endian u16 block count; per block a BE u16 size, then
  bits: 1 + a byte, or 0 + a 12-bit window place + a 4-bit length - 2. Window 4096, first place 1, reset per block. The
  game's own unpacker is sys 8001d294, ours is unpack_lz() in tools/regen.py.
- Functions the translator cannot find by itself are listed in games/ein/extra_*.txt, all BIOS call stubs of main and
  sys included.

## Build

`python -I tools/regen.py --game ein ../disc gen`, then CMake with **Ninja** (MinGW Makefiles break on the "ä" of the
path). About 20 s.

## Changed against N2O

- regen.py: overlays from pack files, unpacking, `gen/modules.h` (which module is at an address now).
- recomp.py: data taken for code does not stop the build.
- A function that was not translated runs in the interpreter (interp.c). RECOMP_DISCOVER=1 also lists it in
  missing_entries.txt; RECOMP_DISCOVER=0 stops there.
- `fast_load` is 0 by default. The N2O movie player patch (native_movies) is gone: the game plays its own movies,
  `hd_movies` cleans the picture.
- gpu.c, processor renderer:
  - A flat top edge is drawn and a flat bottom edge is not, as on the console. It was the other way round.
    dmrecomp and N2O have the same line (`A[i] == 0 && B[i] < 0`).
  - Texture places add half a texel at 1x, as the console does, and TEX_EPS above 1x. Before both fixes text drawn as
    polygons lost or gained a row.

## Test aids

- `--poke frame[+]:addr:val[:size]` writes RAM (`+` = in every frame from then on).
- `--poke 3100+:80085718:64` keeps the ship from being hit.
- Known RAM: 80081376 stage, 80081d8e area, 80081d8c timer, 80085718 hit timer, 801fbe80 title menu state.
- The hidden stage select is no use: it loads the data of stage 1 for every stage. To see a later stage, play there.
- `../tests/play.txt` and `play2.txt` are two scripted players. With the poke above they reach the ending
  (about frame 200000, 4 minutes at --turbo).
- Script for the title: 1500:x, 1700:x, 1900:x. Then left and right pick Game Start, File Option, Configuration.

## Verified (scripts, screenshots, logs)

- The whole game to the ending, results, title and attract mode, RECOMP_DISCOVER=1, no missing function.
- File Option > Create data file writes BASCUS-94243 to memcard1.mcd. The next start loads it (name under the title).
- Fighter and arm selection, Configuration pages.
- OpenGL at 4x: fighter selection and the start of stage 1, by picture.
- Real time at 4x on the graphics card (Vulkan): 60 pictures a second in play, 1 sound gap, at start-up.

- Hand test by the owner, 2026-12-31, all 10 steps: intro movie, data file, stage 1 with all three fighters, controls,
  sound, game over, in-game menu, restart with the saved name, gamepad.

## Not verified

- Saving a score or progress after a stage. Discard data file, Score Ranking, Data Load.
- Widescreen: no HUD slots are set for this game, so expect the HUD to be wrong.
- The second and third fighter after stage 1. A `.cue` image. Linux.

## Owed before a release

launcher/, recomplauncher.json, .recomp.json, .github issue forms, tools/iterate.sh, tools/golden.py, the icon and
THIRD_PARTY_LICENSES.md are still N2O's.
