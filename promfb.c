#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <machine/openpromio.h>

static int fd;

static void dump_node(int node) {
    char name[64] = "", val[256];
    struct opiocdesc op;
    op.op_nodeid = node;

    while (1) {
        op.op_name = name;
        op.op_namelen = strlen(name);
        op.op_buf = name;
        op.op_buflen = sizeof(name) - 1;
        if (ioctl(fd, OPIOCNEXTPROP, &op) < 0 || op.op_buflen <= 0) break;
        name[op.op_buflen] = '\0';

        op.op_name = name;
        op.op_namelen = strlen(name);
        op.op_buf = val;
        op.op_buflen = sizeof(val) - 1;
        if (ioctl(fd, OPIOCGET, &op) < 0) continue;

        printf("  %-16s = ", name);
        if (op.op_buflen == 4) {
            uint32_t v;
            memcpy(&v, val, 4);
            printf("%u (0x%x)\n", v, v);
        } else if (op.op_buflen > 0 && val[0] >= 32 && val[0] < 127) {
      val[op.op_buflen] =                   printf("\"%s\"\n", val);
        } else {
            for (int i = 0; i < op.op_buflen; i++) printf("%02x ", (unsigned char)val[i]);
            printf("\n");
        }
    }
}

static void walk(int node) {
    char buf[64];
    struct opiocdesc op = { node, 4, "name", sizeof(buf) - 1, buf };
    if (ioctl(fd, OPIOCGET, &op) == 0 && op.op_buflen > 0) {
        buf[op.op_buflen] = '\0';
        if (strstr(buf, "cgsix")) {
            printf("PROM node 0x%x (%s):\n", node, buf);
            dump_node(node);
        }
    }
    int child = node;
    if (ioctl(fd, OPIOCGETCHILD, &child) == 0 && child != 0) walk(child);
    int next = node;
    if (ioctl(fd, OPIOCGETNEXT, &next) == 0 && next != 0) walk(next);
}

int main(void) {
    fd = open("/dev/openprom", O_RDONLY);
    if (fd < 0) { perror("open /dev/openprom"); return 1; }
    int root = 0;
    ioctl(fd, OPIOCGETNEXT, &root);
    walk(root);
    close(fd);
    return 0;
}
