#!/usr/bin/env python3
"""Translate a game's code to C from its extracted disc, using a game profile.

usage: python tools/regen.py [--game ID] <extracted disc dir> [out dir]

The profile (games/<id>.json) names the executable, the overlays and data files
that go with it, the overlay load address and the entry-point lists. Without
--game, the game is the one whose executable is on the disc. Iterates so that
main-EXE functions only reachable from overlays become entries too. Also writes
<out>/game.h, which the runtime includes to learn which game it was built for.
"""
import filecmp, glob, json, os, shutil, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load_profiles():
    out = {}
    for p in sorted(glob.glob(os.path.join(ROOT, 'games', '*.json'))):
        with open(p, encoding='utf-8') as f:
            g = json.load(f)
        out[g['id']] = g
    return out


def identify(disc_dir, profiles):
    for g in profiles.values():
        if os.path.isfile(os.path.join(disc_dir, g['exe'])):
            return g
    return None


def lines(path):
    try:
        with open(path, encoding='utf-8', errors='replace') as f:
            return [l.rstrip('\r\n') for l in f]
    except OSError:
        return []


def sync(new, out):
    """Make the files of `out` those of `new`, without touching the ones that are the same, and drop `new`."""
    os.makedirs(out, exist_ok=True)
    names = os.listdir(new)
    for n in os.listdir(out):
        if n not in names and os.path.isfile(os.path.join(out, n)):
            os.remove(os.path.join(out, n))
    changed = 0
    for n in names:
        src, dst = os.path.join(new, n), os.path.join(out, n)
        if not (os.path.isfile(dst) and filecmp.cmp(src, dst, shallow=False)):
            os.replace(src, dst)
            os.utime(dst)   # newer than any object already built from the old text
            changed += 1
    shutil.rmtree(new, ignore_errors=True)
    return changed, len(names)


def unpack_lz(c):
    """A packed chunk, as the game's own unpacker (SYS.EXE 8001d294) reads it: big-endian block count, then per block its
    size and an LZSS bit stream (1 + byte, or 0 + 12-bit window position + 4-bit length - 2; position 0 ends the block)."""
    out, p = bytearray(), 2
    for _ in range(int.from_bytes(c[:2], 'big')):
        n = int.from_bytes(c[p:p + 2], 'big')
        bits, left = int.from_bytes(c[p + 2:p + 2 + n], 'big'), 8 * n
        p += 2 + n
        win, w = bytearray(4096), 1
        while left >= 9:
            left -= 1
            if bits >> left & 1:
                left -= 8
                s = [bits >> left & 255]
                pos = None
            else:
                left -= 12
                pos = bits >> max(left, 0) & 4095
                if left < 4 or not pos:
                    break
                left -= 4
                s = range((bits >> left & 15) + 2)
            for i in s:
                v = i if pos is None else win[(pos + i) & 4095]
                out.append(v)
                win[w] = v
                w = (w + 1) & 4095
    return bytes(out)


def main(argv):
    game_id = None
    args = []
    it = iter(argv)
    for a in it:
        if a == '--game':
            game_id = next(it, None)
        else:
            args.append(a)
    if not args:
        print(__doc__)
        return 2
    disc = os.path.abspath(args[0])
    gen = os.path.abspath(args[1]) if len(args) > 1 else os.path.join(ROOT, 'gen')
    profiles = load_profiles()
    g = profiles.get(game_id) if game_id else identify(disc, profiles)
    if not g:
        print('no game profile matches %s (games: %s)' % (game_id or disc, ', '.join(profiles) or 'none'))
        return 1
    d = lambda n: os.path.join(disc, n)
    exe = d(g['exe'])
    if not os.path.isfile(exe):
        print('not found: %s' % exe)
        return 1
    ex = lambda m: os.path.join(ROOT, g['extras'], 'extra_%s.txt' % m)
    py = [sys.executable, '-I', os.path.join(ROOT, 'tools', 'recomp.py')]
    final, gen = gen, gen + '.new'   # translated here first: only files that changed go to <out>, so only they are compiled again
    shutil.rmtree(gen, ignore_errors=True)
    os.makedirs(gen)
    progs = g.get('programs', {})   # whole programs the boot executable Execs (N2O: N2O.EXE and NEW.EXE, both at 80021500)
    fullcost = g.get('fullcost', {})   # module -> entries whose instructions always cost console time (VSync wait loops)

    def run(cmd):
        subprocess.run(cmd, check=True, cwd=ROOT)

    mods = [('main', exe)] + [(m, d(f)) for m, f in progs.items()]
    for m in g.get('patches', {}):
        if m not in dict(mods):
            print('patches: no program is named %s' % m)
            return 1
    for m, path in mods:
        if not os.path.isfile(path):
            print('not found: %s' % path)
            return 1
        opts = []
        for a in fullcost.get(m, []):
            opts += ['--fullcost', a]
        if g.get('patches', {}).get(m):   # single instructions of this program replaced (new: the movie player calls movie.c)
            patches = os.path.join(gen, 'patches.json')
            with open(patches, 'w', encoding='utf-8') as f:
                json.dump({'patches': g['patches'][m]}, f)
            opts += ['--patches', patches]
        # every program's own files are scanned for code pointers (function tables in its data)
        run(py + [path, m, gen, '--scan', path, '--extra', ex(m)] + opts)
    # overlays: chunks of the BINPACK files. Sector n of the index file lists pack n's chunks: start and length in sectors.
    for m, (pack, chunk, base, *packed) in g.get('overlays', {}).items():
        with open(d(g['pack_index']), 'rb') as f:
            f.seek(pack * 2048 + chunk * 4)
            start, count = struct.unpack('<HH', f.read(4))
        pf = d('BINPACK%d.BIN' % pack)
        with open(pf, 'rb') as f:
            f.seek(start * 2048)
            code = f.read(count * 2048)
        if packed:
            code = unpack_lz(code)
        raw = os.path.join(gen, m + '.bin')
        with open(raw, 'wb') as f:
            f.write(code)
        opts = []
        for a in fullcost.get(m, []):
            opts += ['--fullcost', a]
        # function tables can lie in the data chunks of the same pack too
        run(py + [raw, m, gen, '--raw', base, '--scan', pf, '--extra', ex(m), '--extern', os.path.join(gen, 'sys_entries.txt'),
                  '--roots', os.path.join(gen, 'sys_unresolved.txt')] + opts)   # what SYS.EXE calls in the overlays
        os.remove(raw)
    with open(os.path.join(gen, 'modules.h'), 'w') as f:   # for cpu.c: every module of this game
        f.write('/* written by tools/regen.py */\n' + ''.join('MODULE(%s)\n' % m for m in [m for m, _ in mods] + list(g.get('overlays', {}))))
    with open(os.path.join(gen, 'game.h'), 'w') as f:
        f.write('/* written by tools/regen.py */\n#define GAME_ID "%s"\n#define GAME_NAME "%s"\n'
                '#define GAME_SERIAL "%s"\n#define GAME_EXE "%s"\n'
                '#define GAME_FILE "%s"   /* the name as it can appear in a Windows file name */\n'
                % (g['id'], g['name'], g['serial'], g['exe'], g['name'].replace(':', ' -')))
        if g.get('view_cone'):   # where the game keeps its view cone: widescreen widens it (ws_view_cone in host_common.c)
            f.write('#define GAME_VIEW_CONE 0x%su\n' % g['view_cone'])
        if g.get('hud_slot'):    # the drawing-list slot from which everything is flat: widescreen keeps its shape (mem.c, gpu.c)
            f.write('#define GAME_HUD_SLOT %d\n' % int(g['hud_slot']))
        if g.get('hud_tail'):    # the same for a game whose lists differ in length: how many of the last slots are flat
            f.write('#define GAME_HUD_TAIL %d\n' % int(g['hud_tail']))
        if g.get('sky_slot'):    # the drawing-list slot of the sky backdrop: widescreen squeezes it like the 3D picture
            f.write('#define GAME_SKY_SLOT %d\n' % int(g['sky_slot']))
        if g.get('menu_backdrop'):   # [slot, sprites]: that many sprites before that slot of a 3D list make it a menu, kept 4:3 (mem.c)
            f.write('#define GAME_MENU_SLOT %d\n#define GAME_MENU_SPRITES %d\n' % (int(g['menu_backdrop'][0]), int(g['menu_backdrop'][1])))
        if g.get('split_4x3'):   # a split screen (the drawing area moves between frames) stays 4:3 with widescreen on
            f.write('#define GAME_SPLIT_4X3 1\n')
        if g.get('near_clip'):   # widescreen cuts polygons at the camera's near plane (near_clip.h); only for a game checked with it
            f.write('#define GAME_NEAR_CLIP 1\n')
        if g.get('vertex_y'):    # [add, shift]: the game writes a corner's y as (y + add) >> shift before the GPU gets it (near clipping)
            f.write('#define GAME_VERTEX_Y_ADD %d\n#define GAME_VERTEX_Y_SHIFT %d\n' % (int(g['vertex_y'][0]), int(g['vertex_y'][1])))
    changed, total = sync(gen, final)
    print('translated %s (%s): %d of %d files changed' % (g['name'], g['serial'], changed, total))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
