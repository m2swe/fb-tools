#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>

/* Sun cgsix THC register block offset (from sys/dev/sun/cgsixreg.h) */
#define CG6_THC_OFFSET   0x70001000L
#define THC_MISC_REG     (0x818 / 4)
#define THC_MISC_VIDEN   0x00000400U
#define THC_MISC_SYNCEN  0x00000080U

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <on|off>\n", argv[0]);
        return 1;
    }

    int fb = open("/dev/fb0", O_RDWR);
    if (fb < 0) { perror("open /dev/fb0"); return 1; }

    volatile uint32_t *thc = mmap(0, 0x1000, PROT_READ | PROT_WRITE,
                                  MAP_SHARED, fb, CG6_THC_OFFSET);
    if (thc == MAP_FAILED) { perror("mmap THC"); close(fb); return 1; }

    uint32_t misc = thc[THC_MISC_REG];
    printf("Before THC_MISC: 0x%08x\n", misc);

    if (argv[1][0] == 'o' && argv[1][1] == 'f') {
        /* Clear both Video Enable and Sync Enable -> triggers DPMS standby */
        misc &= ~(THC_MISC_VIDEN | THC_MISC_SYNCEN);
        thc[THC_MISC_REG] = misc;
    } else {
        /* Restore both Video Enable and Sync Enable */
        misc |= (THC_MISC_VIDEN | THC_MISC_SYNCEN);
        thc[THC_MISC_REG] = misc;
    }

    printf("After  THC_MISC: 0x%08x\n", thc[THC_MISC_REG]);
    munmap((void *)thc, 0x1000);
    close(fb);
    return 0;
}

