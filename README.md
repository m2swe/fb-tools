# fb-tools

Small framebuffer tools for SPARC. Vibe coded.

## fbmatrix
"Matrix rain" on /dev/fb0. Uses the Sun fbio interface and an 8-bit
CG6 (cgsix) framebuffer.

    ./fbmatrix [-f fade] [-b max_green] [-d delay_ms] [-s streams]

## Build

    make
