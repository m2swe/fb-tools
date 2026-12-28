#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <dev/sun/fbio.h>

int main(int argc, char **argv) {
    const char *out_path = (argc > 1) ? argv[1] : "shot.ppm";

    int fb = open("/dev/fb0", O_RDONLY);
    if (fb < 0) { perror("open /dev/fb0"); return 1; }

    struct fbtype fbt;
    if (ioctl(fb, FBIOGTYPE, &fbt) < 0) { perror("FBIOGTYPE"); return 1; }
    int w = fbt.fb_width;
    int h = fbt.fb_height;
    size_t fb_bytes = (size_t)w * (size_t)h;

    unsigned char r[256], g[256], b[256];
    struct fbcmap cm = { 0, 256, r, g, b };
    if (ioctl(fb, FBIOGETCMAP, &cm) < 0) { perror("FBIOGETCMAP"); return 1; }

    unsigned char *p = mmap(0, fb_bytes, PROT_READ, MAP_SHARED, fb, 0x70016000);
    if (p == MAP_FAILED) { perror("mmap"); return 1; }

    FILE *fp = fopen(out_path, "wb");
    if (!fp) { perror("fopen"); return 1; }

    fprintf(fp, "P6\n%d %d\n255\n", w, h);

    unsigned char *row_rgb = malloc((size_t)w * 3);
    for (int y = 0; y < h; y++) {
        unsigned char *src = p + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) {
            unsigned char idx = src[x];
            row_rgb[x * 3 + 0] = r[idx];
            row_rgb[x * 3 + 1] = g[idx];
            row_rgb[x * 3 + 2] = b[idx];
        }
        fwrite(row_rgb, 3, (size_t)w, fp);
    }

    free(row_rgb);
    fclose(fp);
    munmap(p, fb_bytes);
    close(fb);
    return 0;
}

