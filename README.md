# fb-tools

Small framebuffer tools for NetBSD/sparc with a CG6 (cgsix) graphics card. Vibe coded.

![fbmatrix on a 1152x900 console](fbshot.png)

| Tool | What it does |
|---|---|
| `fbmatrix` | "Matrix rain" animation |
| `fbdraw` | Image slideshow |
| `fbscroll` | Scrolls one image vertically in a loop |
| `fbshot` | Saves the screen as a PPM file |
| `fbidle` | Idle watcher: starts a screensaver, then blanks the screen |
| `fbpower` | Turns CG6 video and sync on or off |
| `promfb` | Prints the OpenPROM properties of the cgsix node |

## Requirements

- NetBSD/sparc with a cgsix as `/dev/fb0`. The tools use a CG6-specific
  mmap offset and will not work on other framebuffers as they are.
- Read/write access to the devices (you may need root).
- [`stb_image.h`](https://github.com/nothings/stb) for `fbdraw` and `fbscroll`.

## Build

    make

## Usage

### fbmatrix

    fbmatrix [-f fade] [-b max_green] [-d delay_ms] [-s streams]

| Option | Meaning | Range | Default |
|---|---|---|---|
| `-f` | Fade per frame (lower gives longer trails) | 1–32 | 3 |
| `-b` | Peak trail brightness | 20–240 | 138 |
| `-d` | Frame delay in ms | 20–500 | 100 |
| `-s` | Drops per column | 1–4 | 2 |

### fbdraw

    fbdraw [-n] [-1] [-t sec] img1.jpg [img2.jpg ...]

Shows each image for `-t` seconds (default 10) and loops. `-1` runs through
the list once. `-n` leaves the picture and palette in place on exit.
Images are stretched to fill the screen and reduced to 3-3-2 color.

    fbdraw -1 -n logo.png

### fbscroll

    fbscroll [-n] [-t ms] [-s step_px] image.jpg

Scrolls the image downward, `step_px` pixels (default 5) every `ms`
milliseconds (default 50). `step_px` must not be negative.

### fbshot

    fbshot [file.ppm]

Writes the screen, using the current palette, to `shot.ppm` or the given file.

### fbidle

    fbidle <saver_sec> <poweroff_sec> [saver_path args...]

Watches the console, keyboard and mouse devices. After `saver_sec` idle
seconds it starts the screensaver (default `/root/fbmatrix -f 3 -b 138`).
After `poweroff_sec` it blanks the screen with `screenblank`; 0 disables this.
Give the saver as a full path.

    fbidle 300 900 /usr/local/bin/fbmatrix -d 80

Note:

- Power-off is disabled if the kernel version string contains `mkrepro`
  (official NetBSD builds).
- The console is reset (cleared) at startup and on every wake-up.

### fbpower

    fbpower off
    fbpower on

Writes the CG6 THC register directly. Use it only on a cgsix.

### promfb

    promfb

Reads `/dev/openprom`.

## License

BSD 3-Clause, see [LICENSE](LICENSE).
