#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <dev/wscons/wsconsio.h>

static pid_t saver_pid = -1;
static int monitor_off = 0;

struct watch_dev {
    const char *path;
    time_t atime;
    time_t mtime;
};

static struct watch_dev devs[] = {
    { "/dev/console", 0, 0 },
    { "/dev/constty", 0, 0 },
    { "/dev/ttyE0",   0, 0 },
    { "/dev/wskbd",   0, 0 },
    { "/dev/wsmouse", 0, 0 },
    { NULL, 0, 0 }
};

static int is_dpms_kernel(void) {
    struct utsname u;
    if (uname(&u) == 0 && strstr(u.version, "mkrepro") != NULL) {
        return 0;
    }
    return 1;
}

/* Returns 1 if any tracked device's atime or mtime advanced since last check */
static int check_activity(int update_only) {
    int changed = 0;
    struct stat st;
    for (int i = 0; devs[i].path != NULL; i++) {
        if (stat(devs[i].path, &st) == 0) {
            if (st.st_atime > devs[i].atime) {
                if (!update_only) changed = 1;
                devs[i].atime = st.st_atime;
            }
            if (st.st_mtime > devs[i].mtime) {
                if (!update_only) changed = 1;
                devs[i].mtime = st.st_mtime;
            }
        }
    }
    return changed;
}

static void set_video_power(int on) {
    if (on) {
        system("/usr/sbin/screenblank -u -f /dev/fb0 >/dev/null 2>&1");
    } else {
        system("/usr/sbin/screenblank -b -f /dev/fb0 >/dev/null 2>&1");
    }
    monitor_off = !on;
    /* Absorb any timestamp bump caused by screenblank itself */
    check_activity(1);
}

static void reset_console(void) {
    int tty = open("/dev/ttyE0", O_RDWR | O_NOCTTY);
    if (tty >= 0) {
        int mode = WSDISPLAYIO_MODE_EMUL;
        ioctl(tty, WSDISPLAYIO_SMODE, &mode);
        write(tty, "\033c", 2);
        close(tty);
    }
    check_activity(1);
}

static void stop_saver(void) {
    if (saver_pid > 0) {
        kill(saver_pid, SIGTERM);
        waitpid(saver_pid, NULL, 0);
        saver_pid = -1;
    }
}

static void wake_all(void) {
    stop_saver();
    if (monitor_off) {
        set_video_power(1);
    }
    reset_console();
}

static void handle_exit(int sig) {
    (void)sig;
    wake_all();
    _exit(0);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <saver_sec> <poweroff_sec> [saver_bin args...]\n", argv[0]);
        return 1;
    }

    int saver_sec = atoi(argv[1]);
    int poweroff_sec = atoi(argv[2]);
    if (saver_sec < 1) saver_sec = 1;

    if (!is_dpms_kernel()) {
        poweroff_sec = 0;
    }

    char *default_argv[] = { "/root/fbmatrix", "-f", "3", "-b", "138", NULL };
    char **saver_argv = (argc > 3) ? &argv[3] : default_argv;

    signal(SIGINT, handle_exit);
    signal(SIGTERM, handle_exit);

    set_video_power(1);
    reset_console();
    check_activity(1);

    time_t last_active = time(NULL);

    while (1) {
        usleep(250000); /* Match screenblank's 0.25s wakeup poll */

        time_t now = time(NULL);
        if (check_activity(0)) {
            last_active = now;
            if (saver_pid > 0 || monitor_off) {
                wake_all();
            }
            continue;
        }

        time_t idle = now - last_active;

        if (poweroff_sec > 0 && idle >= poweroff_sec) {
            if (saver_pid > 0) {
                stop_saver();
            }
            if (!monitor_off) {
                set_video_power(0);
            }
        } else if (idle >= saver_sec && saver_pid < 0 && !monitor_off) {
            saver_pid = fork();
            if (saver_pid == 0) {
                nice(10);
                execv(saver_argv[0], saver_argv);
                perror("execv");
                _exit(1);
            }
        }
    }
    return 0;
}

