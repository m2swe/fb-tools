#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <dev/sun/fbio.h>
#include <dev/wscons/wsconsio.h>

static int fb = -1;
static unsigned char *p = NULL;
static size_t fb_bytes = 0;
static int is_8bit = 1;
static struct fbcmap orig;
static uint32_t palette32[256];
static int tty_fd = -1;

static const unsigned char glyphs[32][8] = {
    {0x7E,0x02,0x04,0x18,0x10,0x10,0x10,0x00},
    {0x04,0x08,0x18,0x28,0x48,0x08,0x08,0x00},
    {0x10,0x7E,0x42,0x42,0x04,0x08,0x30,0x00},
    {0x7E,0x10,0x10,0x10,0x10,0x10,0x7E,0x00},
    {0x08,0x08,0x7E,0x18,0x28,0x48,0x08,0x00},
    {0x10,0x10,0x7E,0x12,0x12,0x22,0x44,0x00},
    {0x10,0x7E,0x10,0x7E,0x10,0x10,0x08,0x00},
    {0x10,0x3E,0x22,0x42,0x04,0x08,0x30,0x00},
    {0x20,0x3E,0x48,0x08,0x08,0x10,0x20,0x00},
    {0x00,0x7E,0x02,0x02,0x02,0x02,0x7E,0x00},
    {0x24,0x24,0x7E,0x24,0x24,0x04,0x08,0x00},
    {0x40,0x22,0x44,0x08,0x10,0x20,0x40,0x00},
    {0x00,0x7E,0x04,0x08,0x18,0x24,0x42,0x00},
    {0x10,0x10,0x7E,0x12,0x14,0x10,0x3E,0x00},
    {0x42,0x22,0x02,0x04,0x08,0x10,0x60,0x00},
    {0x10,0x3E,0x22,0x52,0x0A,0x04,0x18,0x00},
    {0x06,0x38,0x10,0x7E,0x10,0x10,0x20,0x00},
    {0x44,0x24,0x22,0x02,0x04,0x08,0x30,0x00},
    {0x3C,0x00,0x7E,0x10,0x10,0x10,0x20,0x00},
    {0x10,0x10,0x18,0x14,0x12,0x10,0x10,0x00},
    {0x10,0x10,0x7E,0x10,0x10,0x20,0x40,0x00},
    {0x00,0x3C,0x00,0x00,0x00,0x7E,0x00,0x00},
    {0x7E,0x02,0x24,0x18,0x18,0x24,0x42,0x00},
    {0x10,0x7E,0x04,0x18,0x34,0x52,0x10,0x00},
    {0x04,0x04,0x08,0x08,0x10,0x20,0x40,0x00},
    {0x24,0x24,0x24,0x22,0x42,0x42,0x00,0x00},
    {0x40,0x42,0x7C,0x40,0x40,0x42,0x3C,0x00},
    {0x00,0x7E,0x02,0x02,0x04,0x08,0x30,0x00},
    {0x3C,0x42,0x42,0x42,0x42,0x42,0x3C,0x00},
    {0x10,0x30,0x50,0x10,0x10,0x10,0x7C,0x00},
    {0x3C,0x42,0x02,0x1C,0x20,0x40,0x7E,0x00},
    {0x7E,0x02,0x04,0x18,0x04,0x42,0x3C,0x00}
};

static uint32_t rng_state = 0x12345678U;
static inline uint32_t fast_rand(void) {
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_state = x;
}

static void cleanup(int sig) {
    (void)sig;
    if (fb >= 0) {
        if (p && p != MAP_FAILED && fb_bytes > 0) memset(p, 0, fb_bytes);
        if (is_8bit) ioctl(fb, FBIOPUTCMAP, &orig);
    }
    if (tty_fd >= 0) {
        unsigned int mode = WSDISPLAYIO_MODE_EMUL;
        ioctl(tty_fd, WSDISPLAYIO_SMODE, &mode);
        close(tty_fd);
    }
    _exit(0);
}

/* 8-bit indexed color renderer (SPARC cg3/cg6/tcx) */
static inline void draw_glyph_8(unsigned char *vram, int fb_w, int gx, int gy,
                                unsigned char g_idx, unsigned char color) {
    const unsigned char *bmp = glyphs[g_idx & 31];
    unsigned char *dst = vram + (gy * 16) * fb_w + (gx * 16);
    uint32_t c32 = (uint32_t)color * 0x01010101U;

    for (int row = 0; row < 8; row++) {
        unsigned char bits = bmp[row];
        uint32_t *r0 = (uint32_t *)dst;
        uint32_t *r1 = (uint32_t *)(dst + fb_w);

        uint32_t w0 = ((bits & 0x80) ? (c32 & 0xFFFF0000U) : 0) | ((bits & 0x40) ? (c32 & 0x0000FFFFU) : 0);
        uint32_t w1 = ((bits & 0x20) ? (c32 & 0xFFFF0000U) : 0) | ((bits & 0x10) ? (c32 & 0x0000FFFFU) : 0);
        uint32_t w2 = ((bits & 0x08) ? (c32 & 0xFFFF0000U) : 0) | ((bits & 0x04) ? (c32 & 0x0000FFFFU) : 0);
        uint32_t w3 = ((bits & 0x02) ? (c32 & 0xFFFF0000U) : 0) | ((bits & 0x01) ? (c32 & 0x0000FFFFU) : 0);

        r0[0] = w0; r0[1] = w1; r0[2] = w2; r0[3] = w3;
        r1[0] = w0; r1[1] = w1; r1[2] = w2; r1[3] = w3;

        dst += fb_w * 2;
    }
}

/* 32-bit truecolor renderer (genfb / Bochs VGA / VirtIO-GPU) */
static inline void draw_glyph_32(unsigned char *vram, int fb_w, int gx, int gy,
                                 unsigned char g_idx, unsigned char color) {
    const unsigned char *bmp = glyphs[g_idx & 31];
    uint32_t *dst = (uint32_t *)vram + (gy * 16) * fb_w + (gx * 16);
    uint32_t px = palette32[color];

    for (int row = 0; row < 8; row++) {
        unsigned char bits = bmp[row];
        uint32_t *r0 = dst;
        uint32_t *r1 = dst + fb_w;

        for (int bit = 0; bit < 8; bit++) {
            uint32_t val = (bits & (0x80 >> bit)) ? px : 0;
            int x = bit * 2;
            r0[x] = val; r0[x + 1] = val;
            r1[x] = val; r1[x + 1] = val;
        }
        dst += fb_w * 2;
    }
}

static inline void draw_glyph(unsigned char *vram, int fb_w, int gx, int gy,
                              unsigned char g_idx, unsigned char color) {
    if (is_8bit)
        draw_glyph_8(vram, fb_w, gx, gy, g_idx, color);
    else
        draw_glyph_32(vram, fb_w, gx, gy, g_idx, color);
}

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [-f fade] [-b max_green] [-d delay_ms] [-s streams]\n"
        "  -f fade       Brightness fade per frame (1-32, default: 3; lower = longer trails)\n"
        "  -b max_green  Peak trail green brightness (20-240, default: 138)\n"
        "  -d delay_ms   Frame delay in milliseconds (20-500, default: 100)\n"
        "  -s streams    Overlapping drops per column (1-4, default: 2)\n",
        prog);
}

int main(int argc, char **argv) {
    int fade = 3;
    int max_green = 138;
    int delay_ms = 100;
    int streams = 2;
    int opt;

    tty_fd = open("/dev/ttyE0", O_RDWR);
    if (tty_fd >= 0) {
        unsigned int mode = WSDISPLAYIO_MODE_DUMBFB;
        ioctl(tty_fd, WSDISPLAYIO_SMODE, &mode);
    }


    while ((opt = getopt(argc, argv, "f:b:d:s:h")) != -1) {
        switch (opt) {
            case 'f':
                fade = atoi(optarg);
                if (fade < 1) fade = 1;
                if (fade > 32) fade = 32;
                break;
            case 'b':
                max_green = atoi(optarg);
                if (max_green < 20) max_green = 20;
                if (max_green > 240) max_green = 240;
                break;
            case 'd':
                delay_ms = atoi(optarg);
                if (delay_ms < 20) delay_ms = 20;
                if (delay_ms > 500) delay_ms = 500;
                break;
            case 's':
                streams = atoi(optarg);
                if (streams < 1) streams = 1;
                if (streams > 4) streams = 4;
                break;
            default:
                usage(argv[0]);
                return (opt == 'h') ? 0 : 1;
        }
    }

    fb = open("/dev/fb0", O_RDWR);
    if (fb < 0) { perror("open /dev/fb0"); return 1; }

    struct fbtype fbt;
    if (ioctl(fb, FBIOGTYPE, &fbt) < 0) { perror("FBIOGTYPE"); return 1; }

    int w = fbt.fb_width;
    int h = fbt.fb_height;
    int bpp = (fbt.fb_depth > 0) ? (fbt.fb_depth / 8) : 1;
    if (bpp != 1 && bpp != 4) {
        fprintf(stderr, "Unsupported framebuffer depth: %d\n", fbt.fb_depth);
        return 1;
    }

    is_8bit = (bpp == 1);
    fb_bytes = (fbt.fb_size > 0) ? (size_t)fbt.fb_size : ((size_t)w * (size_t)h * (size_t)bpp);

    unsigned char r[256], g[256], b[256], or[256], og[256], ob[256];
    struct fbcmap cm = { 0, 256, r, g, b };
    orig.index = 0; orig.count = 256;
    orig.red = or; orig.green = og; orig.blue = ob;

    for (int i = 0; i < 256; i++) {
        g[i] = (i == 0) ? 0 : (unsigned char)(12 + (i * max_green) / 255);
        r[i] = (i > 235) ? (i - 235) * 6 : 0;
        b[i] = (i > 245) ? (i - 245) * 12 : 0;
        /* Precompute XRGB8888 lookup table for 32-bit mode */
        palette32[i] = ((uint32_t)r[i] << 16) | ((uint32_t)g[i] << 8) | (uint32_t)b[i];
    }

    signal(SIGINT, cleanup);
    signal(SIGTERM, cleanup);

    if (is_8bit) {
        ioctl(fb, FBIOGETCMAP, &orig);
        ioctl(fb, FBIOPUTCMAP, &cm);
    }

    /* Try offset 0 first (genfb / modern fb / tcx), then Sun cg3/cg6 offset 0x70016000 */
    p = mmap(0, fb_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    if (p == MAP_FAILED) {
        p = mmap(0, fb_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0x70016000);
    }
    if (p == MAP_FAILED) { perror("mmap"); cleanup(1); }
    memset(p, 0, fb_bytes);

    int cols = w / 16;
    int rows = h / 16;
    int grid_size = cols * rows;
    int num_drops = cols * streams;

    unsigned char *cell_glyph = malloc(grid_size);
    unsigned char *cell_bright = calloc(1, grid_size);
    int *drop_col = malloc(num_drops * sizeof(int));
    int *drop_y = malloc(num_drops * sizeof(int));
    int *drop_speed = malloc(num_drops * sizeof(int));
    int *drop_tick = calloc(num_drops, sizeof(int));

    for (int i = 0; i < grid_size; i++) {
        cell_glyph[i] = fast_rand() & 31;
    }
    for (int d = 0; d < num_drops; d++) {
        drop_col[d] = d % cols;
        drop_y[d] = -(int)(fast_rand() % (uint32_t)rows);
        drop_speed[d] = 1 + (int)(fast_rand() % 3);
    }

    useconds_t sleep_us = (useconds_t)delay_ms * 1000U;

    while (1) {
        for (int gy = 0; gy < rows; gy++) {
            for (int gx = 0; gx < cols; gx++) {
                int idx = gy * cols + gx;
                unsigned char old_br = cell_bright[idx];
                if (old_br > 0) {
                    unsigned char br = (old_br > fade) ? (unsigned char)(old_br - fade) : 0;
                    cell_bright[idx] = br;
                    int mutated = 0;
                    if (br > 40 && (fast_rand() & 63) == 0) {
                        cell_glyph[idx] = fast_rand() & 31;
                        mutated = 1;
                    }
                    if (mutated || (old_br >> 3) != (br >> 3)) {
                        draw_glyph(p, w, gx, gy, cell_glyph[idx], br);
                    }
                }
            }
        }

        for (int d = 0; d < num_drops; d++) {
            if (++drop_tick[d] >= drop_speed[d]) {
                drop_tick[d] = 0;
                drop_y[d]++;
                if (drop_y[d] >= rows) {
                    drop_y[d] = -(int)(fast_rand() % (uint32_t)(rows / 4 + 1));
                    drop_speed[d] = 1 + (int)(fast_rand() % 3);
                }
                if (drop_y[d] >= 0 && drop_y[d] < rows) {
                    int c = drop_col[d];
                    int idx = drop_y[d] * cols + c;
                    cell_glyph[idx] = fast_rand() & 31;
                    cell_bright[idx] = 255;
                    draw_glyph(p, w, c, drop_y[d], cell_glyph[idx], 255);
                }
            }
        }

        usleep(sleep_us);
    }

    cleanup(0);
    return 0;
}

