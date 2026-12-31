/* Drawing for the in-game menu (host_menu.h, its only user): shapes with smooth edges and text, into a CPU picture of
   the window's size. Text is a TrueType font of the system, drawn by stb_truetype on every platform; without one, the
   small built-in font (font8x8.h) enlarged. The same file is in the N2O project. */
#include "font8x8.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

/* Positions are in units of 1/720 of the window's height (less in a narrow window), from the corner of the centred
   content area. Colours are 0xRRGGBB, as in the picture. */
#define C_TEXT 0xd6dae2
#define C_DIM 0xb4bac6
#define C_WHITE 0xf4f5f7
#define C_DARK 0x101218
#define C_OFF 0x59606e
#define C_PANEL 0x1d2230
#define C_WARN 0xff8c82         /* on dark */
#define C_WARN_DARK 0xb02028    /* on the white row */
static u32 *paint_px; static int paint_w, paint_h;       /* the picture being drawn */
static float paint_unit = 1, paint_ox, paint_oy;         /* pixels per unit; the content area's corner in units */

static void paint_layout(int w, int h, float *u, float *ox, float *oy, float *cw) {   /* unit, corner, width of the content */
    *u = (float)h / 720; if (*u > (float)w / 900) *u = (float)w / 900;
    float vw = (float)w / *u; *cw = vw - 80 < 1120 ? vw - 80 : 1120;
    *ox = (vw - *cw) / 2; *oy = ((float)h / *u - 720) / 2;
}
static inline void paint_blend(u32 *d, u32 c, int a) {   /* a: 0..255 */
    if (a <= 0) return;
    if (a >= 255) { *d = c; return; }
    u32 o = 0;
    for (int s = 0; s < 24; s += 8) o |= (u32)(((int)(c >> s & 255) * a + (int)(*d >> s & 255) * (255 - a) + 127) / 255) << s;
    *d = o;
}
static inline int paint_cover(float d) { return d < -0.5f ? 255 : d > 0.5f ? 0 : (int)((0.5f - d) * 255 + 0.5f); }   /* d: distance to the edge, negative inside */
static void paint_clip(float x0, float y0, float x1, float y1, int b[4]) {   /* the pixels a shape can touch */
    b[0] = (int)floorf(x0) - 1; b[1] = (int)floorf(y0) - 1; b[2] = (int)ceilf(x1) + 1; b[3] = (int)ceilf(y1) + 1;
    if (b[0] < 0) b[0] = 0;
    if (b[1] < 0) b[1] = 0;
    if (b[2] > paint_w) b[2] = paint_w;
    if (b[3] > paint_h) b[3] = paint_h;
}
/* a rectangle with corners of radius r, filled, or only its edge (ring units thick) */
static void paint_box(float x, float y, float w, float h, float r, float ring, u32 c) {
    float u = paint_unit, x0 = (paint_ox + x) * u, y0 = (paint_oy + y) * u, hw = w * u / 2, hh = h * u / 2, cx = x0 + hw, cy = y0 + hh;
    int b[4]; paint_clip(x0, y0, x0 + 2 * hw, y0 + 2 * hh, b);
    r *= u; ring *= u;
    for (int j = b[1]; j < b[3]; j++) for (int i = b[0]; i < b[2]; i++) {
        float qx = fabsf(i + 0.5f - cx) - (hw - r), qy = fabsf(j + 0.5f - cy) - (hh - r);
        float ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
        float d = sqrtf(ax * ax + ay * ay) + (in < 0 ? in : 0) - r;
        if (ring > 0) d = fabsf(d + ring / 2) - ring / 2;
        paint_blend(&paint_px[(size_t)j * paint_w + i], c, paint_cover(d));
    }
}
static void paint_circle(float cx, float cy, float r, float ring, u32 c) { paint_box(cx - r, cy - r, 2 * r, 2 * r, r, ring, c); }
/* a line with round ends */
static void paint_line(float xa, float ya, float xb, float yb, float thick, u32 c) {
    float u = paint_unit, ax = (paint_ox + xa) * u, ay = (paint_oy + ya) * u, bx = (paint_ox + xb) * u, by = (paint_oy + yb) * u, r = thick * u / 2;
    float vx = bx - ax, vy = by - ay, len = vx * vx + vy * vy;
    int b[4]; paint_clip((ax < bx ? ax : bx) - r, (ay < by ? ay : by) - r, (ax > bx ? ax : bx) + r, (ay > by ? ay : by) + r, b);
    for (int j = b[1]; j < b[3]; j++) for (int i = b[0]; i < b[2]; i++) {
        float qx = i + 0.5f - ax, qy = j + 0.5f - ay, t = len > 0 ? (qx * vx + qy * vy) / len : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t; qx -= vx * t; qy -= vy * t;
        paint_blend(&paint_px[(size_t)j * paint_w + i], c, paint_cover(sqrtf(qx * qx + qy * qy) - r));
    }
}
static void paint_arrow(float x, float cy, int dir, u32 c) {   /* 6 units wide from x; dir -1 points left, 1 right */
    float tip = dir > 0 ? x + 6 : x, end = dir > 0 ? x : x + 6;
    paint_line(end, cy - 6, tip, cy, 2.2f, c); paint_line(tip, cy, end, cy + 6, 2.2f, c);
}

/* ---- text ---- */
enum { F_TITLE, F_BODY, F_BOLD, F_SMALL, F_N };
static const struct { int size, bold, line; } paint_font[F_N] = { { 40, 1, 53 }, { 23, 0, 31 }, { 23, 1, 31 }, { 18, 0, 24 } };   /* line: a paragraph's */
enum { LEFT, RIGHT, CENTRE };
typedef struct { stbtt_fontinfo info; int ok; } PaintFace;
static PaintFace paint_face[2];     /* regular, bold; they stay in memory once loaded */
static float paint_fit = 1;         /* the menu is laid out for Segoe UI; other fonts are wider and drawn a little smaller */
static int paint_load(PaintFace *ft, const char *path) {   /* only the system's own font files (stb_truetype trusts them) */
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    unsigned char *d = n > 4096 && n < (64 << 20) && fseek(f, 0, SEEK_SET) == 0 ? malloc((size_t)n) : NULL;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    if (!d) return 0;
    int at = stbtt_GetFontOffsetForIndex(d, 0);
    if (at < 0 || !stbtt_InitFont(&ft->info, d, at)) { free(d); return 0; }
    return ft->ok = 1;
}
static void paint_fonts(void) {
    static int done;
    if (done) return;
    done = 1;
#ifdef _WIN32
    static const char *const names[2][3] = { { "segoeui.ttf", "tahoma.ttf", "arial.ttf" }, { "seguisb.ttf", "segoeuib.ttf", "arialbd.ttf" } };
    const char *win = getenv("SystemRoot"); char path[600];
    for (int b = 0; b < 2; b++) for (int i = 0; i < 3 && !paint_face[b].ok; i++) {
        snprintf(path, sizeof path, "%s\\Fonts\\%s", win && *win ? win : "C:\\Windows", names[b][i]);
        paint_load(&paint_face[b], path);
        if (paint_face[b].ok && i == 2) paint_fit = 0.95f;
    }
#else
    static const char *const names[2][7] = {
        { "truetype/dejavu/DejaVuSans.ttf", "TTF/DejaVuSans.ttf", "dejavu-sans-fonts/DejaVuSans.ttf", "noto/NotoSans-Regular.ttf",
          "truetype/noto/NotoSans-Regular.ttf", "truetype/liberation/LiberationSans-Regular.ttf", "liberation-sans/LiberationSans-Regular.ttf" },
        { "truetype/dejavu/DejaVuSans-Bold.ttf", "TTF/DejaVuSans-Bold.ttf", "dejavu-sans-fonts/DejaVuSans-Bold.ttf", "noto/NotoSans-Bold.ttf",
          "truetype/noto/NotoSans-Bold.ttf", "truetype/liberation/LiberationSans-Bold.ttf", "liberation-sans/LiberationSans-Bold.ttf" } };
    paint_fit = 0.9f;
    for (int b = 0; b < 2; b++) {
        char path[1024];
        for (int i = 0; i < 7 && !paint_face[b].ok; i++) { snprintf(path, sizeof path, "/usr/share/fonts/%s", names[b][i]); paint_load(&paint_face[b], path); }
        FILE *p = paint_face[b].ok ? NULL : popen(b ? "fc-match -f '%{file}' sans:bold 2>/dev/null" : "fc-match -f '%{file}' sans 2>/dev/null", "r");
        if (p) { size_t n = fread(path, 1, sizeof path - 1, p); path[n] = 0; pclose(p); if (n) paint_load(&paint_face[b], path); }
    }
#endif
    { const char *t = getenv("DMRECOMP_GFX_TEST"); if (t && strstr(t, "nofont")) paint_face[0].ok = paint_face[1].ok = 0; }   /* a test hook */
    if (!paint_face[0].ok) fprintf(stderr, "[menu] no TrueType font found; the menu uses its built-in one\n");
}
static const PaintFace *paint_face_of(int f) { return paint_face[0].ok && paint_font[f].bold && paint_face[1].ok ? &paint_face[1] : &paint_face[0]; }
static int paint_char(const char **s) {   /* the next UTF-8 character; a broken one gives '?' */
    const unsigned char *p = (const unsigned char *)*s; int c = *p++, n = c < 0x80 ? 0 : c >> 5 == 6 ? 1 : c >> 4 == 14 ? 2 : c >> 3 == 30 ? 3 : -1;
    if (n > 0) c &= 0x3f >> n;
    for (int i = 0; i < n; i++) { if ((*p & 0xc0) != 0x80) { n = -1; break; } c = c << 6 | (*p++ & 0x3f); }
    *s = (const char *)p;
    return n < 0 ? '?' : c;
}
static float text_px(int f) { return paint_font[f].size * paint_unit * paint_fit; }
static float text_adv(int f, int c, int next) {   /* how far the pen moves over c, in pixels */
    const PaintFace *ft = paint_face_of(f);
    if (!ft->ok) return text_px(f) * 0.6f;
    int adv, lsb; stbtt_GetCodepointHMetrics(&ft->info, c, &adv, &lsb);
    if (next) adv += stbtt_GetCodepointKernAdvance(&ft->info, c, next);
    return adv * stbtt_ScaleForMappingEmToPixels(&ft->info, text_px(f));
}
static float text_w(int f, const char *s) {   /* in units */
    float w = 0;
    for (int c = *s ? paint_char(&s) : 0, next; c; c = next) { next = *s ? paint_char(&s) : 0; w += text_adv(f, c, next); }
    return ceilf(w) / paint_unit;
}
static void text_glyph(int f, int c, float x, float top, float h, int clip0, int clip1, u32 col) {   /* in pixels; the line is centred in top .. top + h */
    const PaintFace *ft = paint_face_of(f);
    if (!ft->ok) {   /* the built-in font: one dot of its 8 x 8 grid over a cell */
        float px = text_px(f), cw = px * 0.6f, chh = px * 0.8f, y = top + (h - chh) / 2;
        if (c < 32 || c > 126) c = '?';
        for (int j = 0; j < (int)chh; j++) for (int i = 0; i < (int)cw; i++) {
            int dx = (int)x + i, dy = (int)y + j;
            if (font8x8[c - 32][(int)(j * 8 / chh) & 7] >> ((int)(i * 8 / cw) & 7) & 1 && dx >= clip0 && dx < clip1 && dy >= 0 && dy < paint_h)
                paint_px[(size_t)dy * paint_w + dx] = col;
        }
        return;
    }
    float sc = stbtt_ScaleForMappingEmToPixels(&ft->info, text_px(f));
    int asc, desc, gap, gw, gh, xo, yo; stbtt_GetFontVMetrics(&ft->info, &asc, &desc, &gap);
    int base = (int)floorf(top + (h - (asc - desc) * sc) / 2 + asc * sc + 0.5f), ix = (int)floorf(x);
    unsigned char *bm = stbtt_GetCodepointBitmapSubpixel(&ft->info, sc, sc, x - ix, 0, c, &gw, &gh, &xo, &yo);
    if (!bm) return;   /* a space */
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
        int dx = ix + xo + i, dy = base + yo + j;
        if (dx >= clip0 && dx < clip1 && dy >= 0 && dy < paint_h) paint_blend(&paint_px[(size_t)dy * paint_w + dx], col, bm[j * gw + i]);
    }
    stbtt_FreeBitmap(bm, NULL);
}
/* one line in the box x, y, w, h (units), centred up and down; too long for it: cut, with "..." */
static void text(int f, const char *s, float x, float y, float w, float h, int how, u32 c) {
    char cut[160];
    if (!s[0] || w <= 0) return;
    float tw = text_w(f, s);
    if (tw > w + 1) {
        size_t n = strlen(s); if (n > sizeof cut - 4) n = sizeof cut - 4;
        do {
            while (n > 0 && ((unsigned char)s[n] & 0xc0) == 0x80) n--;   /* not inside a UTF-8 character */
            snprintf(cut, sizeof cut, "%.*s...", (int)n, s);
        } while ((tw = text_w(f, cut)) > w && n && n--);
        s = cut;
    }
    float u = paint_unit, x0 = (paint_ox + x) * u, pen = x0 + (how == RIGHT ? w - tw : how == CENTRE ? (w - tw) / 2 : 0) * u;
    int c0 = (int)x0 - 2, c1 = (int)(x0 + w * u) + 3;
    if (c0 < 0) c0 = 0;
    if (c1 > paint_w) c1 = paint_w;
    for (int ch = paint_char(&s), next; ch; ch = next) {
        next = *s ? paint_char(&s) : 0;
        text_glyph(f, ch, pen, (paint_oy + y) * u, h * u, c0, c1, c);
        pen += text_adv(f, ch, next);
    }
}
/* a paragraph w wide, broken at spaces; draw 0 only measures. Returns its height */
static float para(int f, const char *s, float x, float y, float w, u32 c, int draw) {
    float y0 = y, lh = (float)paint_font[f].line; char ln[160];
    while (*s) {
        size_t best = 0, k = 0;
        for (;;) {
            while (s[k] && s[k] != ' ') k++;
            if (k >= sizeof ln) break;
            memcpy(ln, s, k); ln[k] = 0;
            if (best && text_w(f, ln) > w) break;
            best = k;
            if (!s[k]) break;
            k++;
        }
        if (!best) best = sizeof ln - 1;   /* one endless word */
        memcpy(ln, s, best); ln[best] = 0;
        if (draw) text(f, ln, x, y, w + 1, lh, LEFT, c);
        for (s += best; *s == ' ';) s++;
        y += lh;
    }
    return y - y0;
}
