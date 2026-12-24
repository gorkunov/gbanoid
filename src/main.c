/* GBANOID - a brick breaker for the Game Boy Advance. */
#include "gba.h"
#include "gen.h"
#include "sfx.h"

/* ------------------------------------------------------------------ layout */
#define COLS 14
#define ROWS 14
#define FIELD_L 8                 /* inner playfield edges, in pixels */
#define FIELD_R 232
#define FIELD_T 8
#define SCREEN_W 240
#define SCREEN_H 160
#define PADDLE_Y 146
#define SHIELD_Y 155
#define BALL_R 3
#define PAD_MIN 16
#define PAD_MAX 80
#define PAD_START 32

#define SB_TEXT 28                /* BG0: text and HUD */
#define SB_FIELD 29               /* BG1: bricks and walls */
#define SB_BACK 30                /* BG2: scrolling backdrop */
#define SB_OVER 31                /* BG3: shield and armour marks drawn over bricks */
#define FIELD_TILES 28            /* playfield width in tiles, between the walls */
#define HUD_X 20                  /* lives and score sit in the top wall, right corner */
#define HUD_L (HUD_X - 5)          /* left end of the readout: slow-mo charges */
#define VERSION "V1.13"
#define FOCUS_USES 10              /* slow-mo charges per life */
#define FOCUS_TIME 120            /* frames one charge lasts */
#define START_LIVES 5
#define MAX_LIVES 9

/* ------------------------------------------------------------------ bricks */
enum {
    B_EMPTY,                      /* 1..7 are the plain colours */
    B_SILVER = 8, B_STEEL, B_GOLD, B_TNT,
    B_PORTAL_A, B_PORTAL_B,       /* a ball entering one leaves from its partner */
    B_REGEN,                      /* regrows broken neighbours while it lives */
    B_GEN,                        /* shield generator: nearby bricks cannot be hurt */
    B_MIRROR_F, B_MIRROR_B,       /* "/" and "\": turn the ball through 90 degrees */
    B_MAGNET,                     /* bends the path of balls passing by */
    B_HIDDEN,                     /* only visible while a ball is close */
    B_SNIPER,                     /* shoots at the ball when it has a clear line of sight */
    B_BOMB,                       /* heavy bomb: takes out everything within two cells */
    B_TYPES
};
static const u8 base_hp[B_TYPES] = { 0, 1, 1, 1, 1, 1, 1, 1, 2, 3, 1, 1, 1, 1, 2, 2, 1, 1, 2, 1, 2, 1 };
static const u8 brick_value[B_TYPES] = { 0, 10, 10, 10, 10, 10, 10, 10, 30, 50, 0, 20, 0, 0, 60, 80, 0, 0, 40, 20, 70, 40 };
static const u8 brick_dust[B_TYPES] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 7, 2, 4, 14, 8, 8, 15, 11, 1, 12 };

static int is_fixed(int t) {      /* can never be destroyed, never counts towards the stage */
    return t == B_GOLD || t == B_PORTAL_A || t == B_PORTAL_B || t == B_MIRROR_F || t == B_MIRROR_B;
}

/* ---------------------------------------------------------------- capsules */
enum { FX_BREAKER, FX_BLAST, FX_LASER, FX_CATCH, FX_DOUBLE, FX_DIVIDER, FX_GRAVITY, FX_MAGNET,
       FX_REVERSE, FX_GHOST, FX_ANCHOR, FX_MAGBALL, FX_RAIL, FX_COUNT };
static const u16 fx_time[FX_COUNT] = { 1080, 1200, 1680, 1800, 1800, 960, 1440, 1800, 420, 480, 480, 1200, 500 };

static const char *const cap_name[NUM_CAPSULES] = {
    "WIDE PADDLE", "MULTI BALL", "BREAKER", "LASER", "CATCH", "SLOW BALL", "EXTRA LIFE", "SHIELD",
    "BLAST BALL", "DOUBLE SCORE", "DIVIDER", "GRAVITY BALL", "MAGNET", "MAGNET BALL",
    "RAILGUN",
    "SHRINK", "FAST BALL", "REVERSE", "GHOST BALL", "HEAVY PADDLE",
};
/* how often each capsule turns up, relative to the others in its group */
static const u8 cap_weight[NUM_CAPSULES] = { 10, 9, 4, 7, 6, 7, 2, 7, 5, 6, 4, 5, 6, 5, 0, 8, 8, 6, 5, 6 };   /* railgun: never at random */

/* --------------------------------------------------------------- mutators */
/* Three of these are dealt before every stage (unless switched off). */
enum {
    M_MOVING, M_WIND, M_FLIP, M_NOWALLS, M_REGROW, M_ARMOUR, M_FRAGILE, M_INERTIA, M_ELASTIC,
    M_DROPS2, M_CHAOS, M_TRAJECTORY, M_TURBO, M_HEAVY, M_BLACKOUT, M_VOLATILE, M_TRIPLE, M_STAKES,
    M_ERRATIC, M_ARMED, M_FRENZY, M_RAIN, M_COUNT
};
static const char *const mut_name[M_COUNT] = {
    "MOVING BRICKS", "WIND", "UPSIDE DOWN", "NO WALLS", "REGROWTH", "ARMOR +1", "FRAGILE", "INERTIA",
    "ELASTIC PADDLE", "DOUBLE DROPS", "MYSTERY DROPS", "TRAJECTORY", "TURBO", "HEAVY BALL", "BLACKOUT",
    "VOLATILE", "TRIPLE SERVE", "HIGH STAKES", "ERRATIC", "ARMED", "FRENZY", "BALL RAIN",
};

/* Two mutators that turn up together unlock a bonus. */
enum { S_JACKPOT, S_OVERDRIVE, S_LIVING, S_MOMENTUM, S_CALM, S_NIGHT, S_ARMS, S_VOID, S_FIRESTORM,
       S_ALLIN, S_RUSH, S_COUNT };
static const struct { u8 a, b; const char *name, *perk; } synergy[S_COUNT] = {
    { M_DROPS2, M_CHAOS, "JACKPOT", "DROPS X10" },
    { M_TURBO, M_ERRATIC, "OVERDRIVE", "SCORE X3" },
    { M_MOVING, M_REGROW, "LIVING WALL", "+2 LIVES" },
    { M_INERTIA, M_ELASTIC, "MOMENTUM", "GIANT PADDLE" },
    { M_WIND, M_HEAVY, "CALM", "SLOW BALL" },
    { M_BLACKOUT, M_TRAJECTORY, "NIGHT VISION", "WIDE LIGHT" },
    { M_ARMOUR, M_ARMED, "ARMS RACE", "LASER X2" },
    { M_NOWALLS, M_FLIP, "VOID", "AUTO SHIELD" },
    { M_VOLATILE, M_RAIN, "FIRESTORM", "MORE BLASTS" },
    { M_TRIPLE, M_STAKES, "ALL IN", "5 BALL SERVE" },
    { M_FRAGILE, M_FRENZY, "GLASS RUSH", "DROPS X3" },
};

/* ------------------------------------------------------------------- state */
#define MAX_BALLS 40
#define MAX_CAPS 8
#define MAX_SHOTS 6
#define MAX_PARTS 64
#define MAX_BLASTS 8
#define FINALE_TIME 84            /* frames of fireworks after the last brick */
#define MAX_BOOMS 24
#define MAX_FLASH 10
#define MAX_MAGNETS 14
#define MAX_SNIPERS 10
#define MAX_BULLETS 4
#define MAX_HIDDEN 64

typedef struct {
    s32 x, y;                     /* centre, 24.8 fixed point */
    s16 dx, dy;                   /* unit direction, 8.8 */
    u8 active, stuck, bounces;
    s8 stick_off;
    u8 squash;                    /* frames left | 0x80 when squeezed sideways */
    u8 warp;                      /* frames during which portals let it pass */
    u8 unused;
    u8 spare;
} Ball;
typedef struct { s16 x; s32 y; u8 type, active; } Capsule;
typedef struct { s16 x, y; u8 active; } Shot;
typedef struct { s32 x, y; s16 vx, vy; u8 life, colour; } Particle;
typedef struct { u8 c, r, timer; } Cell;

enum { ST_CARD, ST_INTRO, ST_PLAY, ST_LOST, ST_CLEAR, ST_GAMEOVER, ST_WIN };

static u8 grid[ROWS][COLS], hp[ROWS][COLS], orig[ROWS][COLS];
static u8 shielded[ROWS][COLS], shown[ROWS][COLS];
static u16 respawn[ROWS][COLS];
static u8 row_timer[ROWS];
static Ball balls[MAX_BALLS];
static Capsule caps[MAX_CAPS];
static Shot shots[MAX_SHOTS];
static Particle parts[MAX_PARTS];
typedef struct { s16 x, y; u8 age, big, mirror; } Blast;       /* an explosion in progress; age 0 = free */
static Blast blasts[MAX_BLASTS];
#define MAX_IMPACTS 10
typedef struct { s16 x, y; u8 age; } Impact;                   /* the flash where a ball struck; age 0 = free */
static Impact impacts[MAX_IMPACTS];
static int fin_x, fin_y;
static Cell booms[MAX_BOOMS], flashes[MAX_FLASH], magnets[MAX_MAGNETS], hidden[MAX_HIDDEN];
static int num_magnets, num_hidden, num_snipers;
static Cell snipers[MAX_SNIPERS];
typedef struct { s32 x, y; s16 vx, vy; u8 active, bounced, grace; } Bullet;     /* a sniper's shot */
static Bullet bullets[MAX_BULLETS];
static struct { int state, timer, c, r, ball, tx, ty; } snipe;                 /* the sniper taking aim */
static u16 fx[FX_COUNT];

static u32 muts, syns;
static int opt_mutators = 1, opt_music = 1, opt_campaign = 1;
#define MUT(m) (muts & (1u << (m)))
#define SYN(s) (syns & (1u << (s)))

static s32 pad_x;                 /* left edge, 24.8 fixed point */
static int pad_w, pad_v, pad_bump;
static int shield, void_timer, serving, catch_timer, pad_pull;
static int holding;                /* a ball is held on the paddle (served or caught), waiting to be thrown */
static int rail_idx = -1;          /* railgun: the ball that has turned into the beam, kept inside the paddle */
static u8 rail_cell[3];            /* the brick that holds this stage's railgun capsule (room for more); 0xFF once dropped */
static struct { s16 ya, yc, bx, by; u8 age, side; } rail;
static s16 rail_mtx[16];           /* the beam's four turned sprites: OAM's first four affine matrices */
static int serve_aim;              /* the serve's direction, -16..16 across the paddle's fan; L and R turn it */
static u8 gun_cool[2];
static int ball_speed, base_speed, nballs, split_req;
static int state, state_timer, paused, built, reveal_all;
static int lives, bricks_left, combo, drought;
static int wind, wind_timer, rain_timer, regen_timer, level_time;
static int hitstop, flash, finale, force_frame;
static int focus_left, focus_timer, shown_focus;   /* slow-mo: the world crawls, the paddle does not */
static int oam_limit = 128 - 14, pad_oam;         /* the paddle is drawn last, in sprites kept back for it */
static u32 score, hiscore, shown_score;
static int shown_lives, new_best;
static int msg_timer, shake, shake_x, shake_y, flip;
static u32 frame, rng_state = 0x1234ABCD, back_scroll;
static u16 keys, pressed, held_presses;
u32 dbg_max_lines;                /* longest frame, in scanlines (for the test harness) */
u32 dbg_muts;                     /* if set, the test harness's choice of mutators */

static u16 oam_buf[128 * 4];
static int oam_n, oam_prev;

/* Tells emulators and flash carts that the cartridge has battery-backed SRAM. */
__attribute__((used, aligned(4))) static const char save_type[] = "SRAM_V113";

/* ----------------------------------------------------------------- helpers */
void *memcpy(void *dst, const void *src, unsigned n) {
    u8 *d = dst; const u8 *s = src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memset(void *dst, int v, unsigned n) {
    volatile u8 *d = dst;          /* volatile: keeps gcc from turning this into a memset call */
    while (n--) *d++ = v;
    return dst;
}

static u32 rnd(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

/* 0..n-1, without a division (the CPU has none, and the software one is slow) */
static int rnd_range(int n) { return (int)(((rnd() >> 16) * (u32)n) >> 16); }

static int isqrt(int v) {
    int r = 0;
    for (int bit = 1 << 14; bit; bit >>= 2) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
    }
    return r;
}

#define iabs(v) ((v) < 0 ? -(v) : (v))

/* The inner loops run as ARM code from internal RAM, several times faster than
 * Thumb code read from the cartridge. */
#define HOT __attribute__((section(".iwram.text"), target("arm"), noinline))
static int brick_x(int c) { return FIELD_L + c * 16 + 8; }      /* centre of a cell */
static int brick_y(int r) { return FIELD_T + r * 8 + 4; }

/* ------------------------------------------------------------------- video */
/* Square sprites are 8, 16 or 32 pixels tall; wide ones are 8 tall. */
HOT static void sprite(int x, int y, int tile, int pal, int shape, int size, int hflip) {
    x += shake_x; y += shake_y;
    int h = shape ? 8 : 8 << size;
    if (oam_n >= oam_limit || x <= -32 || x >= SCREEN_W || y <= -h || y >= SCREEN_H) return;
    if (flip) y = SCREEN_H - h - y;
    u16 *o = &oam_buf[oam_n++ * 4];
    o[0] = (y & 0xFF) | shape << 14;
    o[1] = (x & 0x1FF) | size << 14 | (hflip ? 0x1000 : 0) | (flip ? 0x2000 : 0);
    o[2] = tile | 1 << 10 | pal << 12;
}

static void vsync(void) {
    u32 lines = REG_VCOUNT;
    lines = lines >= 160 ? lines - 160 : lines + 68;
    if (lines > dbg_max_lines) dbg_max_lines = lines;
    bios_vblank_wait();
    for (int i = 0; i < oam_n * 4; i++) OAM[i] = oam_buf[i];
    for (int i = oam_n; i < oam_prev; i++) OAM[i * 4] = 0x0200;
    for (int i = 0; i < 16; i++) OAM[i * 4 + 3] = rail_mtx[i];
    oam_prev = oam_n;
    oam_n = 0;
    REG_BGHOFS(0) = -shake_x & 0x1FF;
    REG_BGHOFS(1) = -shake_x & 0x1FF;
    REG_BGHOFS(3) = -shake_x & 0x1FF;
    REG_BGVOFS(0) = -shake_y & 0x1FF;
    REG_BGVOFS(1) = -shake_y & 0x1FF;
    REG_BGVOFS(3) = -shake_y & 0x1FF;
    REG_BGHOFS(2) = (back_scroll >> 3) - shake_x;
    REG_BGVOFS(2) = (back_scroll >> 4) - shake_y;
    sfx_update();
    u16 now = ~REG_KEYINPUT & 0x3FF;
    pressed = now & ~keys;
    keys = now;
    frame++;
    back_scroll++;
}

/* Screen brightness: 0 = normal .. 16 = black. */
static void set_fade(int level16) {
    REG_BLDCNT = level16 ? 0x00FF : 0;
    REG_BLDY = level16;
}

static void fade_out(void) { for (int i = 0; i <= 16; i += 2) { set_fade(i); vsync(); } }
static void fade_in(void) { for (int i = 16; i >= 0; i -= 2) { set_fade(i); vsync(); } }

static void print(int x, int y, int pal, const char *s) {
    volatile u16 *m = SCREENBLOCK(SB_TEXT) + y * 32 + x;
    while (*s) *m++ = (*s++ - 32) | pal << 12;
}

static void print_centered(int y, int pal, const char *s) {
    int n = 0;
    while (s[n]) n++;
    print((30 - n) / 2, y, pal, s);
}

static int level;

/* Classic mode is stages 1-50; the campaign's worlds of five follow them in the table. */
static int in_campaign(void) { return level >= NUM_CLASSIC; }
static int stage_index(void) { return in_campaign() ? level - NUM_CLASSIC : level; }
static int last_stage(void) { return level + 1 == (in_campaign() ? NUM_LEVELS : NUM_CLASSIC); }

/* How hard the stage is, 0-49: sets the ball speed, the bonus and the share of bad capsules. */
static int rank(void) {
    if (!in_campaign()) return level;
    int k = level - NUM_CLASSIC, world = 0;
    while (k >= WORLD_LEVELS) { k -= WORLD_LEVELS; world++; }
    return world * 5 + k * 4;
}

static void print_num(int x, int y, int pal, u32 v, int digits);
static void print(int x, int y, int pal, const char *s);

/* Heavy rain, the campaign's third world: every serve is three balls and dividers pour down. */
static int heavy_rain(void) {
    return in_campaign() && (level - NUM_CLASSIC) / WORLD_LEVELS == W_RAIN;
}

/* "STAGE 07", or "STAGE 2-3" in the campaign. */
static void print_stage(int x, int y, int pal) {
    print(x, y, pal, "STAGE");
    if (!in_campaign()) { print_num(x + 6, y, pal, level + 1, 2); return; }
    int k = level - NUM_CLASSIC, world = 0;
    while (k >= WORLD_LEVELS) { k -= WORLD_LEVELS; world++; }
    print_num(x + 6, y, pal, world + 1, 1);
    print(x + 7, y, pal, "-");
    print_num(x + 8, y, pal, k + 1, 1);
}

static void print_num(int x, int y, int pal, u32 v, int digits) {
    volatile u16 *m = SCREENBLOCK(SB_TEXT) + y * 32 + x;
    static const u32 pow10[6] = { 1, 10, 100, 1000, 10000, 100000 };
    for (int i = 0; i < digits; i++) {            /* by subtraction: no division */
        u32 p = pow10[digits - 1 - i];
        int d = 0;
        while (v >= p && d < 9) { v -= p; d++; }
        m[i] = ('0' - 32 + d) | pal << 12;
    }
}

static void clear_text(int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            SCREENBLOCK(SB_TEXT)[y * 32 + x] = 0;
}

static void clear_row(int y) { clear_text(0, y, 29, y); }

static void clear_map(int sb) {
    for (int i = 0; i < 32 * 32; i++) SCREENBLOCK(sb)[i] = 0;
}

static void set_backdrop(int n) {
    const u16 *tint = &gfx_level_tint[(n % 10) * 4];
    for (int i = 0; i < 4; i++) PAL_BG[PAL_PATTERN * 16 + 1 + i] = tint[i];
    PAL_BG[0] = tint[0];
    int base = T_PATTERN + ((n + n / 10) % NUM_PATTERNS) * 16;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            SCREENBLOCK(SB_BACK)[y * 32 + x] = (base + (y & 3) * 4 + (x & 3)) | PAL_PATTERN << 12;
}

#define DISPLAY (DISP_MODE0 | DISP_OBJ_1D | DISP_BG0 | DISP_BG1 | DISP_BG2 | DISP_BG3 | DISP_OBJ)

static void video_init(void) {
    REG_DISPCNT = DISP_BLANK;
    for (int i = 0; i < NUM_BG_TILES * 8; i++) VRAM_BG_TILES[i] = gfx_bg_tiles[i];
    for (int i = 0; i < NUM_OBJ_TILES * 8; i++) VRAM_OBJ_TILES[i] = gfx_obj_tiles[i];
    for (int i = 0; i < 256; i++) { PAL_BG[i] = gfx_bg_pal[i]; PAL_OBJ[i] = gfx_obj_pal[i]; }
    for (int i = 0; i < 128; i++) OAM[i * 4] = 0x0200;
    clear_map(SB_TEXT); clear_map(SB_FIELD); clear_map(SB_BACK); clear_map(SB_OVER);
    REG_BGCNT(0) = 0 | SB_TEXT << 8;
    REG_BGCNT(1) = 2 | SB_FIELD << 8;
    REG_BGCNT(2) = 3 | SB_BACK << 8;
    REG_BGCNT(3) = 1 | SB_OVER << 8;
    set_fade(16);
    REG_DISPCNT = DISPLAY;
}

/* Colours that pulse: capsule outlines, explosive bricks, generator shields. */
static void animate_palettes(void) {
    int hi = (frame >> 3) & 1;
    for (int i = 0; i < NUM_CAPSULE_PALS; i++)
        PAL_OBJ[(OP_CAPSULE + i) * 16 + 1] = capsule_glow[hi * NUM_CAPSULE_PALS + i];
    PAL_BG[PAL_TNT * 16 + 3] = (frame >> 4) & 1 ? TNT_COLOUR_B : TNT_COLOUR_A;
    PAL_BG[PAL_SPECIAL * 16 + 12] = (frame >> 3) & 1 ? SHIELD_COLOUR_B : SHIELD_COLOUR_A;
}

/* The blackout mutator shows the field only through a window around a ball. */
static void set_blackout(int on) {
    REG_DISPCNT = DISPLAY | (on ? DISP_WIN0 : 0);
    REG_WININ = 0x003F;
    REG_WINOUT = 0x0031;          /* outside: text, sprites, blending */
}

static void move_blackout(int x, int y) {
    int hw = SYN(S_NIGHT) ? 64 : 38, hh = SYN(S_NIGHT) ? 48 : 30;
    if (flip) y = SCREEN_H - y;
    int x0 = x - hw, x1 = x + hw, y0 = y - hh, y1 = y + hh;
    if (x0 < 0) x0 = 0;
    if (x1 > SCREEN_W) x1 = SCREEN_W;
    if (y0 < 0) y0 = 0;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if (x1 <= x0 || y1 <= y0) x0 = x1 = y0 = y1 = 0;
    REG_WIN0H = x0 << 8 | x1;
    REG_WIN0V = y0 << 8 | y1;
}

/* ------------------------------------------------------------------- saves */
static void load_save(void) {
    u32 v = 0, chk = 0;
    for (int i = 0; i < 4; i++) { v |= (u32)SRAM[4 + i] << (8 * i); chk |= (u32)SRAM[8 + i] << (8 * i); }
    if (SRAM[0] == 'G' && SRAM[1] == 'B' && SRAM[2] == 'N' && SRAM[3] == '2' && chk == (v ^ 0xA5C3F00D) && v < 1000000) {
        hiscore = v;
        opt_mutators = SRAM[12] != 0;
        opt_campaign = SRAM[14] != 0xA5;
        opt_music = SRAM[13] != 0xA5;         /* older saves have no such byte: music on */
    }
}

static void store_save(void) {
    u32 chk = hiscore ^ 0xA5C3F00D;
    SRAM[0] = 'G'; SRAM[1] = 'B'; SRAM[2] = 'N'; SRAM[3] = '2';
    for (int i = 0; i < 4; i++) { SRAM[4 + i] = hiscore >> (8 * i); SRAM[8 + i] = chk >> (8 * i); }
    SRAM[12] = opt_mutators;
    SRAM[13] = opt_music ? 0x5A : 0xA5;
    SRAM[14] = opt_campaign ? 0x5A : 0xA5;
}

/* --------------------------------------------------------------- particles */
static void particle(int x, int y, int vx, int vy, int life, int colour) {
    static int next;
    Particle *p = &parts[next];
    if (++next == MAX_PARTS) next = 0;
    p->x = x << 8; p->y = y << 8; p->vx = vx; p->vy = vy; p->life = life; p->colour = colour;
}

static void burst(int x, int y, int colour, int count, int power) {
    for (int i = 0; i < count; i++)
        particle(x + rnd_range(9) - 4, y + rnd_range(5) - 2,
                 rnd_range(power * 2 + 1) - power, rnd_range(power * 2 + 1) - power - power / 2,
                 14 + rnd_range(14), colour);
}

HOT /* A firework: two rings of sparks flying outwards. */
static void ring(int x, int y) {
    static const s16 dir[12][2] = {
        { 256, 0 }, { 222, 128 }, { 128, 222 }, { 0, 256 }, { -128, 222 }, { -222, 128 },
        { -256, 0 }, { -222, -128 }, { -128, -222 }, { 0, -256 }, { 128, -222 }, { 222, -128 },
    };
    for (int i = 0; i < 12; i++) {
        particle(x, y, dir[i][0] * 2, dir[i][1] * 2 - 120, 26, i & 1 ? 14 : 11);
        if (i & 1) particle(x, y, dir[i][0], dir[i][1] - 80, 20, 13);
    }
}

/* The flash where a ball strikes a brick, a wall or the paddle. */
HOT static void impact(int x, int y) {
    static int next;
    Impact *m = &impacts[next];
    if (++next == MAX_IMPACTS) next = 0;
    m->x = x; m->y = y; m->age = 1;
}

/* A fireball: six frames of 64x64 (big) or 32x32. */
static void blast(int x, int y, int big) {
    Blast *pick = &blasts[0];
    for (int i = 0; i < MAX_BLASTS; i++) {
        if (!blasts[i].age) { pick = &blasts[i]; break; }
        if (blasts[i].age > pick->age) pick = &blasts[i];
    }
    pick->x = x; pick->y = y; pick->age = 1; pick->big = big; pick->mirror = rnd() & 1;
}

static void update_particles(void) {
    for (int i = 0; i < MAX_PARTS; i++) {
        Particle *p = &parts[i];
        if (!p->life) continue;
        p->life--;
        p->x += p->vx; p->y += p->vy;
        p->vy += 14;
        int size = p->life > 14 ? 0 : (p->life > 6 ? 1 : 2);
        sprite(p->x >> 8, p->y >> 8, O_PARTICLE + size * 15 + p->colour - 1, OP_PARTICLE, 0, 0, 0);
    }
    for (int i = 0; i < MAX_IMPACTS; i++) {
        Impact *m = &impacts[i];
        if (!m->age) continue;
        int f = (m->age - 1) / 3;
        if (f >= 3) { m->age = 0; continue; }
        m->age++;
        sprite(m->x - 8, m->y - 8, O_IMPACT + f * 4, OP_SHOT, 0, 1, 0);
    }
    for (int i = 0; i < MAX_BLASTS; i++) {        /* fireballs, behind the sparks */
        Blast *b = &blasts[i];
        if (!b->age) continue;
        int f = (b->age - 1) / (b->big ? 4 : 3);
        if (f >= 6) { b->age = 0; continue; }
        b->age++;
        if (b->big) sprite(b->x - 32, b->y - 32, O_BLAST + f * 64, OP_BALL + 1, 0, 3, b->mirror);
        else sprite(b->x - 16, b->y - 16, O_BLAST_SMALL + f * 16, OP_BALL + 1, 0, 2, b->mirror);
    }
}

/* --------------------------------------------------------------------- hud */
static int msg_row(void) { return flip ? 3 : 16; }

static void message(const char *s, int pal) {
    clear_row(msg_row());
    print_centered(msg_row(), pal, s);
    msg_timer = 70;
}

static void add_score(int points) {
    if (fx[FX_DOUBLE]) points *= 2;
    if (MUT(M_STAKES)) points *= 3;
    if (SYN(S_OVERDRIVE)) points *= 3;
    score += points;
    if (score > 999999) score = 999999;
    if (score > hiscore) { hiscore = score; new_best = 1; }
}

/* Lives (heart and count) and score, set into the top wall. */
static void hud_update(void) {
    if (shown_lives != lives) {
        shown_lives = lives;
        print(HUD_X, 0, PAL_BRICK + 0, "$");
        print_num(HUD_X + 1, 0, PAL_TEXT, lives, 1);
    }
    if (shown_focus != focus_left) {
        shown_focus = focus_left;
        print(HUD_L + 1, 0, focus_left ? PAL_BRICK + 4 : PAL_WALL, "&");
        print_num(HUD_L + 2, 0, focus_left ? PAL_TEXT : PAL_WALL, focus_left, 2);
    }
    if (shown_score != score) {
        shown_score = score;
        print_num(HUD_X + 3, 0, PAL_TEXT, score, 6);
    }
}

/* ------------------------------------------------------------------ bricks */
HOT static void draw_brick(int c, int r, int lit) {
    int row = flip ? 18 - r : r + 1;
    volatile u16 *m = SCREENBLOCK(SB_FIELD) + row * 32 + 1 + c * 2;
    volatile u16 *o = SCREENBLOCK(SB_OVER) + row * 32 + 1 + c * 2;
    int t = grid[r][c], tile, pal, over = 0;
    if (!t || !built || (t == B_HIDDEN && !shown[r][c] && !reveal_all && !lit)) {
        m[0] = m[1] = 0;
        o[0] = o[1] = 0;
        return;
    }
    switch (t) {
    case B_SILVER: tile = hp[r][c] >= 2 ? T_SILVER : T_SILVER_1; pal = PAL_SILVER; break;
    case B_STEEL: tile = hp[r][c] >= 3 ? T_STEEL : (hp[r][c] == 2 ? T_STEEL_1 : T_STEEL_2); pal = PAL_STEEL; break;
    case B_GOLD: tile = T_GOLD; pal = PAL_GOLD; break;
    case B_TNT: tile = T_TNT; pal = PAL_TNT; break;
    case B_PORTAL_A: tile = T_PORTAL_A; pal = PAL_BRICK + 6; break;
    case B_PORTAL_B: tile = T_PORTAL_B; pal = PAL_BRICK + 1; break;
    case B_REGEN: tile = T_REGEN; pal = PAL_BRICK + 3; break;
    case B_GEN: tile = T_GEN; pal = PAL_BRICK + 4; break;
    case B_MIRROR_F: tile = T_MIRROR_F; pal = PAL_SILVER; break;
    case B_MIRROR_B: tile = T_MIRROR_B; pal = PAL_SILVER; break;
    case B_MAGNET: tile = T_MAGNET; pal = PAL_SPECIAL; break;
    case B_HIDDEN: tile = T_HIDDEN; pal = PAL_SPECIAL; break;
    case B_SNIPER: tile = T_SNIPER; pal = PAL_SPECIAL; break;
    case B_BOMB: tile = T_BOMB; pal = PAL_TNT; break;
    default: tile = T_BRICK; pal = PAL_BRICK + t - 1; break;
    }
    if (shielded[r][c]) over = T_OVER_SHIELD;
    else if (hp[r][c] > base_hp[t]) over = T_OVER_ARMOUR;
    if (lit) pal = PAL_FLASH;
    u16 attr = pal << 12 | (flip ? 0x0800 : 0);
    m[0] = tile | attr;
    m[1] = (tile + 1) | attr;
    attr = PAL_SPECIAL << 12 | (flip ? 0x0800 : 0);
    o[0] = over ? over | attr : 0;
    o[1] = over ? (over + 1) | attr : 0;
}

static void flash_brick(int c, int r) {
    static int next;
    Cell *f = &flashes[next];
    if (++next == MAX_FLASH) next = 0;
    if (f->timer) draw_brick(f->c, f->r, 0);
    f->c = c; f->r = r; f->timer = 4;
    draw_brick(c, r, 1);
}

/* Rebuilds everything derived from the grid: magnets, hidden bricks, shields.
 * It is not cheap, so changes only ask for it and it runs once a frame. */
static int grid_dirty;
static void grid_changed(void) { grid_dirty = 1; }

HOT static void rebuild_grid(void) {
    grid_dirty = 0;
    num_magnets = num_hidden = num_snipers = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) shielded[r][c] = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            int t = grid[r][c];
            if (t == B_MAGNET && num_magnets < MAX_MAGNETS) { magnets[num_magnets].c = c; magnets[num_magnets++].r = r; }
            if (t == B_SNIPER && num_snipers < MAX_SNIPERS) { snipers[num_snipers].c = c; snipers[num_snipers++].r = r; }
            if (t == B_HIDDEN && num_hidden < MAX_HIDDEN) { hidden[num_hidden].c = c; hidden[num_hidden++].r = r; }
            if (t != B_GEN) continue;
            for (int rr = r - SHIELD_RANGE; rr <= r + SHIELD_RANGE; rr++)
                for (int cc = c - SHIELD_RANGE; cc <= c + SHIELD_RANGE; cc++)
                    if (rr >= 0 && rr < ROWS && cc >= 0 && cc < COLS && grid[rr][cc] &&
                        grid[rr][cc] != B_GEN && !is_fixed(grid[rr][cc]))
                        shielded[rr][cc] = 1;
        }
    if (built)
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLS; c++) draw_brick(c, r, 0);
}

#define BIG_BOOM 0x80                             /* flag in a queued explosion's timer: a heavy bomb */
static void explode(int c, int r, int reach);

static void queue_boom(int c, int r, int delay) {
    for (int i = 0; i < MAX_BOOMS; i++)
        if (!booms[i].timer) { booms[i].c = c; booms[i].r = r; booms[i].timer = delay; return; }
    if (delay & BIG_BOOM) explode(c, r, 2);       /* no room to queue it: a heavy bomb still goes off */
}

static void spawn_capsule(int x, int y, int type) {
    Capsule *cp = &caps[0];
    for (int i = 0; i < MAX_CAPS; i++) if (!caps[i].active) { cp = &caps[i]; break; }
    cp->active = 1; cp->type = type; cp->x = x - 8; cp->y = (y - 4) << 8;
}

/* A few bricks in the first rows hold the stage's railgun capsules. */
static int rail_drop(int c, int r) {
    for (int i = 0; i < 3; i++)
        if (rail_cell[i] == (r << 4 | c)) {
            rail_cell[i] = 0xFF;
            spawn_capsule(brick_x(c), brick_y(r), CAP_RAILGUN);
            return 1;
        }
    return 0;
}

static void drop_capsule(int x, int y) {
    /* the longer since the last capsule, the likelier the next one */
    int chance = 14 + drought * 3;
    if (chance > 55) chance = 55;
    if (MUT(M_DROPS2)) chance *= 2;
    if (SYN(S_RUSH)) chance *= 3;
    if (SYN(S_JACKPOT)) chance *= 5;
    if (heavy_rain()) chance += 12;
    drought++;
    if (rnd_range(100) >= chance) return;
    Capsule *cp = 0;
    for (int i = 0; i < MAX_CAPS; i++) if (!caps[i].active) { cp = &caps[i]; break; }
    if (!cp) return;
    drought = 0;
    int bad_chance = 10 + rank() / 2;              /* mostly good ones, a little less so later on */
    if (bad_chance > 30) bad_chance = 30;
    if (MUT(M_STAKES)) bad_chance += 25;
    int bad = rnd_range(100) < bad_chance;
    int first = bad ? NUM_GOOD_CAPSULES : 0;
    int last = bad ? NUM_CAPSULES : NUM_GOOD_CAPSULES;
    int total = 0;
    for (int i = first; i < last; i++) total += cap_weight[i];
    int pick = rnd_range(total), type = first;
    while (type < last - 1 && pick >= cap_weight[type]) pick -= cap_weight[type++];
    if (heavy_rain() && !bad && rnd_range(100) < 55) type = rnd_range(100) < 75 ? CAP_DIVIDER : CAP_MULTI;
    cp->active = 1; cp->type = type; cp->x = x - 8; cp->y = (y - 4) << 8;
}

static void resize_paddle(int w);

/* Returns 1 if the brick was destroyed. power 99 destroys anything breakable. */
static int hit_brick(int c, int r, int power) {
    int t = grid[r][c];
    if (!t) return 0;
    int x = brick_x(c), y = brick_y(r);
    if (t == B_GOLD && power >= 100) {            /* the breaker goes through gold as well */
        grid[r][c] = 0;
        draw_brick(c, r, 0);
        burst(x, y, brick_dust[t], 6, 240);
        add_score(20);
        sfx_play(SFX_GOLD, 0);
        sfx_play(SFX_BRICK, combo);
        return 1;
    }
    if (is_fixed(t) || (shielded[r][c] && power < 100)) {
        flash_brick(c, r);
        if (power < 99) sfx_play(t == B_MIRROR_F || t == B_MIRROR_B ? SFX_MIRROR : (shielded[r][c] ? SFX_SHIELDED : SFX_GOLD), 0);
        return 0;
    }
    if (power < hp[r][c]) {
        hp[r][c] -= power;
        flash_brick(c, r);
        sfx_play(SFX_HARD, 0);
        burst(x, y, 8, 3, 180);
        add_score(5);
        return 0;
    }
    grid[r][c] = 0;
    bricks_left--;
    if (MUT(M_REGROW)) respawn[r][c] = 1200;
    draw_brick(c, r, 0);
    burst(x, y, brick_dust[t], 5, 220);
    int mult = 1 + combo / 4;
    add_score(brick_value[t] * (mult > 8 ? 8 : mult));
    sfx_play(SFX_BRICK, combo);
    if (combo < 250) combo++;
    if (combo == 10 || combo == 20 || combo == 30) {
        message(combo == 10 ? "COMBO X10" : (combo == 20 ? "COMBO X20" : "COMBO X30"), PAL_BRICK + 2);
        sfx_play(SFX_COMBO, combo / 5);
    }
    if (MUT(M_ELASTIC)) resize_paddle(pad_w + 2);
    if (t == B_STEEL || t == B_GEN) hitstop = 2;
    if (t == B_GEN) {
        sfx_play(SFX_GEN_DOWN, 0);
        burst(x, y, 14, 10, 360);
        flash = 3;
    }
    if (t == B_GEN || t == B_MAGNET || t == B_HIDDEN || t == B_SNIPER) grid_changed();
    if (rail_drop(c, r)) { }
    else if (t == B_BOMB) queue_boom(c, r, 6 | BIG_BOOM);
    else if (t == B_TNT || (MUT(M_VOLATILE) && rnd_range(100) < (SYN(S_FIRESTORM) ? 35 : 12))) queue_boom(c, r, 4);
    else drop_capsule(x, y);
    if (!bricks_left && !finale) {            /* the last brick goes out with a bang */
        finale = FINALE_TIME;
        fin_x = x; fin_y = y;
        hitstop = 0;
        flash = 8;
        shake = 30;
        blast(x, y, 1);
        ring(x, y);
        burst(x, y, 11, 10, 520);
        burst(x, y, 13, 10, 380);
        sfx_play(SFX_FINALE, 0);
        for (int i = 0; i < MAX_BULLETS; i++) bullets[i].active = 0;
        for (int i = 0; i < MAX_SHOTS; i++) shots[i].active = 0;
        for (int i = 0; i < MAX_CAPS; i++) caps[i].active = 0;
    }
    return 1;
}

static void explode(int c, int r, int reach) {
    int x = brick_x(c), y = brick_y(r);
    burst(x, y, 12, 8, 420);
    burst(x, y, 13, 6, 300);
    burst(x, y, 11, 3, 200);
    sfx_play(SFX_EXPLODE, 0);
    if (shake < 8) shake = 8;
    hitstop = 2;
    if (flash < 2) flash = 2;
    if (reach > 1) {                              /* heavy bomb: a fireball and a shockwave */
        blast(x, y, 1);
        ring(x, y);
        burst(x, y, 12, 10, 560);
        sfx_play(SFX_EXPLODE, 8);
        shake = 18;
        hitstop = 4;
        flash = 5;
    }
    for (int dr = -reach; dr <= reach; dr++)
        for (int dc = -reach; dc <= reach; dc++) {
            int nc = c + dc, nr = r + dr;
            if ((dc || dr) && nc >= 0 && nc < COLS && nr >= 0 && nr < ROWS) hit_brick(nc, nr, 99);
        }
}

/* Whether no ball overlaps a cell: bricks may only appear in free cells. */
static int cell_free(int c, int r) {
    int x = brick_x(c), y = brick_y(r);
    for (int i = 0; i < MAX_BALLS; i++)
        if (balls[i].active && iabs((balls[i].x >> 8) - x) < 8 + BALL_R + 2 && iabs((balls[i].y >> 8) - y) < 4 + BALL_R + 2)
            return 0;
    return 1;
}

static void restore_brick(int c, int r) {
    int t = orig[r][c];
    grid[r][c] = t;
    hp[r][c] = MUT(M_FRAGILE) ? 1 : base_hp[t] + (MUT(M_ARMOUR) ? 1 : 0);
    respawn[r][c] = 0;
    bricks_left++;
    burst(brick_x(c), brick_y(r), 4, 4, 160);
    sfx_play(SFX_REGEN, 0);
    grid_changed();
}

/* Every regenerator block regrows one broken neighbour at a time. */
static void regenerators_tick(void) {
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            if (grid[r][c] != B_REGEN) continue;
            int start = rnd_range(15);
            for (int k = 0; k < 15; k++) {
                int n = (start + k) % 15, rr = r + n / 5 - 1, cc = c + n % 5 - 2;
                if (rr < 0 || rr >= ROWS || cc < 0 || cc >= COLS || grid[rr][cc]) continue;
                int t = orig[rr][cc];
                if (!t || is_fixed(t) || t == B_REGEN || !cell_free(cc, rr)) continue;
                restore_brick(cc, rr);
                break;
            }
        }
}

/* Regrowth mutator: every broken brick comes back 20 seconds later. */
static void regrowth_tick(void) {
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            if (!respawn[r][c]) continue;
            if (respawn[r][c] > 4) { respawn[r][c] -= 4; continue; }
            if (!grid[r][c] && cell_free(c, r)) restore_brick(c, r);
            else if (grid[r][c]) respawn[r][c] = 0;
        }
}

/* Moving mutator: rows slide sideways one brick at a time and wrap around.
 * A row only moves while no ball is level with it, so nothing gets swallowed. */
static void moving_tick(void) {
    int moved = 0;
    u32 busy = 0;                 /* rows that have a ball level with them */
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!balls[i].active) continue;
        int y = (balls[i].y >> 8) - FIELD_T;
        for (int r = (y - BALL_R - 3) >> 3; r <= (y + BALL_R + 3) >> 3; r++)
            if (r >= 0 && r < ROWS) busy |= 1u << r;
    }
    for (int r = 0; r < ROWS; r++) {
        if (row_timer[r]) { row_timer[r]--; continue; }
        int any = 0;
        if (busy >> r & 1) continue;
        row_timer[r] = 110;
        for (int c = 0; c < COLS; c++) any |= grid[r][c];
        if (!any) continue;
        int dir = r & 1 ? 1 : -1;
        u8 g[COLS], h[COLS], o[COLS], s[COLS];
        u16 rs[COLS];
        for (int c = 0; c < COLS; c++) {
            int d = c + dir;
            if (d < 0) d = COLS - 1;
            if (d >= COLS) d = 0;
            g[d] = grid[r][c]; h[d] = hp[r][c]; o[d] = orig[r][c]; s[d] = shown[r][c]; rs[d] = respawn[r][c];
        }
        for (int c = 0; c < COLS; c++) {
            grid[r][c] = g[c]; hp[r][c] = h[c]; orig[r][c] = o[c]; shown[r][c] = s[c]; respawn[r][c] = rs[c];
        }
        moved = 1;
    }
    if (moved) grid_changed();
}

/* Hidden bricks fade in while a ball is near. */
HOT static void hidden_tick(void) {
    for (int i = 0; i < num_hidden; i++) {
        int c = hidden[i].c, r = hidden[i].r, x = brick_x(c), y = brick_y(r), near = 0, seen = 0;
        for (int b = 0; b < MAX_BALLS && !near && seen < 12; b++) {
            if (!balls[b].active) continue;
            seen++;
            if (iabs((balls[b].x >> 8) - x) < 36 && iabs((balls[b].y >> 8) - y) < 26) near = 1;
        }
        if (near != shown[r][c]) { shown[r][c] = near; draw_brick(c, r, 0); }
    }
}

static void update_bricks(void) {
    for (int i = 0; i < MAX_BOOMS; i++)
        if (booms[i].timer & ~BIG_BOOM) {
            int big = booms[i].timer & BIG_BOOM;
            if (!(--booms[i].timer & ~BIG_BOOM)) { booms[i].timer = 0; explode(booms[i].c, booms[i].r, big ? 2 : 1); }
        }
    for (int i = 0; i < MAX_FLASH; i++)
        if (flashes[i].timer && !--flashes[i].timer) draw_brick(flashes[i].c, flashes[i].r, 0);
}

/* The brick covering a pixel as row << 4 | column, or -1. */
HOT static int cell_at(int x, int y) {
    if (x < FIELD_L || x >= FIELD_R || y < FIELD_T || y >= FIELD_T + ROWS * 8) return -1;
    int c = (x - FIELD_L) >> 4, r = (y - FIELD_T) >> 3;
    return grid[r][c] ? r << 4 | c : -1;
}

/* ------------------------------------------------------------------ shield */
static void draw_shield(void) {
    volatile u16 *m = SCREENBLOCK(SB_FIELD) + (flip ? 0 : 19) * 32 + 1;
    u16 t = shield ? (T_SHIELD + ((frame >> 3) & 1)) | (PAL_BRICK + 4) << 12 | (flip ? 0x0800 : 0) : 0;
    int n = flip ? HUD_L - 1 : FIELD_TILES;       /* leave the score window alone */
    for (int i = 0; i < n; i++) m[i] = t;
}

/* ------------------------------------------------------------------- balls */
/* Both keep the direction a unit vector that is never close to horizontal:
 * norm_dx trusts dx and rebuilds dy, norm_dy does the reverse. */
static void norm_dx(Ball *b) {
    if (b->dx > 236) b->dx = 236;
    if (b->dx < -236) b->dx = -236;
    int dy = isqrt(65536 - b->dx * b->dx);
    b->dy = b->dy > 0 ? dy : -dy;
}

static void norm_dy(Ball *b) {
    int dy = b->dy;
    if (dy > -99 && dy < 99) dy = 99;             /* a rising ball tips over and falls */
    if (dy > 250) dy = 250;
    if (dy < -250) dy = -250;
    int dx = isqrt(65536 - dy * dy);
    b->dy = dy;
    b->dx = b->dx < 0 ? -dx : dx;
}

static void aim_from_paddle(Ball *b, int offset) {
    int i = offset * 16 / (pad_w / 2);
    if (i < -16) i = -16;
    if (i > 16) i = 16;
    b->dx = paddle_dx[i + 16];
    b->dy = paddle_dy[i + 16];
}

/* The direction held balls will leave in, all of them together: L and R turn it. */
static void aim_held(Ball *b) {
    (void)aim_from_paddle;
    b->dx = paddle_dx[serve_aim + 16];
    b->dy = paddle_dy[serve_aim + 16];
}

static void serve(void) {
    for (int i = 0; i < MAX_BALLS; i++) balls[i].active = 0;
    Ball *b = &balls[0];
    b->active = b->stuck = 1;
    b->stick_off = 0;
    b->bounces = b->squash = b->warp = 0;
    ball_speed = base_speed;
    serving = 1;
    serve_aim = rnd_range(9) - 4;
    rail_idx = -1;
    combo = 0;
    nballs = 1;
}

/* A copy of a ball, heading off about 25 degrees to one side. */
static Ball *clone_ball(const Ball *src, int side) {
    if (nballs >= MAX_BALLS) return 0;
    for (int j = 0; j < MAX_BALLS; j++) {
        if (balls[j].active) continue;
        Ball *b = &balls[j];
        int s = side ? 108 : -108;
        *b = *src;
        b->stuck = 0;
        b->dx = (src->dx * 232 - src->dy * s) >> 8;
        b->dy = (src->dx * s + src->dy * 232) >> 8;
        if (b->dy == 0) b->dy = -1;
        norm_dx(b);
        nballs++;
        return b;
    }
    return 0;
}

static void split_balls(void) {
    u8 was[MAX_BALLS];
    for (int i = 0; i < MAX_BALLS; i++) was[i] = balls[i].active;
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!was[i]) continue;
        Ball *src = &balls[i];
        if (src->stuck) { src->dx = 0; src->dy = -256; }
        for (int k = 0; k < 2; k++) {
            Ball *b = clone_ball(src, k);
            if (!b) return;
            if (src->stuck) { b->dy = -1; norm_dx(b); }
        }
    }
}

/* A ball that only ever sees walls and gold is caught in a loop: nudge it. */
static void count_bounce(Ball *b) {
    if (MUT(M_ERRATIC)) {
        b->dx += rnd_range(81) - 40;
        norm_dx(b);
    }
    if (++b->bounces > 24) {
        b->bounces = 0;
        b->dx += rnd() & 1 ? 56 : -56;
        norm_dx(b);
    }
}

static void wall_bounce(Ball *b) {
    sfx_play(SFX_WALL, 0);
    count_bounce(b);
}

/* What a ball finds at a pixel: a brick index or -1. Portals are open to a
 * ball that has just come out of one. */
HOT static int probe(const Ball *b, int x, int y) {
    int cell = cell_at(x, y);
    if (cell >= 0 && b->warp) {
        int t = grid[cell >> 4][cell & 15];
        if (t == B_PORTAL_A || t == B_PORTAL_B) return -1;
    }
    return cell;
}

static int teleport(Ball *b, int c, int r) {
    int t = grid[r][c];
    int pc = c, pr = r;
    for (int k = 1; k < ROWS * COLS; k++) {       /* the next one of its kind, in reading order */
        if (++pc == COLS) { pc = 0; if (++pr == ROWS) pr = 0; }
        if (grid[pr][pc] != t) continue;
        burst(b->x >> 8, b->y >> 8, brick_dust[t], 5, 200);
        b->x = brick_x(pc) << 8;
        b->y = brick_y(pr) << 8;
        b->warp = 16;
        burst(brick_x(pc), brick_y(pr), brick_dust[t], 6, 260);
        sfx_play(SFX_PORTAL, 0);
        return 1;
    }
    return 0;
}

enum { PASS, BOUNCE, WARPED, TURNED };

/* The ball, moving by v along an axis (0 = x), has touched brick `cell`. */
static int touch(Ball *b, int cell, int axis, int v) {
    int c = cell & 15, r = cell >> 4, t = grid[r][c];
    if (t == B_PORTAL_A || t == B_PORTAL_B) {
        if (teleport(b, c, r)) return WARPED;
        flash_brick(c, r);
        count_bounce(b);
        return BOUNCE;
    }
    if (t == B_MIRROR_F || t == B_MIRROR_B) {
        /* "/" swaps and negates the direction's parts, "\" just swaps them */
        int ndx = t == B_MIRROR_F ? -b->dy : b->dy, ndy = t == B_MIRROR_F ? -b->dx : b->dx;
        int lead = axis ? ndy : ndx;
        flash_brick(c, r);
        sfx_play(SFX_MIRROR, 0);
        count_bounce(b);
        if (v > 0 ? lead >= 0 : lead <= 0) return BOUNCE;     /* would carry on into the mirror */
        b->dx = ndx; b->dy = ndy;
        norm_dx(b);
        return TURNED;
    }
    if (fx[FX_BREAKER]) {                         /* ploughs through anything, gold and shields included; */
        hit_brick(c, r, 100);                     /* with blast as well, exploding as it goes */
        if (fx[FX_BLAST]) queue_boom(c, r, 1);
        return PASS;
    }
    if (t != B_GOLD && !shielded[r][c]) {
        if (fx[FX_BLAST]) { hit_brick(c, r, 99); queue_boom(c, r, 1); b->bounces = 0; return BOUNCE; }
        if (fx[FX_DIVIDER]) split_req = 1;
    }
    if (hit_brick(c, r, 1)) b->bounces = 0;
    else count_bounce(b);
    return BOUNCE;
}

HOT static void step_ball(Ball *b, int vx, int vy) {
    int open = MUT(M_NOWALLS);

    /* horizontal move */
    s32 nx = b->x + vx;
    int px = nx >> 8, py = b->y >> 8;
    if (!open && px - BALL_R < FIELD_L) { nx = (FIELD_L + BALL_R) << 8; b->dx = iabs(b->dx); b->squash = 0x84; wall_bounce(b); impact(FIELD_L, py); }
    else if (!open && px + BALL_R > FIELD_R) { nx = (FIELD_R - BALL_R) << 8; b->dx = -iabs(b->dx); b->squash = 0x84; wall_bounce(b); impact(FIELD_R, py); }
    else {
        int ex = vx > 0 ? px + BALL_R - 1 : px - BALL_R;
        int cell = probe(b, ex, py);
        if (cell < 0) cell = probe(b, ex, py - BALL_R);
        if (cell < 0) cell = probe(b, ex, py + BALL_R - 1);
        if (cell >= 0) {
            int res = touch(b, cell, 0, vx);
            if (res == WARPED) return;
            if (res != PASS) { nx = b->x; b->squash = 0x84; impact(ex, py); }
            if (res == BOUNCE) b->dx = -b->dx;
        }
        if (open) {                               /* out of one side, in from the other */
            if (nx < -(BALL_R << 8)) nx += (SCREEN_W + 2 * BALL_R) << 8;
            else if (nx > (SCREEN_W + BALL_R) << 8) nx -= (SCREEN_W + 2 * BALL_R) << 8;
        }
    }
    b->x = nx;

    /* vertical move */
    s32 ny = b->y + vy;
    px = b->x >> 8; py = ny >> 8;
    if (!open && py - BALL_R < FIELD_T) { ny = (FIELD_T + BALL_R) << 8; b->dy = iabs(b->dy); b->squash = 4; wall_bounce(b); impact(px, FIELD_T); }
    else {
        int ey = vy > 0 ? py + BALL_R - 1 : py - BALL_R;
        int cell = probe(b, px, ey);
        if (cell < 0) cell = probe(b, px - BALL_R, ey);
        if (cell < 0) cell = probe(b, px + BALL_R - 1, ey);
        if (cell >= 0) {
            int res = touch(b, cell, 1, vy);
            if (res == WARPED) return;
            if (res != PASS) { ny = b->y; b->squash = 4; impact(px, ey); }
            if (res == BOUNCE) b->dy = -b->dy;
        }
        if (open && ny < -(BALL_R << 8)) ny = (SCREEN_H + BALL_R) << 8;   /* out of the top, in from below */
    }
    b->y = ny;
    py = ny >> 8;

    int left = pad_x >> 8, right = left + pad_w;
    int reach = fx[FX_MAGNET] ? 10 : 0;           /* the magnet snatches a ball just off either end */
    if (b->dy > 0 && py + BALL_R >= PADDLE_Y && py + BALL_R <= PADDLE_Y + 7 &&
        px + BALL_R > left - reach && px - BALL_R < right + reach) {
        int offset = px - (left + right) / 2;
        b->y = (PADDLE_Y - BALL_R) << 8;
        aim_from_paddle(b, offset);
        b->bounces = 0;
        b->squash = 5;
        combo = 0;
        pad_bump = 5;
        if (ball_speed < base_speed + 150) ball_speed += 6;
        if (MUT(M_ELASTIC)) resize_paddle(pad_w - 4);
        if (fx[FX_CATCH]) {
            int half = pad_w / 2 - 2, others = 0;
            for (int i = 0; i < MAX_BALLS; i++) others |= balls[i].active && balls[i].stuck && i != rail_idx;
            if (!others) {                        /* the first one caught sets the aim, by where it landed */
                int a = offset * 16 / (pad_w / 2);
                serve_aim = a < -16 ? -16 : (a > 16 ? 16 : a);
            }
            b->stuck = 1;
            b->stick_off = offset < -half ? -half : (offset > half ? half : offset);
            catch_timer = 150;
            sfx_play(SFX_CATCH, 0);
        } else {
            sfx_play(SFX_PADDLE, 0);
        }
        burst(px, PADDLE_Y, 14, 4, 160);
        impact(px, PADDLE_Y);
        return;
    }
    if (shield && b->dy > 0 && py + BALL_R >= SHIELD_Y) {
        b->y = (SHIELD_Y - BALL_R) << 8;
        b->dy = -b->dy;
        b->squash = 5;
        shield = 0;
        void_timer = 480;
        draw_shield();
        sfx_play(SFX_SHIELD, 0);
        burst(px, SHIELD_Y, 14, 10, 260);
    } else if (b->dy > 0 && py - BALL_R >= SCREEN_H) {
        b->active = 0;
    }
}

static void launch(Ball *b) {
    b->stuck = 0;
    aim_held(b);
    sfx_play(SFX_LAUNCH, 0);
    if (serving && (MUT(M_TRIPLE) || heavy_rain())) {
        clone_ball(b, 0);
        clone_ball(b, 1);
        if (SYN(S_ALLIN)) {                       /* two more, wider still */
            Ball *l = clone_ball(b, 0), *r = clone_ball(b, 1);
            if (l) { l->dx -= 70; norm_dx(l); }
            if (r) { r->dx += 70; norm_dx(r); }
        }
    }
}

/* Magnet ball: plain bricks near the leading ball slide a cell towards it. */
static void magball_pull(Ball *lead) {
    int bc = ((lead->x >> 8) - FIELD_L) >> 4, br = ((lead->y >> 8) - FIELD_T) >> 3, moved = 0;
    u16 done[ROWS];
    for (int r = 0; r < ROWS; r++) done[r] = 0;
    for (int r = br - 5; r <= br + 5; r++)
        for (int c = bc - 3; c <= bc + 3; c++) {
            if (r < 0 || r >= ROWS || c < 0 || c >= COLS || (done[r] >> c & 1)) continue;
            int t = grid[r][c];
            if (!t || (t > B_STEEL && t != B_TNT && t != B_BOMB) || shielded[r][c]) continue;
            int sc = c < bc ? 1 : (c > bc ? -1 : 0), sr = r < br ? 1 : (r > br ? -1 : 0);
            int wide = iabs(bc - c) * 2 >= iabs(br - r);          /* cells are twice as wide as tall */
            for (int k = 0; k < 2; k++) {
                int c2 = c + ((k == 0) == wide ? sc : 0), r2 = r + ((k == 0) == wide ? 0 : sr);
                if ((c2 == c && r2 == r) || r2 < 0 || r2 >= ROWS || brick_y(r2) > PADDLE_Y - 30 ||
                    grid[r2][c2] || !cell_free(c2, r2)) continue;        /* never down onto the paddle */
                u8 v; u16 w;
                v = grid[r][c]; grid[r][c] = grid[r2][c2]; grid[r2][c2] = v;
                v = hp[r][c]; hp[r][c] = hp[r2][c2]; hp[r2][c2] = v;
                v = orig[r][c]; orig[r][c] = orig[r2][c2]; orig[r2][c2] = v;
                v = shown[r][c]; shown[r][c] = shown[r2][c2]; shown[r2][c2] = v;
                w = respawn[r][c]; respawn[r][c] = respawn[r2][c2]; respawn[r2][c2] = w;
                for (int i = 0; i < 3; i++) if (rail_cell[i] == (r << 4 | c)) rail_cell[i] = r2 << 4 | c2;
                done[r2] |= 1 << c2;
                draw_brick(c, r, 0);
                draw_brick(c2, r2, 0);
                particle(brick_x(c), brick_y(r), 0, 0, 8, 2);
                moved = 1;
                break;
            }
        }
    if (moved) grid_changed();
}

/* Gravity ball: the first few balls lean towards their nearest brick. */
HOT static void gravity_steer(void) {
    int done = 0;
    for (int i = 0; i < MAX_BALLS && done < 4; i++) {
        Ball *b = &balls[i];
        if (!b->active || b->stuck) continue;
        done++;
        int px = b->x >> 8, py = b->y >> 8, best = 1 << 30, tx = px;
        for (int r = 0; r < ROWS; r++)
            for (int c = 0; c < COLS; c++) {
                if (!grid[r][c] || is_fixed(grid[r][c])) continue;
                int d = iabs(brick_x(c) - px) + iabs(brick_y(r) - py) * 2;
                if (d < best) { best = d; tx = brick_x(c); }
            }
        if (iabs(tx - px) > 6) {
            b->dx += tx > px ? 26 : -26;
            norm_dx(b);
        }
    }
}

HOT static void update_balls(void) {
    int pal = OP_BALL + (fx[FX_BREAKER] ? 1 : (fx[FX_BLAST] ? 2 : 0));
    int bend_tick = !(frame & 3), trail = fx[FX_BREAKER] || fx[FX_BLAST];
    if (catch_timer) catch_timer--;
    if (fx[FX_GRAVITY] && !(frame & 7)) gravity_steer();
    Ball *lead = 0;                               /* magnet ball: the first ball in flight is the magnet */
    if (fx[FX_MAGBALL])
        for (int i = 0; i < MAX_BALLS && !lead; i++)
            if (balls[i].active && !balls[i].stuck) lead = &balls[i];
    if (lead && !finale && frame % 14 == 0) magball_pull(lead);
    nballs = 0;
    for (int i = 0; i < MAX_BALLS; i++) nballs += balls[i].active;
    for (int i = 0; i < MAX_BALLS; i++) {
        Ball *b = &balls[i];
        if (!b->active) continue;
        if (b->warp) b->warp--;
        if (b->squash & 0x7F) b->squash--;
        if (i == rail_idx) {                      /* it is the beam for now: nothing to move or draw */
            b->x = ((pad_x >> 8) + pad_w / 2) << 8;
            b->y = (PADDLE_Y - BALL_R) << 8;
            nballs++;
            continue;
        }
        if (b->stuck) {
            b->x = ((pad_x >> 8) + pad_w / 2 + b->stick_off) << 8;
            b->y = (PADDLE_Y - BALL_R) << 8;
            if ((pressed & (KEY_A | KEY_B)) || (!serving && !catch_timer)) { launch(b); serving = 0; }
        } else {
            if (fx[FX_MAGNET] && b->dy > 0 && !((frame + i) & 1)) {
                /* magnet capsule: a falling ball that would miss is steered on to the paddle */
                int px = b->x >> 8, fall = PADDLE_Y - (b->y >> 8);
                if (fall > 0 && fall < 124) {
                    int left = (pad_x >> 8) + 5, right = (pad_x >> 8) + pad_w - 5;
                    int ddx = px < left ? left - px : (px > right ? right - px : 0);
                    pad_pull = 8;
                    if (ddx) {
                        int len = iabs(ddx) > fall ? iabs(ddx) + fall / 2 : fall + iabs(ddx) / 2;
                        int want = ddx * 300 / len;           /* a little past true, to be sure of it */
                        b->dx += (want - b->dx) / 2 + (ddx > 0 ? 12 : -12);
                        norm_dx(b);
                    }
                }
            }
            if (bend_tick) {
                int px = b->x >> 8, py = b->y >> 8, bent = 0;
                if (MUT(M_WIND)) { b->dx += wind * 9; bent = 1; }
                for (int m = 0; m < num_magnets; m++) {
                    int ddx = brick_x(magnets[m].c) - px, ddy = brick_y(magnets[m].r) - py;
                    if (iabs(ddx) >= 76 || iabs(ddy) >= 54) continue;
                    magnets[m].timer = 12;        /* pulling: show its field */
                    if (iabs(ddx) > 4) { b->dx += ddx > 0 ? 44 : -44; bent = 1; }
                }
                if (bent) norm_dx(b);
                if (lead && b != lead) {                  /* the other balls swarm to the magnet ball */
                    int ddx = (lead->x >> 8) - px, ddy = (lead->y >> 8) - py;
                    if (iabs(ddx) >= iabs(ddy)) { if (iabs(ddx) > 6) { b->dx += ddx > 0 ? 50 : -50; norm_dx(b); } }
                    else { b->dy += ddy > 0 ? 50 : -50; norm_dy(b); }
                }
                if (MUT(M_HEAVY)) { b->dy += 7; norm_dy(b); }
            }
            /* fast balls move in two half steps so they cannot skip a brick; the
             * velocity is re-read each step because a bounce changes it */
            int steps = ball_speed > 512 ? 2 : 1, shift = steps == 2 ? 9 : 8;
            for (int s = 0; s < steps && b->active && !b->stuck; s++) {
                step_ball(b, (b->dx * ball_speed) >> shift, (b->dy * ball_speed) >> shift);
                if (split_req) {
                    split_req = 0;
                    if (clone_ball(b, rnd() & 1)) sfx_play(SFX_SPLIT, 0);
                }
            }
            if (!b->active) continue;
            if (trail && !(frame & 1) && i < 8)
                particle((b->x >> 8) - 1, (b->y >> 8) - 1, 0, -20, 9, fx[FX_BREAKER] ? 12 + (frame >> 1 & 1) : 7);
        }
        int px = b->x >> 8, py = b->y >> 8;
        if (fx[FX_GHOST] && !b->stuck && py < 116 && (frame + i * 7) % 28 >= 7) continue;
        int tile = O_BALL;
        if (b->squash & 0x7F) tile += b->squash & 0x80 ? 2 : 1;
        b->spare = oam_n;                         /* where its sprite is, for slow-mo */
        sprite(px - 4, py - 4, tile, b == lead ? OP_BALL + 2 : pal, 0, 0, 0);
        if (b == lead) {                              /* its field closes in from all four sides */
            int d = 7 - ((frame >> 1) & 7), n = d < 3 ? 0 : (d < 6 ? 1 : 2);
            sprite(px - 12 - d, py - 4, O_WAVE + n, OP_WAVE, 0, 0, 0);
            sprite(px + 4 + d, py - 4, O_WAVE + n, OP_WAVE, 0, 0, 1);
            sprite(px - 8, py - 12 - d, O_WAVE_UP + n * 2, OP_WAVE, 1, 0, 0);
            sprite(px - 8, py + 4 + d, O_WAVE_DOWN + n * 2, OP_WAVE, 1, 0, 0);
        }
    }
}

/* ----------------------------------------------------------------- snipers */
/* Whether nothing stands between a sniper block and a point. */
static int clear_shot(int c, int r, int tx, int ty) {
    int x0 = brick_x(c), y0 = brick_y(r), dx = tx - x0, dy = ty - y0;
    int n = (iabs(dx) > iabs(dy) ? iabs(dx) : iabs(dy)) / 4;
    if (n < 5) return 0;                          /* point blank: hold fire */
    for (int i = 1; i < n; i++) {
        int cell = cell_at(x0 + dx * i / n, y0 + dy * i / n);
        if (cell >= 0 && cell != (r << 4 | c)) return 0;
    }
    return 1;
}

static void bullet_burst(Bullet *bl) {
    int x = bl->x >> 8, y = bl->y >> 8;
    bl->active = 0;
    blast(x, y, 0);
    burst(x, y, 13, 5, 260);
    sfx_play(SFX_HARD, 0);
}

/* One sniper at a time: it tracks a ball with a dotted line, locks on to
 * where the ball will be, and fires. */
static void sniper_tick(void) {
    if (!num_snipers) { snipe.state = 0; return; }
    if (!snipe.state) {
        if (snipe.timer) { snipe.timer--; return; }
        snipe.timer = 14;                         /* nothing to shoot at: look again shortly */
        Cell *sn = &snipers[rnd_range(num_snipers)];
        int start = rnd_range(MAX_BALLS);
        for (int k = 0; k < MAX_BALLS; k++) {
            int i = start + k < MAX_BALLS ? start + k : start + k - MAX_BALLS;
            Ball *b = &balls[i];
            if (!b->active || b->stuck) continue;
            if (!clear_shot(sn->c, sn->r, b->x >> 8, b->y >> 8)) break;
            snipe.state = 1; snipe.timer = 64;
            snipe.c = sn->c; snipe.r = sn->r; snipe.ball = i;
            sfx_play(SFX_TICK, 12);
            break;
        }
        return;
    }
    Ball *b = &balls[snipe.ball];
    if (grid[snipe.r][snipe.c] != B_SNIPER || !b->active || b->stuck) {      /* lost its target, or its life */
        snipe.state = 0; snipe.timer = 50;
        return;
    }
    int x0 = brick_x(snipe.c), y0 = brick_y(snipe.r);
    if (snipe.timer > 14) {                       /* tracking */
        snipe.tx = b->x >> 8; snipe.ty = b->y >> 8;
    } else if (snipe.timer == 14) {               /* lock: lead the ball by its flight time */
        int vx = (b->dx * ball_speed) >> 8, vy = (b->dy * ball_speed) >> 8;      /* 24.8 per frame */
        int d = iabs((b->x >> 8) - x0) + iabs((b->y >> 8) - y0);
        int t = 14 + d / 5;
        snipe.tx = (b->x + vx * t) >> 8; snipe.ty = (b->y + vy * t) >> 8;
        if (snipe.tx < FIELD_L + 4) snipe.tx = FIELD_L + 4;
        if (snipe.tx > FIELD_R - 4) snipe.tx = FIELD_R - 4;
        if (snipe.ty < FIELD_T + 4) snipe.ty = FIELD_T + 4;
        if (snipe.ty > PADDLE_Y) snipe.ty = PADDLE_Y;
        sfx_play(SFX_TICK, 19);
        flash_brick(snipe.c, snipe.r);
    }
    /* the sight line: red dots marching towards the target, white once locked */
    int dx = snipe.tx - x0, dy = snipe.ty - y0;
    int n = (iabs(dx) > iabs(dy) ? iabs(dx) : iabs(dy)) / 8;
    if (n > 20) n = 20;
    int locked = snipe.timer <= 14, colour = locked && (frame & 2) ? 15 : 1;
    for (int i = 1; i <= n; i++) {
        int f = i * 8 - (locked ? 0 : (frame & 7));
        sprite(x0 + dx * f / (n * 8) - 1, y0 + dy * f / (n * 8) - 1, O_PARTICLE + (locked ? 0 : 15) + colour - 1, OP_PARTICLE, 0, 0, 0);
    }
    if (--snipe.timer) return;
    snipe.state = 0;
    snipe.timer = 170 + rnd_range(110) - num_snipers * 12;
    for (int i = 0; i < MAX_BULLETS; i++) {
        Bullet *bl = &bullets[i];
        if (bl->active) continue;
        int len = iabs(dx) > iabs(dy) ? iabs(dx) + iabs(dy) / 2 : iabs(dy) + iabs(dx) / 2;       /* near enough */
        if (len < 1) len = 1;
        bl->active = 1; bl->bounced = 0; bl->grace = 8;
        bl->x = x0 << 8; bl->y = y0 << 8;
        bl->vx = dx * 1200 / len; bl->vy = dy * 1200 / len;
        sfx_play(SFX_SNIPE, 0);
        flash_brick(snipe.c, snipe.r);
        burst(x0, y0, 13, 4, 200);
        if (shake < 3) shake = 3;
        break;
    }
}

static void update_bullets(void) {
    int left = pad_x >> 8, right = left + pad_w;
    for (int i = 0; i < MAX_BULLETS; i++) {
        Bullet *bl = &bullets[i];
        if (!bl->active) continue;
        bl->x += bl->vx; bl->y += bl->vy;
        if (bl->grace) bl->grace--;
        int px = bl->x >> 8, py = bl->y >> 8, hit = 0;
        for (int k = 0; k < MAX_BALLS && !hit; k++) {         /* a ball: knock it on to the bullet's course */
            Ball *b = &balls[k];
            if (!b->active || b->stuck || iabs((b->x >> 8) - px) > 6 || iabs((b->y >> 8) - py) > 6) continue;
            b->dx = bl->vx / 5;
            b->dy = bl->vy >= 0 ? 1 : -1;
            norm_dx(b);
            b->squash = 5;
            b->bounces = 0;
            impact(px, py);
            sfx_play(SFX_MIRROR, 0);
            if (shake < 5) shake = 5;
            hit = 1;
        }
        if (hit) { bullet_burst(bl); continue; }
        if (bl->vy > 0 && py >= PADDLE_Y && py <= PADDLE_Y + 8 && px > left - 3 && px < right + 3) {
            int k = (px - (left + right) / 2) * 16 / (pad_w / 2);      /* the paddle sends it back like a ball */
            if (k < -16) k = -16;
            if (k > 16) k = 16;
            bl->vx = paddle_dx[k + 16] * 5; bl->vy = paddle_dy[k + 16] * 5;
            bl->y = (PADDLE_Y - 2) << 8;
            bl->bounced = 1;
            pad_bump = 5;
            impact(px, PADDLE_Y);
            sfx_play(SFX_PADDLE, 0);
            continue;
        }
        if (py >= SCREEN_H + 4 || px < -4 || px > SCREEN_W + 4 || py < -4) { bl->active = 0; continue; }
        if (!MUT(M_NOWALLS) && (px <= FIELD_L || px >= FIELD_R || py <= FIELD_T)) { bullet_burst(bl); continue; }
        int cell = bl->grace ? -1 : cell_at(px, py);
        if (cell >= 0) {                                      /* a returned bullet does a brick real harm */
            if (bl->bounced) hit_brick(cell & 15, cell >> 4, 3);
            else flash_brick(cell & 15, cell >> 4);
            bullet_burst(bl);
            continue;
        }
        sprite(px - 4, py - 4, O_BULLET, OP_SHOT, 0, 0, 0);
        if (!(frame & 1)) particle(px, py, 0, 0, 7, bl->bounced ? 14 : 1);
    }
}

/* Waves closing in on every magnet that is pulling a ball. */
static void draw_magnets(void) {
    int drawn = 0;
    for (int m = 0; m < num_magnets; m++) {
        if (!magnets[m].timer) continue;
        magnets[m].timer--;
        if (++drawn > 4) continue;                /* a field of magnets: sprites for the first few only */
        int x = brick_x(magnets[m].c), y = brick_y(magnets[m].r) - 4;
        for (int k = 0; k < 2; k++) {
            int d = 15 - (((frame >> 1) & 7) + k * 8);        /* 15 = far out .. 0 = at the block */
            int n = d < 5 ? 0 : (d < 10 ? 1 : 2), v = d >> 1;
            sprite(x - 14 - d, y, O_WAVE + n, OP_WAVE, 0, 0, 0);
            sprite(x + 6 + d, y, O_WAVE + n, OP_WAVE, 0, 0, 1);
            sprite(x - 8, y - 6 - v, O_WAVE_UP + n * 2, OP_WAVE, 1, 0, 0);
            sprite(x - 8, y + 6 + v, O_WAVE_DOWN + n * 2, OP_WAVE, 1, 0, 0);
        }
    }
}

static Ball *first_ball(void) {
    for (int i = 0; i < MAX_BALLS; i++) if (balls[i].active) return &balls[i];
    return 0;
}

/* A dotted line along the path a ball would take from a point. */
static void trace_path(int x, int y, int dx, int dy, int dots, int bold) {
    dx *= 7; dy *= 7;
    for (int i = 0; i < dots; i++) {
        x += dx; y += dy;
        int px = x >> 8, py = y >> 8;
        if (MUT(M_NOWALLS)) {
            if (px < 0 || px >= SCREEN_W || py < 0) return;
        } else {
            if (px < FIELD_L + BALL_R) { x = (FIELD_L + BALL_R) << 8; dx = -dx; }
            if (px > FIELD_R - BALL_R) { x = (FIELD_R - BALL_R) << 8; dx = -dx; }
            if (py < FIELD_T + BALL_R) { y = (FIELD_T + BALL_R) << 8; dy = -dy; }
        }
        px = x >> 8; py = y >> 8;
        if (py > PADDLE_Y - 2 || cell_at(px, py) >= 0) return;
        sprite(px, py, O_PARTICLE + (bold ? 15 : 30) + 10, OP_PARTICLE, 0, 0, 0);
    }
}

/* Trajectory mutator: where the first ball is heading. */
static void draw_trajectory(int dots, int bold) {
    Ball *b = first_ball();
    if (b && b - balls == rail_idx) b = 0;
    for (int i = 0; i < MAX_BALLS && (!b || b->stuck); i++)
        if (balls[i].active && !balls[i].stuck) b = &balls[i];
    if (b && !b->stuck) trace_path(b->x, b->y, b->dx, b->dy, dots, bold);
}

/* Held balls: the way they will be thrown. A serve of three shows all three. */
static void draw_aim(void) {
    Ball *b = 0;
    for (int i = MAX_BALLS - 1; i >= 0; i--)
        if (balls[i].active && balls[i].stuck && i != rail_idx) b = &balls[i];
    if (!b) return;
    Ball aim = *b;
    aim_held(&aim);
    trace_path(aim.x, aim.y, aim.dx, aim.dy, 20, 1);
    if (serving && (MUT(M_TRIPLE) || heavy_rain()))
        for (int k = 0; k < 2; k++) {             /* the same turn clone_ball gives them */
            Ball side = aim;
            int t = k ? 108 : -108;
            side.dx = (aim.dx * 232 - aim.dy * t) >> 8;
            side.dy = (aim.dx * t + aim.dy * 232) >> 8;
            if (side.dy == 0) side.dy = -1;
            norm_dx(&side);
            trace_path(side.x, side.y, side.dx, side.dy, 14, 0);
        }
}

/* ----------------------------------------------------------------- railgun */
/* The ball turns into a beam: out of the middle of the paddle to a side wall,
 * on to a brick, across to the other wall and back into the paddle, a new
 * path every shot. Everything on the way breaks. */
static void rail_start(void) {
    fx[FX_RAIL] = fx_time[FX_RAIL];
    if (rail_idx >= 0 && balls[rail_idx].active) return;
    Ball *b = 0;
    for (int i = MAX_BALLS - 1; i >= 0; i--)
        if (balls[i].active && (!b || (b->stuck && !balls[i].stuck) || balls[i].stuck == b->stuck)) b = &balls[i];
    if (!b) return;
    rail_idx = b - balls;
    b->stuck = 1;
    b->stick_off = 0;
    b->bounces = b->squash = 0;
    serving = 0;
    rail.age = 255;
}

static void rail_end(void) {
    fx[FX_RAIL] = 0;
    if (rail_idx < 0) return;
    Ball *b = &balls[rail_idx];
    int a = rnd_range(13) - 6;
    rail_idx = -1;
    if (!b->active) return;
    b->stuck = 0;
    b->dx = paddle_dx[a + 16];
    b->dy = paddle_dy[a + 16];
    sfx_play(SFX_LAUNCH, 0);
}

static void rail_tick(void) {
    if (rail_idx < 0) return;
    if (!fx[FX_RAIL] || finale) { rail_end(); return; }
    int cx = (pad_x >> 8) + pad_w / 2, cy = PADDLE_Y - 3;
    if (!(frame & 3)) particle(cx - 6 + rnd_range(12), cy, 0, -60, 10, 1 + rnd_range(7));
    if (rail.age >= 44) {                         /* fire: pick the walls' heights and a brick to go through */
        if (fx[FX_RAIL] < 24) return;             /* no time left for another */
        rail.age = 0;
        rail.side ^= 1;
        rail.ya = FIELD_T + 10 + rnd_range(PADDLE_Y - FIELD_T - 40);
        rail.yc = FIELD_T + 10 + rnd_range(PADDLE_Y - FIELD_T - 40);
        rail.bx = FIELD_L + 24 + rnd_range(FIELD_R - FIELD_L - 48);
        rail.by = FIELD_T + 6;
        int c = rnd_range(COLS), r = rnd_range(ROWS), skip = rnd() & 3;
        for (int i = 0; i < COLS * ROWS; i++) {   /* some brick still standing */
            int t = grid[r][c];
            if (t && t != B_PORTAL_A && t != B_PORTAL_B && t != B_MIRROR_F && t != B_MIRROR_B) {
                rail.bx = brick_x(c); rail.by = brick_y(r);
                if (!skip--) break;
            }
            if (++c == COLS) { c = 0; if (++r == ROWS) r = 0; }
        }
        if (shake < 10) shake = 10;
        if (flash < 2) flash = 2;
        pad_bump = 5;
        sfx_play(SFX_SNIPE, 0);
        sfx_play(SFX_EXPLODE, 6);
        burst(cx, cy, 11, 8, 300);
    }
    int age = rail.age++;
    if (age >= 22) return;                        /* the beam itself lasts a third of a second */
    int wx0 = rail.side ? FIELD_R - 4 : FIELD_L + 4, wx1 = rail.side ? FIELD_L + 4 : FIELD_R - 4;
    int px[5] = { cx, wx0, rail.bx, wx1, cx }, py[5] = { cy, rail.ya, rail.by, rail.yc, cy };
    int kills = 0, left = (age + 1) * 3;          /* it shoots out along its path, then holds */
    int show = age < 16 || (age & 1);             /* and flickers out */
    for (int seg = 0; seg < 4; seg++) {
        int dx = px[seg + 1] - px[seg], dy = py[seg + 1] - py[seg];
        int n = (iabs(dx) > iabs(dy) ? iabs(dx) : iabs(dy)) / 5;
        if (n < 1) n = 1;
        int sx = (dx << 8) / n, sy = (dy << 8) / n, x = px[seg] << 8, y = py[seg] << 8;
        for (int i = 0; i < n && age < 16 && kills < 2; i++) {    /* a couple of bricks a frame: it eats along its path */
            x += sx; y += sy;
            int cell = cell_at(x >> 8, y >> 8);
            if (cell < 0) continue;
            int t = grid[cell >> 4][cell & 15];
            if (t == B_PORTAL_A || t == B_PORTAL_B || t == B_MIRROR_F || t == B_MIRROR_B) continue;
            hit_brick(cell & 15, cell >> 4, 100);
            kills++;
        }
        /* the beam: a rainbow band turned to the segment's angle, laid end to end */
        int len = isqrt(dx * dx + dy * dy);
        if (len < 2 || !show) continue;
        int ux = (dx << 8) / len, uy = (dy << 8) / len;
        int pieces = (len + 29) / 30, step = (len << 8) / pieces;
        int fy = flip ? -uy : uy, turn = (frame >> 1) & 1 ? -1 : 1;       /* shimmer: end for end */
        s16 *m = &rail_mtx[seg * 4];
        m[0] = ux * turn; m[1] = fy * turn; m[2] = -fy * turn; m[3] = ux * turn;
        for (int i = 0; i < pieces && left > 0 && oam_n < oam_limit; i++, left--) {
            int pos = step / 2 + i * step;
            int bx = px[seg] + ((ux * pos) >> 16) + shake_x, by = py[seg] + ((uy * pos) >> 16) + shake_y;
            if (flip) by = SCREEN_H - by;
            if (bx < -15 || bx > SCREEN_W + 15 || by < -15 || by > SCREEN_H + 15) continue;
            u16 *o = &oam_buf[oam_n++ * 4];
            o[0] = ((by - 16) & 0xFF) | 0x0100;
            o[1] = ((bx - 16) & 0x1FF) | seg << 9 | 2 << 14;
            o[2] = O_BEAM | 1 << 10 | OP_PARTICLE << 12;
        }
    }
}

/* ------------------------------------------------------- paddle and capsules */
static void resize_paddle(int w) {
    if (w < PAD_MIN) w = PAD_MIN;
    if (w > PAD_MAX) w = PAD_MAX;
    int x = (pad_x >> 8) + pad_w / 2 - w / 2;
    pad_w = w;
    if (x < FIELD_L) x = FIELD_L;
    if (x > FIELD_R - w) x = FIELD_R - w;
    pad_x = x << 8;
}

static void clear_effects(void) {
    for (int i = 0; i < MAX_BULLETS; i++) bullets[i].active = 0;
    snipe.state = 0; snipe.timer = 120;
    for (int i = 0; i < FX_COUNT; i++) fx[i] = 0;
    for (int i = 0; i < MAX_CAPS; i++) caps[i].active = 0;
    for (int i = 0; i < MAX_SHOTS; i++) shots[i].active = 0;
    if (shield) { shield = 0; draw_shield(); }
    catch_timer = 0;
    rail_idx = -1;
}

static void lose_life(void) {
    int centre = (pad_x >> 8) + pad_w / 2;
    for (int i = 0; i < MAX_BALLS; i++) balls[i].active = 0;
    clear_effects();
    focus_timer = 0;
    burst(centre, PADDLE_Y + 3, 14, 14, 420);
    burst(centre, PADDLE_Y + 3, 11, 10, 300);
    burst(centre, PADDLE_Y + 3, 15, 8, 360);
    sfx_play(SFX_LOST, 0);
    shake = 14;
    hitstop = 4;
    flash = 4;
    lives--;
    state = ST_LOST;
    state_timer = 80;
}

static void collect(int type) {
    if (type >= NUM_CAPSULES) return;
    int good = type < NUM_GOOD_CAPSULES;
    int sound = good ? SFX_GOOD : SFX_BAD;
    if (good) add_score(50);
    switch (type) {
    case CAP_EXPAND: resize_paddle(pad_w + 16); sound = SFX_EXPAND; break;
    case CAP_SHRINK: resize_paddle(pad_w - 12); sound = SFX_SHRINK; break;
    case CAP_MULTI: split_balls(); serving = 0; sound = SFX_MULTI; break;
    case CAP_BREAKER: fx[FX_BREAKER] = fx_time[FX_BREAKER]; sound = SFX_POWER; break;
    case CAP_BLAST: fx[FX_BLAST] = fx_time[FX_BLAST]; sound = SFX_POWER; break;
    case CAP_LASER: fx[FX_LASER] = fx_time[FX_LASER]; break;
    case CAP_CATCH: fx[FX_CATCH] = fx_time[FX_CATCH]; break;
    case CAP_SLOW: ball_speed = base_speed * 3 / 4; break;
    case CAP_FAST: ball_speed += 150; if (ball_speed > base_speed + 300) ball_speed = base_speed + 300; break;
    case CAP_LIFE: if (lives < MAX_LIVES) lives++; sound = SFX_LIFE; break;
    case CAP_SHIELD: shield = 1; draw_shield(); break;
    case CAP_DOUBLE: fx[FX_DOUBLE] = fx_time[FX_DOUBLE]; break;
    case CAP_DIVIDER: fx[FX_DIVIDER] = fx_time[FX_DIVIDER]; sound = SFX_POWER; break;
    case CAP_GRAVITY: fx[FX_GRAVITY] = fx_time[FX_GRAVITY]; break;
    case CAP_MAGNET: fx[FX_MAGNET] = fx_time[FX_MAGNET]; break;
    case CAP_MAGBALL: fx[FX_MAGBALL] = fx_time[FX_MAGBALL]; sound = SFX_POWER; break;
    case CAP_RAILGUN: rail_start(); sound = SFX_POWER; break;
    case CAP_REVERSE: fx[FX_REVERSE] = fx_time[FX_REVERSE]; break;
    case CAP_GHOST: fx[FX_GHOST] = fx_time[FX_GHOST]; break;
    case CAP_ANCHOR: fx[FX_ANCHOR] = fx_time[FX_ANCHOR]; break;
    }
    sfx_play(sound, 0);
    message(cap_name[type], PAL_BRICK + (good ? 3 : 0));
}

static void draw_paddle(int x, int pal) {
    int y = PADDLE_Y + (pad_bump > 2 ? 2 : (pad_bump ? 1 : 0)), w = pad_w;
    /* drawn front to back: caps and light first, then the middle, which is
     * plain enough to overlap itself for any width */
    sprite(x, y, O_PAD_CAP, pal, 0, 0, 0);
    sprite(x + w - 8, y, O_PAD_CAP, pal, 0, 0, 1);
    if (w >= 28) sprite(x + w / 2 - 4, y, O_PAD_LIGHT, pal, 0, 0, 0);
    int pos = x + 8, rem = w - 16;
    while (rem >= 32) { sprite(pos, y, O_PAD_MID, pal, 1, 1, 0); pos += 32; rem -= 32; }
    if (rem >= 16) { sprite(pos, y, O_PAD_MID, pal, 1, 0, 0); pos += 16; rem -= 16; }
    if (rem >= 8) { sprite(pos, y, O_PAD_MID, pal, 0, 0, 0); pos += 8; rem -= 8; }
    if (rem > 0) sprite(x + w - 16, y, O_PAD_MID, pal, 0, 0, 0);
}

static void update_paddle(int control) {
    if (pad_bump) pad_bump--;
    if (control) {
        int speed = 800;
        if (fx[FX_ANCHOR]) speed = 330;
        int dir = (keys & KEY_RIGHT ? 1 : 0) - (keys & KEY_LEFT ? 1 : 0);
        if (fx[FX_REVERSE]) dir = -dir;
        if (MUT(M_INERTIA)) {                    /* the paddle has weight: it speeds up and coasts */
            pad_v += dir * (speed / 9);
            if (!dir) pad_v -= pad_v / 12;
            if (pad_v > speed + 300) pad_v = speed + 300;
            if (pad_v < -speed - 300) pad_v = -speed - 300;
        } else {
            pad_v = dir * speed;
        }
        pad_x += pad_v;
        if (pad_x < FIELD_L << 8) { pad_x = FIELD_L << 8; pad_v = 0; }
        if (pad_x > (FIELD_R - pad_w) << 8) { pad_x = (FIELD_R - pad_w) << 8; pad_v = 0; }
    }
    int pal = OP_PADDLE + (fx[FX_CATCH] ? 1 : 0);
    pad_oam = oam_n;
    oam_limit = 128;
    draw_paddle(pad_x >> 8, pal);
    if (fx[FX_LASER]) {                           /* a turret on each end; it kicks when fired */
        int x = pad_x >> 8;
        sprite(x, PADDLE_Y - 8 + (gun_cool[0] > 8) * 2, O_GUN, OP_PADDLE + 2, 0, 0, 0);
        sprite(x + pad_w - 8, PADDLE_Y - 8 + (gun_cool[1] > 8) * 2, O_GUN, OP_PADDLE + 2, 0, 0, 0);
    }
    if (pad_pull) {                               /* magnet: its field reaches up for the ball */
        int d = (frame >> 1) & 7, x = (pad_x >> 8) + pad_w / 2 - 8;
        pad_pull--;
        sprite(x, PADDLE_Y - 18 + d, O_WAVE_UP + (d > 4 ? 0 : (d > 1 ? 2 : 4)), OP_WAVE, 1, 0, 0);
        sprite(x, PADDLE_Y - 26 + d, O_WAVE_UP + 4, OP_WAVE, 1, 0, 0);
    }
    oam_limit = 128 - 14;
}

static void update_shots(void) {
    int left = pad_x >> 8, right = left + pad_w;
    for (int g = 0; g < 2; g++) {                 /* L fires the left gun, R the right one */
        if (gun_cool[g]) gun_cool[g]--;
        if (!fx[FX_LASER] || finale || serving || holding || gun_cool[g] || !(keys & (g ? KEY_R : KEY_L))) continue;
        for (int i = 0; i < MAX_SHOTS; i++) {
            Shot *s = &shots[i];
            if (s->active) continue;
            s->active = 1;
            s->x = g ? right - 4 : left + 4;
            s->y = PADDLE_Y - 12;
            gun_cool[g] = 12;
            sfx_play(SFX_SHOT, 0);
            burst(s->x, PADDLE_Y - 9, 13, 3, 150);        /* muzzle flash */
            if (shake < 2) shake = 2;             /* recoil */
            break;
        }
    }
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &shots[i];
        if (!s->active) continue;
        s->y -= 5;
        int cell = cell_at(s->x, s->y);
        if (cell < 0) cell = cell_at(s->x, s->y + 4);
        if (cell >= 0) {
            hit_brick(cell & 15, cell >> 4, SYN(S_ARMS) ? 2 : 1);
            burst(s->x, s->y, 13, 2, 140);
            s->active = 0;
        } else if (s->y < FIELD_T) {
            s->active = 0;
        } else {
            sprite(s->x - 3, s->y, O_SHOT, OP_SHOT, 0, 0, 0);
        }
    }
}

static void update_capsules(void) {
    Ball *pull = fx[FX_GRAVITY] ? first_ball() : 0;
    for (int i = 0; i < MAX_CAPS; i++) {
        Capsule *cp = &caps[i];
        if (!cp->active) continue;
        cp->y += MUT(M_FRENZY) ? 460 : 230;
        int y = cp->y >> 8, got = 0;
        if (pull) {                               /* gravity ball: capsules come to the ball */
            int bx = (pull->x >> 8) - 8, by = (pull->y >> 8) - 4;
            cp->x += bx > cp->x ? 1 : (bx < cp->x ? -1 : 0);
            if (by < y) cp->y -= 330;
            if (iabs(bx - cp->x) < 10 && iabs(by - y) < 8) got = 1;
        }
        if (y + 11 >= PADDLE_Y && y - 4 <= PADDLE_Y + 7) {
            int left = pad_x >> 8;
            if (cp->x + 15 > left && cp->x + 1 < left + pad_w) got = 1;
        }
        if (got) {
            cp->active = 0;
            burst(cp->x + 8, y + 4, 11, 6, 240);
            collect(cp->type);
            if (state != ST_PLAY) return;
            continue;
        }
        if (y - 4 >= SCREEN_H) { cp->active = 0; continue; }
        if (!(frame & 7)) particle(cp->x + 4 + rnd_range(8), y, 0, -30, 8, 11);
        int before = oam_n;
        if (MUT(M_CHAOS)) sprite(cp->x, y - 4, O_MYSTERY, OP_MYSTERY, 0, 1, 0);
        else sprite(cp->x, y - 4, O_CAPSULE + cp->type * 4, capsule_pal[cp->type], 0, 1, 0);
        if (oam_n > before) oam_buf[before * 4 + 1] &= ~0x2000;       /* pictures stay upright when the field is flipped */
    }
}

/* ------------------------------------------------------------------ levels */
static void draw_field_frame(void) {
    volatile u16 *m = SCREENBLOCK(SB_FIELD);
    int wall_row = flip ? 19 : 0, vf = flip ? 0x0800 : 0;
    clear_map(SB_FIELD);
    clear_map(SB_OVER);
    if (!MUT(M_NOWALLS))
        for (int y = 0; y < 20; y++) {
            int top = y == wall_row;
            u16 t = (top ? T_WALL_C : (y % 4 == 2 ? T_WALL_VJ : T_WALL_V)) | PAL_WALL << 12 | vf;
            m[y * 32] = t;
            m[y * 32 + 29] = t | 0x0400;
            if (top)
                for (int x = 1; x < 29; x++)
                    m[y * 32 + x] = (x % 4 == 2 ? T_WALL_HJ : T_WALL_H) | PAL_WALL << 12 | vf;
        }
    for (int x = HUD_L; x < 29; x++) m[x] = T_PANEL | PAL_TEXT << 12;     /* readout window */
}

static void roll_mutators(void) {
    muts = syns = 0;
    if (!opt_mutators) return;
    muts = dbg_muts;
    if (!muts && rnd_range(100) < 25) {                    /* now and then, deal a synergy pair on purpose */
        int s = rnd_range(S_COUNT);
        muts = 1u << synergy[s].a | 1u << synergy[s].b;
    }
    for (;;) {
        int n = 0;
        for (int i = 0; i < M_COUNT; i++) n += (muts >> i) & 1;
        if (n >= 3) break;
        int m = rnd_range(M_COUNT);
        if ((m == M_ARMOUR && MUT(M_FRAGILE)) || (m == M_FRAGILE && MUT(M_ARMOUR))) continue;
        muts |= 1u << m;
    }
    for (int i = 0; i < S_COUNT; i++)
        if (MUT(synergy[i].a) && MUT(synergy[i].b)) syns |= 1u << i;
}

/* One ordinary brick near the middle of the layout holds the stage's railgun capsule. */
static void place_rails(void) {
    int c0 = COLS, c1 = -1, r0 = ROWS, r1 = -1;
    for (int i = 0; i < 3; i++) rail_cell[i] = 0xFF;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            if (!grid[r][c]) continue;
            if (c < c0) c0 = c;
            if (c > c1) c1 = c;
            if (r < r0) r0 = r;
            if (r > r1) r1 = r;
        }
    u8 best[6];
    int dist[6], n = 0;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            if (grid[r][c] < 1 || grid[r][c] > B_STEEL) continue;
            int d = iabs(2 * c - c0 - c1) * 2 + iabs(2 * r - r0 - r1), k;     /* cells are twice as wide as tall */
            if (n < 6) k = n++;
            else if (dist[5] > d) k = 5;
            else continue;
            while (k > 0 && dist[k - 1] > d) { dist[k] = dist[k - 1]; best[k] = best[k - 1]; k--; }
            dist[k] = d; best[k] = r << 4 | c;
        }
    if (n) rail_cell[0] = best[rnd_range(n)];     /* one of the six nearest the centre */
}

static void load_level(void) {
    const u8 *src = &level_bricks[level * COLS * ROWS];
    roll_mutators();
    flip = MUT(M_FLIP) != 0;
    bricks_left = 0;
    built = 0;
    reveal_all = 1;
    for (int r = 0; r < ROWS; r++) {
        row_timer[r] = 30 + r * 17 % 110;
        for (int c = 0; c < COLS; c++) {
            int t = *src++;
            grid[r][c] = orig[r][c] = t;
            hp[r][c] = MUT(M_FRAGILE) ? 1 : base_hp[t] + (MUT(M_ARMOUR) && !is_fixed(t) ? 1 : 0);
            respawn[r][c] = 0;
            shown[r][c] = 0;
            if (t && !is_fixed(t)) bricks_left++;
        }
    }
    for (int i = 0; i < MAX_BOOMS; i++) booms[i].timer = 0;
    for (int i = 0; i < MAX_FLASH; i++) flashes[i].timer = 0;
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
    shield = 0;
    clear_effects();
    pad_w = SYN(S_MOMENTUM) ? PAD_MAX : PAD_START;
    pad_x = (FIELD_L + (FIELD_R - FIELD_L - pad_w) / 2) << 8;
    pad_v = pad_bump = 0;
    base_speed = 470 + rank() * 5;
    if (MUT(M_TURBO)) base_speed = base_speed * 13 / 10;
    if (SYN(S_CALM)) base_speed = base_speed * 3 / 4;
    if (SYN(S_LIVING)) { lives += 2; if (lives > MAX_LIVES) lives = MAX_LIVES; }
    drought = 3;
    shake = msg_timer = hitstop = flash = finale = 0;
    for (int i = 0; i < MAX_BLASTS; i++) blasts[i].age = 0;
    for (int i = 0; i < MAX_IMPACTS; i++) impacts[i].age = 0;
    focus_left = FOCUS_USES;
    focus_timer = 0;
    wind = rnd() & 1 ? 1 : -1;
    rain_timer = 500;
    wind_timer = 420;
    regen_timer = 220;
    void_timer = 60;
    level_time = 0;
    place_rails();

    clear_map(SB_TEXT);
    set_blackout(0);
    draw_field_frame();
    rebuild_grid();
    set_backdrop(level);
    shown_score = ~0u;
    shown_lives = shown_focus = -1;
    hud_update();
    serve();
    music_play(MUS_DRIVE + stage_index() % (MUS_COUNT - 1));      /* a different track each stage */
    state = ST_CARD;
    state_timer = 0;
}

/* -------------------------------------------------------------- game states */
/* ------------------------------------------- mutator icons, slot machine */
#define SLOT_TX 5                 /* the cabinet's top left corner, in tiles */
#define SLOT_TY 6
#define REEL_X(k) (SLOT_TX * 8 + 16 + (k) * 48)
#define REEL_Y (SLOT_TY * 8 + 32)

typedef struct {
    u8 cur, next, target;
    u8 state;                     /* 0 spinning, 1 target coming up, 2 stopped */
    u8 off, speed, bounce, flash;
} Reel;
static Reel reels[3];
static int slot_done, slot_skip, slot_pair;

/* A 32x32 mutator picture. Never flipped or shaken. */
static void icon(int x, int y, int m) {
    if (oam_n >= 128 || y <= -32 || y >= SCREEN_H) return;
    u16 *o = &oam_buf[oam_n++ * 4];
    o[0] = y & 0xFF;
    o[1] = (x & 0x1FF) | 2 << 14;
    o[2] = (O_MUTATOR + m * 16) | 1 << 10 | OP_ICON << 12;
}

/* The cabinet goes on the text layer, in front of the sprites, so the icons
 * are only seen through its three windows; the white reels go behind them. */
static void slot_open(void) {
    for (int i = 0; i < 16; i++) PAL_BG[PAL_SPECIAL * 16 + i] = gfx_slot_pal[i];
    for (int y = 0; y < SLOT_H; y++)
        for (int x = 0; x < SLOT_W; x++)
            SCREENBLOCK(SB_TEXT)[(SLOT_TY + y) * 32 + SLOT_TX + x] = gfx_slot_map[y * SLOT_W + x] | PAL_SPECIAL << 12;
    int k = 0;
    slot_pair = 0;
    for (int i = 0; i < M_COUNT && k < 3; i++) {
        if (!MUT(i)) continue;
        Reel *r = &reels[k];
        r->target = i;
        r->cur = rnd_range(M_COUNT);
        r->next = rnd_range(M_COUNT);
        r->state = r->off = r->bounce = r->flash = 0;
        r->speed = 9 + k * 2;
        for (int n = 0; n < S_COUNT; n++)
            if (SYN(n) && (synergy[n].a == i || synergy[n].b == i)) slot_pair |= 1 << k;
        for (int ty = 0; ty < 4; ty++)
            for (int tx = 0; tx < 4; tx++)
                SCREENBLOCK(SB_FIELD)[(SLOT_TY + 4 + ty) * 32 + SLOT_TX + 2 + k * 6 + tx] = (T_REEL + ty) | PAL_SPECIAL << 12;
        k++;
    }
    slot_done = slot_skip = 0;
}

static void slot_close(void) {
    clear_text(0, 1, 29, 17);
    for (int y = 0; y < 4; y++)
        for (int x = SLOT_TX; x < SLOT_TX + SLOT_W; x++)
            SCREENBLOCK(SB_FIELD)[(SLOT_TY + 4 + y) * 32 + x] = 0;
    for (int i = 0; i < 16; i++) PAL_BG[PAL_SPECIAL * 16 + i] = gfx_special_pal[i];
}

/* One frame of the machine. The reels stop left to right on their mutators;
 * a synergy pair then blinks. Returns 1 when the show is over. */
static int slot_tick(int t) {
    static const u8 stop_at[3] = { 55, 85, 115 };
    volatile u16 *pal = &PAL_BG[PAL_SPECIAL * 16];
    int spinning = 0, jackpot = slot_done && slot_pair && t >= slot_done + 12;
    if (pressed & (KEY_A | KEY_START)) {
        if (!slot_done) slot_skip = 1;
        else if (t > slot_done + 8) return 1;
    }
    for (int k = 0; k < 3; k++) {
        Reel *r = &reels[k];
        int y = REEL_Y;
        if (r->state < 2) {
            spinning = 1;
            r->off += r->speed;
            if (r->off >= 32) {
                r->off -= 32;
                r->cur = r->next;
                if (r->state == 1) {              /* the target has arrived */
                    r->state = 2;
                    r->off = 0;
                    r->bounce = 6;
                    r->flash = 10;
                    sfx_play(SFX_CARD, k * 2);
                } else if (t >= stop_at[k] || slot_skip) {
                    r->next = r->target;
                    r->state = 1;
                } else {
                    r->next = rnd_range(M_COUNT);
                }
            }
        }
        if (r->bounce) y += r->bounce-- > 3 ? 3 : 1;
        icon(REEL_X(k), y + r->off, r->cur);
        if (r->state < 2) icon(REEL_X(k), y + r->off - 32, r->next);
        int lit = r->flash || (jackpot && (slot_pair >> k & 1) && (t & 4));
        if (r->flash) r->flash--;
        pal[10 + k] = lit ? 0x7FFF : gfx_slot_pal[10 + k];
    }
    if (spinning && !(t & 3)) sfx_play(SFX_TICK, 3 + (t >> 2 & 3));
    int phase = jackpot ? t >> 2 & 1 : t >> 3 & 1;       /* the marquee lights chase */
    pal[13] = gfx_slot_pal[phase ? 14 : 13];
    pal[14] = gfx_slot_pal[phase ? 13 : 14];
    if (!spinning && !slot_done) slot_done = t;
    if (slot_done && slot_pair && t == slot_done + 12) sfx_play(SFX_SYNERGY, 0);
    return slot_done && t >= slot_done + (slot_pair ? 170 : 120);       /* time to read the result */
}

/* While paused the game's sprites give way to a legend: each picture with its name. */
static void pause_legend(void) {
    int n = 0;
    oam_n = 0;
    for (int i = 0; i < M_COUNT; i++)
        if (MUT(i)) icon(28, 36 + n++ * 32, i);
}

static void pause_toggle(void) {
    paused = !paused;
    sfx_play(SFX_PAUSE, 0);
    music_volume(paused ? 35 : 100);
    clear_text(0, 2, 29, 18);
    if (paused) {
        int n = 0;
        REG_DISPCNT = DISPLAY;                    /* no blackout window while paused */
        REG_BLDCNT = 0x00EE;                      /* darken the field, not the text or the pictures */
        REG_BLDY = 11;
        print(8, 2, PAL_TEXT, "PAUSED");
        print_stage(15, 2, PAL_BRICK + 2);
        for (int i = 0; i < M_COUNT; i++)
            if (MUT(i)) print(9, 6 + n++ * 4, PAL_TEXT, mut_name[i]);
        for (int i = 0; i < S_COUNT; i++)
            if (SYN(i)) {
                print(3, 16, PAL_BRICK + 3, synergy[i].name);
                print(16, 16, PAL_BRICK + 2, synergy[i].perk);
            }
        print_centered(18, PAL_WALL, "SELECT: QUIT");
    } else {
        set_fade(0);
        force_frame = 1;                          /* the sprites must be drawn afresh */
        if (MUT(M_BLACKOUT)) set_blackout(1);
    }
}

static void draw_ball_on_paddle(void) {
    Ball *b = &balls[0];
    b->x = ((pad_x >> 8) + pad_w / 2 + b->stick_off) << 8;
    b->y = (PADDLE_Y - BALL_R) << 8;
    sprite((b->x >> 8) - 4, (b->y >> 8) - 4, O_BALL, OP_BALL, 0, 0, 0);
}

/* End-of-game summary: this run's score and the best score on record. */
static void show_results(int y) {
    print(9, y, PAL_BRICK + 4, "SCORE");
    print_num(15, y, PAL_TEXT, score, 6);
    print(9, y + 2, PAL_BRICK + 2, "BEST");
    print_num(15, y + 2, PAL_TEXT, hiscore, 6);
    if (new_best && score) print_centered(y + 4, PAL_BRICK + 3, "NEW BEST!");
}

/* Mutator effects that run all through a stage. */
static void mutators_tick(void) {
    level_time++;
    if (MUT(M_MOVING)) moving_tick();
    if (MUT(M_REGROW) && !(level_time & 3)) regrowth_tick();
    if (!--regen_timer) { regen_timer = 220; regenerators_tick(); }
    if (num_hidden && !(level_time & 3)) hidden_tick();
    if (MUT(M_ARMED)) fx[FX_LASER] = fx_time[FX_LASER];
    if (MUT(M_WIND)) {
        if (!--wind_timer) {
            wind_timer = 420;
            wind = -wind;
            message(wind > 0 ? "WIND >>>" : "<<< WIND", PAL_SPECIAL);
        }
        if (!(frame & 3)) particle(wind > 0 ? 0 : SCREEN_W - 2, 20 + rnd_range(120), wind * 900, -40, 26, 8);
    }
    if (MUT(M_RAIN) && !serving && !--rain_timer) {
        rain_timer = 600;
        Ball seed = { 0 };
        seed.x = (FIELD_L + 20 + rnd_range(180)) << 8;
        seed.y = (FIELD_T + BALL_R + 1) << 8;
        seed.dy = 256;
        seed.active = 1;
        if (cell_at(seed.x >> 8, seed.y >> 8) < 0 && clone_ball(&seed, rnd() & 1))
            burst(seed.x >> 8, seed.y >> 8, 14, 6, 220);
    }
    if (SYN(S_VOID) && !shield && !--void_timer) { shield = 1; draw_shield(); }
}

/* Runs one game from `start_level` until game over or the last stage is cleared. */
static void play_game(int start_level) {
    level = start_level;
    lives = START_LIVES;
    score = 0;
    paused = new_best = 0;
    for (int i = 0; i < 16; i++) PAL_BG[PAL_SPECIAL * 16 + i] = gfx_special_pal[i];
    load_level();
    fade_in();

    for (;;) {
        vsync();
        pressed |= held_presses;
        held_presses = 0;
        if (state == ST_PLAY && (pressed & KEY_START)) pause_toggle();
        if (paused) {
            if (pressed & KEY_SELECT) { paused = 0; music_volume(100); break; }
            pause_legend();
            continue;
        }
        /* hit stop and slow motion: hold the picture and skip the game, but
         * remember any button pressed meanwhile */
        if (!force_frame && hitstop) {
            if (hitstop) hitstop--;
            held_presses = pressed;
            oam_n = oam_prev;
            continue;
        }

        /* slow-mo: three frames in four only the paddle moves, redrawn in place
         * (its sprites are the last ones), carrying any ball stuck to it */
        if (focus_timer && state == ST_PLAY) {
            focus_timer--;
            if ((frame & 3) && !force_frame) {
                held_presses = pressed & ~KEY_B;
                oam_n = pad_oam;
                update_paddle(1);
                for (int i = 0; i < MAX_BALLS; i++) {
                    Ball *b = &balls[i];
                    if (!b->active || !b->stuck || i == rail_idx || b->spare >= pad_oam) continue;
                    int x = (pad_x >> 8) + pad_w / 2 + b->stick_off;
                    b->x = x << 8;
                    oam_buf[b->spare * 4 + 1] = (oam_buf[b->spare * 4 + 1] & ~0x1FF) | ((x - 4 + shake_x) & 0x1FF);
                }
                continue;
            }
        }

        force_frame = 0;
        animate_palettes();
        if (shake) {
            shake--;
            int amp = shake > 6 ? 5 : 3;
            shake_x = rnd_range(amp) - amp / 2;
            shake_y = rnd_range(amp) - amp / 2;
        } else {
            shake_x = shake_y = 0;
        }
        if (state == ST_PLAY || state == ST_LOST) {
            if (flash) { REG_BLDCNT = 0x00BF; REG_BLDY = flash * 2; flash--; }
            else if (focus_timer && state == ST_PLAY) { REG_BLDCNT = 0x00CE; REG_BLDY = 7; }   /* dim the field */
            else REG_BLDCNT = 0;
        }
        if (msg_timer && !--msg_timer) clear_row(msg_row());
        if (grid_dirty) rebuild_grid();
        music_speed(focus_timer ? 70 : 100);      /* slow motion drags the music down too */

        switch (state) {
        case ST_CARD: {
            /* the stage title, and the slot machine dealing its three mutators */
            int t = state_timer++, over;
            if (t == 0) {
                int row = muts ? 2 : 7;
                print_stage(11, row, PAL_TEXT);
                print_centered(row + 2, PAL_BRICK + 2, level_names[level]);
                sfx_play(SFX_START, 0);
                if (muts) slot_open();
            }
            update_paddle(1);
            draw_ball_on_paddle();
            if (muts) over = slot_tick(t);
            else over = t == 80 || (t > 20 && (pressed & (KEY_A | KEY_START)));
            if (over) {
                if (muts) slot_close();
                else clear_text(0, 1, 29, 17);
                state = ST_INTRO;
                state_timer = 0;
                built = 1;
            }
            break;
        }
        case ST_INTRO: {
            /* bricks build in row by row */
            int t = state_timer++;
            if (t % 3 == 0 && t / 3 < ROWS) {
                int r = t / 3, any = 0;
                for (int c = 0; c < COLS; c++) { draw_brick(c, r, 0); any |= grid[r][c]; }
                if (any) sfx_play(SFX_TICK, r);
            }
            if (t == ROWS * 3 + 24) {
                reveal_all = 0;
                for (int i = 0; i < num_hidden; i++) draw_brick(hidden[i].c, hidden[i].r, 0);
                if (MUT(M_BLACKOUT)) set_blackout(1);
                state = ST_PLAY;
            }
            update_paddle(1);
            draw_ball_on_paddle();
            break;
        }
        case ST_PLAY:
            for (int i = 0; i < FX_COUNT; i++) if (fx[i]) fx[i]--;
            if (shield && !(frame & 7)) draw_shield();
            mutators_tick();
            update_bricks();
            int held = 0;                           /* B throws a held ball; otherwise it is slow-mo */
            for (int i = 0; i < MAX_BALLS; i++) held |= balls[i].active && balls[i].stuck && i != rail_idx;
            holding = held;
            update_balls();
            draw_magnets();
            if (!finale) sniper_tick();
            update_bullets();
            update_shots();
            update_capsules();
            if ((pressed & KEY_B) && !held && focus_left && !focus_timer && !finale) {
                focus_left--;
                focus_timer = FOCUS_TIME;
                sfx_play(SFX_SLOWMO, 0);
            }
            rail_tick();
            if (!(frame & 31))                      /* the bricks holding a railgun glint */
                for (int i = 0; i < 3; i++)
                    if (rail_cell[i] != 0xFF)
                        particle(brick_x(rail_cell[i] & 15) - 6 + rnd_range(12), brick_y(rail_cell[i] >> 4) - 2, 0, -30, 12, 1 + rnd_range(7));
            if (held) {                             /* a throw: its path is shown, L and R turn it */
                if (!(frame & 1)) {
                    if ((keys & KEY_L) && serve_aim > -16) serve_aim--;
                    if ((keys & KEY_R) && serve_aim < 16) serve_aim++;
                }
                draw_aim();
            }
            if (MUT(M_TRAJECTORY)) draw_trajectory(12, 0);
            update_particles();
            update_paddle(1);
            if (MUT(M_BLACKOUT)) {
                Ball *b = first_ball();
                if (b) move_blackout(b->x >> 8, b->y >> 8);
            }
            if (finale) {
                /* the last brick: every ball goes up at once, then the rest of the
                 * stage follows in a chain of fireballs */
                int t = FINALE_TIME - finale;
                if (t == 0) {
                    int rings = 0;
                    for (int i = 0; i < MAX_BALLS; i++) {
                        Ball *b = &balls[i];
                        if (!b->active) continue;
                        b->active = 0;
                        blast(b->x >> 8, b->y >> 8, rings == 0);
                        if (rings++ < 2) ring(b->x >> 8, b->y >> 8);
                    }
                    sfx_play(SFX_EXPLODE, 0);
                }
                if (t > 4 && t < FINALE_TIME - 20 && t % 5 == 0) {
                    /* a standing brick if there is one, else a firework near the first blast */
                    int x = fin_x + rnd_range(121) - 60, y = fin_y + rnd_range(61) - 30, found = 0;
                    for (int r = 0; r < ROWS && !found; r++)
                        for (int c = 0; c < COLS && !found; c++)
                            if (grid[r][c]) {
                                grid[r][c] = 0;
                                draw_brick(c, r, 0);
                                x = brick_x(c); y = brick_y(r);
                                found = 1;
                            }
                    if (x < FIELD_L + 10) x = FIELD_L + 10;
                    if (x > FIELD_R - 10) x = FIELD_R - 10;
                    if (y < 20) y = 20;
                    blast(x, y, t % 20 == 0);
                    burst(x, y, 10 + rnd_range(5), 5, 320);
                    if (t % 10 == 0) { ring(x, y); sfx_play(SFX_EXPLODE, 0); }
                    if (shake < 8) shake = 8;
                    if (t % 20 == 0) flash = 3;
                }
                if (--finale) break;
                for (int i = 0; i < MAX_BALLS; i++) balls[i].active = 0;
                clear_effects();
                set_blackout(0);
                REG_BLDCNT = 0;
                for (int r = 0; r < ROWS; r++)          /* pop whatever is left standing */
                    for (int c = 0; c < COLS; c++)
                        if (grid[r][c]) {
                            grid[r][c] = 0;
                            draw_brick(c, r, 0);
                            burst(brick_x(c), brick_y(r), 10, 4, 260);
                        }
                clear_row(msg_row());
                msg_timer = 0;
                int bonus = 500 + rank() * 20 + lives * 100;
                add_score(bonus);
                print_centered(8, PAL_BRICK + 3, "STAGE CLEAR!");
                print(10, 10, PAL_TEXT, "BONUS");
                print_num(16, 10, PAL_BRICK + 2, bonus, 4);
                sfx_play(last_stage() ? SFX_WIN : SFX_CLEAR, 0);
                music_play(-1);
                state = ST_CLEAR;
                state_timer = 170;
            } else if (!first_ball()) {
                lose_life();
            }
            break;
        case ST_LOST:
            update_bricks();
            update_particles();
            if (!--state_timer) {
                REG_BLDCNT = 0;
                if (lives == 0) {
                    set_blackout(0);
                    REG_BLDCNT = 0x00FE;      /* dim the field behind the text */
                    REG_BLDY = 9;
                    clear_text(0, 1, 29, 19);
                    print_centered(6, PAL_BRICK + 0, "GAME OVER");
                    print_stage(11, 8, PAL_WALL);
                    show_results(10);
                    sfx_play(SFX_GAMEOVER, 0);
                    music_play(-1);
                    state = ST_GAMEOVER;
                    state_timer = 360;
                } else {
                    resize_paddle(SYN(S_MOMENTUM) ? PAD_MAX : PAD_START);
                    focus_left = FOCUS_USES;      /* a new life, a full set of slow-mo charges */
                    serve();
                    state = ST_PLAY;
                }
            }
            break;
        case ST_CLEAR:
            update_bricks();
            update_paddle(1);
            update_particles();
            if (!(state_timer & 7))
                burst(FIELD_L + 12 + rnd_range(200), 24 + rnd_range(70), 1 + rnd_range(7), 8, 380);
            if (!--state_timer) {
                if (!last_stage()) {
                    fade_out();
                    level++;
                    load_level();
                    fade_in();
                } else {
                    clear_text(0, 1, 29, 19);
                    print_centered(4, PAL_BRICK + 2, "CONGRATULATIONS!");
                    print_centered(6, PAL_TEXT, "ALL STAGES CLEARED");
                    show_results(9);
                    music_play(MUS_NEON);
                    state = ST_WIN;
                    state_timer = 600;
                }
            }
            break;
        case ST_GAMEOVER:
        case ST_WIN:
            update_particles();
            if (state == ST_WIN && !(state_timer & 7))
                burst(FIELD_L + 12 + rnd_range(200), 24 + rnd_range(90), 1 + rnd_range(7), 8, 380);
            if (state_timer) state_timer--;
            break;
        }
        hud_update();
        if ((state == ST_GAMEOVER || state == ST_WIN) &&
            (!state_timer || (state_timer < (state == ST_WIN ? 480 : 300) && (pressed & (KEY_START | KEY_A)))))
            break;
    }

    store_save();
    fade_out();
    sfx_stop_all();
    music_speed(100);
    set_blackout(0);
    muts = syns = 0;
    flip = shake = shake_x = shake_y = 0;
}

/* Title screen and its four-line menu. Returns the stage to start from, counted within the mode. */
static int title(int start_level) {
    int row = 1, repeat = 0, named = -1;
    oam_n = 0;
    clear_map(SB_TEXT);
    clear_map(SB_FIELD);
    clear_map(SB_OVER);
    set_backdrop(7);
    for (int i = 0; i < 16; i++) PAL_BG[PAL_LOGO * 16 + i] = gfx_logo_pal[i];
    for (int y = 0; y < LOGO_H; y++)
        for (int x = 0; x < LOGO_W; x++)
            SCREENBLOCK(SB_FIELD)[(y + 2) * 32 + x] = gfx_logo_map[y * LOGO_W + x] | PAL_LOGO << 12;
    for (int x = 0; x < 30; x++) {          /* rainbow brick borders */
        int pal = PAL_BRICK + (x / 2) % 7;
        SCREENBLOCK(SB_FIELD)[x] = (T_BRICK + (x & 1)) | pal << 12;
        SCREENBLOCK(SB_FIELD)[19 * 32 + x] = (T_BRICK + (x & 1)) | (PAL_BRICK + 6 - (x / 2) % 7) << 12;
    }
    print(5, 8, PAL_BRICK + 4, "POCKET BRICK BREAKER");
    print(1, 18, PAL_WALL, "A:LAUNCH B:SLOW-MO L/R:GUNS");
    print(25, 1, PAL_WALL, VERSION);
    music_enable(opt_music);
    music_play(MUS_NEON);
    fade_in();

    int bx = 60 << 8, by = 100 << 8, bvx = 380, bvy = -300;
    for (;;) {
        vsync();
        animate_palettes();
        int count = opt_campaign ? NUM_CAMPAIGN : NUM_CLASSIC;
        if (pressed & KEY_UP) { row = (row + 3) & 3; sfx_play(SFX_MOVE, 0); }
        if (pressed & KEY_DOWN) { row = (row + 1) & 3; sfx_play(SFX_MOVE, 0); }
        int dir = (keys & KEY_RIGHT ? 1 : 0) - (keys & KEY_LEFT ? 1 : 0);
        repeat = dir ? repeat + 1 : 0;
        if (dir && (repeat == 1 || (repeat > 18 && repeat % 4 == 0))) {     /* hold to run through */
            if (row == 1) start_level = (start_level + dir + count) % count;
            else if (repeat != 1) dir = 0;
            else if (row == 0) { opt_campaign = !opt_campaign; start_level = 0; }
            else if (row == 2) opt_mutators = !opt_mutators;
            else { opt_music = !opt_music; music_enable(opt_music); }
            if (dir) sfx_play(SFX_MOVE, 0);
        }
        static const char *const label[4] = { "MODE", "STAGE", "MUTATORS", "MUSIC" };
        for (int i = 0; i < 4; i++) {
            print(7, 12 + i, row == i ? PAL_BRICK + 2 : PAL_TEXT, row == i ? ">" : " ");
            print(9, 12 + i, row == i ? PAL_BRICK + 2 : PAL_TEXT, label[i]);
        }
        print(18, 12, PAL_BRICK + 4, opt_campaign ? "CAMPAIGN" : "CLASSIC ");
        level = opt_campaign ? NUM_CLASSIC + start_level : start_level;
        print(18, 13, PAL_BRICK + 2, "<    >");
        if (opt_campaign) {
            print(20, 13, PAL_BRICK + 2, "   ");
            print_stage(14, 13, PAL_BRICK + 2);
            print(14, 13, PAL_TEXT, "     ");                /* keep the numbers, not the word */
            print(18, 13, PAL_BRICK + 2, "< ");
        } else {
            print_num(20, 13, PAL_BRICK + 2, start_level + 1, 2);
        }
        print(18, 14, opt_mutators ? PAL_BRICK + 3 : PAL_BRICK + 0, opt_mutators ? "ON " : "OFF");
        print(18, 15, opt_music ? PAL_BRICK + 3 : PAL_BRICK + 0, opt_music ? "ON " : "OFF");
        /* the world's name under the menu */
        if (named != level) {
            named = level;
            clear_text(0, 17, 29, 17);
            if (opt_campaign) print_centered(17, PAL_WALL, level_names[level]);
        }
        if (frame & 32) print(9, 10, PAL_TEXT, "PRESS START");
        else clear_text(9, 10, 19, 10);

        bx += bvx; by += bvy;               /* a ball wandering about */
        if (bx < 4 << 8 || bx > 236 << 8) bvx = -bvx;
        if (by < 12 << 8 || by > 148 << 8) bvy = -bvy;
        sprite((bx >> 8) - 4, (by >> 8) - 4, O_BALL, OP_BALL, 0, 0, 0);
        if (!(frame & 3)) particle(bx >> 8, by >> 8, 0, 0, 12, 14);
        update_particles();

        rnd();                              /* stir the generator while we wait */
        if (pressed & (KEY_START | KEY_A)) break;
    }
    rng_state ^= frame * 2654435761u;
    if (!rng_state) rng_state = 1;
    sfx_play(SFX_SELECT, 0);
    for (int i = 0; i < 14; i++) vsync();
    fade_out();
    for (int i = 0; i < MAX_PARTS; i++) parts[i].life = 0;
    return start_level;
}

int main(void) {
    REG_WAITCNT = 0x4317;         /* the usual fast cartridge timings */
    video_init();
    sfx_init();
    REG_DISPSTAT |= 0x0008;       /* vblank interrupt */
    REG_IE = 0x0001;
    REG_IME = 1;
    load_save();
    int start = 0;
    for (;;) {
        start = title(start);
        play_game(opt_campaign ? NUM_CLASSIC + start : start);
    }
}
