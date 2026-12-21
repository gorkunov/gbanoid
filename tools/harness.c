/* Headless GBA test harness: drives a libretro core (mGBA) from a script.
 *
 *   harness <core.dylib> <rom.gba> <command>...
 *
 * Commands:
 *   run N            run N frames with no buttons held
 *   hold KEYS N      hold buttons for N frames (KEYS like "A", "LEFT+B")
 *   tap KEYS         hold for 2 frames then release for 2
 *   shot FILE.bmp    save the current frame
 *   rec FILE N       record every Nth frame as raw 240x160 RGB (for tools/mkgif.py)
 *   wav FILE.wav     write all audio produced so far (and keep recording)
 *   peek ADDR N      print N bytes of emulated memory at ADDR (hex)
 *   peek32 ADDR      print a little-endian u32
 *   poke ADDR VAL    write one byte
 *   poke32 ADDR VAL  write a little-endian u32
 */
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct retro_game_info { const char *path; const void *data; size_t size; const char *meta; };
struct retro_memory_descriptor {
    uint64_t flags; void *ptr; size_t offset; size_t start; size_t select;
    size_t disconnect; size_t len; const char *addrspace;
};
struct retro_memory_map { const struct retro_memory_descriptor *descriptors; unsigned num_descriptors; };
struct retro_log_callback { void (*log)(int level, const char *fmt, ...); };

static void *core;
#define SYM(type, name) __typeof__(type) name = (__typeof__(type))dlsym(core, #name); if (!name) { fprintf(stderr, "missing %s\n", #name); return 1; }

static uint32_t frame[240 * 160];
static unsigned fb_w = 240, fb_h = 160;
static int pixfmt = 0; /* 0 = 0RGB1555, 1 = XRGB8888, 2 = RGB565 */
static uint16_t buttons;
static int16_t *audio; static size_t audio_len, audio_cap;
static struct retro_memory_descriptor maps[32]; static unsigned nmaps;

static void log_cb(int level, const char *fmt, ...) {
    if (level < 2) return;
    va_list ap; va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
}

static bool env_cb(unsigned cmd, void *data) {
    switch (cmd & 0xFFFF) {
    case 10: pixfmt = *(int *)data; return true;                 /* SET_PIXEL_FORMAT */
    case 27: ((struct retro_log_callback *)data)->log = log_cb; return true;
    case 36: {                                                    /* SET_MEMORY_MAPS */
        const struct retro_memory_map *m = data;
        nmaps = m->num_descriptors > 32 ? 32 : m->num_descriptors;
        memcpy(maps, m->descriptors, nmaps * sizeof maps[0]);
        return true;
    }
    default: return false;
    }
}

static FILE *rec_file; static unsigned rec_every = 1, rec_count;
static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch);
static void video_rec(const void *data, unsigned w, unsigned h, size_t pitch) {
    video_cb(data, w, h, pitch);
    if (rec_file && rec_count++ % rec_every == 0)
        for (int i = 0; i < 240 * 160; i++) {
            uint8_t px[3] = { frame[i] >> 16, frame[i] >> 8, frame[i] };
            fwrite(px, 1, 3, rec_file);
        }
}

static void video_cb(const void *data, unsigned w, unsigned h, size_t pitch) {
    if (!data) return;
    fb_w = w > 240 ? 240 : w; fb_h = h > 160 ? 160 : h;
    for (unsigned y = 0; y < fb_h; y++) {
        const uint8_t *row = (const uint8_t *)data + y * pitch;
        for (unsigned x = 0; x < fb_w; x++) {
            uint32_t r, g, b;
            if (pixfmt == 1) { uint32_t p = ((const uint32_t *)row)[x]; r = p >> 16 & 255; g = p >> 8 & 255; b = p & 255; }
            else if (pixfmt == 2) { uint16_t p = ((const uint16_t *)row)[x]; r = (p >> 11) * 255 / 31; g = (p >> 5 & 63) * 255 / 63; b = (p & 31) * 255 / 31; }
            else { uint16_t p = ((const uint16_t *)row)[x]; r = (p >> 10 & 31) * 255 / 31; g = (p >> 5 & 31) * 255 / 31; b = (p & 31) * 255 / 31; }
            frame[y * 240 + x] = r << 16 | g << 8 | b;
        }
    }
}

static void audio_push(const int16_t *s, size_t frames) {
    if (audio_len + frames * 2 > audio_cap) {
        audio_cap = (audio_len + frames * 2) * 2;
        audio = realloc(audio, audio_cap * sizeof *audio);
    }
    memcpy(audio + audio_len, s, frames * 2 * sizeof *audio);
    audio_len += frames * 2;
}
static void audio_cb(int16_t l, int16_t r) { int16_t s[2] = { l, r }; audio_push(s, 1); }
static size_t audio_batch_cb(const int16_t *d, size_t frames) { audio_push(d, frames); return frames; }
static void poll_cb(void) {}
static int16_t input_cb(unsigned port, unsigned dev, unsigned idx, unsigned id) {
    (void)idx;
    if (port || dev != 1) return 0;
    if (id == 256) return buttons;       /* bitmask query */
    return buttons >> id & 1;
}

static uint16_t parse_keys(const char *s) {
    static const struct { const char *n; int bit; } k[] = {
        { "B", 0 }, { "SELECT", 2 }, { "START", 3 }, { "UP", 4 }, { "DOWN", 5 },
        { "LEFT", 6 }, { "RIGHT", 7 }, { "A", 8 }, { "L", 10 }, { "R", 11 }, { "NONE", -1 },
    };
    char buf[64]; uint16_t m = 0;
    snprintf(buf, sizeof buf, "%s", s);
    for (char *t = strtok(buf, "+"); t; t = strtok(NULL, "+")) {
        int ok = 0;
        for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++)
            if (!strcmp(t, k[i].n)) { if (k[i].bit >= 0) m |= 1u << k[i].bit; ok = 1; }
        if (!ok) { fprintf(stderr, "unknown key %s\n", t); exit(2); }
    }
    return m;
}

static uint8_t *mem_at(uint32_t addr) {
    for (unsigned i = 0; i < nmaps; i++)
        if (maps[i].ptr && addr >= maps[i].start && addr < maps[i].start + maps[i].len)
            return (uint8_t *)maps[i].ptr + maps[i].offset + (addr - maps[i].start);
    fprintf(stderr, "address %08x is not mapped\n", addr);
    exit(2);
}

static void save_bmp(const char *path, int scale) {
    unsigned w = 240 * scale, h = 160 * scale, row = w * 3, size = 54 + row * h;
    uint8_t hdr[54] = { 'B', 'M' };
    hdr[2] = size; hdr[3] = size >> 8; hdr[4] = size >> 16; hdr[10] = 54; hdr[14] = 40;
    hdr[18] = w; hdr[19] = w >> 8; hdr[22] = h; hdr[23] = h >> 8; hdr[26] = 1; hdr[28] = 24;
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite(hdr, 1, 54, f);
    for (int y = h - 1; y >= 0; y--)
        for (unsigned x = 0; x < w; x++) {
            uint32_t p = frame[(y / scale) * 240 + x / scale];
            uint8_t bgr[3] = { p, p >> 8, p >> 16 };
            fwrite(bgr, 1, 3, f);
        }
    fclose(f);
}

static void save_wav(const char *path, unsigned rate) {
    uint32_t bytes = audio_len * 2, v;
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite("RIFF", 1, 4, f); v = 36 + bytes; fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
    uint16_t fmt[2] = { 1, 2 }; fwrite(fmt, 2, 2, f);
    v = rate; fwrite(&v, 4, 1, f); v = rate * 4; fwrite(&v, 4, 1, f);
    uint16_t blk[2] = { 4, 16 }; fwrite(blk, 2, 2, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    fwrite(audio, 2, audio_len, f);
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: harness core.dylib rom.gba commands...\n"); return 2; }
    core = dlopen(argv[1], RTLD_NOW);
    if (!core) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    SYM(void (*)(bool (*)(unsigned, void *)), retro_set_environment)
    SYM(void (*)(void (*)(const void *, unsigned, unsigned, size_t)), retro_set_video_refresh)
    SYM(void (*)(void (*)(int16_t, int16_t)), retro_set_audio_sample)
    SYM(void (*)(size_t (*)(const int16_t *, size_t)), retro_set_audio_sample_batch)
    SYM(void (*)(void (*)(void)), retro_set_input_poll)
    SYM(void (*)(int16_t (*)(unsigned, unsigned, unsigned, unsigned)), retro_set_input_state)
    SYM(void (*)(void), retro_init)
    SYM(bool (*)(const struct retro_game_info *), retro_load_game)
    SYM(void (*)(void), retro_run)
    SYM(void (*)(void *), retro_get_system_av_info)

    FILE *f = fopen(argv[2], "rb");
    if (!f) { perror(argv[2]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    void *rom = malloc(n);
    if (fread(rom, 1, n, f) != (size_t)n) return 1;
    fclose(f);

    retro_set_environment(env_cb);
    retro_set_video_refresh(video_rec);
    retro_set_audio_sample(audio_cb);
    retro_set_audio_sample_batch(audio_batch_cb);
    retro_set_input_poll(poll_cb);
    retro_set_input_state(input_cb);
    retro_init();
    struct retro_game_info info = { argv[2], rom, n, NULL };
    if (!retro_load_game(&info)) { fprintf(stderr, "core rejected the rom\n"); return 1; }
    struct { unsigned bw, bh, mw, mh; float aspect; double fps, rate; } av;
    retro_get_system_av_info(&av);

    unsigned long frames = 0;
    for (int i = 3; i < argc; i++) {
        const char *c = argv[i];
#define ARG() (++i < argc ? argv[i] : (fprintf(stderr, "%s: missing argument\n", c), exit(2), ""))
        if (!strcmp(c, "run")) { int k = atoi(ARG()); buttons = 0; while (k-- > 0) { retro_run(); frames++; } }
        else if (!strcmp(c, "hold")) { buttons = parse_keys(ARG()); int k = atoi(ARG()); while (k-- > 0) { retro_run(); frames++; } buttons = 0; }
        else if (!strcmp(c, "tap")) { buttons = parse_keys(ARG()); retro_run(); retro_run(); buttons = 0; retro_run(); retro_run(); frames += 4; }
        else if (!strcmp(c, "bot")) {
            /* plays the game: bot N BALLS_ADDR PADX_ADDR PADW_ADDR */
            int k = atoi(ARG());
            uint32_t ba = strtoul(ARG(), NULL, 0), pa = strtoul(ARG(), NULL, 0), sa = strtoul(ARG(), NULL, 0);
            while (k-- > 0) {
                int best = -1, besty = -100000;
                for (int b = 0; b < 40; b++) {
                    uint8_t *m = mem_at(ba + b * 20);
                    if (!m[12]) continue;
                    int y = *(int32_t *)(m + 4) >> 8;
                    if (*(int16_t *)(m + 10) < 0) y -= 400;
                    if (y > besty) { besty = y; best = b; }
                }
                buttons = (frames % 20 < 2) ? 1u << 8 : 0;
                if (best >= 0) {
                    int target = (*(int32_t *)mem_at(ba + best * 20) >> 8) + (int)(frames / 90 % 5 - 2) * 5;
                    int centre = (*(int32_t *)mem_at(pa) >> 8) + *(int32_t *)mem_at(sa) / 2;
                    if (centre > target + 2) buttons |= 1u << 6;
                    if (centre < target - 2) buttons |= 1u << 7;
                    if (abs(centre - target) > 24) buttons |= 1u << 0;
                }
                retro_run(); frames++;
            }
            buttons = 0;
        }
        else if (!strcmp(c, "rec")) {      /* rec FILE N: append every Nth frame as raw RGB; rec - 0 stops */
            const char *path = ARG(); rec_every = atoi(ARG());
            if (rec_file) fclose(rec_file);
            rec_file = rec_every ? fopen(path, "wb") : NULL; rec_count = 0;
        }
        else if (!strcmp(c, "maps")) {
            for (unsigned m = 0; m < nmaps; m++)
                printf("%u: start %08zx len %zx offset %zx select %zx ptr %p\n", m, maps[m].start, maps[m].len, maps[m].offset, maps[m].select, maps[m].ptr);
        }
        else if (!strcmp(c, "shot")) save_bmp(ARG(), 2);
        else if (!strcmp(c, "wav")) save_wav(ARG(), (unsigned)(av.rate + 0.5));
        else if (!strcmp(c, "peek")) {
            uint32_t a = strtoul(ARG(), NULL, 0); int k = atoi(ARG());
            printf("%08x:", a); while (k-- > 0) printf(" %02x", *mem_at(a++)); printf("\n");
        }
        else if (!strcmp(c, "peek32")) {
            uint32_t a = strtoul(ARG(), NULL, 0), v = 0;
            for (int b = 0; b < 4; b++) v |= (uint32_t)*mem_at(a + b) << (8 * b);
            printf("%08x: %u (0x%x)\n", a, v, v);
        }
        else if (!strcmp(c, "poke")) { uint32_t a = strtoul(ARG(), NULL, 0); *mem_at(a) = strtoul(ARG(), NULL, 0); }
        else if (!strcmp(c, "poke32")) {
            uint32_t a = strtoul(ARG(), NULL, 0), v = strtoul(ARG(), NULL, 0);
            for (int b = 0; b < 4; b++) *mem_at(a + b) = v >> (8 * b);
        }
        else { fprintf(stderr, "unknown command %s\n", c); return 2; }
    }
    if (rec_file) fclose(rec_file);
    fprintf(stderr, "ran %lu frames\n", frames);
    return 0;
}
