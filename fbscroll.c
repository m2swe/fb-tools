#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_SIMD
#include "stb_image.h"
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <dev/sun/fbio.h>

static int fb = -1, restore = 1;
static unsigned char *p = NULL;
static size_t fb_bytes = 0;
static struct fbcmap orig;

static void cleanup(int sig) {
    if (fb >= 0 && restore) {
        if (p && p != MAP_FAILED && fb_bytes > 0) memset(p, 0, fb_bytes);
        ioctl(fb, FBIOPUTCMAP, &orig);
    }
    _exit(0);
}

int main(int argc, char **argv) {
    int delay_ms = 50; /* Default 50ms (~20 FPS) */
    int step = 5;      /* Shift 5 pixels per frame */
    int start = 1;

    while (start < argc && *argv[start] == '-') {
        if (strcmp(argv[start], "-t") == 0 && start + 1 < argc) {
            delay_ms = atoi(argv[start + 1]);
            start += 2;
        } else if (strcmp(argv[start], "-s") == 0 && start + 1 < argc) {
            step = atoi(argv[start + 1]);
            start += 2;
        } else if (strcmp(argv[start], "-n") == 0) {
            restore = 0;
            start++;
        } else {
            break;
        }
    }

    if (argc <= start) {
        fprintf(stderr, "usage: %s [-n] [-t ms] [-s step_px] matrix.jpg\n", *argv);
        return 1;
    }

    fb = open("/dev/fb0", O_RDWR);
    if (fb < 0) { perror("open /dev/fb0"); return 1; }

    struct fbtype fbt;
    if (ioctl(fb, FBIOGTYPE, &fbt) < 0) { perror("FBIOGTYPE"); return 1; }
    int fb_w = fbt.fb_width;
    int fb_h = fbt.fb_height;
    fb_bytes = (size_t)fb_w * (size_t)fb_h;

    unsigned char *r = malloc(256), *g = malloc(256), *b = malloc(256);
    struct fbcmap cm = { 0, 256, r, g, b };
    orig.index = 0; orig.count = 256;
    orig.red = malloc(256); orig.green = malloc(256); orig.blue = malloc(256);

    for (int i = 0; i < 256; i++) {
        *(r + i) = ((i >> 5) & 7) * 255 / 7;
        *(g + i) = ((i >> 2) & 7) * 255 / 7;
        *(b + i) = (i & 3) * 255 / 3;
    }

    ioctl(fb, FBIOGETCMAP, &orig);
    signal(SIGINT, cleanup);
    signal(SIGTERM, cleanup);
    ioctl(fb, FBIOPUTCMAP, &cm);

    p = mmap(0, fb_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0x70016000);
    if (p == MAP_FAILED) { perror("mmap"); cleanup(1); }

    /* Decode and convert to 8-bit framebuffer format ONCE */
    int w, h, n;
    unsigned char *img = stbi_load(argv[start], &w, &h, &n, 3);
    if (!img) { fprintf(stderr, "Failed to load %s\n", argv[start]); cleanup(1); }

    unsigned char *buf = malloc(fb_bytes);
    for (int y = 0; y < fb_h; y++) {
        int sy = y * h / fb_h;
        for (int x = 0; x < fb_w; x++) {
            int sx = x * w / fb_w;
            unsigned char *px = img + (sy * w + sx) * 3;
            buf[y * fb_w + x] = (px[0] & 0xE0) | ((px[1] & 0xE0) >> 3) | (px[2] >> 6);
        }
    }
    stbi_image_free(img);

    /* Fast scroll loop: only 2 memcpy calls per frame */
    int offset = 0;
    while (1) {
        size_t top_bytes = (size_t)offset * (size_t)fb_w;
        size_t bot_bytes = fb_bytes - top_bytes;

        /* Copy wrapped bottom section to top of screen */
        if (top_bytes > 0) {
            memcpy(p, buf + bot_bytes, top_bytes);
        }
        /* Copy main upper section shifted downward */
        memcpy(p + top_bytes, buf, bot_bytes);

        offset = (offset + step) % fb_h;
        if (delay_ms > 0) usleep((useconds_t)delay_ms * 1000);
    }

    cleanup(0);
    return 0;
}

