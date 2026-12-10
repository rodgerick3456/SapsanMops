/*
 * MOPS NA SAPSANE  (Pug on a Sapsan) - PSP homebrew, PSPSDK, plain C.
 * Everything is drawn by code into a software framebuffer (no textures).
 */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspge.h>
#include <psppower.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("MopsSapsan", 0, 1, 0);

typedef uint32_t u32;

#define W 480
#define H 272
#define STRIDE 512
#define PI_F 3.14159265f
#define RGB(r,g,b) (0xFF000000u | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))

static u32 fb[STRIDE * H] __attribute__((aligned(64)));

/* ------------------------------------------------------------ callbacks */
static int exit_callback(int a1, int a2, void *c) { sceKernelExitGame(); return 0; }
static int callback_thread(SceSize args, void *argp) {
    int cbid = sceKernelCreateCallback("exit_cb", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}
static void setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0) sceKernelStartThread(thid, 0, 0);
}

/* ------------------------------------------------------------ helpers */
static float frand(void) { return (float)rand() / (float)RAND_MAX; }
static int roundi(float v) { return (int)floorf(v + 0.5f); }
static float wrapf(float v, float m) { v = fmodf(v, m); if (v < 0) v += m; return v; }

static u32 mulc(u32 c, int r, int g, int b) {
    int cr = c & 255, cg = (c >> 8) & 255, cb = (c >> 16) & 255;
    return RGB((cr * r) >> 8, (cg * g) >> 8, (cb * b) >> 8);
}
static u32 dark(u32 c, int f) { return mulc(c, f, f, f); }
static u32 lerpc(u32 a, u32 b, float t) {
    int ar = a & 255, ag = (a >> 8) & 255, ab = (a >> 16) & 255;
    int br = b & 255, bg = (b >> 8) & 255, bb = (b >> 16) & 255;
    return RGB((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t), (int)(ab + (bb - ab) * t));
}
static u32 blend(u32 d, u32 s, int a) {
    int dr = d & 255, dg = (d >> 8) & 255, db = (d >> 16) & 255;
    int sr = s & 255, sg = (s >> 8) & 255, sb = (s >> 16) & 255;
    dr += ((sr - dr) * a) >> 8;
    dg += ((sg - dg) * a) >> 8;
    db += ((sb - db) * a) >> 8;
    return RGB(dr, dg, db);
}

/* time of day: 0 day, 1 sunset, 2 night */
static int phase = 0;
static const int TM[3][3] = { {256, 256, 256}, {256, 205, 180}, {62, 82, 140} };
static u32 tint(u32 c) { return mulc(c, TM[phase][0], TM[phase][1], TM[phase][2]); }

/* ------------------------------------------------------------ primitives */
static void rect(int x, int y, int w, int h, u32 c, int a) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int yy = y0; yy < y1; yy++) {
        u32 *p = &fb[yy * STRIDE + x0];
        if (a >= 255) { for (int xx = x0; xx < x1; xx++) *p++ = c; }
        else { for (int xx = x0; xx < x1; xx++) { *p = blend(*p, c, a); p++; } }
    }
}

static void circle(int cx, int cy, int r, u32 c, int a) {
    for (int y = -r; y <= r; y++) {
        int dx = (int)sqrtf((float)(r * r - y * y));
        rect(cx - dx, cy + y, dx * 2 + 1, 1, c, a);
    }
}

static void tri(int x0, int y0, int x1, int y1, int x2, int y2, u32 c, int a) {
    int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > W - 1) maxx = W - 1;
    if (maxy > H - 1) maxy = H - 1;
    int area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) return;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            int w0 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
            int w1 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
            int w2 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
            int in = (area > 0) ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0);
            if (in) {
                u32 *p = &fb[y * STRIDE + x];
                *p = (a >= 255) ? c : blend(*p, c, a);
            }
        }
    }
}

/* convex polygon, float coords */
static void poly(const float *p, int n, u32 c, int a) {
    int v[80];
    for (int i = 0; i < n * 2; i++) v[i] = roundi(p[i]);
    for (int i = 1; i < n - 1; i++)
        tri(v[0], v[1], v[i * 2], v[i * 2 + 1], v[i * 2 + 2], v[i * 2 + 3], c, a);
}

static void thickline(float x0, float y0, float x1, float y1, float w, u32 c, int a) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.001f) return;
    float nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
    float p[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
    poly(p, 4, c, a);
}

/* ------------------------------------------------------------ 5x7 font */
static const char CHARSET[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/:.,+=!";
static const unsigned char FONT[][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11},
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, {0x01,0x01,0x02,0x04,0x08,0x10,0x10},
    {0x00,0x04,0x04,0x00,0x04,0x04,0x00}, {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},
    {0x00,0x00,0x00,0x00,0x0C,0x04,0x08}, {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, {0x04,0x04,0x04,0x04,0x04,0x00,0x04}
};

static void text_raw(int x, int y, const char *s, int sc, u32 col) {
    for (; *s; s++, x += 6 * sc) {
        char ch = *s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch == ' ') continue;
        const char *p = strchr(CHARSET, ch);
        if (!p) continue;
        const unsigned char *g = FONT[p - CHARSET];
        for (int r = 0; r < 7; r++)
            for (int c = 0; c < 5; c++)
                if (g[r] & (0x10 >> c)) rect(x + c * sc, y + r * sc, sc, sc, col, 255);
    }
}
static void text(int x, int y, const char *s, int sc, u32 col) {
    int o = sc > 1 ? 2 : 1;
    text_raw(x + o, y + o, s, sc, RGB(0, 0, 0));
    text_raw(x, y, s, sc, col);
}

/* ------------------------------------------------------------ game state */
#define ROOF_Y 186
#define DOGX 205
#define DSC 1.7f

static float speed = 250.f, t_game = 0.f, risk = 0.f;
static int breed = 0, mask = 0;
static int dstate = 0; /* 0 on roof, 1 flying away, 2 gone */
static float fx, fy, fvx, fvy, frot, fspin;

static float off_tree, off_pole, off_hill, off_sl, wheel_ang;

typedef struct { float x, y, s; } Cloud;
typedef struct { float x, y, v, len; } Wind;
typedef struct { int x, y; float ph; } Star;
static Cloud clouds[6];
static Wind winds[20];
static Star stars[50];

static const char *BREED_NAMES[5] = { "PUG", "CORGI", "HUSKY", "DACHSHUND", "POODLE" };
static const char *MASK_NAMES[6] = { "NONE", "GP-5", "GP-4U", "GP-7", "PBF HAMSTER", "PMG NEREKHTA" };
static const char *PHASE_NAMES[3] = { "DAY", "SUNSET", "NIGHT" };

/* ------------------------------------------------------------ dog drawing */
typedef struct {
    float L, bh, leg, legw, hr, snout;
    u32 body, belly, legc, headc, muz, earc, eyec;
    int ear, tail;
} Breed;

static const Breed BR[5] = {
    /* pug */
    { 17, 11, 7, 3.6f, 14, 0.55f, RGB(222,190,140), RGB(235,210,165), RGB(222,190,140), RGB(222,190,140),
      RGB(70,52,46), RGB(58,44,40), RGB(20,15,15), 0, 0 },
    /* corgi */
    { 20, 10, 5, 3.8f, 12, 0.95f, RGB(226,140,52), RGB(250,245,235), RGB(250,245,235), RGB(226,140,52),
      RGB(250,245,235), RGB(226,140,52), RGB(30,20,15), 1, 1 },
    /* husky */
    { 19, 11, 10, 3.4f, 13, 1.0f, RGB(105,115,130), RGB(245,245,248), RGB(245,245,248), RGB(235,238,242),
      RGB(242,242,246), RGB(95,105,120), RGB(70,170,245), 2, 2 },
    /* dachshund */
    { 31, 7, 5, 2.8f, 9, 1.3f, RGB(112,66,36), RGB(140,90,52), RGB(112,66,36), RGB(112,66,36),
      RGB(92,54,30), RGB(80,44,24), RGB(15,10,10), 3, 3 },
    /* poodle */
    { 16, 10, 11, 2.6f, 11, 1.15f, RGB(228,176,126), RGB(240,200,160), RGB(228,176,126), RGB(228,176,126),
      RGB(215,160,110), RGB(228,176,126), RGB(20,15,15), 4, 4 }
};

static float dox, doy, dpx, dpy, dcs = 1.f, dsn = 0.f;

static void tx(float lx, float ly, float *ox, float *oy) {
    lx -= dpx; ly -= dpy;
    *ox = dox + (lx * dcs - ly * dsn) * DSC;
    *oy = doy + (lx * dsn + ly * dcs) * DSC;
}
static void dpoly(const float *p, int n, u32 c) {
    float q[40];
    for (int i = 0; i < n; i++) tx(p[i * 2], p[i * 2 + 1], &q[i * 2], &q[i * 2 + 1]);
    poly(q, n, c, 255);
}
static void dell(float cx, float cy, float rx, float ry, u32 c) {
    float p[28];
    for (int i = 0; i < 14; i++) {
        float a = i * (2.f * PI_F / 14.f);
        p[i * 2] = cx + cosf(a) * rx;
        p[i * 2 + 1] = cy + sinf(a) * ry;
    }
    dpoly(p, 14, c);
}
static void dcirc(float cx, float cy, float r, u32 c) { dell(cx, cy, r, r, c); }
static void dline(float x0, float y0, float x1, float y1, float w, u32 c) {
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 0.001f) return;
    float nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
    float p[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
    dpoly(p, 4, c);
}

static void draw_mask(int m, float hx, float hy, float hr, float L, float bh, float bcy) {
    u32 BLK = RGB(25, 25, 28);
    switch (m) {
    case 1: { /* GP-5: grey helmet-mask, round lenses, filter below */
        dcirc(hx - hr * 0.05f, hy - hr * 0.1f, hr * 1.08f, RGB(112, 118, 112));
        dell(hx + hr * 0.75f, hy + hr * 0.35f, hr * 0.75f, hr * 0.6f, RGB(100, 106, 100));
        dline(hx - hr * 0.9f, hy - hr * 0.1f, hx - hr * 0.5f, hy + hr * 0.8f, 2.f, BLK);
        dcirc(hx + hr * 0.35f, hy - hr * 0.15f, hr * 0.42f, BLK);
        dcirc(hx + hr * 0.35f, hy - hr * 0.15f, hr * 0.3f, RGB(150, 195, 205));
        dcirc(hx + hr * 0.27f, hy - hr * 0.24f, hr * 0.1f, RGB(235, 250, 255));
        float f[8] = { hx + hr * 0.25f, hy + hr * 0.8f, hx + hr * 0.85f, hy + hr * 0.8f,
                       hx + hr * 0.85f, hy + hr * 1.4f, hx + hr * 0.25f, hy + hr * 1.4f };
        dpoly(f, 4, RGB(70, 76, 70));
        dline(hx + hr * 0.25f, hy + hr * 1.05f, hx + hr * 0.85f, hy + hr * 1.05f, 1.5f, BLK);
        dline(hx + hr * 0.25f, hy + hr * 1.25f, hx + hr * 0.85f, hy + hr * 1.25f, 1.5f, BLK);
        break; }
    case 2: { /* GP-4U: green mask + long corrugated hose */
        dell(hx + hr * 0.25f, hy + hr * 0.2f, hr * 1.05f, hr * 0.95f, RGB(64, 92, 56));
        dline(hx - hr * 0.8f, hy - hr * 0.3f, hx - hr * 0.4f, hy + hr * 0.7f, 2.f, BLK);
        dcirc(hx + hr * 0.4f, hy - hr * 0.2f, hr * 0.36f, BLK);
        dcirc(hx + hr * 0.4f, hy - hr * 0.2f, hr * 0.26f, RGB(125, 155, 115));
        dcirc(hx + hr * 0.33f, hy - hr * 0.28f, hr * 0.08f, RGB(230, 250, 230));
        float sx = hx + hr * 0.55f, sy = hy + hr * 0.95f;
        float ex = L * 0.2f, ey = bcy + bh * 0.2f;
        float cx = hx - hr * 0.1f, cy = bcy + bh * 0.9f;
        for (int i = 0; i <= 14; i++) {
            float u = i / 14.f, v = 1.f - u;
            float px = v * v * sx + 2 * v * u * cx + u * u * ex;
            float py = v * v * sy + 2 * v * u * cy + u * u * ey;
            dcirc(px, py, 2.0f, (i & 1) ? RGB(52, 78, 46) : RGB(86, 118, 74));
        }
        dcirc(sx, sy, 2.8f, RGB(45, 62, 40));
        dell(ex, ey, bh * 0.45f, bh * 0.55f, RGB(70, 100, 60));
        dcirc(ex, ey, bh * 0.22f, RGB(40, 58, 36));
        break; }
    case 3: { /* GP-7: black mask, round filter on the cheek */
        dcirc(hx - hr * 0.1f, hy - hr * 0.3f, hr * 0.95f, RGB(34, 34, 38));
        dell(hx + hr * 0.2f, hy + hr * 0.15f, hr * 1.05f, hr * 0.95f, RGB(30, 30, 34));
        dline(hx - hr * 0.9f, hy - hr * 0.1f, hx - hr * 0.5f, hy + hr * 0.8f, 2.f, RGB(60, 60, 66));
        dell(hx + hr * 0.5f, hy - hr * 0.2f, hr * 0.32f, hr * 0.24f, RGB(10, 10, 12));
        dell(hx + hr * 0.5f, hy - hr * 0.2f, hr * 0.24f, hr * 0.17f, RGB(120, 145, 155));
        dcirc(hx + hr * 0.15f, hy + hr * 0.65f, hr * 0.5f, RGB(55, 58, 62));
        dcirc(hx + hr * 0.15f, hy + hr * 0.65f, hr * 0.38f, RGB(86, 90, 94));
        dcirc(hx + hr * 0.15f, hy + hr * 0.65f, hr * 0.2f, RGB(40, 42, 46));
        dcirc(hx + hr * 0.9f, hy + hr * 0.7f, hr * 0.17f, RGB(85, 90, 95));
        break; }
    case 4: { /* PBF "Hamster": grey valveless with cheeks */
        dell(hx + hr * 0.25f, hy + hr * 0.2f, hr * 1.0f, hr * 0.92f, RGB(138, 145, 138));
        dcirc(hx - hr * 0.15f, hy + hr * 0.7f, hr * 0.5f, RGB(148, 155, 148));
        dcirc(hx + hr * 0.55f, hy + hr * 0.62f, hr * 0.55f, RGB(160, 167, 160));
        dline(hx - hr * 0.85f, hy - hr * 0.2f, hx - hr * 0.5f, hy + hr * 0.6f, 2.f, RGB(70, 74, 70));
        dell(hx + hr * 0.45f, hy - hr * 0.18f, hr * 0.3f, hr * 0.2f, RGB(40, 55, 60));
        dcirc(hx + hr * 0.38f, hy - hr * 0.24f, hr * 0.06f, RGB(210, 230, 235));
        dline(hx + hr * 0.1f, hy + hr * 0.15f, hx + hr * 0.1f, hy + hr * 1.0f, 1.5f, RGB(105, 112, 105));
        break; }
    case 5: { /* PMG "Nerekhta": pale pointed nose */
        dcirc(hx - hr * 0.3f, hy - hr * 0.1f, hr * 0.95f, RGB(210, 212, 208));
        float p[10] = { hx - hr * 0.2f, hy - hr * 0.6f, hx + hr * 0.7f, hy - hr * 0.3f, hx + hr * 1.9f, hy + hr * 0.6f,
                        hx + hr * 0.7f, hy + hr * 1.0f, hx - hr * 0.2f, hy + hr * 0.9f };
        dpoly(p, 5, RGB(232, 232, 228));
        dline(hx + hr * 0.1f, hy - hr * 0.35f, hx + hr * 1.8f, hy + hr * 0.55f, 1.5f, RGB(170, 172, 168));
        dell(hx + hr * 0.4f, hy - hr * 0.1f, hr * 0.45f, hr * 0.2f, RGB(95, 125, 145));
        dcirc(hx + hr * 1.6f, hy + hr * 0.65f, hr * 0.13f, RGB(60, 62, 66));
        dline(hx - hr * 0.9f, hy - hr * 0.1f, hx - hr * 0.5f, hy + hr * 0.8f, 2.f, RGB(120, 122, 120));
        break; }
    default: break;
    }
}

static void draw_dog(int bi, int mk, float t) {
    const Breed *B = &BR[bi];
    float L = B->L, bh = B->bh, leg = B->leg, hr = B->hr, lw = B->legw * 0.5f;
    float bcy = -(leg + bh);
    float hx = L * 0.72f, hy = bcy - bh * 0.9f - hr * 0.25f;
    float wag = sinf(t * 13.f) * 2.2f;
    u32 body = B->body;

    /* tail */
    switch (B->tail) {
    case 0: {
        float cx = -L * 0.9f - 3.f, cy = bcy - bh * 0.8f - 3.f + wag * 0.2f;
        for (int i = 0; i < 10; i++) {
            float a = i * 0.6283f;
            dcirc(cx + cosf(a) * 5.f, cy + sinf(a) * 5.f, 2.5f, body);
        }
        break; }
    case 1: dell(-L * 0.95f, bcy - bh * 0.15f + wag * 0.3f, 4.f, 3.5f, body); break;
    case 2:
        dline(-L * 0.85f, bcy - bh * 0.3f, -L - 9.f, bcy - bh * 1.5f + wag, 7.f, body);
        dcirc(-L - 9.f, bcy - bh * 1.5f + wag, 4.5f, B->belly);
        break;
    case 3: dline(-L * 0.95f, bcy - bh * 0.2f, -L - 13.f, bcy - bh * 1.4f + wag, 3.f, body); break;
    default:
        dline(-L * 0.9f, bcy - bh * 0.3f, -L - 6.f, bcy - bh * 1.4f, 2.f, body);
        dcirc(-L - 8.f, bcy - bh * 1.8f + wag * 0.5f, 5.5f, body);
        break;
    }

    /* legs */
    float lxs[4] = { -L * 0.8f, -L * 0.55f, L * 0.5f, L * 0.76f };
    for (int i = 0; i < 4; i++) {
        u32 lc = (i == 0 || i == 2) ? dark(B->legc, 190) : B->legc;
        float x = lxs[i];
        float q[8] = { x - lw, bcy, x + lw, bcy, x + lw, -1.f, x - lw, -1.f };
        dpoly(q, 4, lc);
        dell(x + lw * 0.4f, -1.5f, lw * 1.5f, 2.3f, lc);
    }

    /* body */
    dell(0, bcy, L, bh, body);
    dell(0, bcy + bh * 0.45f, L * 0.85f, bh * 0.5f, B->belly);
    if (bi == 1 || bi == 2) dell(L * 0.62f, bcy + bh * 0.1f, L * 0.38f, bh * 0.9f, B->belly);
    dell(L * 0.58f, bcy - bh * 0.55f, bh * 0.8f, bh * 0.9f, body);

    if (bi == 4) { /* curly poodle bumps */
        for (int i = 0; i < 12; i++) {
            float a = i * 0.5236f;
            dcirc(cosf(a) * L * 0.92f, bcy + sinf(a) * bh * 0.92f, 4.8f, body);
        }
        for (int i = 0; i < 4; i++) dcirc(lxs[i], -5.f, 4.2f, body);
        dcirc(L * 0.6f, bcy - bh * 0.9f, 6.f, body);
        for (int i = 0; i < 8; i++) {
            float a = i * 0.7854f;
            dcirc(hx + cosf(a) * hr * 0.85f, hy + sinf(a) * hr * 0.85f, hr * 0.38f, body);
        }
    }

    /* head */
    dcirc(hx, hy, hr, B->headc);
    if (bi == 2) dell(hx - hr * 0.15f, hy - hr * 0.45f, hr * 0.85f, hr * 0.5f, body);

    /* ears */
    switch (B->ear) {
    case 0: {
        float e[8] = { hx - hr * 0.55f, hy - hr * 0.55f, hx + hr * 0.1f, hy - hr * 0.95f,
                       hx + hr * 0.25f, hy - hr * 0.2f, hx - hr * 0.3f, hy + hr * 0.15f };
        dpoly(e, 4, B->earc);
        break; }
    case 1: {
        float e1[6] = { hx - hr * 0.95f, hy - hr * 0.35f, hx - hr * 0.8f, hy - hr * 2.05f, hx - hr * 0.05f, hy - hr * 0.7f };
        float e2[6] = { hx - hr * 0.55f, hy - hr * 0.4f, hx - hr * 0.4f, hy - hr * 2.1f, hx + hr * 0.35f, hy - hr * 0.7f };
        float in[6] = { hx - hr * 0.42f, hy - hr * 0.6f, hx - hr * 0.35f, hy - hr * 1.65f, hx + hr * 0.1f, hy - hr * 0.78f };
        dpoly(e1, 3, dark(B->earc, 200));
        dpoly(e2, 3, B->earc);
        dpoly(in, 3, RGB(240, 170, 160));
        break; }
    case 2: {
        float e1[6] = { hx - hr * 0.95f, hy - hr * 0.3f, hx - hr * 0.8f, hy - hr * 1.7f, hx - hr * 0.1f, hy - hr * 0.7f };
        float e2[6] = { hx - hr * 0.6f, hy - hr * 0.35f, hx - hr * 0.4f, hy - hr * 1.75f, hx + hr * 0.3f, hy - hr * 0.72f };
        float in[6] = { hx - hr * 0.45f, hy - hr * 0.6f, hx - hr * 0.38f, hy - hr * 1.4f, hx + hr * 0.05f, hy - hr * 0.78f };
        dpoly(e1, 3, dark(B->earc, 200));
        dpoly(e2, 3, B->earc);
        dpoly(in, 3, RGB(225, 190, 190));
        break; }
    case 3: {
        float e[8] = { hx - hr * 0.4f, hy - hr * 0.6f, hx + hr * 0.4f, hy - hr * 0.5f,
                       hx + hr * 0.3f, hy + hr * 1.2f, hx - hr * 0.5f, hy + hr * 1.0f };
        dpoly(e, 4, B->earc);
        break; }
    default:
        dell(hx - hr * 0.75f, hy + hr * 0.25f, hr * 0.5f, hr * 0.85f, body);
        dcirc(hx - hr * 0.1f, hy - hr * 0.95f, hr * 0.62f, body);
        break;
    }

    /* muzzle, nose, eye */
    float mcx = hx + hr * (0.45f + B->snout * 0.45f), mrx = hr * B->snout;
    dell(mcx, hy + hr * 0.3f, mrx, hr * (bi == 0 ? 0.5f : 0.4f), B->muz);
    dell(mcx + mrx * 0.85f, hy + hr * 0.18f, hr * 0.2f, hr * 0.16f, RGB(15, 12, 12));
    if (bi == 2) {
        dcirc(hx + hr * 0.3f, hy - hr * 0.2f, hr * 0.22f, B->eyec);
        dcirc(hx + hr * 0.33f, hy - hr * 0.2f, hr * 0.1f, RGB(10, 10, 10));
    } else {
        dcirc(hx + hr * 0.3f, hy - hr * 0.2f, hr * 0.2f, B->eyec);
        dcirc(hx + hr * 0.26f, hy - hr * 0.26f, hr * 0.06f, RGB(255, 255, 255));
    }
    if (mk == 0)
        dell(mcx + mrx * 0.2f, hy + hr * 0.72f + sinf(t * 12.f) * 0.8f, hr * 0.2f, hr * 0.32f, RGB(240, 110, 130));

    draw_mask(mk, hx, hy, hr, L, bh, bcy);
}

/* ------------------------------------------------------------ world */
static void init_world(void) {
    srand(12345);
    for (int i = 0; i < 6; i++) {
        clouds[i].x = frand() * W;
        clouds[i].y = 16 + frand() * 70;
        clouds[i].s = 0.8f + frand() * 1.0f;
    }
    for (int i = 0; i < 20; i++) {
        winds[i].x = frand() * W;
        winds[i].y = 16 + frand() * 236;
        winds[i].v = frand() * 3.f;
        winds[i].len = 0;
    }
    for (int i = 0; i < 50; i++) {
        stars[i].x = rand() % W;
        stars[i].y = rand() % 150;
        stars[i].ph = frand() * 6.28f;
    }
}

static const u32 SKY_T[3] = { RGB(70, 150, 235), RGB(95, 55, 135), RGB(4, 6, 24) };
static const u32 SKY_B[3] = { RGB(175, 220, 250), RGB(255, 150, 70), RGB(22, 28, 64) };
static const u32 CLOUD_C[3] = { RGB(252, 252, 255), RGB(255, 196, 170), RGB(48, 58, 105) };

static void draw_sky(float t) {
    for (int y = 0; y < H; y++) {
        float k = y / 190.f;
        if (k > 1.f) k = 1.f;
        u32 c = lerpc(SKY_T[phase], SKY_B[phase], k);
        u32 *p = &fb[y * STRIDE];
        for (int x = 0; x < W; x++) p[x] = c;
    }
    if (phase == 0) {
        circle(300, 48, 34, RGB(255, 250, 210), 50);
        circle(300, 48, 20, RGB(255, 244, 160), 255);
    } else if (phase == 1) {
        circle(330, 160, 46, RGB(255, 190, 90), 60);
        circle(330, 160, 28, RGB(255, 165, 60), 255);
    } else {
        for (int i = 0; i < 50; i++) {
            float b = 0.5f + 0.5f * sinf(t * 3.f + stars[i].ph);
            int a = 90 + (int)(b * 165);
            rect(stars[i].x, stars[i].y, 2, 2, RGB(255, 255, 240), a);
        }
        circle(70, 48, 16, RGB(235, 235, 215), 255);
        circle(64, 43, 3, RGB(205, 205, 188), 255);
        circle(76, 54, 4, RGB(205, 205, 188), 255);
    }
}

static void draw_clouds(void) {
    u32 c = CLOUD_C[phase];
    for (int i = 0; i < 6; i++) {
        Cloud *cl = &clouds[i];
        float s = cl->s;
        int x = (int)cl->x, y = (int)cl->y;
        circle(x, y, (int)(12 * s), c, 255);
        circle(x + (int)(17 * s), y - (int)(8 * s), (int)(15 * s), c, 255);
        circle(x + (int)(35 * s), y - (int)(1 * s), (int)(12 * s), c, 255);
        rect(x, y, (int)(35 * s), (int)(12 * s), c, 255);
    }
}

static void draw_hills(void) {
    u32 far = tint(RGB(150, 188, 205)), near = tint(RGB(108, 165, 120));
    for (int x = 0; x < W; x++) {
        float h = 38.f + sinf((x + off_hill * 0.5f) * 0.009f) * 16.f + sinf((x + off_hill * 0.5f) * 0.023f) * 7.f;
        rect(x, 168 - (int)h, 1, (int)h, far, 255);
    }
    for (int x = 0; x < W; x++) {
        float h = 20.f + sinf((x + off_hill) * 0.012f) * 12.f + sinf((x + off_hill) * 0.031f) * 6.f;
        rect(x, 168 - (int)h, 1, (int)h, near, 255);
    }
    rect(0, 168, W, 90, tint(RGB(88, 150, 72)), 255);
}

static const int TREE_X[12] = { 30, 120, 200, 300, 380, 470, 560, 650, 730, 820, 880, 930 };

static void draw_trees(void) {
    for (int i = 0; i < 12; i++) {
        float sx = wrapf(TREE_X[i] - off_tree, 960.f);
        if (sx > 920.f) sx -= 960.f;
        if (sx > W + 30) continue;
        int x = (int)sx, h = 30 + (i * 7) % 18;
        if (i % 3 == 0) {
            int r = 11 + (i % 4) * 2;
            rect(x - 2, 168, 4, 16, tint(RGB(90, 60, 40)), 255);
            circle(x, 164 - r / 2, r, tint(RGB(62, 140, 62)), 255);
            circle(x - r / 3, 160 - r / 2, r / 2, tint(RGB(80, 160, 76)), 255);
        } else {
            rect(x - 2, 176, 4, 8, tint(RGB(90, 60, 40)), 255);
            tri(x - 14, 180, x + 14, 180, x, 180 - h, tint(RGB(30, 100, 52)), 255);
            tri(x - 10, 180 - h * 4 / 10, x + 10, 180 - h * 4 / 10, x, 180 - h - 8, tint(RGB(40, 120, 62)), 255);
        }
    }
}

static void draw_poles(void) {
    u32 wire = tint(RGB(35, 35, 40)), pc = tint(RGB(150, 152, 158));
    rect(0, 97, W, 1, wire, 255);
    rect(0, 105, W, 1, wire, 255);
    float base = wrapf(off_pole, 150.f);
    for (int i = 0; i < 5; i++) {
        int x = (int)(i * 150 - base);
        if (x < -20 || x > W + 20) continue;
        rect(x - 2, 92, 4, 92, pc, 255);
        rect(x - 15, 94, 31, 3, pc, 255);
        rect(x - 13, 97, 2, 5, tint(RGB(200, 200, 205)), 255);
        rect(x + 11, 97, 2, 5, tint(RGB(200, 200, 205)), 255);
    }
}

static void draw_track(float t) {
    rect(0, 253, W, H - 253, tint(RGB(112, 106, 100)), 255);
    float so = wrapf(off_sl, 44.f);
    for (int i = -1; i < 12; i++) rect((int)(i * 44 - so), 253, 18, 8, tint(RGB(72, 52, 42)), 255);
    for (int i = 0; i < 30; i++) {
        int sx = (int)wrapf(i * 53.f - off_sl, 500.f) - 10;
        rect(sx, 262 + (i * 5) % 9, 3, 2, tint(RGB(150, 144, 138)), 255);
    }
    rect(0, 250, W, 3, tint(RGB(175, 175, 182)), 255);
}

static void draw_train(int o, float t) {
    u32 white = tint(RGB(238, 240, 244)), grey = tint(RGB(138, 144, 152));
    u32 red = tint(RGB(205, 32, 48)), roof = tint(RGB(190, 195, 202)), dk = tint(RGB(40, 44, 52));
    u32 win = (phase == 2) ? RGB(255, 222, 120) : tint(RGB(35, 50, 80));

    /* bogies and wheels */
    rect(40, 238 + o, 90, 8, dk, 255);
    rect(240, 238 + o, 90, 8, dk, 255);
    int wx[4] = { 62, 108, 262, 308 };
    for (int i = 0; i < 4; i++) {
        circle(wx[i], 244 + o, 6, RGB(28, 28, 32), 255);
        thickline(wx[i], 244 + o, wx[i] + cosf(wheel_ang + i) * 5, 244 + o + sinf(wheel_ang + i) * 5, 1.5f, RGB(190, 190, 195), 255);
    }

    /* body */
    rect(0, ROOF_Y + o, 330, 52, white, 255);
    rect(0, ROOF_Y + o, 330, 5, roof, 255);
    float nose[10] = { 330, ROOF_Y + o, 372, 195 + o, 408, 222 + o, 408, 238 + o, 330, 238 + o };
    poly(nose, 5, white, 255);
    rect(0, 222 + o, 408, 5, red, 255);
    rect(0, 227 + o, 408, 11, grey, 255);

    /* windows */
    for (int c = 0; c < 3; c++)
        for (int x = c * 110 + 8; x + 18 < c * 110 + 104; x += 26)
            rect(x, 199 + o, 18, 15, win, 255);
    rect(106, ROOF_Y + o, 4, 52, dk, 255);
    rect(216, ROOF_Y + o, 4, 52, dk, 255);

    /* cab window + headlight */
    float cab[8] = { 345, 195 + o, 370, 200 + o, 392, 214 + o, 345, 214 + o };
    poly(cab, 4, (phase == 2) ? RGB(255, 222, 120) : tint(RGB(30, 45, 70)), 255);
    circle(404, 224 + o, 4, RGB(255, 250, 200), 255);

    /* livery text */
    for (int c = 0; c < 3; c++) text_raw(c * 110 + 30, 229 + o, "SAPSAN", 1, RGB(255, 255, 255));

    /* roof gear */
    thickline(50, ROOF_Y + o, 64, ROOF_Y - 16 + o, 2.5f, dk, 255);
    thickline(64, ROOF_Y - 16 + o, 78, ROOF_Y + o, 2.5f, dk, 255);
    rect(54, ROOF_Y - 18 + o, 22, 2, dk, 255);
    rect(44, ROOF_Y - 3 + o, 40, 3, dk, 255);
    rect(118, ROOF_Y - 4 + o, 34, 4, roof, 255);
    rect(260, ROOF_Y - 4 + o, 34, 4, roof, 255);
}

static void draw_wind(void) {
    if (speed < 30.f) return;
    int a = (int)(speed * 0.7f);
    if (a > 200) a = 200;
    for (int i = 0; i < 20; i++) {
        Wind *w = &winds[i];
        int len = (int)(6 + speed * (0.15f + 0.05f * w->v));
        rect((int)w->x, (int)w->y, len, (i & 1) ? 2 : 1, RGB(255, 255, 255), a);
    }
}

static void draw_night_beam(void) {
    if (phase != 2) return;
    tri(408, 224, 480, 175, 480, 270, RGB(255, 245, 190), 80);
    tri(408, 224, 480, 205, 480, 243, RGB(255, 250, 215), 70);
    circle(408, 224, 16, RGB(255, 240, 170), 60);
    circle(408, 224, 9, RGB(255, 250, 210), 90);
}

/* ------------------------------------------------------------ HUD */
static void draw_hud(void) {
    char buf[48];
    /* info panel */
    rect(4, 4, 236, 70, RGB(0, 0, 0), 140);
    sprintf(buf, "BREED: %s", BREED_NAMES[breed]);
    text(10, 8, buf, 2, RGB(255, 255, 255));
    sprintf(buf, "MASK: %s", MASK_NAMES[mask]);
    text(10, 24, buf, 2, RGB(255, 255, 255));
    sprintf(buf, "TIME: %s", PHASE_NAMES[phase]);
    text(10, 40, buf, 2, RGB(255, 255, 255));
    text(10, 60, "WIND RISK", 1, RGB(255, 255, 255));
    float fr = risk / 0.55f;
    if (fr > 1.f) fr = 1.f;
    rect(70, 59, 100, 8, RGB(30, 30, 30), 255);
    rect(70, 59, (int)(100 * fr), 8, lerpc(RGB(60, 220, 80), RGB(255, 50, 40), fr), 255);

    /* speedometer */
    int cx = 432, cy = 52;
    circle(cx, cy, 43, RGB(0, 0, 0), 150);
    for (int i = 0; i <= 14; i++) {
        float ang = (135.f + 270.f * i / 14.f) * PI_F / 180.f;
        float ca = cosf(ang), sa = sinf(ang);
        int sp = i * 25;
        u32 c = (sp >= 250) ? RGB(235, 50, 40) : (sp >= 225 ? RGB(255, 170, 40) : RGB(230, 230, 230));
        float r0 = (i % 2 == 0) ? 31.f : 35.f;
        thickline(cx + ca * r0, cy + sa * r0, cx + ca * 40.f, cy + sa * 40.f, 2.f, c, 255);
    }
    float na = (135.f + 270.f * (speed / 350.f)) * PI_F / 180.f;
    thickline(cx, cy, cx + cosf(na) * 30.f, cy + sinf(na) * 30.f, 3.f, RGB(255, 70, 50), 255);
    circle(cx, cy, 4, RGB(240, 240, 240), 255);
    sprintf(buf, "%d", (int)speed);
    text(cx - (int)strlen(buf) * 6, cy + 10, buf, 2, RGB(255, 255, 255));
    text(cx - 12, cy + 27, "KM/H", 1, RGB(200, 220, 255));

    /* bottom hint strip */
    rect(0, 262, W, 10, RGB(0, 0, 0), 170);
    text_raw(6, 264, "UP/DN,L1/R1:SPEED  LEFT/RIGHT:BREED  SQ:MASK  TRI:TIME  X/START:RESPAWN", 1, RGB(230, 230, 230));

    if (dstate == 2) {
        if (((int)(t_game * 3.f)) & 1) text(141, 96, "BLOWN AWAY!", 3, RGB(255, 80, 70));
        text(144, 130, "PRESS X OR START", 2, RGB(255, 255, 255));
    }
}

/* ------------------------------------------------------------ main */
static void present(int *page, void *vram_hw, void *vram_unc) {
    size_t sz = (size_t)STRIDE * H * 4;
    memcpy((char *)vram_unc + (size_t)(*page) * sz, fb, sz);
    sceDisplaySetFrameBuf((char *)vram_hw + (size_t)(*page) * sz, STRIDE, PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    *page ^= 1;
}

int main(void) {
    setup_callbacks();
    scePowerSetClockFrequency(333, 333, 166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    sceDisplaySetMode(0, W, H);

    void *vram_hw = sceGeEdramGetAddr();
    void *vram_unc = (void *)((uintptr_t)vram_hw | 0x40000000);
    int page = 0;

    init_world();

    SceCtrlData pad;
    unsigned last = 0;
    SceInt64 lastT = sceKernelGetSystemTimeWide();

    while (1) {
        SceInt64 now = sceKernelGetSystemTimeWide();
        float dt = (float)(now - lastT) / 1000000.f;
        lastT = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;
        t_game += dt;

        /* ---- input ---- */
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned b = pad.Buttons, pr = b & ~last;
        last = b;
        if (b & (PSP_CTRL_UP | PSP_CTRL_RTRIGGER)) speed += 90.f * dt;
        if (b & (PSP_CTRL_DOWN | PSP_CTRL_LTRIGGER)) speed -= 90.f * dt;
        if (speed < 0.f) speed = 0.f;
        if (speed > 350.f) speed = 350.f;
        if (pr & PSP_CTRL_LEFT) breed = (breed + 4) % 5;
        if (pr & PSP_CTRL_RIGHT) breed = (breed + 1) % 5;
        if (pr & PSP_CTRL_SQUARE) mask = (mask + 1) % 6;
        if (pr & PSP_CTRL_TRIANGLE) phase = (phase + 1) % 3;
        if (pr & (PSP_CTRL_CROSS | PSP_CTRL_START)) dstate = 0;

        /* ---- update ---- */
        off_tree += speed * 1.1f * dt;
        off_pole += speed * 2.2f * dt;
        off_hill += speed * 0.2f * dt;
        off_sl += speed * 3.2f * dt;
        wheel_ang += speed * 0.08f * dt;

        for (int i = 0; i < 6; i++) {
            clouds[i].x -= (6.f + speed * 0.12f) * dt;
            if (clouds[i].x < -90.f * clouds[i].s) {
                clouds[i].x = W + 20;
                clouds[i].y = 16 + frand() * 70;
            }
        }
        for (int i = 0; i < 20; i++) {
            winds[i].x -= speed * (3.5f + winds[i].v) * dt;
            int len = (int)(6 + speed * (0.15f + 0.05f * winds[i].v));
            if (winds[i].x + len < 0) {
                winds[i].x = W + frand() * 120.f;
                winds[i].y = 16 + frand() * 236;
                winds[i].v = frand() * 3.f;
            }
        }

        risk = 0.f;
        if (speed > 180.f) {
            float u = (speed - 180.f) / 170.f;
            risk = 0.02f + u * u * 0.5f;
        }
        float lean = -(speed / 350.f) * 0.2f;
        if (dstate == 0) {
            if (frand() < risk * dt) {
                dstate = 1;
                fx = DOGX;
                fy = ROOF_Y - 22 * DSC;
                fvx = -(220.f + speed * 1.6f);
                fvy = -(90.f + speed * 0.35f);
                frot = lean;
                fspin = -(5.f + speed * 0.03f);
            }
        } else if (dstate == 1) {
            fvy += 320.f * dt;
            fx += fvx * dt;
            fy += fvy * dt;
            frot += fspin * dt;
            if (fx < -100.f || fy > H + 100) dstate = 2;
        }

        /* ---- render ---- */
        float amp = speed / 350.f * 2.4f;
        int tsh = roundi(sinf(t_game * 53.f) * amp * 0.5f);
        float jit = sinf(t_game * 47.f) * amp + sinf(t_game * 29.f) * amp * 0.5f;

        draw_sky(t_game);
        draw_clouds();
        draw_hills();
        draw_trees();
        draw_poles();
        draw_track(t_game);
        draw_train(tsh, t_game);

        if (dstate == 0) {
            dpx = 0; dpy = 0;
            dox = DOGX; doy = ROOF_Y + tsh + jit;
            dcs = cosf(lean); dsn = sinf(lean);
            draw_dog(breed, mask, t_game);
        } else if (dstate == 1) {
            dpx = 0; dpy = -22.f;
            dox = fx; doy = fy;
            dcs = cosf(frot); dsn = sinf(frot);
            draw_dog(breed, mask, t_game);
        }

        draw_wind();
        draw_night_beam();
        draw_hud();
        present(&page, vram_hw, vram_unc);
    }
    return 0;
}
