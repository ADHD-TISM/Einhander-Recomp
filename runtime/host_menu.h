/* The in-game menu: part of host_common.c (included once, after present and save_png), kept apart for its size.
   The menu key (key_menu, Escape unless changed) or the gamepad controls of pad_menu (Back + Start unless changed) open it. While it is open the
   game stands still: host_frame does not return, so no guest code runs, no sound is made and no game time passes. The
   menu fills the window: signs of its sections at the left, the section's rows beside them, and what the chosen row does
   at the right (the design of the Tenchu and WRC recomps). The CPU draws it over a darkened copy of the game's last frame
   into a picture of the window's own size, shown through the backend's ordinary CPU-picture path, so it looks the same
   under Vulkan, OpenGL and the software stretch, with the GPU renderer or without. A setting changed here takes effect
   at once and is written to einrecomp.ini at once too (the window can be closed with the menu open): only its own line is
   replaced, the rest of the file is kept. */
#include <time.h>
#include "menu_paint.h"

#define C_ACCENT 0xff78c4   /* this game's colour */

/* Replace the line "name = ..." in the settings file, or add it; every other line is kept as it is. A second line with the
   same name is dropped: the game reads the file top to bottom, so that one would win at the next start. The new text is
   written beside the file and then takes its place in one step (plat_replace_file), so there is no moment without a
   settings file; when the old file cannot be read through, it is left alone. -> 1 written (or there is no file to write) */
static int config_store(const char *name, const char *val) {
    if (!config_path[0]) return 1;
    char tmp[530]; snprintf(tmp, sizeof tmp, "%s.new", config_path);
    errno = 0;
    FILE *in = fopen(config_path, "r");
    if (!in && errno != ENOENT) { fprintf(stderr, "[menu] could not read %s; %s is not saved\n", log_path(config_path), name); return 0; }
    FILE *out = fopen(tmp, "w");
    if (!out) { if (in) fclose(in); fprintf(stderr, "[menu] could not write beside %s; %s is not saved\n", log_path(config_path), name); return 0; }
    char line[512]; int done = 0, line_start = 1, ends_nl = 1;
    while (in && fgets(line, sizeof line, in)) {
        size_t len = strlen(line);
        if (line_start) {
            char key[64]; const char *q = line; size_t k = 0;
            while (*q == ' ' || *q == '\t') q++;
            while (*q && *q != '=' && *q != ' ' && *q != '\t' && *q != '\n' && k < sizeof key - 1) key[k++] = *q++;
            key[k] = 0;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '=' && !_stricmp(key, name)) {
                if (!done) fprintf(out, "%s = %s\n", name, val);
                done = 1;
                while (len && line[len - 1] != '\n' && fgets(line, sizeof line, in)) len = strlen(line);   /* the rest of a very long line */
                line_start = ends_nl = 1;
                continue;
            }
        }
        fputs(line, out);
        line_start = ends_nl = len && line[len - 1] == '\n';
    }
    int bad = in && ferror(in);
    if (!done) fprintf(out, "%s%s = %s\n", ends_nl ? "" : "\n", name, val);
    if (in) fclose(in);
    if (ferror(out)) bad = 1;
    if (fclose(out) != 0 || bad || !plat_replace_file(tmp, config_path)) {   /* a full disk, a read error: the old file stays */
        remove(tmp);
        fprintf(stderr, "[menu] could not write %s; %s is not saved\n", log_path(config_path), name);
        return 0;
    }
    return 1;
}

/* ---- the entries ---- */
/* Buttons and keys page: one row per console button (its pad bit, what it does in the game, its name in the settings file), in
   the order a pad shows them. The actions are those of the game's own controller screen (Configuration > Controller, its default buttons), shortened to fit; Select was tried in play. L3 and R3 have no key setting (key_opts), only a gamepad control. */
static const struct { int bit; const char *label, *name; } menu_ctl[16] = {
    { 4, "Move up", "up" }, { 6, "Move down", "down" }, { 7, "Move left", "left" }, { 5, "Move right", "right" },
    { 15, "Arm 1", "square" }, { 14, "Arm 2", "cross" }, { 13, "Manipulator", "circle" }, { 12, "Exit (in menus)", "triangle" },
    { 9, "Speed up", "r2" }, { 8, "Speed down", "l2" }, { 11, "Gunpod right", "r1" }, { 10, "Gunpod left", "l1" }, { 1, "Not used (L3)", "l3" }, { 2, "Not used (R3)", "r3" },
    { 3, "Pause", "start" }, { 0, "Score display", "select" } };
/* in section order: a section is the rows from its first one to the next section's */
enum { MI_RESUME, MI_CARD, MI_REVERT, MI_RESET, MI_EXIT,
       MI_SCALE, MI_FILTER, MI_FSR, MI_WIDE, MI_ASPECT, MI_FULL, MI_MONITOR, MI_VSYNC,
       MI_VOLUME,
       MI_RUMBLE, MI_CONTROLS,
       MI_LOGS, MI_COPYLOG, MI_ABOUT,
       MI_ROWS, MI_BACK = MI_ROWS, MI_CTL_DEF, MI_CTL0, MI_COUNT = MI_CTL0 + 16 };   /* MI_BACK on: the buttons and keys page */
#define MI_IS_CTL(i) ((i) >= MI_CTL0 && (i) < MI_CTL0 + 16)
enum { TAB_GAME, TAB_DISPLAY, TAB_SOUND, TAB_CONTROLS, TAB_HELP, TAB_N };
static const int tab_first[TAB_N + 1] = { MI_RESUME, MI_SCALE, MI_VOLUME, MI_RUMBLE, MI_LOGS, MI_ROWS };
static const char *const tab_name[TAB_N] = { "Game", "Display", "Sound", "Controls", "Help" };
static const char *const tab_help[TAB_N] = {
    "Resume, card backups, undo, reset and leaving the game.", "The window, and the sharpness and shape of the picture.",
    "How loud the game is.", "Vibration, and the buttons and keys.", "The log for problem reports, and the version." };
static int tab_of(int i) { int t = 0; while (t < TAB_N - 1 && i >= tab_first[t + 1]) t++; return t; }
static const char *const menu_names[MI_COUNT] = {
    "Resume", "Card backup", "Undo changes", "Reset settings", "Exit game",
    "Internal resolution", "Picture filter", "FSR upscaler", "Widescreen", "Picture shape", "Window mode", "Monitor", "VSync",
    "Volume", "Vibration", "Buttons and keys", "Open log folder", "Copy log", "About", "Back", "Default controls" };   /* the controls rows: menu_ctl */
static const char *const menu_help[MI_ROWS] = {
    [MI_RESUME] = "Go back to the game.",
    [MI_CARD] = "Puts back an older copy of a memory card. Left and Right choose the copy. The game then closes, and the next start loads that card.",
    [MI_REVERT] = "Sets everything in this menu back to how it was when you opened it, buttons and keys too.",
    [MI_RESET] = "Returns the settings in this menu to their defaults. Your buttons and keys stay as they are.",
    [MI_EXIT] = "Closes the game. Progress since your last save is lost.",
    [MI_SCALE] = "Higher is sharper and needs a faster computer. If the game slows down, lower this. Match goes by the window's size.",
    [MI_FILTER] = "How the picture is enlarged to the window. Sharp bilinear keeps the pixels sharp and all the same size.",
    [MI_FSR] = "AMD FSR 1 sharpens the picture when the window is larger than the game's picture.",
    [MI_WIDE] = "Shows more of the scene at the sides. The game's own menus stay 4:3.",
    [MI_ASPECT] = "Keep shape leaves black bars where the picture does not fit. Stretch fills the window.",
    [MI_FULL] = "Fullscreen and Borderless fill the screen. Borderless suits switching between programs. Alt+Enter also switches.",
    [MI_MONITOR] = "The monitor the game opens on, from its next start. Windows only.",
    [MI_VSYNC] = "Shows frames in step with the screen, which stops tearing. A screen below 60 Hz makes the game slower.",
    [MI_VOLUME] = "The volume of the whole game.",
    [MI_RUMBLE] = "The gamepad vibrates when the game asks for it.",
    [MI_CONTROLS] = "Choose the key and the gamepad control of each PlayStation button.",
    [MI_LOGS] = "Opens the game's folder, with the logs and crash reports.",
    [MI_COPYLOG] = "Copies the end of this run's log, to paste into a problem report.",
    [MI_ABOUT] = "The version and the licences." };
/* a gamepad control as the menu shows it: always the PlayStation name, whatever pad is attached (the settings file keeps
   xnames, the Xbox-style spelling) */
static const char *const menu_pad_names[] = { "None", "Cross", "Circle", "Square", "Triangle", "L1", "R1", "L2", "R2", "Start",
                                              "Select", "L3", "R3", "Up", "Down", "Left", "Right" };
_Static_assert(sizeof menu_pad_names == sizeof xnames, "one shown name per gamepad control");
static const char *pad_label(int k) { return menu_pad_names[k]; }
static const char *menu_name(int i) { return MI_IS_CTL(i) ? menu_ctl[i - MI_CTL0].label : menu_names[i]; }
/* the About page: the version, this program's licence and the third-party parts (THIRD_PARTY_LICENSES.md); NULL is the
   version line */
extern char g_version[33];
static const char *const menu_about[] = {
    NULL,
    "",
    "This program's own code: MIT licence.",
    "No game data is shipped: the game is built from your own disc.",
    "",
    "Third-party code:",
#ifdef _WIN32
    "SDL 2 (SDL2.dll, gamepads): zlib licence",
#else
    "SDL 2 (window, sound, gamepads): zlib licence",
#endif
    "AMD FidelityFX Super Resolution 1: MIT, (c) 2021 AMD",
    "Vulkan headers: MIT, (c) The Khronos Group",
    "Achievements: Recomp Achievements, rcheevos, cJSON",
    "stb_truetype (this menu's text): MIT, (c) 2017 Sean Barrett",
#ifdef _WIN32
    "MinGW-w64 runtime (built into the game)",
#endif
    "",
    "The list with each licence: THIRD_PARTY_LICENSES.md in the project's source (downloaded by the launcher).",
};

/* ---- the menu's state ---- */
enum { PG_MAIN, PG_CTL, PG_ABOUT };
static int menu_pg, menu_sel, menu_ctl_sel;   /* the page; the chosen row of the main page and of the buttons and keys page (MI_ numbers) */
static int menu_rail;        /* the arrows are on the section signs at the left, not on the rows */
static int menu_hover = -1;  /* the section sign under the mouse, not chosen yet */
static int menu_armed;       /* Exit game or Reset settings: 1 press again, 2 (Exit) the settings could not be saved, press again */
static int menu_keyboard;    /* the last press came from the keyboard or mouse: the bottom line names keys, not pad buttons */
static int menu_wait;        /* the buttons and keys page waits for a key or a gamepad button: the seconds left */
static char menu_note[128];  /* a line for the chosen row, until the next change */
static unsigned char menu_unsaved[MI_COUNT];   /* settings the file did not take (a controls row: 1 its keys, 2 its pad control): tried again when the menu closes */

/* the keys and the gamepad control of a console button, and their settings lines */
static const char *menu_key_opt(int bit) {   /* "key_cross", or NULL for L3 / R3 */
    for (int i = 0; key_opts[i].name; i++) if (key_opts[i].bit == bit) return key_opts[i].name;
    return NULL;
}
static void menu_keys_text(int bit, char *t, size_t n) {   /* "z, k" or "none" */
    t[0] = 0;
    for (int j = 0; j < MAXKEYS && keymap[bit][j]; j++) {
        size_t l = strlen(t); snprintf(t + l, n - l, "%s%s", j ? ", " : "", key_label(keymap[bit][j]));
    }
    if (!t[0]) snprintf(t, n, "none");
}
static int menu_ctl_row(int bit) { for (int i = 0; i < 16; i++) if (menu_ctl[i].bit == bit) return MI_CTL0 + i; return MI_CTL0; }
static void menu_save_note(int bad) { if (bad) snprintf(menu_note, sizeof menu_note, "Not saved: the settings file could not be written. It is tried again when the menu closes."); }
static void menu_store_keys(int bit) {
    const char *o = menu_key_opt(bit); if (!o) return;
    char t[64]; menu_keys_text(bit, t, sizeof t);
    int r = menu_ctl_row(bit), bad = !config_store(o, t);
    menu_unsaved[r] = (unsigned char)((menu_unsaved[r] & ~1) | bad);
}
static void menu_store_pad(int bit) {
    int r = menu_ctl_row(bit), bad = 0;
    for (int i = 0; pad_opts[i].name; i++) if (pad_opts[i].bit == bit) bad |= !config_store(pad_opts[i].name, xnames[padmap[bit]]);
    menu_unsaved[r] = (unsigned char)((menu_unsaved[r] & ~2) | bad << 1);
}
/* Card backup: the backups there are (bios.c keeps 3 per card), chosen with Left / Right, restored with Cross twice */
int host_card_backup(int slot, int k, long long *when); int host_card_restore(int slot, int k); const char *host_card_path(int slot);
static struct { int slot, k; long long when; } menu_cards[6]; static int menu_ncards, menu_card_at, menu_card_armed;
static double menu_card_armed_at;   /* when the restore question was asked (plat_now_ms) */
static void menu_cards_scan(void) {
    menu_ncards = 0; menu_card_at = 0; menu_card_armed = 0;
    for (int s = 0; s < 2; s++) for (int k = 1; k <= 3; k++) {
        long long w;
        if (host_card_backup(s, k, &w)) { menu_cards[menu_ncards].slot = s; menu_cards[menu_ncards].k = k; menu_cards[menu_ncards].when = w; menu_ncards++; }
    }
}
int crash_open_folder(void);   /* crash.c: the game folder (logs, crash reports) in the file browser */
/* Copy log: the end of this run's log (last-run.log in the game folder, which the launcher writes, and only when it is
   this process's stderr), 1 MB at most from a line start, onto the clipboard for a bug report. -> 1 copied (*bytes),
   0 no log file of this run, -1 empty, -2 could not copy */
static int menu_copy_log(size_t *bytes) {
    struct stat st;   /* a plain file only: opening a pipe of that name could wait for ever */
    /* EOVERFLOW: a regular file too big for this struct stat (past 2 GB on Windows); on the builds we ship only such a file overflows */
    if (stat("last-run.log", &st) != 0 ? errno != EOVERFLOW : !S_ISREG(st.st_mode)) return 0;
    FILE *f = fopen("last-run.log", "rb");
    if (!f) return 0;
    if (!plat_stderr_same(f)) { fclose(f); return 0; }   /* only this run's own log: an older one would go into a report unseen */
    const long cap = 1L << 20, cap_bytes_max = cap;
#ifdef _WIN32   /* long is 32 bits there: a log past 2 GB (debug logging, a long session) needs the 64-bit calls */
#define LOG_SEEK _fseeki64
#define LOG_TELL _ftelli64
#else
#define LOG_SEEK fseeko
#define LOG_TELL ftello
#endif
    long long size = LOG_SEEK(f, 0, SEEK_END) == 0 ? (long long)LOG_TELL(f) : -1;
    if (size < 0) { fclose(f); return -2; }
    int cut = size > cap;
    long long from = cut ? size - cap - 1 : 0;   /* one byte more: is the cut at a line start? */
    char *buf = malloc((size_t)(size - from) + 1);
    size_t got = buf && LOG_SEEK(f, from, SEEK_SET) == 0 ? fread(buf, 1, (size_t)(size - from), f) : 0;
#undef LOG_SEEK
#undef LOG_TELL
    fclose(f);
    if (!buf) return -2;
    for (size_t k = 0; k < got; k++) if (!buf[k]) buf[k] = ' ';   /* a NUL would end the text early */
    buf[got] = 0;
    char *s = buf;
    if (cut && got) {   /* start at a whole line: right after the cut if it is a line start, else after the next newline */
        s = buf + 1;
        if (buf[0] != '\n') {
            char *nl = strchr(s, '\n');
            if (nl) s = nl + 1;
            else while (*s && ((unsigned char)*s & 0xc0) == 0x80) s++;   /* one long line: not mid-character */
        }
    }
    if (!*s) { free(buf); return -1; }   /* nothing to copy: the clipboard is left as it is */
    /* the user's folder as %USERPROFILE% / $HOME (logpriv.c), also in lines written before it was replaced or by the
       launcher; the tag can be longer than the folder, so the text is cut back to 1 MB from a line start */
    size_t rcap = strlen(s) * 7 + 64;   /* the tag (13 bytes) over the shortest folder logpriv.c takes (2 bytes, \\a) */
    char *red = malloc(rcap);
    if (!red) { free(buf); return -2; }
    size_t rn = log_redact(s, red, rcap);
    free(buf);
    char *t = red;
    if (rn > (size_t)cap_bytes_max) {
        t = red + (rn - (size_t)cap_bytes_max);
        if (t[-1] != '\n') { char *nl = strchr(t, '\n'); t = nl ? nl + 1 : t; }   /* a cut at a line start keeps that line */
        while (*t && ((unsigned char)*t & 0xc0) == 0x80) t++;   /* not mid-character */
    }
    if (!*t) { free(red); return -1; }
    *bytes = strlen(t);
    int ok = plat_clipboard_set(t);
    free(red);
    return ok ? 1 : -2;
}
static const struct { double ratio; const char *name; } menu_wide[] = { { 0, "off" }, { 16.0 / 10, "16:10" }, { 16.0 / 9, "16:9" }, { 21.0 / 9, "21:9" },
                                                                        { 32.0 / 9, "32:9" } };   /* narrow to wide */
#define NWIDE ((int)(sizeof menu_wide / sizeof *menu_wide))
static int menu_wide_at(void) {   /* which of the shapes is set; -1 for one typed into the settings file */
    for (int i = 0; i < NWIDE; i++) if (fabs(ws_ratio - menu_wide[i].ratio) < 0.005) return i;
    return -1;
}
/* the entry's value as shown, and (ini) as the settings file spells it; "" for an entry without a value */
static const char *menu_value(int item, int ini) {
    static char t[80];
    switch (item) {
    case MI_SCALE:
        if (!g_scale_set) return ini ? "match" : "Match";   /* the scale it gives is known only after the next game frame */
        snprintf(t, sizeof t, ini ? "%d" : g_scale_set == 1 ? "1x (PlayStation)" : "%dx", g_scale_set); return t;
    case MI_FILTER: return g_filter == 2 ? (ini ? "sharp_bilinear" : "Sharp bilinear") : g_filter ? (ini ? "smooth" : "Smooth") : ini ? "nearest" : "Sharp pixels";
    case MI_ASPECT: return g_aspect ? (ini ? "stretch" : "Stretch") : ini ? "4:3" : "Keep shape";
    case MI_FSR: return g_upscale ? (ini ? "fsr" : "On") : (ini ? "off" : "Off");
    case MI_WIDE: {
        int i = menu_wide_at();
        if (!ini) { if (i < 0) snprintf(t, sizeof t, "Custom (%.2f:1)", ws_ratio); else snprintf(t, sizeof t, "%s", i ? menu_wide[i].name : "Off (4:3)"); return t; }
        /* a shape typed into the file is written back as it was typed: 2001:1001 has no a:b with b <= 1000, and 1777:1000
           would show (and be written) as the 16:9 it is close to */
        if (ws_ratio > 0 && ws_text[0] && ws_text_ratio == ws_ratio) return ws_text;
        if (i >= 0) return menu_wide[i].name;
        for (int b = 1; b <= 1000; b++) { double a = ws_ratio * b; if (fabs(a - floor(a + 0.5)) < 1e-6) { snprintf(t, sizeof t, "%d:%d", (int)floor(a + 0.5), b); return t; } }
        return "off";
    }
    case MI_FULL: return ((const char *const[2][FULL_COUNT]){ { "Windowed", "Fullscreen", "Borderless" }, { "0", "1", "2" } })[ini != 0][g_fullscreen];
    case MI_VOLUME: snprintf(t, sizeof t, ini ? "%d" : "%d%%", g_volume); return t;
    case MI_RUMBLE: return g_rumble ? (ini ? "1" : "On") : (ini ? "0" : "Off");
    case MI_VSYNC: return g_vsync ? (ini ? "1" : "On") : (ini ? "0" : "Off");
    case MI_MONITOR: return ini ? g_monitor : !_stricmp(g_monitor, "auto") ? "Automatic" : !_stricmp(g_monitor, "primary") ? "Primary" : g_monitor;
    case MI_CARD:
        if (!menu_ncards) return "None yet";
        snprintf(t, sizeof t, "Card %d, copy %d", menu_cards[menu_card_at].slot + 1, menu_cards[menu_card_at].k); return t;
    case MI_EXIT: return menu_sel != item || !menu_armed ? "" : menu_armed == 2 ? "Not saved: press again" : "Press again to exit";
    case MI_RESET: return menu_sel != item || !menu_armed ? "" : "Press again to reset";
    }
    return "";
}
static const char *const menu_ini[MI_COUNT] = { [MI_SCALE] = "scale", [MI_FILTER] = "filter", [MI_ASPECT] = "aspect", [MI_FSR] = "upscale",
                                                [MI_WIDE] = "widescreen", [MI_FULL] = "fullscreen", [MI_VOLUME] = "volume", [MI_RUMBLE] = "rumble",
                                                [MI_VSYNC] = "vsync", [MI_MONITOR] = "monitor" };
static int menu_switch(int i) { return i == MI_FSR || i == MI_VSYNC || i == MI_RUMBLE; }
static int menu_steps(int i) { return menu_ini[i] || (i == MI_CARD && menu_ncards); }   /* Left and Right change it */
/* where the entry stands among its *n choices, for the marks in the detail panel; *n = 0: none are shown */
static int menu_choice(int i, int *n) {
    *n = 0;
    switch (i) {
    case MI_SCALE: *n = 5; return g_scale_set == 0 ? 4 : g_scale_set == 1 ? 0 : g_scale_set == 2 ? 1 : g_scale_set == 4 ? 2 : 3;
    case MI_FILTER: *n = 3; return g_filter;
    case MI_WIDE: *n = NWIDE; return menu_wide_at();
    case MI_ASPECT: *n = 2; return g_aspect;
    case MI_FSR: *n = 2; return g_upscale;
    case MI_FULL: *n = FULL_COUNT; return g_fullscreen;
    case MI_VSYNC: *n = 2; return g_vsync;
    case MI_RUMBLE: *n = 2; return g_rumble;
    case MI_CARD: *n = menu_ncards; return menu_card_at;
    }
    return 0;
}
static void menu_store(int item) { menu_unsaved[item] = !config_store(menu_ini[item], menu_value(item, 1)); }
/* the settings the file did not take, once more; -> how many it still does not take */
static int menu_save_again(void) {
    int bad = 0;
    for (int i = 0; i < MI_COUNT; i++) {
        if (!menu_unsaved[i]) continue;
        if (MI_IS_CTL(i)) { int was = menu_unsaved[i], bit = menu_ctl[i - MI_CTL0].bit; if (was & 1) menu_store_keys(bit); if (was & 2) menu_store_pad(bit); }
        else menu_store(i);
        bad += menu_unsaved[i] != 0;
    }
    return bad;
}

/* Undo changes and Reset settings: the menu's own settings, as a set. Undo goes back to what they were when the menu
   was opened (also after a Reset); Reset gives the values a new settings file has (config_write_default). Settings the
   menu does not show are not touched. Each one that changes is applied as its own entry would and saved at once. */
typedef struct { int scale, filter, aspect, upscale, full, volume, rumble; double wide; int vsync; char monitor[64]; } MenuSet;
static void menu_get(MenuSet *s) {
    s->scale = g_scale_set; s->filter = g_filter; s->aspect = g_aspect; s->upscale = g_upscale; s->full = g_fullscreen;
    s->volume = g_volume; s->rumble = g_rumble; s->wide = ws_ratio; s->vsync = g_vsync;
    snprintf(s->monitor, sizeof s->monitor, "%s", g_monitor);
}
static const MenuSet menu_defaults = { 1, 0, 0, 0, 0, 100, 1, 0, 0, "auto" };
/* the controls as a set, for Undo changes (to when the menu opened) and Default controls (keymap_def, padmap_def) */
typedef struct { int keys[16][MAXKEYS], pad[16]; } MenuCtl;
static void menu_ctl_get(MenuCtl *c) { memcpy(c->keys, keymap, sizeof keymap); memcpy(c->pad, padmap, sizeof padmap); }
static int menu_ctl_put(const int keys[16][MAXKEYS], const int pad[16]) {   /* -> how many buttons changed */
    int n = 0;
    for (int b = 0; b < 16; b++) {
        int ch = 0;
        if (memcmp(keymap[b], keys[b], sizeof keymap[b])) { memcpy(keymap[b], keys[b], sizeof keymap[b]); menu_store_keys(b); ch = 1; }
        if (padmap[b] != pad[b]) { padmap[b] = pad[b]; menu_store_pad(b); ch = 1; }
        n += ch;
    }
    return n;
}
static int menu_put(const MenuSet *s) {   /* -> how many settings changed */
    MenuSet now; menu_get(&now);
    int n = 0;
#define MENU_PUT(field, item, apply) if (now.field != s->field) { apply; menu_store(item); n++; }
    MENU_PUT(filter, MI_FILTER, g_filter = s->filter)
    MENU_PUT(aspect, MI_ASPECT, g_aspect = s->aspect)
    MENU_PUT(upscale, MI_FSR, g_upscale = s->upscale)
    MENU_PUT(wide, MI_WIDE, ws_ratio = s->wide)
    MENU_PUT(full, MI_FULL, set_fullscreen(s->full))
    MENU_PUT(volume, MI_VOLUME, g_volume = s->volume)
    MENU_PUT(rumble, MI_RUMBLE, g_rumble = s->rumble)
    MENU_PUT(vsync, MI_VSYNC, g_vsync = s->vsync)
    if (strcmp(now.monitor, s->monitor)) {   /* a name typed into the file comes back as it was */
        snprintf(g_monitor, sizeof g_monitor, "%s", s->monitor); menu_store(MI_MONITOR); n++;
    }
    MENU_PUT(scale, MI_SCALE, scale_choose(s->scale))
#undef MENU_PUT
    if (n) show_settings();
    return n;
}
static void menu_default(int item) {   /* one setting to its default */
    MenuSet s; menu_get(&s);
    switch (item) {
    case MI_SCALE: s.scale = menu_defaults.scale; break;
    case MI_FILTER: s.filter = menu_defaults.filter; break;
    case MI_ASPECT: s.aspect = menu_defaults.aspect; break;
    case MI_FSR: s.upscale = menu_defaults.upscale; break;
    case MI_WIDE: s.wide = menu_defaults.wide; break;
    case MI_FULL: s.full = menu_defaults.full; break;
    case MI_VOLUME: s.volume = menu_defaults.volume; break;
    case MI_RUMBLE: s.rumble = menu_defaults.rumble; break;
    case MI_VSYNC: s.vsync = menu_defaults.vsync; break;
    case MI_MONITOR: snprintf(s.monitor, sizeof s.monitor, "%s", menu_defaults.monitor); break;
    default: return;
    }
    menu_put(&s);
}
static void menu_change(int item, int dir) {   /* dir: +1 the next value, -1 the one before */
    switch (item) {
    case MI_SCALE: {
        static const int order[5] = { 1, 2, 4, 8, 0 };   /* 0 = match the window */
        int at = 0; while (at < 4 && order[at] != g_scale_set) at++;
        do at = (at + dir + 5) % 5; while (order[at] > scale_cap);   /* above what this session could set up: passed over */
        scale_choose(order[at]); break;
    }
    case MI_FILTER: g_filter = (g_filter + dir + 3) % 3; break;   /* nearest, smooth, sharp bilinear */
    case MI_ASPECT: g_aspect = !g_aspect; break;
    case MI_FSR: g_upscale = !g_upscale; break;
    case MI_WIDE: {
        int i = menu_wide_at();
        if (i >= 0) i = (i + dir + NWIDE) % NWIDE;
        else {   /* a shape typed into the settings file: the nearest of ours on the side asked for, else off */
            i = 0;
            for (int k = 1; k < NWIDE; k++) {
                double d = (menu_wide[k].ratio - ws_ratio) * dir;
                if (d > 0 && (!i || d < (menu_wide[i].ratio - ws_ratio) * dir)) i = k;
            }
        }
        ws_ratio = menu_wide[i].ratio; break;
    }
    case MI_FULL: set_fullscreen((g_fullscreen + dir + FULL_COUNT) % FULL_COUNT); break;
    case MI_VOLUME: {   /* steps of 10, stopping at the ends; a value between steps goes to the next step first */
        int v = dir > 0 ? (g_volume / 10 + 1) * 10 : ((g_volume + 9) / 10 - 1) * 10;
        g_volume = v < 0 ? 0 : v > 100 ? 100 : v; break;
    }
    case MI_RUMBLE: g_rumble = !g_rumble; break;
    case MI_MONITOR: {   /* auto, primary, then the monitors found when the window opened; used from the next start */
        int n = 2 + plat_monitor_count(), at = -1;
        for (int i = 0; i < n && at < 0; i++) if (!_stricmp(g_monitor, i == 0 ? "auto" : i == 1 ? "primary" : plat_monitor_key(i - 2))) at = i;
        at = at < 0 ? (dir > 0 ? 0 : n - 1) : (at + dir + n) % n;   /* a name typed into the file: the list's first or last */
        snprintf(g_monitor, sizeof g_monitor, "%s", at == 0 ? "auto" : at == 1 ? "primary" : plat_monitor_key(at - 2));
        snprintf(menu_note, sizeof menu_note, "%s", plat_monitor_count() ? "The game opens on this monitor from its next start."
                 : "Windows only: elsewhere the system places the window.");
        break;
    }
    case MI_VSYNC: g_vsync = !g_vsync; break;   /* the next frame's present picks it up (gfx_vk.c vk_pmode, plat_gl_vsync) */
    }
    show_settings();
}


/* ---- the picture ---- */
static u32 *menu_bg, *menu_px;      /* the darkened game picture, and the picture shown: menu_w x menu_h each, one block */
static int menu_w, menu_h, menu_bg_aspect, menu_bg_smooth;
static double menu_bg_wide;         /* the shape of the game's picture when the menu opened */
/* Make the picture fit the window as it is now: the window's size, or that shape at 1440 lines at most (then it is
   enlarged). -> 1 when it was made anew. Without the memory for it the old one stays and is stretched. */
static int menu_fit(void) {
    int cw, ch; plat_client_size(&cw, &ch);
    if (cw <= 0 || ch <= 0) return 0;   /* minimized */
    int most = gfx_max_picture < 8192 ? gfx_max_picture : 8192;
    double k = ch > 1440 ? 1440.0 / ch : 1;
    if (cw * k > most) k = (double)most / cw;
    int w = (int)(cw * k + 0.5), h = (int)(ch * k + 0.5), smooth = g_filter || g_upscale;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w == menu_w && h == menu_h && g_aspect == menu_bg_aspect && smooth == menu_bg_smooth) return 0;
    if (w != menu_w || h != menu_h) {
        u32 *b = malloc((size_t)w * h * 8);
        if (!b) return 0;
        free(menu_bg); menu_bg = b; menu_px = b + (size_t)w * h; menu_w = w; menu_h = h;
    }
    menu_bg_aspect = g_aspect; menu_bg_smooth = smooth;
    /* the game's picture where it stands in the window (present) */
    int gw, gh; picture_size(cw, ch, menu_bg_wide, &gw, &gh);
    gw = (int)((long long)gw * w / cw); gh = (int)((long long)gh * h / ch);   /* this picture may be smaller than the window */
    if (gw < 1) gw = 1;
    if (gh < 1) gh = 1;
    int x0 = (w - gw) / 2, y0 = (h - gh) / 2;
#define MENU_DIM(v, c) (((v) * 60 + (c) * 195 + 127) / 255)
    const u32 bar = MENU_DIM(0, 11) << 16 | MENU_DIM(0, 13) << 8 | MENU_DIM(0, 18);
    for (int y = 0; y < h; y++) {
        u32 *out = menu_bg + (size_t)y * w;
        if (present_skipped || y < y0 || y >= y0 + gh) {   /* skipped: there was no room for the game's picture */ for (int x = 0; x < w; x++) out[x] = bar; continue; }
        /* 24.8 places in the game's picture; smooth blends the four pixels around the place, as the filter does */
        int fy = (int)(((long long)(y - y0) * 2 + 1) * fb_h * 128 / gh) - (smooth ? 128 : 0);
        if (fy < 0) fy = 0;
        int sy = fy >> 8, sy1 = sy + 1 < fb_h ? sy + 1 : sy, ty = smooth ? fy & 255 : 0;
        const u32 *a = fb + (size_t)sy * fb_w, *b = fb + (size_t)sy1 * fb_w;
        for (int x = 0; x < w; x++) {
            if (x < x0 || x >= x0 + gw) { out[x] = bar; continue; }
            int fx = (int)(((long long)(x - x0) * 2 + 1) * fb_w * 128 / gw) - (smooth ? 128 : 0);
            if (fx < 0) fx = 0;
            int sx = fx >> 8, sx1 = sx + 1 < fb_w ? sx + 1 : sx, tx = smooth ? fx & 255 : 0; u32 o = 0;
            static const int tint[3] = { 18, 13, 11 };
            for (int s = 0; s < 3; s++) {
                int c = s * 8;
                int v = (int)(((a[sx] >> c & 255) * (256 - tx) + (a[sx1] >> c & 255) * tx) * (256 - ty) + ((b[sx] >> c & 255) * (256 - tx) + (b[sx1] >> c & 255) * tx) * ty) >> 16;
                o |= (u32)MENU_DIM(v, tint[s]) << c;
            }
            out[x] = o;
        }
    }
    return 1;
}
/* where things are, in units (menu_paint.h): drawn and hit by the mouse from the same numbers */
enum { MENU_TOP = 140, MENU_ROW = 56, MENU_ROW_H = 52, MENU_RAIL = 56, MENU_SIGN = 66, MENU_GAP = 24, MENU_BAR_X = 218, MENU_BAR_W = 110,
       MENU_CTL_TOP = 158, MENU_CTL_ROW = 43, MENU_CTL_H = 40, MENU_CTL_PAD = 136, MENU_CTL_ROWS = 9 };   /* CTL_PAD: the pad control's place at a row's right */
#define MENU_SIDE(cw) ((cw) >= 1000 ? 360.0f : 280.0f)
static int menu_less_item = -1; static float menu_less_x;   /* the row whose "less" arrow was drawn last, and where: a click there steps back */
/* the buttons and keys page: two columns of 8 buttons, and Back and Default controls below them (row 8) */
static int menu_ctl_at(int c, int r) { return r < 8 ? MI_CTL0 + c * 8 + r : MI_BACK + c; }
static float menu_ctl_y(int r) { return MENU_CTL_TOP + MENU_CTL_ROW * (float)r + (r == 8 ? 14 : 0); }

/* a section's sign, about 28 units wide, around cx, cy */
static void menu_tab_sign(int t, float cx, float cy, u32 c) {
    switch (t) {
    case TAB_GAME:   /* a gamepad */
        paint_box(cx - 15, cy - 9, 30, 19, 8, 2.4f, c);
        paint_line(cx - 8, cy, cx - 2, cy, 2.2f, c); paint_line(cx - 5, cy - 3, cx - 5, cy + 3, 2.2f, c);
        paint_circle(cx + 5, cy + 2, 1.8f, 0, c); paint_circle(cx + 9, cy - 2, 1.8f, 0, c); break;
    case TAB_DISPLAY: paint_box(cx - 14, cy - 12, 28, 19, 3, 2.4f, c); paint_line(cx, cy + 7, cx, cy + 12, 2.4f, c); paint_line(cx - 6, cy + 12, cx + 6, cy + 12, 2.4f, c); break;
    case TAB_SOUND:
        for (int k = 0; k < 5; k++) { static const float len[5] = { 4, 9, 12, 7, 3 }; paint_line(cx - 12 + 6 * k, cy - len[k], cx - 12 + 6 * k, cy + len[k], 2.8f, c); }
        break;
    case TAB_CONTROLS:
        for (int k = 0; k < 3; k++) {
            static const float knob[3] = { 5, -5, 3 }; float y = cy - 8 + 8 * k, kx = cx + knob[k];
            paint_line(cx - 12, y, kx - 4, y, 2.2f, c); paint_line(kx + 4, y, cx + 12, y, 2.2f, c); paint_circle(kx, y, 3.6f, 2, c);
        }
        break;
    default: paint_circle(cx, cy, 13, 2.4f, c); text(F_BOLD, "?", cx - 13, cy - 16, 26, 31, CENTRE, c); break;
    }
}
/* one hint of the bottom line: key caps or a pad button's sign ("X" cross, "O" circle, "^" triangle), then what it does.
   Returns where the next one starts */
static float menu_hint(float x, const char *cap, const char *cap2, const char *what) {
    float y = 655;
    for (int k = 0; k < 2; k++, cap = cap2) {
        if (!cap) break;
        float cx = x + 13, cy = y + 13;
        if (!menu_keyboard && (!strcmp(cap, "X") || !strcmp(cap, "O") || !strcmp(cap, "^"))) {
            paint_circle(cx, cy, 13, 1.6f, C_DIM);
            if (*cap == 'X') { paint_line(cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, 2, C_WHITE); paint_line(cx - 4.5f, cy + 4.5f, cx + 4.5f, cy - 4.5f, 2, C_WHITE); }
            else if (*cap == 'O') paint_circle(cx, cy, 6, 2, C_WHITE);
            else { paint_line(cx, cy - 6.5f, cx - 6, cy + 4, 2, C_WHITE); paint_line(cx, cy - 6.5f, cx + 6, cy + 4, 2, C_WHITE); paint_line(cx - 6, cy + 4, cx + 6, cy + 4, 2, C_WHITE); }
            x += 32;
        } else {
            float w = text_w(F_SMALL, cap) + 16; if (w < 26) w = 26;
            paint_box(x, y, w, 26, 6, 1.6f, C_DIM); text(F_SMALL, cap, x, y, w, 25, CENTRE, C_WHITE);
            x += w + 6;
        }
    }
    float w = text_w(F_SMALL, what) + 4;
    text(F_SMALL, what, x + 2, y, w, 25, LEFT, C_DIM);
    return x + w + 22;
}
static const char *menu_ok_cap(void) { return menu_keyboard ? "Enter" : "X"; }
static const char *menu_back_cap(void) { return menu_keyboard ? "Esc" : "O"; }
static const char *menu_def_cap(void) { return menu_keyboard ? "Del" : "^"; }
/* the right side of a row: a switch, or its value, between two arrows on the chosen row */
static void menu_draw_value(int i, float right, float y, float room) {
    int on = i == menu_sel && !menu_rail; u32 c = on ? C_DARK : C_WHITE; float cy = y + MENU_ROW_H / 2.0f;
    if (menu_switch(i)) {
        int n, yes = menu_choice(i, &n) == 1;
        paint_box(right - 46, cy - 13, 46, 26, 13, 0, yes ? C_ACCENT : C_OFF);
        paint_circle(yes ? right - 13 : right - 33, cy, 9, 0, 0xffffff);
        return;
    }
    const char *v = menu_value(i, 0);
    if (!menu_steps(i)) {
        if (*v) text(F_BODY, v, right - room, y, room, MENU_ROW_H - 2, RIGHT, c);
        else if (i == MI_CONTROLS || i == MI_ABOUT) paint_arrow(right - 9, cy, 1, c);
        return;
    }
    float w = text_w(F_BODY, v) + 2, most = room - 44;
    if (w > most) w = most;
    float x = right - (on ? 22 : 0) - w;
    text(F_BODY, v, x, y, w, MENU_ROW_H - 2, RIGHT, c);
    if (on) { paint_arrow(right - 9, cy, 1, c); menu_less_item = i; menu_less_x = x - 22; paint_arrow(menu_less_x + 3, cy, -1, c); }
    if (i == MI_VOLUME) {
        x = right - MENU_BAR_X;   /* a fixed place: the bar must not move with the number */
        paint_box(x, cy - 3, MENU_BAR_W, 6, 3, 0, C_OFF);
        if (g_volume > 0) paint_box(x, cy - 3, MENU_BAR_W * g_volume / 100.0f, 6, 3, 0, C_ACCENT);
    }
}
static void menu_card_text(char *t, size_t n) {   /* which file the chosen backup is and when it was saved */
    char when[24] = "?"; time_t w = (time_t)menu_cards[menu_card_at].when; struct tm *tm = w ? localtime(&w) : NULL;
    if (tm) strftime(when, sizeof when, "%d %b %Y %H:%M", tm);
    const char *p = host_card_path(menu_cards[menu_card_at].slot), *q;   /* the name only: a --data folder can be long */
    if ((q = strrchr(p, '/'))) p = q + 1;
    if ((q = strrchr(p, '\\'))) p = q + 1;
    snprintf(t, n, "%.24s.bak%d, saved %s", p, menu_cards[menu_card_at].k, when);
}
static void menu_draw_main(float cw) {
    const int s = menu_sel, t = tab_of(s); const float top = MENU_TOP, side = MENU_SIDE(cw), rx = MENU_RAIL + MENU_GAP, rw = cw - rx - side - MENU_GAP, sx = cw - side, in = side - 48;
    for (int k = 0; k < TAB_N; k++) {
        float y = top + MENU_SIGN * k;
        if (k == t) paint_box(0, y, MENU_RAIL, MENU_RAIL, 16, 0, menu_rail ? C_WHITE : C_ACCENT);
        else if (k == menu_hover) paint_box(0, y, MENU_RAIL, MENU_RAIL, 16, 0, C_OFF);
        menu_tab_sign(k, MENU_RAIL / 2.0f, y + MENU_RAIL / 2.0f, k == t ? C_DARK : k == menu_hover ? C_WHITE : C_DIM);
    }
    for (int i = tab_first[t]; i < tab_first[t + 1]; i++) {
        float y = top + MENU_ROW * (float)(i - tab_first[t]); int on = i == s && !menu_rail;
        if (on) paint_box(rx, y, rw, MENU_ROW_H, 14, 0, C_WHITE);
        float lw = text_w(on ? F_BOLD : F_BODY, menu_names[i]) + 4;
        text(on ? F_BOLD : F_BODY, menu_names[i], rx + 18, y, lw, MENU_ROW_H - 2, LEFT,
             i == MI_EXIT ? on ? C_WARN_DARK : C_WARN : on ? C_DARK : C_TEXT);
        menu_draw_value(i, rx + rw - 18, y, rw - 36 - lw - 10);
    }
    float x;
    if (menu_rail) {   /* what the section holds */
        float hh = para(F_SMALL, tab_help[t], 0, 0, in, 0, 0);
        paint_box(sx, top, side, 24 + 44 + 34 + hh + 24, 18, 0, C_PANEL);
        menu_tab_sign(t, sx + 24 + 15, top + 24 + 15, C_ACCENT);
        text(F_BOLD, tab_name[t], sx + 24, top + 68, in, 32, LEFT, C_WHITE);
        para(F_SMALL, tab_help[t], sx + 24, top + 102, in, C_TEXT, 1);
        x = menu_hint(0, "Up", "Down", "Section"); x = menu_hint(x, "Right", NULL, "Open"); menu_hint(x, menu_back_cap(), NULL, "Resume");
        return;
    }
    /* what the chosen row does */
    char card[96] = ""; const char *v = menu_value(s, 0), *note = menu_note;
    if (s == MI_CARD && menu_ncards && !note[0]) { menu_card_text(card, sizeof card); note = card; }
    char val[80]; snprintf(val, sizeof val, "%s", v);
    int n, at = menu_choice(s, &n);
    float nh = para(F_BOLD, menu_names[s], 0, 0, in, 0, 0), vh = val[0] ? para(F_BODY, val, 0, 0, in, 0, 0) + 8 : 0;
    float oh = note[0] ? para(F_SMALL, note, 0, 0, in, 0, 0) + 10 : 0, hh = para(F_SMALL, menu_help[s], 0, 0, in, 0, 0);
    paint_box(sx, top, side, 24 + 44 + nh + 6 + vh + oh + hh + (n ? 24 : 0) + 24, 18, 0, C_PANEL);
    float y = top + 24;
    menu_tab_sign(t, sx + 24 + 15, y + 15, C_ACCENT); y += 44;
    para(F_BOLD, menu_names[s], sx + 24, y, in, C_WHITE, 1); y += nh + 6;
    if (val[0]) { para(F_BODY, val, sx + 24, y, in, C_ACCENT, 1); y += vh; }
    if (note[0]) { para(F_SMALL, note, sx + 24, y, in, C_ACCENT, 1); y += oh; }
    para(F_SMALL, menu_help[s], sx + 24, y, in, C_TEXT, 1); y += hh + 18;
    float pip = n ? (in - 6 * (float)(n - 1)) / (float)n : 0; if (pip > 26) pip = 26;
    for (int k = 0; k < n; k++) paint_box(sx + 24 + (pip + 6) * (float)k, y, pip, 5, 2.5f, 0, k == at ? C_ACCENT : C_OFF);
    x = menu_hint(0, menu_keyboard ? "Q" : "L1", menu_keyboard ? "E" : "R1", "Section");
    x = menu_hint(x, menu_ok_cap(), NULL, "Select");
    x = menu_hint(x, menu_back_cap(), NULL, s == MI_RESUME ? "Resume" : "Back");
    if (menu_ini[s]) x = menu_hint(x, menu_def_cap(), NULL, "Default");
    if (s == MI_RESUME) menu_hint(x, "Left", NULL, "Sections");
}
static void menu_ctl_keys(int bit, char *t, size_t n) {   /* the keys as they are shown: "Z, K"; "-" where there can be none */
    if (!menu_key_opt(bit)) { snprintf(t, n, "-"); return; }
    menu_keys_text(bit, t, n);
    for (char *c = t; *c; c++) if ((c == t || c[-1] == ' ') && *c >= 'a' && *c <= 'z') *c -= 32;
}
/* the buttons and keys page: each action, its keys and its gamepad control */
static void menu_draw_ctl(float cw) {
    float col = (cw - 24) / 2;
    const int s = menu_ctl_sel; char t[128];
    paint_box(0, menu_ctl_y(8) - 4, cw, MENU_CTL_H + 58, 14, 0, C_PANEL);
    for (int c = 0; c < 2; c++) {
        float x = (float)c * (col + 24), kx = x + 172, px = x + col - MENU_CTL_PAD;
        paint_box(x, MENU_CTL_TOP - 34, col, 34 + 8 * MENU_CTL_ROW + 4, 14, 0, C_PANEL);
        text(F_SMALL, "Action", x + 14, MENU_CTL_TOP - 32, 100, 28, LEFT, C_DIM);
        text(F_SMALL, "Keyboard", kx, MENU_CTL_TOP - 32, px - kx, 28, CENTRE, C_DIM);
        text(F_SMALL, "Gamepad", px, MENU_CTL_TOP - 32, MENU_CTL_PAD - 8, 28, CENTRE, C_DIM);
        for (int r = 0; r < MENU_CTL_ROWS; r++) {
            int i = menu_ctl_at(c, r), on = i == s; float y = menu_ctl_y(r);
            if (on) paint_box(x, y, col, MENU_CTL_H, 11, 0, C_WHITE);
            text(on ? F_BOLD : F_BODY, menu_name(i), x + 14, y, MI_IS_CTL(i) ? 156 : col - 28, MENU_CTL_H - 2, LEFT, on ? C_DARK : MI_IS_CTL(i) ? C_TEXT : C_ACCENT);
            if (!MI_IS_CTL(i)) continue;
            int bit = menu_ctl[i - MI_CTL0].bit;
            if (on && menu_wait) { text(F_BODY, menu_key_opt(bit) ? "Press a key or button" : "Press a gamepad button", kx, y, col - 180, MENU_CTL_H - 2, CENTRE, C_WARN_DARK); continue; }
            menu_ctl_keys(bit, t, sizeof t);
            text(F_BODY, t, kx, y, px - kx, MENU_CTL_H - 2, CENTRE, on ? C_DARK : C_WHITE);
            text(F_BODY, pad_label(padmap[bit]), px, y, MENU_CTL_PAD - 8, MENU_CTL_H - 2, CENTRE, on ? C_DARK : C_WHITE);
        }
    }
    if (menu_wait) snprintf(t, sizeof t, "%s stays as it is in %d second%s.", menu_name(s), menu_wait, menu_wait == 1 ? "" : "s");
    else snprintf(t, sizeof t, "%s", menu_note[0] ? menu_note : s == MI_BACK ? "Back to the menu. The actions are those of configuration 1 in the game's options." : s == MI_CTL_DEF ? "Puts back the keys and gamepad buttons the game came with."
        : "Select an action, then press the key or the gamepad button you want for it.");
    para(F_SMALL, t, 14, menu_ctl_y(8) + MENU_CTL_H + 6, cw - 28, menu_wait || menu_note[0] ? C_ACCENT : C_TEXT, 1);
    if (menu_wait) { menu_hint(menu_key_opt(menu_ctl[s - MI_CTL0].bit) ? menu_hint(0, "Del", NULL, "No key") : 0, "Esc", NULL, "Keep it as it is"); return; }
    float x = menu_hint(0, menu_ok_cap(), NULL, MI_IS_CTL(s) ? "Change" : "Select");
    if (MI_IS_CTL(s)) x = menu_hint(x, menu_def_cap(), NULL, "Default");
    x = menu_hint(x, "Left", "Right", "Other column");
    menu_hint(x, menu_back_cap(), NULL, "Back");
}
static void menu_draw(void) {
    menu_fit();
    if (!menu_px) return;
    memcpy(menu_px, menu_bg, (size_t)menu_w * menu_h * 4);
    paint_px = menu_px; paint_w = menu_w; paint_h = menu_h; menu_less_item = -1;
    float cw; paint_layout(menu_w, menu_h, &paint_unit, &paint_ox, &paint_oy, &cw);
    text(F_SMALL, GAME_NAME, 0, 36, cw - 130, 26, LEFT, C_DIM);
    text(F_TITLE, menu_pg == PG_CTL ? "Buttons and keys" : menu_pg == PG_ABOUT ? "About" : tab_name[tab_of(menu_sel)], 0, 60, cw, 56, LEFT, C_WHITE);
    float px0 = cw - text_w(F_SMALL, "Paused") - 4;
    text(F_SMALL, "Paused", px0, 36, cw - px0, 26, LEFT, C_DIM);
    paint_line(px0 - 18, 44, px0 - 18, 55, 3, C_DIM); paint_line(px0 - 11, 44, px0 - 11, 55, 3, C_DIM);
    if (menu_pg == PG_CTL) menu_draw_ctl(cw);
    else if (menu_pg == PG_ABOUT) {
        char ver[64]; snprintf(ver, sizeof ver, "Static recompilation, %s", g_version[0] ? g_version : "developer build");
        for (int k = 0; k < (int)(sizeof menu_about / sizeof *menu_about); k++)
            text(F_SMALL, menu_about[k] ? menu_about[k] : ver, 0, 140 + 30 * (float)k, cw, 28, LEFT, menu_about[k] ? C_TEXT : C_ACCENT);
        menu_hint(0, menu_back_cap(), NULL, "Back");
    } else menu_draw_main(cw);
}
static void menu_show(void) {
    int cw, ch; plat_client_size(&cw, &ch);
    if (cw <= 0 || ch <= 0 || !menu_px) return;
    GfxFrame f; memset(&f, 0, sizeof f);
    f.fb = menu_px; f.fb_w = menu_w; f.fb_h = menu_h;
    f.cw = f.w = cw; f.ch = f.h = ch;
    f.filter = cw != menu_w || ch != menu_h; f.fsr_sharp = g_fsr_sharp;   /* dot for dot, blended when it is enlarged; never FSR */
    f.grab = want_grab;
    f.vsync = g_vsync;   /* as the game's frames: opening the menu must not switch it (nor rebuild a Vulkan swapchain) */
    int fw = gfx_picture_failed_w, fh = gfx_picture_failed_h;   /* the menu's picture never steps the game down; */
    gfx->present(&f);
    gfx_picture_failed_w = fw; gfx_picture_failed_h = fh;      /* a game picture's failure still waits for present() */
}

/* ---- input: the pad buttons as the game would get them, plus keys that always work here ---- */
enum { MB_UP = 1 << 4, MB_RIGHT = 1 << 5, MB_DOWN = 1 << 6, MB_LEFT = 1 << 7, MB_START = 1 << 3, MB_SELECT = 1 << 0,
       MB_CROSS = 1 << 14, MB_CIRCLE = 1 << 13, MB_TRIANGLE = 1 << 12, MB_L1 = 1 << 10, MB_R1 = 1 << 11, MB_MENU = 1 << 16,
       MB_HELD = 1 << 17,   /* one of pad_menu's controls is down: no action, but the wait after the menu must see it */
       MB_DIRS = MB_UP | MB_DOWN | MB_LEFT | MB_RIGHT };
static int menu_pad_combo;   /* pad_menu is held on player 1's gamepad */
static u32 menu_pad_down, menu_wheel_down;   /* what of the last menu_buttons came from the gamepad, and from the wheel */
/* Win32 reads the keypad's Enter as the main one, so "numenter" is Enter there and is filtered like it; SDL tells them
   apart, so there numenter keeps its binding in the menu (-1 matches no key) */
#if defined(_WIN32) && !defined(DM_SDL)   /* the test plat_win32.c uses */
#define MENU_NUMENTER HK_NUMENTER
#else
#define MENU_NUMENTER (-1)
#endif
/* a and k are the same key on this front end: on Win32 Enter and numenter are one (MENU_NUMENTER) */
static int menu_same_key(int a, int k) {
    if (a == k) return 1;
    return MENU_NUMENTER > 0 && ((a == HK_ENTER && k == MENU_NUMENTER) || (a == MENU_NUMENTER && k == HK_ENTER));
}
/* These keys mean only this here, whatever the game's controls bind them to: an arrow bound to Cross would otherwise both
   move and select with one press, and the selection may be Exit. */
static const struct { int key; u32 what; } menu_keys[] = {
    { HK_UP, MB_UP }, { HK_DOWN, MB_DOWN }, { HK_LEFT, MB_LEFT }, { HK_RIGHT, MB_RIGHT }, { HK_ENTER, MB_CROSS }, { HK_SPACE, MB_CROSS },
    { HK_BACKSPACE, MB_CIRCLE }, { HK_ESCAPE, MB_CIRCLE }, { HK_DELETE, MB_TRIANGLE }, { 'Q', MB_L1 }, { 'E', MB_R1 } };
#define MENU_NKEYS ((int)(sizeof menu_keys / sizeof *menu_keys))
static int menu_own_key(int k) {
    if (k == MENU_NUMENTER || k == HK_ESCAPE || k == key_menu) return 1;
    for (int i = 0; i < MENU_NKEYS; i++) if (menu_keys[i].key == k) return 1;
    return 0;
}
static u32 menu_buttons(void) {
    static unsigned probe;
    u32 r = 0; u16 wheel = 0;
    for (int i = 0; i < 16; i++) for (int j = 0; j < MAXKEYS && keymap[i][j]; j++)
        if (!menu_own_key(keymap[i][j]) && key(keymap[i][j])) { r |= 1u << i; break; }
    mouse_input(&wheel); menu_wheel_down = wheel; r |= wheel;   /* the clicks are the menu's own (mouse_clicks_own) */
    HostPad s; u32 b = 0;
    menu_pad_combo = 0; int menu_pad_one = 0;
    if (!test_nopad && !pads_away() && (pad_found[0] || probe++ % 60 == 0) && (pad_found[0] = plat_pad(0, &s)) != 0) {
        /* The controls that open the menu (pad_menu) mean only that in here, alone or together: with back+start, Start
           would otherwise select the highlighted entry on the way to closing the menu, and that entry may be Exit. The
           others have their built-in meaning, as the signs in the bottom line say, however the game's controls are set. The
           d-pad always moves (bits 4 to 7), also when pad_menu has one of its directions. */
        for (int i = 0; i < 16; i++)
            if (padmap_def[i] != X_NONE && ((i >= 4 && i < 8) || (padmap_def[i] != pad_menu[0] && padmap_def[i] != pad_menu[1])) && xsrc(&s, padmap_def[i])) b |= 1u << i;
        if (s.ly > 16000) b |= MB_UP;
        if (s.ly < -16000) b |= MB_DOWN;
        if (s.lx < -16000) b |= MB_LEFT;
        if (s.lx > 16000) b |= MB_RIGHT;
        menu_pad_combo = pad_menu_held(&s) && plat_focused();
        /* those controls are not in b (above), so one of a pair held alone would be invisible: after a close with
           back+start, Back let go first, the wait for "nothing held" would end with Start down, and the game would get it */
        menu_pad_one = (pad_menu[0] && xsrc(&s, pad_menu[0])) || (pad_menu[1] && xsrc(&s, pad_menu[1]));
    }
    menu_pad_down = b | (menu_pad_combo ? MB_MENU : 0);
    r |= menu_pad_down;
    if (mouse_held) r |= MB_HELD;   /* a click that closed the menu must be let go before the game runs again */
    if (!key(HK_ENTER)) enter_used = 0;   /* Alt+Enter was for the window, until Enter is let go */
    for (int i = 0; i < MENU_NKEYS; i++) if (key(menu_keys[i].key) && !(enter_used && menu_keys[i].key == HK_ENTER)) r |= menu_keys[i].what;
    /* Escape goes one level back, also when it is the menu key; another menu key closes the menu from anywhere */
    if (key_menu != HK_ESCAPE && key(key_menu) && !(enter_used && menu_same_key(HK_ENTER, key_menu))) r |= MB_MENU;
    if (menu_pad_one) r |= MB_HELD;
    return r;
}
/* The four directions from the keyboard alone (the arrows and the keys mapped to them), not the menu key */
static u32 menu_arrow_keys(void) {
    u32 r = 0;
    for (int i = 0; i < 4; i++) if (menu_keys[i].key != key_menu && key(menu_keys[i].key)) r |= menu_keys[i].what;   /* key_menu may be an arrow (key_parse) */
    for (int i = 4; i < 8; i++) for (int j = 0; j < MAXKEYS && keymap[i][j]; j++) if (!menu_own_key(keymap[i][j]) && key(keymap[i][j])) r |= 1u << i;   /* pad bits 4 to 7 */
    return r;
}

/* --menu-at FRAME:KEYS (a test aid): the menu opens at that frame and gets these presses, one a turn: u d l r, x (select),
   o (back), t (default), q e (section before, after) and m (the menu controls); @X,Y; moves the mouse to that place of the
   window, !X,Y; clicks there and ?X,Y; clicks there with the right button; * writes menu_<frame>_<n>.png (with
   --shot-window: what the window shows). After the last one menu_<frame>.png is written and the menu closes, unless a
   press already closed it. */
static unsigned menu_test_frame; static const char *menu_test_keys;
void host_set_menu_test(const char *t) {
    menu_test_frame = (unsigned)strtoul(t, (char **)&t, 10);
    menu_test_keys = *t == ':' ? t + 1 : "";
}
static const char *menu_test;   /* the presses still to come; NULL: the menu is used by hand */
static void menu_test_shot(unsigned frame, int n) {
    char name[64]; if (n) snprintf(name, sizeof name, "menu_%05u_%02d.png", frame, n); else snprintf(name, sizeof name, "menu_%05u.png", frame);
    want_grab = g_shot_window && gfx->hw; menu_draw(); menu_show(); want_grab = 0;
    int w = menu_w, h = menu_h; const u32 *p = g_shot_window && gfx->hw ? gfx->grab(&w, &h) : NULL;
    if (menu_px) png_write(name, p ? p : menu_px, p ? w : menu_w, p ? h : menu_h);
}

/* Buttons and keys: wait for the key or the gamepad control a console button gets. -> the key, MENU_PADKEY + the control (X_),
   0 to leave it as it is (Escape, the menu key, or nothing in 10 s), -1 for no key (Delete). In a --menu-at test the next
   character of the presses is the answer: a capital letter or a digit is that key, a to p that place in xnames, '-' Delete,
   anything else leaves it. */
#define MENU_PADKEY 0x10000
static u32 menu_pad_held(void) {   /* player 1's gamepad: one bit for each control that is down */
    HostPad s; u32 r = 0;
    if (!test_nopad && !pads_away() && plat_pad(0, &s)) for (int c = X_NONE + 1; c < (int)(sizeof xnames / sizeof *xnames); c++) if (xsrc(&s, c)) r |= 1u << c;
    return r;
}
static int menu_wait_key(void) {
    menu_wait = 10;
    if (menu_test) {
        if (*menu_test == '*') { menu_test++; menu_draw(); if (menu_px) png_write("menu_wait.png", menu_px, menu_w, menu_h); }
        char c = *menu_test ? *menu_test++ : 0;
        return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : c >= 'a' && c <= 'p' ? MENU_PADKEY + c - 'a' + 1 : c == '-' ? -1 : 0;
    }
    static unsigned char was[HK_COUNT];   /* what was down already: the key that chose the row is not the answer */
    for (int k = '0'; k < HK_COUNT; k++) was[k] = (unsigned char)key(k);
    u32 pad_was = menu_pad_held();
    menu_draw();
    for (double end = plat_now_ms() + 10000, left; (left = end - plat_now_ms()) > 0;) {
        plat_pump();
        for (int k = '0'; k < HK_COUNT; k++) {
            if (k > '9' && k < 'A') continue;
            if (k > 'Z' && k < 256) continue;
            int d = key(k) && !(enter_used && menu_same_key(HK_ENTER, k));
            if (d && !was[k]) return k == HK_ESCAPE || menu_same_key(k, key_menu) ? 0 : k == HK_DELETE ? -1 : k;
            was[k] = (unsigned char)d;
        }
        u32 pad = menu_pad_held(), hit = pad & ~pad_was; pad_was = pad;
        if (hit) { int c = 0; while (!(hit >> c & 1)) c++; return MENU_PADKEY + c; }
        int s = (int)(left / 1000) + 1;
        if (menu_fit() || s != menu_wait) { menu_wait = s; menu_draw(); }
        menu_show(); plat_sleep_ms(16);
    }
    return 0;
}
static const char *menu_key_owner(int k) {   /* the job a key has that the game keeps for itself, or NULL */
    static const char *const hot[HOT_COUNT] = { "fullscreen", "resolution", "filter", "aspect", "FSR", "widescreen", "screenshot" };
    for (int i = 0; i < HOT_COUNT; i++) if (menu_same_key(hotkeys[i], k)) return hot[i];
    return menu_same_key(key_turbo, k) ? "fast-forward" : NULL;
}
static const char *menu_free_key(int bit, int k) {   /* one key, one button: it leaves the button that had it; -> that button's name, or NULL */
    const char *from = NULL;
    for (int b = 0; b < 16; b++) {
        if (b == bit) continue;
        int had = 0, o = 0;
        for (int j = 0; j < MAXKEYS; j++) { if (keymap[b][j] && menu_same_key(keymap[b][j], k)) had = 1; else keymap[b][o++] = keymap[b][j]; }
        while (o < MAXKEYS) keymap[b][o++] = 0;
        if (had) { menu_store_keys(b); from = menu_name(menu_ctl_row(b)); }
    }
    return from;
}
/* give console button `bit` key k (or none, k = -1); a note says what happened */
static void menu_set_key(int bit, int k, const char *label) {
    if (!k) { snprintf(menu_note, sizeof menu_note, "%s: not changed.", label); return; }
    const char *own = k > 0 ? menu_key_owner(k) : NULL;
    if (own) { snprintf(menu_note, sizeof menu_note, "%s is the %s key: not changed.", key_label(k), own); return; }
    const char *from = k > 0 ? menu_free_key(bit, k) : NULL;
    memset(keymap[bit], 0, sizeof keymap[bit]);
    if (k > 0) keymap[bit][0] = k;
    menu_store_keys(bit);
    if (k < 0) snprintf(menu_note, sizeof menu_note, "%s: no key now.", label);
    else if (from) snprintf(menu_note, sizeof menu_note, "%s: key %s (taken from %s).", label, key_label(k), from);
    else snprintf(menu_note, sizeof menu_note, "%s: key %s.", label, key_label(k));
}
/* give console button `bit` gamepad control c; a button that had that control gets this one's */
static void menu_set_pad(int bit, int c, const char *label) {
    int old = padmap[bit]; menu_note[0] = 0;
    if (c == old) return;
    padmap[bit] = c; menu_store_pad(bit);
    const char *swap = NULL;
    if (c != X_NONE)
        for (int b = 0; b < 16; b++)
            if (b != bit && padmap[b] == c) { padmap[b] = old; menu_store_pad(b); swap = menu_name(menu_ctl_row(b)); }
    if (swap) snprintf(menu_note, sizeof menu_note, "%s: gamepad %s; %s gets %s.", label, pad_label(c), swap, pad_label(old));
    else menu_note[0] = 0;
}
/* console button `bit` back to its own keys and gamepad control; a key with another job now is left out */
static void menu_ctl_default(int bit, const char *label) {
    int list[MAXKEYS] = { 0 }, n = 0;
    for (int j = 0; j < MAXKEYS && keymap_def[bit][j]; j++) if (!menu_key_owner(keymap_def[bit][j]) && !menu_same_key(keymap_def[bit][j], key_menu)) list[n++] = keymap_def[bit][j];
    menu_note[0] = 0;
    menu_set_pad(bit, padmap_def[bit], label);
    if (memcmp(keymap[bit], list, sizeof list)) {
        for (int j = 0; j < n; j++) menu_free_key(bit, list[j]);
        memcpy(keymap[bit], list, sizeof list); menu_store_keys(bit);
    }
    if (!menu_note[0]) snprintf(menu_note, sizeof menu_note, "%s: its own keys and gamepad control.", label);
}

/* ---- what a press does ---- */
enum { MA_ON, MA_DROP, MA_CLOSE, MA_QUIT };   /* MA_DROP: another page or a question shows now; the rest of this turn's presses do not count, and a held direction must be pressed again */
static MenuSet menu_opened; static MenuCtl menu_opened_ctl;   /* what Undo changes goes back to */
static int menu_unsaved_any(void) { for (int i = 0; i < MI_COUNT; i++) if (menu_unsaved[i]) return 1; return 0; }
static void menu_say(void) { if (menu_test && menu_note[0]) fprintf(stderr, "[menu] %s\n", menu_note); }
static void menu_go(int i) { menu_sel = i; menu_armed = 0; menu_card_armed = 0; menu_note[0] = 0; }
static void menu_to(int page, int rail) { menu_pg = page; menu_rail = rail; menu_hover = -1; menu_go(menu_sel); }
static void menu_step(int item, int dir) {   /* the setting's next value, or the one before */
    menu_note[0] = 0;
    if (item == MI_CARD) { menu_card_armed = 0; menu_card_at = (menu_card_at + dir + menu_ncards) % menu_ncards; return; }
    menu_change(item, dir); menu_store(item);   /* saved at once */
    menu_save_note(menu_unsaved[item]);
}
static int menu_do(int item) {   /* Cross on a row that is no setting */
    switch (item) {
    case MI_RESUME: return MA_CLOSE;
    case MI_CONTROLS: menu_to(PG_CTL, 0); menu_ctl_sel = MI_CTL0; return MA_DROP;
    case MI_ABOUT: menu_to(PG_ABOUT, 0); return MA_DROP;
    case MI_EXIT:
        if (menu_armed == 1 && menu_save_again()) { menu_armed = 2; return MA_DROP; }   /* said once; the next press leaves anyway */
        if (menu_armed) return MA_QUIT;
        menu_armed = 1; return MA_DROP;
    case MI_CARD: {
        if (!menu_ncards) { snprintf(menu_note, sizeof menu_note, "One is made when the game saves."); return MA_DROP; }
        int s = menu_cards[menu_card_at].slot, k = menu_cards[menu_card_at].k;
        if (!menu_card_armed || (!menu_test && plat_now_ms() - menu_card_armed_at < 1000)) {
            /* a confirm within 1 s of the question only asks again: the second click of a double click (Windows
               allows up to 900 ms between them) must not restore the card and close the game */
            menu_card_armed = 1; menu_card_armed_at = plat_now_ms();
            snprintf(menu_note, sizeof menu_note, "Press again: card %d gets copy %d, and the game closes.", s + 1, k);
        } else if (host_card_restore(s, k)) return MA_QUIT;   /* the next start loads it */
        else {   /* a failed restore may have moved the backups down part way: the list is read again, so a retry
                    picks the backup it shows (the chosen one is kept as .restoringN beside the card, see the log) */
            menu_cards_scan();
            snprintf(menu_note, sizeof menu_note, "Not restored: the log says why.");
        }
        menu_say(); return MA_DROP;
    }
    case MI_REVERT: case MI_RESET: {
        if (item == MI_RESET && !menu_armed) { menu_armed = 1; menu_note[0] = 0; return MA_DROP; }
        menu_armed = 0;
        int n = menu_put(item == MI_REVERT ? &menu_opened : &menu_defaults);
        if (item == MI_REVERT) n += menu_ctl_put((const int (*)[MAXKEYS])menu_opened_ctl.keys, menu_opened_ctl.pad);   /* Undo covers the controls too */
        const char *pl = n == 1 ? "" : "s";
        if (!n) snprintf(menu_note, sizeof menu_note, item == MI_REVERT ? "Nothing to undo." : "These settings are at their defaults.");
        else if (item == MI_REVERT) snprintf(menu_note, sizeof menu_note, "%d setting%s set back.", n, pl);
        else snprintf(menu_note, sizeof menu_note, "%d setting%s reset. Undo changes brings them back.", n, pl);
        menu_save_note(menu_unsaved_any());
        menu_say(); return MA_DROP;
    }
    case MI_LOGS:   /* in fullscreen the folder opens behind the game; the menu stays open either way */
        if (menu_test) snprintf(menu_note, sizeof menu_note, "Open log folder (not opened in a test).");
        else snprintf(menu_note, sizeof menu_note, crash_open_folder() ? "Opened. In fullscreen it is behind the game." : "Could not open the folder.");
        menu_say(); return MA_ON;
    case MI_COPYLOG: {
        size_t bytes = 0; int r = menu_test ? 0 : menu_copy_log(&bytes);   /* a test leaves the clipboard alone */
        if (r == 1) snprintf(menu_note, sizeof menu_note, "Log copied (%u KB): paste it with Ctrl+V.", (unsigned)((bytes + 1023) / 1024));
        else snprintf(menu_note, sizeof menu_note, "%s", menu_test ? "Copy log (not copied in a test)." : r == 0 ? "No log of this run: start it from the launcher." :
                      r == -1 ? "The log is empty." : "Could not copy the log.");
        fprintf(stderr, "[menu] %s\n", menu_note);
        return MA_ON;
    }
    }
    if (menu_ini[item]) menu_step(item, 1);
    return MA_ON;
}
static int menu_press_ctl(u32 b) {   /* the buttons and keys page: the arrows move, Cross asks for a new key or gamepad control */
    int i = menu_ctl_sel, bit = MI_IS_CTL(i) ? menu_ctl[i - MI_CTL0].bit : -1;
    int c = bit < 0 ? i - MI_BACK : (i - MI_CTL0) / 8, r = bit < 0 ? 8 : (i - MI_CTL0) % 8;
    if (b & MB_DIRS) {
        if (b == MB_UP || b == MB_DOWN) r = (r + (b == MB_UP ? MENU_CTL_ROWS - 1 : 1)) % MENU_CTL_ROWS; else c ^= 1;
        menu_ctl_sel = menu_ctl_at(c, r); menu_note[0] = 0; return MA_ON;
    }
    if (b == MB_CIRCLE || (b == MB_CROSS && i == MI_BACK)) { menu_to(PG_MAIN, 0); return MA_DROP; }
    if (b == MB_CROSS && i == MI_CTL_DEF) {
        int n = menu_ctl_put((const int (*)[MAXKEYS])keymap_def, padmap_def);
        if (n) snprintf(menu_note, sizeof menu_note, "%d action%s back to the default controls.", n, n == 1 ? "" : "s");
        else snprintf(menu_note, sizeof menu_note, "The controls are the defaults already.");
    } else if (bit < 0) return MA_ON;
    else if (b == MB_TRIANGLE) menu_ctl_default(bit, menu_name(i));
    else if (b == MB_CROSS) {
        int k = menu_wait_key(); menu_wait = 0;
        if (k >= MENU_PADKEY) {
            menu_set_pad(bit, k - MENU_PADKEY, menu_name(i));
            if (!menu_note[0]) snprintf(menu_note, sizeof menu_note, "%s: gamepad %s.", menu_name(i), pad_label(padmap[bit]));
        } else if (k && !menu_key_opt(bit)) snprintf(menu_note, sizeof menu_note, "%s can have a gamepad button only: not changed.", menu_name(i));
        else menu_set_key(bit, k, menu_name(i));
        menu_save_note(menu_unsaved_any()); menu_say();
        return MA_DROP;   /* the key just pressed is not a menu press */
    } else return MA_ON;
    menu_save_note(menu_unsaved_any()); menu_say();
    return MA_ON;
}
static int menu_press(u32 b) {   /* one press (an MB_ bit) */
    if (b == MB_MENU) return MA_CLOSE;
    if (menu_pg == PG_CTL) return menu_press_ctl(b);
    if (menu_pg == PG_ABOUT) { if (!(b & (MB_CROSS | MB_CIRCLE | MB_LEFT))) return MA_ON; menu_to(PG_MAIN, 0); return MA_DROP; }
    int t = tab_of(menu_sel), first = tab_first[t], n = tab_first[t + 1] - first;
    menu_hover = -1;
    if (b == MB_CIRCLE) {   /* one level back: the signs first; from there, or from Resume, where the menu opens, out */
        if (menu_rail || menu_sel == MI_RESUME) return MA_CLOSE;
        menu_to(PG_MAIN, 1); return MA_DROP;
    }
    int turn = b == MB_L1 || (menu_rail && b == MB_UP) ? TAB_N - 1 : b == MB_R1 || (menu_rail && b == MB_DOWN) ? 1 : 0;
    if (turn) { menu_go(tab_first[(t + turn) % TAB_N]); return MA_DROP; }
    if (menu_rail) { if (b == MB_RIGHT || b == MB_CROSS) { menu_to(PG_MAIN, 0); return MA_DROP; } return MA_ON; }
    /* only Circle leaves the rows; on Resume Circle closes the menu, so there Left goes to the signs */
    if (b == MB_LEFT && menu_sel == MI_RESUME) { menu_to(PG_MAIN, 1); return MA_DROP; }
    if (b == MB_UP || b == MB_DOWN) menu_go(first + (menu_sel - first + (b == MB_UP ? n - 1 : 1)) % n);
    else if (b == MB_LEFT || b == MB_RIGHT) { if (menu_steps(menu_sel)) menu_step(menu_sel, b == MB_RIGHT ? 1 : -1); }
    else if (b == MB_CROSS) return menu_do(menu_sel);
    else if (b == MB_TRIANGLE && menu_ini[menu_sel]) { menu_note[0] = 0; menu_default(menu_sel); menu_save_note(menu_unsaved[menu_sel]); }
    return MA_ON;
}

/* ---- the mouse ---- */
enum { MH_NONE = -1, MH_TAB = 1000 };   /* what is under the pointer: an entry (MI_), or MH_TAB + a section */
static int menu_mx, menu_my, menu_at_last;   /* where the pointer was, and over what */
static int menu_under(int mx, int my, float *ux, float *right) {   /* ux: the place across, in units; right: the row's right edge */
    int cw, ch; plat_client_size(&cw, &ch);
    if (cw <= 0 || ch <= 0 || !menu_px || mx < 0) return MH_NONE;
    float u, ox, oy, w; paint_layout(menu_w, menu_h, &u, &ox, &oy, &w);
    float x = (mx + 0.5f) * menu_w / cw / u - ox, y = (my + 0.5f) * menu_h / ch / u - oy;
    *ux = x;
    if (menu_pg == PG_ABOUT) return MH_NONE;
    if (menu_pg == PG_CTL) {
        float col = (w - 24) / 2; int c = x >= col + 24; float x0 = c ? col + 24 : 0;
        if (y < MENU_CTL_TOP || x < x0 || x >= x0 + col) return MH_NONE;
        int r = y >= menu_ctl_y(8) ? 8 : (int)(y - MENU_CTL_TOP) / MENU_CTL_ROW;
        if ((r == 8 && y < menu_ctl_y(8)) || y - menu_ctl_y(r) >= MENU_CTL_H) return MH_NONE;
        *right = x0 + col;
        return menu_ctl_at(c, r);
    }
    if (y < MENU_TOP) return MH_NONE;
    y -= MENU_TOP;
    if (x >= 0 && x < MENU_RAIL) { int t = (int)y / MENU_SIGN; return t < TAB_N && y - t * MENU_SIGN < MENU_RAIL ? MH_TAB + t : MH_NONE; }
    int t = tab_of(menu_sel), r = (int)y / MENU_ROW; *right = w - MENU_SIDE(w) - MENU_GAP;
    if (x < MENU_RAIL + MENU_GAP || x >= *right || r >= tab_first[t + 1] - tab_first[t] || y - r * MENU_ROW >= MENU_ROW_H) return MH_NONE;
    return tab_first[t] + r;
}
static void menu_mouse_rest(void) {   /* where the pointer lies now chooses nothing until it moves to something else */
    float a, b; if (menu_test) return;
    if (!plat_mouse_pos(&menu_mx, &menu_my)) menu_mx = menu_my = -1;
    menu_at_last = menu_under(menu_mx, menu_my, &a, &b);
}
/* the pointer is at mx, my (-1: not over the window), and these buttons were pressed (1 left, 2 right); -> an MA_ value.
   *used: something changed */
static int menu_mouse(int mx, int my, int clicks, int *used) {
    float x = 0, right = 0; int at = menu_under(mx, my, &x, &right);
    if (mx >= 0 && (mx != menu_mx || my != menu_my)) {
        /* only onto something else: a nudge inside the row it rests on (Exit, say) must not undo a keyboard choice */
        if (at != menu_at_last) {
            int hover = at >= MH_TAB && at - MH_TAB != tab_of(menu_sel) ? at - MH_TAB : -1;
            if (hover != menu_hover) { menu_hover = hover; *used = 1; }
            if (at != MH_NONE && at < MH_TAB) {
                if (menu_pg == PG_CTL) { if (menu_ctl_sel != at) { menu_ctl_sel = at; menu_note[0] = 0; } }
                else if (at != menu_sel || menu_rail) { menu_rail = 0; menu_go(at); }
                *used = 1;
            }
        }
        menu_at_last = at;
    }
    menu_mx = mx; menu_my = my;
    if (!(clicks & 3)) return MA_ON;
    *used = 1;
    if (menu_pg == PG_ABOUT) return menu_press(MB_CIRCLE);
    if (at == MH_NONE) return MA_ON;
    if (at >= MH_TAB) {
        if (!(clicks & 1)) return MA_ON;
        int t = at - MH_TAB; menu_sel = t == tab_of(menu_sel) ? menu_sel : tab_first[t]; menu_to(PG_MAIN, 1);
        return MA_DROP;
    }
    if (menu_pg == PG_CTL) {
        if (menu_ctl_sel != at) { menu_ctl_sel = at; menu_note[0] = 0; }
        return clicks & 1 ? menu_press(MB_CROSS) : MA_ON;
    }
    if (at != menu_sel || menu_rail) { menu_rail = 0; menu_go(at); }
    if (!(clicks & 1)) return menu_steps(at) ? menu_press(MB_LEFT) : MA_ON;   /* Left on Resume would go to the section signs */
    right -= 18;
    if (at == MI_VOLUME && x >= right - MENU_BAR_X - 6 && x < right - MENU_BAR_X + MENU_BAR_W + 6) {   /* on the bar: that volume, in tens */
        int v = (int)((x - (right - MENU_BAR_X)) * 10 / MENU_BAR_W + 0.5f) * 10; v = v < 0 ? 0 : v > 100 ? 100 : v;
        if (v != g_volume) { g_volume = v; menu_note[0] = 0; menu_store(at); menu_save_note(menu_unsaved[at]); }
        return MA_ON;
    }
    if (menu_steps(at) && !menu_switch(at)) {   /* the arrows, as last drawn: a row not chosen then had none */
        if (menu_less_item == at && x >= menu_less_x - 8 && x < menu_less_x + 20) return menu_press(MB_LEFT);
        if (menu_less_item == at && x >= right - 20) return menu_press(MB_RIGHT);
    }
    return menu_press(MB_CROSS);
}

static void menu_run(unsigned frame, const char *test) {
    host_pad_rumble(0, 0, 0); host_pad_rumble(1, 0, 0);
    paint_fonts();
    menu_capture = 1; present(); menu_capture = 0;   /* fb now holds the game's picture, also when the graphics card drew it */
    menu_bg_wide = present_ar;
    menu_test = test; menu_wait = 0; menu_sel = MI_RESUME; menu_to(PG_MAIN, 0);
    menu_get(&menu_opened); menu_ctl_get(&menu_opened_ctl);
    if (unplug_note[0]) { snprintf(menu_note, sizeof menu_note, "%s", unplug_note); unplug_note[0] = 0; }   /* why it opened */
    menu_cards_scan();
    mouse_clicks_own = 1;
    if (!test) plat_menu_cursor(1);
    u32 prev = test ? 0 : menu_buttons();   /* what is held now does not count as a press */
    menu_keyboard = test || !(menu_pad_down & MB_MENU);
    /* ...but a direction tapped in the same frame as the menu key, down and up already, is a press: the menu's first
       plat_pump forgets it (plat_key), so it counts in the first turn. Escape and Down at once: Down was lost. */
    u32 early = 0;
    if (!test && g_tap_hold) { early = menu_arrow_keys(); g_tap_hold = 0; early &= ~menu_arrow_keys(); g_tap_hold = 1; }
    menu_draw();
    if (!menu_px) { fprintf(stderr, "[menu] not enough memory for the menu's picture\n"); mouse_clicks_own = 0; if (!test) plat_menu_cursor(0); return; }
    menu_mx = menu_my = -1; menu_at_last = MH_NONE; menu_mouse_rest();
    int prev_mouse = mouse_held, act = MA_ON, shots = 0, idle = 0, focused = 1; u32 repeat = 0; double repeat_at = 0;
    MenuSet shown; memset(&shown, 0, sizeof shown); menu_get(&shown);
    while (act < MA_CLOSE) {
        u32 hit = 0; int mx = -1, my = -1, clicks = 0, used = 0;
        act = MA_ON;
        if (test) {
            char c = *menu_test ? *menu_test++ : 0;
            hit = c == 'u' ? MB_UP : c == 'd' ? MB_DOWN : c == 'l' ? MB_LEFT : c == 'r' ? MB_RIGHT : c == 'x' ? MB_CROSS : c == 't' ? MB_TRIANGLE
                : c == 'o' ? MB_CIRCLE : c == 'q' ? MB_L1 : c == 'e' ? MB_R1
                : c == 'm' ? MB_MENU | MB_START | MB_SELECT : 0;   /* m: the menu controls, with the meanings they must not have here */
            if (c == '*' || !c) menu_test_shot(frame, c ? ++shots : 0);
            if (!c) break;
            if (c == '@' || c == '!' || c == '?') {
                char *e; mx = (int)strtol(menu_test, &e, 10); my = *e == ',' ? (int)strtol(e + 1, &e, 10) : 0;
                menu_test = *e == ';' ? e + 1 : e; clicks = c == '!' ? 1 : c == '?' ? 2 : 0;
            }
        } else {
            plat_pump();
            MenuSet set; memset(&set, 0, sizeof set); menu_get(&set);
            if (memcmp(&set, &shown, sizeof set)) { shown = set; used = 1; }   /* a display key (F6 and so on) works here too */
            if (menu_fit()) { menu_mouse_rest(); used = 1; }   /* the window changed under the pointer: that is not a choice */
            int focus = plat_focused();
            if (focus && !focused) menu_mouse_rest();   /* the click that brought the window back chooses nothing */
            focused = focus;
            u32 pad_was = menu_pad_down, b = menu_buttons();
            hit = (b & ~prev) | early; prev = b; early = 0;
            /* the wheel goes through the rows only: at the top one it stops, and Shift + wheel changes values only */
            if (hit & menu_wheel_down && menu_pg == PG_MAIN && !menu_rail) {
                if (menu_sel == tab_first[tab_of(menu_sel)]) hit &= ~(menu_wheel_down & MB_UP);
                if (!menu_steps(menu_sel)) hit &= ~(menu_wheel_down & MB_LEFT);
            }
            /* a held direction repeats: Up and Down, and Left and Right for the volume */
            double now = plat_now_ms();
            repeat &= b;   /* the held ones that were pressed on this page */
            if (hit & MB_DIRS) { repeat |= hit & MB_DIRS; repeat_at = now + 350; }
            else if (repeat && now >= repeat_at && !(menu_wheel_down & MB_DIRS)) {
                hit |= repeat & (MB_UP | MB_DOWN | (menu_pg == PG_MAIN && !menu_rail && menu_sel == MI_VOLUME ? MB_LEFT | MB_RIGHT : 0));
                repeat_at = now + 110;
            }
            if (hit & ~MB_HELD) menu_keyboard = !(hit & menu_pad_down & ~pad_was) && (menu_keyboard || !(hit & menu_pad_down));
            /* a click counts once: as a button that is down now and was not last turn, or as one that went down and
               came up again inside this turn (a fast click, a touchpad tap), which mouse_held never sees */
            clicks = (mouse_held & ~prev_mouse) | (test_nopad ? 0 : plat_mouse_pressed());   /* nopad: as mouse_input */
            prev_mouse = mouse_held;
            if (!plat_mouse_pos(&mx, &my)) mx = my = -1;
            if (clicks & 3) menu_keyboard = 1;
        }
        if (hit & MB_START) hit |= MB_CROSS;     /* Start works like Cross, Select like Circle */
        if (hit & MB_SELECT) hit |= MB_CIRCLE;
        static const u32 order[] = { MB_MENU, MB_CIRCLE, MB_UP, MB_DOWN, MB_LEFT, MB_RIGHT, MB_L1, MB_R1, MB_CROSS, MB_TRIANGLE };   /* MB_MENU first: the press that closes the menu selects nothing */
        int moved = 0;
        for (int i = 0; i < 10 && act == MA_ON; i++) {
            if (!(hit & order[i])) continue;
            if (moved && order[i] & (MB_CROSS | MB_TRIANGLE)) break;   /* not on a row the same turn moved to */
            act = menu_press(order[i]); moved |= (order[i] & MB_DIRS) != 0; used = 1;
        }
        if (act == MA_ON) act = menu_mouse(mx, my, clicks, &used);
        if (act >= MA_CLOSE) break;
        if (act == MA_DROP && !test) { repeat = 0; prev = menu_buttons(); prev_mouse = mouse_held; }   /* what is held now does not count on the new page */
        if (used) { menu_draw(); if (!test && (hit || act == MA_DROP)) menu_mouse_rest(); }
        if (test) continue;
        if (used || ++idle >= 15) { idle = 0; menu_show(); }   /* a still picture is shown again now and then, for a window that was covered */
        plat_sleep_ms(16);
    }
    if (menu_unsaved_any()) menu_save_again();   /* what still fails stays marked for the next close */
    if (act == MA_QUIT) host_quit();
    /* the button that closed the menu must not reach the game: wait until nothing is held (2 seconds at most) */
    for (int n = 0; !test && n < 120 && menu_buttons(); n++) { plat_pump(); plat_sleep_ms(16); }
    mouse_clicks_own = 0; menu_test = NULL;
    if (!test) plat_menu_cursor(0);
    free(menu_bg); menu_bg = menu_px = NULL; menu_w = menu_h = 0;
}
