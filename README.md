# P9 Academy

An interactive, native desktop application for learning Plan 9 and 9front systems programming in C—covering per-process namespaces, `rfork`, `libdraw`, `libthread`, and 9P file servers across 12 structured courses with a built-in code playground and visual lab.

## Features

- **Dual Native Backends:** Zero external UI frameworks—runs natively on **9front** (`libdraw` / `libthread` / `rio`) and **Linux** (`X11` / `Xft`).
- **12-Course Curriculum:** Hands-on C examples covering file I/O, directory reading, `rfork`, namespace binding, graphics buffering, and custom 9P servers (`lessons/`).
- **Interactive Playground & Visual Lab:** Edit, inspect, and experiment with Plan 9 concepts directly inside the app.

## Building & Running

### Linux (X11 + Xft)

Requires a C99 compiler (`gcc` or `clang`) and X11/Xft development headers (`libx11-dev`, `libxft-dev` on Debian/Ubuntu/Mint):

```sh
make
./p9academy
```

To clean build artifacts:

```sh
make clean
```

### 9front (Native `libdraw`)

Clone or extract the repository on 9front and build using `mk`:

```rc
mk
./6.out
```

## Project Layout

- `main.c`, `ui.c` — Shared application loop and UI rendering
- `gfx.h`, `gfx_p9.c`, `gfx_x11.c` — Platform-specific graphics & event backends
- `lesson.c`, `playground.c`, `progress.c`, `port.c` — Curriculum loader, editor, and progress tracking
- `lessons/` — Course index and C/rc example programs (`c09`–`c12`+)
- `Makefile`, `mkfile` — Build definitions for Linux and 9front
