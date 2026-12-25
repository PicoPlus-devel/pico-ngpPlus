/*
 * Runs the Neo Geo Pocket core on a PC: scripted input, frame dumps, sound file,
 * cartridge saves and statistics. See README.md.
 */
#include <getopt.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "ngp_int.h"

static uint16_t frame[NGP_HEIGHT][NGP_WIDTH];
static size_t flash_bytes, flash_limit = (size_t)-1;

uint16_t ngp_color(uint16_t c)          /* RGB565 */
{
    unsigned r = (c & 15) * 17, g = ((c >> 4) & 15) * 17, b = ((c >> 8) & 15) * 17;
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
}

void ngp_line_out(int line, const uint8_t *pix, const uint16_t *colors)
{
    for (int x = 0; x < NGP_WIDTH; x++)
        frame[line][x] = colors[pix[x]];
}

void ngp_get_time(uint8_t t[7])         /* fixed, so that runs repeat exactly */
{
    static const uint8_t now[7] = { 26, 12, 25, 12, 0, 0, 5 };
    memcpy(t, now, 7);
}

void *ngp_flash_alloc(size_t n)
{
    if (flash_bytes + n > flash_limit)
        return NULL;
    flash_bytes += n;
    return malloc(n);
}

static struct { uint8_t bit; int from, to; } press[256];
static int npress;

static void parse_script(char *s)
{
    static const char keys[] = "UDLRABO";
    for (char *t = strtok(s, ","); t; t = strtok(NULL, ",")) {
        char k;
        int a, b, n = sscanf(t, "%c:%d-%d", &k, &a, &b);
        const char *p = n >= 2 ? strchr(keys, k) : NULL;
        if (!p || npress == 256) {
            fprintf(stderr, "bad input '%s'\n", t);
            exit(2);
        }
        press[npress].bit = 1 << (p - keys);
        press[npress].from = a;
        press[npress++].to = n == 3 ? b : a + 6;
    }
}

/* Random buttons, the same for every run with the same seed */
static uint32_t mash_state;
static uint8_t held;
static uint8_t mash(int n)
{
    if (n % 6 == 0) {
        uint32_t r = mash_state = mash_state * 1664525u + 1013904223u;
        r >>= 8;
        held = (r & 3) ? 1 << ((r >> 2) & 3) : 0;           /* a direction */
        if ((r >> 4) & 1)
            held |= (r >> 5) & 3 ? NGP_A : NGP_B;
        if (((r >> 8) & 31) == 0)
            held |= NGP_OPTION;
    }
    return held;
}

/* Pictures and sound of a number of frames as one value */
static uint32_t add_hash(uint32_t h, const void *data, size_t n)
{
    const uint16_t *p = data;
    for (n /= 2; n--; p++)
        h = (h ^ *p) * 16777619u;
    return h;
}

static uint8_t buttons(int n)
{
    uint8_t in = 0;
    for (int i = 0; i < npress; i++)
        if (n >= press[i].from && n <= press[i].to)
            in |= press[i].bit;
    return mash_state ? in | mash(n) : in;
}

static void write_ppm(const char *name)
{
    FILE *f = fopen(name, "wb");
    if (!f) {
        perror(name);
        exit(1);
    }
    fprintf(f, "P6\n%d %d\n255\n", NGP_WIDTH, NGP_HEIGHT);
    for (int y = 0; y < NGP_HEIGHT; y++)
        for (int x = 0; x < NGP_WIDTH; x++) {
            unsigned v = frame[y][x];
            uint8_t c[3] = { (v >> 11) * 255 / 31, ((v >> 5) & 63) * 255 / 63, (v & 31) * 255 / 31 };
            fwrite(c, 1, 3, f);
        }
    fclose(f);
}

static FILE *sav;
static bool put(const void *d, uint32_t n) { return fwrite(d, 1, n, sav) == n; }
static bool get(void *d, uint32_t n) { return fread(d, 1, n, sav) == n; }
/* The whole cartridge as the game sees it */
static uint32_t cartridge_sum(uint32_t size)
{
    uint32_t h = 2166136261u;
    ngp_flash_reset();                  /* leave a half-finished command */
    for (uint32_t i = 0; i < size; i++)
        h = (h ^ ngp_flash_read(i)) * 16777619u;
    return h;
}

static void wav_head(FILE *f, uint32_t bytes, uint32_t rate)
{
    uint32_t h[11] = { 0x46464952, bytes + 36, 0x45564157, 0x20746D66, 16, 1 | 2 << 16,
                       rate, rate * 4, 4 | 16 << 16, 0x61746164, bytes };
    rewind(f);
    fwrite(h, 1, sizeof h, f);
}

static void usage(void)
{
    fprintf(stderr, "usage: ngp_host [options] <rom> <frames>\n"
        "  -d N       write every Nth frame as a .ppm file\n"
        "  -o dir     for the .ppm files (default hosttest/out)\n"
        "  -r file    write every Nth frame (-e, default 1) as raw RGB565\n"
        "  -e N\n"
        "  -i script  input, e.g. A:300-310,O:500 (U D L R A B O)\n"
        "  -w file    sound as .wav\n"
        "  -s file    cartridge save (.ngf): read at the start, written at the end\n"
        "  -j         Japanese console\n"
        "  -z seed    random input\n"
        "  -t frame   test a save state made after this frame\n"
        "  -m bytes   memory limit for changed cartridge pages\n");
    exit(2);
}

int main(int argc, char **argv)
{
    int opt, dump = 0, every = 1, rate = 44100, lang = 1, state_at = 0;
    bool saved = false, differ = false;
    const char *dir = "hosttest/out", *raw = NULL, *wav = NULL, *save = NULL;

    while ((opt = getopt(argc, argv, "d:o:r:e:i:w:s:jm:z:t:")) != -1)
        switch (opt) {
        case 'd': dump = atoi(optarg); break;
        case 'o': dir = optarg; break;
        case 'r': raw = optarg; break;
        case 'e': every = atoi(optarg); break;
        case 'i': parse_script(optarg); break;
        case 'w': wav = optarg; break;
        case 's': save = optarg; break;
        case 'j': lang = 0; break;
        case 'z': mash_state = atoi(optarg) * 2 + 1; break;
        case 't': state_at = atoi(optarg); break;
        case 'm': flash_limit = strtoul(optarg, NULL, 0); break;
        default: usage();
        }
    if (argc - optind != 2 || every < 1)
        usage();

    FILE *f = fopen(argv[optind], "rb");
    if (!f) {
        perror(argv[optind]);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    uint8_t *rom = malloc(size);        /* exact size: ASan sees every read past the end */
    if (fread(rom, 1, size, f) != (size_t)size)
        return 1;
    fclose(f);

    ngp_set_language(lang);
    if (!ngp_init(rom, size, rate)) {
        fprintf(stderr, "not a usable ROM\n");
        return 1;
    }
    if (save && (sav = fopen(save, "rb"))) {
        if (!ngp_flash_load(get))
            fprintf(stderr, "%s: bad save file\n", save);
        fclose(sav);
    }

    FILE *fr = raw ? fopen(raw, "wb") : NULL;
    FILE *fw = wav ? fopen(wav, "wb") : NULL;
    if (fw)
        wav_head(fw, 0, rate);
    if (dump)
        mkdir(dir, 0777);

    int frames = atoi(argv[optind + 1]), peak = 0;
    double sum = 0;
    uint32_t total = 0, hash = 2166136261u, state_mash = 0;
    uint8_t state_held = 0;
    char *state = NULL;
    size_t state_size = 0;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int n = 1; n <= frames; n++) {
        ngp_run_frame(buttons(n), true);
        const int16_t *s;
        int c = ngp_audio(&s);
        for (int i = 0; i < c; i++) {
            int m = (s[i * 2] + s[i * 2 + 1]) / 2;
            sum += (double)m * m;
            if (abs(m) > peak)
                peak = abs(m);
        }
        total += c;
        if (n > state_at && state) {
            hash = add_hash(hash, frame, sizeof frame);
            hash = add_hash(hash, s, c * 4);
        }
        if (n == state_at) {
            sav = open_memstream(&state, &state_size);
            differ |= !ngp_state_save(put);
            fclose(sav);
            state_mash = mash_state;
            state_held = held;
        }
        if (fw)
            fwrite(s, 4, c, fw);
        if (fr && n % every == 0)
            fwrite(frame, 1, sizeof frame, fr);
        if (dump && n % dump == 0) {
            char name[512];
            snprintf(name, sizeof name, "%s/frame_%05d.ppm", dir, n);
            write_ppm(name);
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (fw) {
        wav_head(fw, total * 4, rate);
        fclose(fw);
    }
    if (fr)
        fclose(fr);
    if (save && ngp_flash_dirty && (sav = fopen(save, "wb"))) {
        if (!ngp_flash_save(put))
            fprintf(stderr, "%s: write error\n", save);
        fclose(sav);
        saved = true;
    }
    printf("%.1f us/frame, sound peak %d rms %.0f, cartridge: %u bytes written, %u erases, "
           "%u pages, %u blocks, %zu bytes of memory, %u lost\n",
           ((t1.tv_sec - t0.tv_sec) * 1e9 + t1.tv_nsec - t0.tv_nsec) / 1e3 / frames, peak,
           total ? sqrt(sum / total) : 0, ngp_flash_stats.programs, ngp_flash_stats.erases,
           ngp_flash_stats.pages, ngp_flash_stats.blocks, flash_bytes, ngp_flash_stats.lost);
    if (state) {
        /* The same frames once more from the state must give the same result */
        uint32_t again = 2166136261u;
        sav = fmemopen(state, state_size, "rb");
        mash_state = state_mash;
        held = state_held;
        bool ok = ngp_state_load(get);
        for (int n = state_at + 1; ok && n <= frames; n++) {
            const int16_t *s;
            ngp_run_frame(buttons(n), true);
            int c = ngp_audio(&s);
            again = add_hash(add_hash(again, frame, sizeof frame), s, c * 4);
        }
        fclose(sav);
        ok = ok && again == hash;
        printf("save state of %zu bytes: %s\n", state_size, ok ? "same" : "DIFFERENT");
        free(state);
        differ |= !ok;
    }
    if (saved) {
        /* A new console must read back exactly the same cartridge */
        uint32_t before = cartridge_sum(size);
        ngp_init(rom, size, rate);
        sav = fopen(save, "rb");
        bool bad = !sav || !ngp_flash_load(get) || cartridge_sum(size) != before;
        if (sav)
            fclose(sav);
        printf("save file read back: %s\n", bad ? "DIFFERENT" : "same");
        differ |= bad;
    }
    free(rom);
    return differ;
}
