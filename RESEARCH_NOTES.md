# P9 Academy — RESEARCH_NOTES.md

**Stage:** 1 — research and design only  
**Target:** native 9front, Plan 9 C, `libdraw`  
**Authority rule:** the installed 9front headers, manual pages, and source on the build machine are the final authority. This document is a research map, not a replacement for them.  
**Source-code status:** no P9 Academy application source is included in Stage 1. Function declarations below are quotations or close transcriptions of public interfaces for identification, not proposed implementation code.

## 1. Evidence vocabulary

Every consequential statement in the design uses one of these labels:

- **[V9F] Verified for 9front:** found in the 9front manual, 9front source repository, or 9front-maintained guidance. DeepSeek must still compare it with the installed revision.
- **[VP9] Verified Plan 9 background:** found in Bell Labs Plan 9 documentation. It explains the native model but may be historically older than 9front.
- **[GUIDE] Secondary practical guidance:** useful working examples, normally the 9front wiki; verify details against primary documentation.
- **[ASSUME] Assumption:** a working assumption requiring an explicit test before reliance.
- **[PROPOSE] Proposal:** a P9 Academy design choice, not an operating-system facility or fact.
- **[OPEN] Unresolved:** research or an on-target experiment is required.

No Linux/POSIX interface is promoted to a native Plan 9 interface. APE, `pcc`, C++, Qt, QML, browser technology, and Linux emulation are excluded from the product architecture.

## 2. Research baseline and precedence

Use references in this order when details disagree:

1. The target machine's `/$objtype/include/u.h`, `/sys/include/*`, `/sys/man/*`, and `/sys/src/*`.
2. The corresponding current pages at `man.9front.org` and files in the 9front repository.
3. 9front wiki examples, treated as guidance rather than specification.
4. Bell Labs manual pages and papers, especially for rationale and long-lived conventions.
5. Plan 9 from User Space documentation only for conceptual comparison; **never** as proof of a native 9front signature.

**[PROPOSE]** Before Stage 2, DeepSeek must create a short `doc/target-baseline.md` recording the actual 9front release or source revision, `$objtype`, `$cputype`, compiler version information available on that installation, tested hardware/VM, screen sizes, and any deviations from these notes. It must not invent a Linux-style version command if 9front does not provide one; use the installation's source-control and release metadata.

## 3. Native C language and conventions

### 3.1 Language family

- **[VP9]** The native compilers accept the core 1989 ANSI C language with extensions, a simplified preprocessor, native libraries, and a different header organization. The primary paper is *How to Use the Plan 9 C Compiler* (`/sys/doc/comp.ps` on traditional installations; HTML reference below).
- **[V9F]** The compiler man page is `2c(1)` even when the actual compiler is `6c`, `8c`, and so on. It states that functions used without a new-style ANSI C prototype are rejected by default; `-B` relaxes that behavior. P9 Academy must not use `-B` to hide missing declarations.
- **[VP9]** The default preprocessor handles a subset including `#define`, `#include`, `#undef`, `#ifdef`, `#ifndef`, `#endif`, and `#line`; it is not a full ISO preprocessor. `#if` is notably absent in the traditional native preprocessor. `-p` invokes an ANSI preprocessor, and `cpp(1)` exists separately. **[PROPOSE]** Do not make the project depend on `-p`, APE, or macro-heavy conditional compilation.
- **[VP9]** The compilers do their own register allocation; `register` is ignored. The historical compiler paper says `const` and `volatile` are ignored. **[OPEN]** Confirm the current 9front behavior in its `2c(1)` page and compiler source before teaching this as a present-tense rule; do not claim ISO `const` checking or ISO `volatile` semantics.
- **[V9F]** Documented extensions include unnamed nested structures/unions with promoted member access, structure-valued expressions, and designated array/structure initializers in both historical Plan 9 spelling and newer `=` spelling. These are native dialect topics, not portable ISO C techniques.
- **[VP9]** Source text and program text are UTF. Non-ASCII runes can occur in identifiers in the historical compiler. A byte string is not automatically a sequence of characters; use rune/UTF routines where character semantics matter.
- **[OPEN]** Historical papers contain older statements about `Rune` width. Do not copy a width from a paper. Read the target `u.h` and use `Rune`, `chartorune`, `runetochar`, `utflen`, and related APIs rather than assuming a C wide-character layout.

### 3.2 Program entry, termination, and status

- **[VP9]/[V9F source examples]** Native programs conventionally define `void main(int argc, char *argv[])` or `void main(void)`, not ISO-hosted `int main`. Threaded programs define `void threadmain(int argc, char *argv[])`; `libthread` supplies `main`.
- **[V9F]** A process exit status is a string. Empty/null status conventionally means success; a nonempty string reports failure. Use `exits(nil)` for success in an unthreaded program and `threadexitsall(nil)` to terminate a threaded program. A fatal library/system failure is commonly reported with `sysfatal("context: %r")`.
- **[V9F]** `sysfatal` prints a formatted message and terminates; in a threaded program the thread documentation states that it is safe and leads to `threadexitsall` behavior.
- **[PROPOSE]** Returning from a P9 Academy module is for recoverable errors; reserve `sysfatal` for unrecoverable startup, graphics, or internal invariant failures. Content and save-file errors must be displayed in the interface and must not silently become success.

### 3.3 Types, headers, and formatting

- **[V9F]** `<u.h>` is architecture-dependent and precedes `<libc.h>`. Native code uses types such as `uchar`, `ushort`, `uint`, `ulong`, `vlong`, `uvlong`, `uintptr`, and `Rune` as declared by the target headers. Do not substitute Linux fixed-width typedef guesses.
- **[V9F]** `nil` is the native null-pointer convention in system source. `nelem` is provided by native headers. Exact definitions belong to the installed headers.
- **[V9F]** Native formatted output is `print`, `fprint`, `snprint`, `seprint`, and allocated `smprint`, declared through `<libc.h>`. It is not ISO `printf` with renamed headers.
- **[V9F]** The `%r` conversion takes no argument and prints/consumes the current error string as specified by `print(2)` and `errstr(2)`. `%C` handles a rune; `%S` handles a rune string. `snprint` NUL-terminates and avoids splitting a UTF character when truncating. `smprint` returns allocated memory that the caller must free.
- **[V9F]** Compiler format checking is supported (`-F` and `#pragma varargck` machinery in native headers). **[PROPOSE]** Retain the warning/format flags supplied by `/$objtype/mkfile`; add or remove flags only after reading the target definitions and `2c(1)`.

### 3.4 Style

**[VP9] and repeated in 9front contribution guidance:** follow `style(6)` and nearby system source. Important conventions include tabs rather than spaces for indentation, no space after `if`/`for`/`while`, no braces around a single-line controlled statement, lowercase function and variable names without underscores, capitalized structure tags with matching typedefs, capitalized constants, and no initialization of automatic variables in their declarations. Integer-returning functions conventionally return `-1` on error and set `errstr`.

**[PROPOSE]** P9 Academy adds only project-local clarity rules: one module owns each allocation, public functions have header prototypes, every parser reports path and line number, and comments explain ownership/protocol decisions rather than narrating obvious syntax.

## 4. Compiler, linker, and `mk`

### 4.1 Toolchain facts

- **[V9F]** Each architecture has a compiler, assembler, and loader sharing a letter prefix. Examples relevant to development are `6c`/`6l` for amd64 and `8c`/`8l` for 386. Object files use the corresponding suffix (`.6`, `.8`); traditional default linked output is `6.out`, `8.out`, etc.
- **[V9F]** `$objtype` names the target architecture. `/\$objtype/mkfile` configures `CC`, `LD`, `AS`, `O`, `YACC`, and `MK` appropriately. `/\$objtype/include`, `/\$objtype/lib`, and `/\$objtype/bin` hold architecture-specific material.
- **[V9F]** Compilation and loading are separate operations. A native manual example is conceptually `6c file.c` followed by `6l -o program file.6`; this is toolchain documentation, not a P9 Academy build script.
- **[V9F]** The compiler searches quoted/local includes, `-I` directories, `/sys/include`, and `/\$objtype/include` according to `2c(1)` rules.
- **[V9F]** Headers can carry `#pragma lib`, which records libraries for the loader and usually avoids a Unix-style sequence of manual `-l` options.
- **[V9F]** `mk` rules contain `rc` recipes, not POSIX shell recipes. `$NPROC` controls concurrent updates. `/sys/src/cmd/mkone` and `/sys/src/cmd/mkmany` are standard build include files visible in the 9front source tree.

### 4.2 Build decision

**[PROPOSE]** Use a root `mkfile` beginning with the architecture include and small explicit project rules. Use `/sys/src/cmd/mkone` for the single main program if its assumptions match the final layout; otherwise keep the same variables and explicit rules rather than forcing an unsuitable template. Tests may use `mkmany`. There is no generated `configure`, CMake, GNU Make, external package manager, or host-side code generator requirement.

**[OPEN]** DeepSeek must inspect the installed `mkone` before selecting it, particularly target naming, `BIN`, `OFILES`, `HFILES`, `install`, `clean`, `man`, and `UPDATE` behavior. Document the choice in `doc/build.md`.

## 5. Memory, strings, and UTF

### 5.1 Verified allocator behavior

From 9front `malloc(2)`:

- `malloc(ulong size)`, `mallocz(ulong size, int clr)`, `realloc(void *ptr, ulong size)`, `calloc(ulong nelem, ulong elsize)`, and `free(void *ptr)` are native allocator entry points.
- `malloc(0)` returns a valid pointer rather than null.
- `mallocz` zeroes when `clr` is nonzero.
- `realloc(nil, size)` behaves as allocation; `realloc(ptr, 0)` frees and returns null.
- Allocation failure returns null and `errstr` is likely set; callers must check rather than assuming an aborting allocator.
- `free(nil)` is a no-op.
- `poolcheck(mainmem)` and `mainmem->flags |= POOL_NOREUSE` are documented diagnostic techniques after including `pool.h`; `leak(1)` and `acid` support investigation.

**[PROPOSE]** Parsing and layout routines must check arithmetic before converting content lengths to allocation sizes. Ownership is explicit: catalog owns course/lesson summaries; lesson cache owns parsed lesson blocks; search owns its token/posting arrays; a view never frees model memory.

### 5.2 Strings and runes

- **[V9F]** Native byte-string routines and rune routines are declared by native headers; use bounded construction (`snprint`, `seprint`) and explicit destination capacities.
- **[VP9]** `chartorune`, `runetochar`, `utflen`, `utfrune`, `utfrrune`, and `utfutf` are the appropriate conceptual tools for UTF-aware processing. Invalid UTF decoding conventionally yields `Runeerror` and advances one byte.
- **[PROPOSE]** Curriculum and content files are UTF-8 with newline termination. Search in early milestones performs ASCII case folding plus UTF-preserving substring matching; full Unicode case folding is explicitly out of scope unless a verified native facility is selected later.

## 6. File descriptors, files, and buffered I/O

### 6.1 Descriptor and file calls

**[V9F] `open(2)`:**

- `open(char *file, int omode)`, `create(char *file, int omode, ulong perm)`, and `close(int fd)` use integer descriptors.
- Access modes include `OREAD`, `OWRITE`, `ORDWR`, and `OEXEC`; flags include `OTRUNC`, `OCEXEC`, and `ORCLOSE`.
- `create` creates or truncates. `OEXCL` requests exclusive creation. Directory creation uses `DMDIR` in the permission/mode argument.
- Failure returns `-1` and sets `errstr`. A valid descriptor can be zero, so tests are `fd < 0`, never `fd == 0` or truthiness.

**[VP9] `read(2)`, stable native semantics to recheck locally:**

- `read` and `write` may transfer fewer bytes than requested. A read of zero conventionally means EOF; negative means error.
- `readn` repeats until the requested count or a nonpositive read.
- `pread`/`pwrite` take a `vlong` offset and avoid shared-descriptor seek interference.
- A short `write` is an error for P9 Academy persistence, not silent success.

**[V9F] `stat(2)` and `dirread(2)`:**

- `dirstat`, `dirfstat`, and related `Dir` routines use allocated `Dir` structures; freeing the structure also frees associated strings.
- `dirread` and `dirreadall` decode directory entries into allocated arrays. They return an entry count, zero at EOF, and negative on error, with `*buf` set to nil on EOF/error.
- Directory data is not read as a private binary struct layout. Use the `Dir` routines.

### 6.2 Buffered I/O

**[V9F] `bio(2)`:** include `<bio.h>` after `<u.h>` and `<libc.h>`. `Bopen`, `Binit`, `Binits`, `Brdline`, `Brdstr`, `Bgetrune`, `Bprint`, `Bwrite`, `Bflush`, and `Bterm` are available.

- `Brdline` returns internal storage, includes the delimiter, and is not necessarily NUL-terminated; `Blinelen` gives its length. Its buffer is overwritten by later operations on the same `Biobuf`.
- `Brdstr` allocates a NUL-terminated arbitrarily long line and can remove the delimiter. The caller owns the result.
- `Bterm` flushes; for buffers allocated by `Bopen`, `Bfdopen`, or `Bstropen`, current 9front documentation says it frees the buffer and closes the file. Do not generalize older ownership examples without checking the installed page.

**[PROPOSE]** Content parsers use `Brdstr` for simple ownership and path/line diagnostics, with hard limits checked after allocation. Later profiling may replace it with `Brdline`, but correctness comes first.

## 7. Error handling

**[V9F] `errstr(2)`:** native 9front declares `errstr(char *err, uint nerr)`, `rerrstr(char *err, uint nerr)`, and `werrstr(char *fmt, ...)`. The per-process error buffer is `ERRMAX` bytes. `errstr` exchanges the buffer; `rerrstr` reads without clearing; `werrstr` formats a new error.

**[PROPOSE]** Module contracts:

1. A function returning an error leaves a useful `errstr`, adding path/record context with `werrstr` without destroying the underlying cause where practical.
2. UI boundaries copy the error immediately with `rerrstr` before making other calls.
3. Expected learner mistakes (wrong answer, failed compile) are results, not fatal process errors.
4. Broken content is a visible content error identifying the file and line; never an empty lesson presented as valid.
5. State write failure leaves the previous valid snapshot available and produces a persistent status message.

## 8. Processes, execution, and namespaces

- **[V9F] `fork(2)`:** `rfork` controls sharing/copying of namespace, descriptor table, environment, note group, rendezvous group, and memory. Relevant flags include `RFPROC`, `RFNOWAIT`, `RFNAMEG`, `RFCNAMEG`, `RFNOMNT`, `RFENVG`, `RFCENVG`, `RFNOTEG`, `RFFDG`, `RFCFDG`, `RFREND`, and `RFMEM`. `fork()` is documented as `rfork(RFFDG|RFREND|RFPROC)`.
- **[V9F] `bind(2)`:** `bind(char *name, char *old, int flag)` and `mount(int fd, int afd, char *old, int flag, char *aname)` modify the current namespace group. Flags include `MREPL`, `MBEFORE`, `MAFTER`, `MCREATE`, and mount-only `MCACHE`; `unmount` reverses bindings. Bind/mount return zero on success and `-1` on failure.
- **[V9F] `namespace(4)`:** `/bin` is conventionally a union containing architecture and `rc` binaries. `$home`, `$user`, `$objtype`, and `$cputype` are standard environment concepts.
- **[VP9] `thread(2)`:** `libthread` procs and cooperatively scheduled threads share an address space; channels carry fixed-size messages. A blocking system call blocks the whole proc, so later exercise I/O belongs in a separate proc. `alt` waits on channel operations.
- **[V9F] `proc(3)`:** `/proc` exposes per-process files including `ctl`, `fd`, `ns`, `status`, `wait`, and note-related files.

**[PROPOSE]** Exercise execution is not a security sandbox. Learner-written native code runs with the user's authority unless separately constrained. The UI must say this plainly. Milestone 5 may copy an isolated namespace and working directory for repeatability, but must not advertise that as a security boundary.

**[OPEN]** Design and test child-group cancellation against the installed `notify(2)`, `postnote(2)`, and `proc(3)` pages. Do not guess a `kill` signature or process-group numeric convention. A supervisor proc, bounded output, explicit timeout, and reliable status report are required before exercise execution is called complete.

## 9. `libdraw`, windowing, and text

### 9.1 Initialization and lifetime

**[V9F] `graphics(2)`:**

- `initdraw(void (*errfun)(Display*, char*), char *font, char *label)` connects to the display, returning `-1` on failure and setting `errstr`.
- It establishes global `display`, `screen` (an `Image *`), `_screen`, and default `font`. Under `rio`, `screen` represents the client window; the naming is historically confusing.
- A nil error function selects `drawerror`; a nil font selects `$font` or the system default. A nonnil label identifies the window.
- `newwindow(char *str)` may be called before initialization to request a new `rio` window; otherwise the program normally occupies its current graphical window.
- `getwindow(Display *d, int ref)` reattaches after resize. `Refnone` is the normal choice under `rio` because `rio` supplies backing store.
- `closedisplay(Display *d)` disconnects and frees display-associated data.
- `flushimage(Display *d, int vis)` flushes buffered graphics commands. Event/input paths often flush automatically, but an explicit final frame flush is acceptable where needed.

### 9.2 Drawing and images

**[V9F] `draw(2)`:**

- `draw(Image *dst, Rectangle r, Image *src, Image *mask, Point p)` composites images. A nil mask means no separate mask. Source replication (`repl`) enables solid-color/tiled images to cover a destination efficiently.
- `string(Image *dst, Point p, Image *src, Point sp, Font *f, char *s)` draws UTF text and returns the next point. `stringbg` variants can paint background; rune and counted variants exist.
- `line`, `border`, polygons, ellipses, and other primitives are available. There are no anti-aliased geometric primitives according to the page.
- `ZP` is the zero point. `Rect`, `Pt`, `Dx`, `Dy`, `addpt`, `subpt`, `rectaddpt`, `ptinrect`, and rectangle intersection helpers are documented in `addpt(2)` and used throughout native source.
- **[V9F/GUIDE]** `allocimage` takes display, rectangle, channel format, replication flag, and fill color; `freeimage` releases an image. One-pixel replicated images are appropriate for interface palette entries. Color numeric literals in 9front examples use `0xRRGGBBAA`; the exact channel constants (`RGB24`, `RGBA32`, etc.) come from `draw.h`/`allocimage(2)`.

### 9.3 Fonts and measurement

- **[V9F]** `openfont(Display *d, char *name)` loads a font description; `freefont` releases a font opened by the application. Do not free the global default font as though it were an independently opened font.
- **[V9F]** `stringsize(Font*, char*)` returns a `Point`; `stringwidth` returns width; rune/count variants exist. Font `height` is interline spacing and `ascent` is baseline distance.
- **[V9F]** Font files conventionally live under `/lib/font/bit`; external font description syntax is in `font(6)`.
- **[PROPOSE]** All layout metrics derive from actual `Font` metrics and `screen->r`; no assumed pixel height or character width. Milestone 1 uses the global default font for every role. Optional proportional/fixed/title fonts are loaded later with fallback, never as a startup dependency on one guessed filename.

## 10. Input models

### 10.1 Simple unthreaded model — taught, not used by the application core

**[V9F lineage; verify installed `event(2)`]:** `<event.h>` supplies `einit(Emouse|Ekeyboard)`, `event(Event*)`, `eread`, `estart`, `etimer`, `emouse`, `ekbd`, and `emenuhit`. The application supplies `eresized(int new)`; when `new` is nonzero it calls `getwindow`, then redraws. Mouse buttons 1, 2, and 4 correspond to left, middle, and right. This is appropriate for small single-source programs and is included in the curriculum.

### 10.2 Threaded model — selected for P9 Academy

**[V9F/GUIDE] `mouse(2)`, `keyboard(2)`, `thread(2)`:**

- Initialize graphics first, then `initmouse(nil, screen)` and `initkeyboard(nil)`.
- `Mousectl` exposes a mouse channel `c` and resize channel `resizec`; `Keyboardctl` exposes a keyboard rune channel `c`.
- The main `threadmain` loop uses an `Alt` array with `CHANRCV` entries and a `CHANEND` terminator to wait for mouse, resize, and keyboard events.
- Resize receipt is followed by `getwindow(display, Refnone)`, full layout invalidation, and a complete redraw.
- Later worker procs report through channels, extending the same event loop rather than replacing it.

**[PROPOSE]** This model is selected from Milestone 1 so exercise execution and asynchronous content work do not force a later UI rewrite. Milestone 1 still has no background parser or compiler worker.

**[OPEN]** Read installed `mouse(2)`/`mouse.h` for scroll-wheel button bits and cooked/raw mouse modes before implementing scrolling. Use named constants if supplied. Do not infer wheel behavior from a third-party SDL port. All scrolling actions must also have keyboard and on-screen controls.

## 11. Native graphical conventions

- **[V9F] `rio(1)`/`rio(4)`:** opening the window's mouse device transfers mouse responsibility to the application; keyboard input is delivered as runes in the selected input model. A resize notification arrives through the mouse/resize path and requires `getwindow`.
- **[V9F]** `rio` owns window placement, stacking, deletion, and its external menus. P9 Academy must not draw a fake title bar or implement an inner window manager.
- **[GUIDE]** Delete is the conventional quit/interrupt key in graphical examples; threaded examples terminate with `threadexitsall(nil)`. Provide a visible Quit action as well.
- **[PROPOSE]** Launch normally from a `rio` terminal; document `window p9academy` as an optional way to give it a fresh window after verifying `window(1)` syntax on the target. Never require a particular screen resolution or resize another application window.

## 12. Verified API shortlist for Milestone 1

This is a checklist, not code to copy blindly:

| Concern | Required native references | Design use |
|---|---|---|
| Entry/arguments | `arg(2)`, `exits(2)`, `thread(2)` | `threadmain`, `ARGBEGIN`/`ARGEND`, clean status |
| Files | `open(2)`, `read(2)`, `bio(2)`, `stat(2)` | catalog and lesson loading |
| Diagnostics | `errstr(2)`, `perror(2)`, `print(2)` | `%r`, path/line errors |
| Memory | `malloc(2)`, `rune(2)` | owned content models, UTF text |
| Drawing | `graphics(2)`, `draw(2)`, `addpt(2)`, `stringsize(2)` | immediate full-frame rendering |
| Input | `thread(2)`, `mouse(2)`, `keyboard(2)` | channel-driven controller |
| Build | `2c(1)`, `2l(1)`, `mk(1)`, installed `mkone` | native `$objtype` build |
| Style/debug | `style(6)`, `acid(1)`, `leak(1)`, `malloc(2)` | readable implementation and leak checks |

## 13. Primary references

### 9front manual and source

1. `2c(1)` — C compilers: https://man.9front.org/1/2c
2. `mk(1)` — native build rules and `rc` recipes: https://man.9front.org/1/mk
3. `graphics(2)` — display, font, initialization, resize: https://man.9front.org/2/graphics
4. `draw(2)` — images, compositing, text, shapes: https://man.9front.org/2/draw
5. `window(2)` — refresh models and `rio` backing store: https://man.9front.org/2/window
6. `open(2)` — native open/create/close: https://man.9front.org/2/open
7. `malloc(2)` — allocator behavior and diagnostics: https://man.9front.org/2/malloc
8. `fork(2)` — `rfork` resource semantics: https://man.9front.org/2/fork
9. `bind(2)` — bind/mount/unmount: https://man.9front.org/2/bind
10. `rio(1)` — window system behavior: https://man.9front.org/1/rio
11. `rio(4)` — window files and resize protocol: https://man.9front.org/4/rio
12. `namespace(4)` — conventional namespace: https://man.9front.org/4/namespace
13. `proc(3)` — process files: https://man.9front.org/3/proc
14. `mouse(3)` — mouse records and multiplexing: https://man.9front.org/3/mouse
15. `font(6)` — external font descriptions: https://man.9front.org/6/font
16. 9front source browser (current tree): https://git.9front.org/plan9front/plan9front/HEAD/f.html
17. 9front source directory listing showing compilers, `mkone`, `mkmany`, and native commands: https://git.9front.org/plan9front/plan9front/2ca3934809cc51fed6a386eb13f67f08fd89fdf2/sys/src/cmd/f.html
18. 9front native source example using `Brdline` and `tokenize`: https://git.9front.org/plan9front/plan9front/7010ad85c5a5648ea86d4f17a6b1547c10823938/sys/src/cmd/upas/ml/common.c/f.html

### 9front-maintained practical guidance

19. Native GUI tutorial with `libdraw`, `libthread`, mouse/keyboard channels, resize, and Delete handling: https://wiki.9front.org/programming-gui
20. Programming pointers and compiler naming: https://wiki.9front.org/programming
21. `libdraw` examples and replicated-image techniques; benchmark claims here are not adopted as requirements: https://wiki.9front.org/libdraw-tips

### Bell Labs Plan 9 documentation

22. *How to Use the Plan 9 C Compiler*: https://9p.io/sys/doc/comp.html
23. *Plan 9 from Bell Labs*, including prototypes and preprocessor rationale: https://9p.io/sys/doc/9.html
24. *C Programming in Plan 9 from Bell Labs*: https://doc.cat-v.org/plan_9/programming/c_programming_in_plan_9
25. *Changes to the Programming Environment in the Fourth Release* (`Dir` ownership and directory reads): https://plan9.io/sys/doc/prog4.html
26. `bio(2)`: https://9p.io/magic/man2html/2/bio
27. `read(2)`: https://9p.io/magic/man2html/2/read
28. `thread(2)`: https://man.cat-v.org/plan_9/2/thread
29. Contribution/style guidance: https://9p.io/wiki/plan9/how_to_contribute/index.html
30. Manual volume 2 document index: https://doc.cat-v.org/plan_9/4th_edition/papers/

Some web mirrors expose newer 9front text under a different host. Where a mirror was needed for search extraction, the cited interface was cross-checked against the corresponding 9front/Bell Labs page name. DeepSeek must use local manual pages as final validation.

## 14. Unresolved technical questions and required experiments

| Priority | Question | Required resolution before reliance |
|---|---|---|
| P0 | Exact installed compiler warnings/flags and `mkone` defaults | Read `/$objtype/mkfile`, `/sys/src/cmd/mkone`, `2c(1)`; compile a trivial probe with the chosen mk rules |
| P0 | Current `Rune` representation and UTF APIs | Read target `u.h`, `libc.h`, `rune(2)`; never serialize a `Rune` array directly |
| P0 | Current mouse/keyboard channel structures and close behavior | Read `mouse.h`, `keyboard.h`, `mouse(2)`, `keyboard(2)`; test startup/resize/quit under `rio` |
| P0 | Wheel event masks and repeat behavior | Read installed docs/header and test three-button/wheel hardware; retain keyboard scrolling regardless |
| P0 | Minimum practical layout under default and large `$font` values | Run manual size/font matrix; all dimensions derive from metrics |
| P1 | Whether an optional fixed font exists on every target | Enumerate available font files, allow configured path, always fall back to global `font` |
| P1 | Correct `Bterm`/descriptor ownership for each chosen `bio` opening mode | Follow installed `bio(2)` exactly and add descriptor-leak tests |
| P1 | Behavior of `create`/`dirwstat` and permissions in `$home/lib` | Test first run, read-only home, existing directories, interrupted writes |
| P1 | Child execution, timeout, and cancellation | Prototype only in M5 using installed `exec`, `wait`, `notify`, `postnote`, and `proc` docs; test grandchildren and blocked learners |
| P1 | Nonblocking exercise output without stalling the render proc | Use separate proc/channel architecture; test output flood and early EOF |
| P2 | Snarf/plumb integration details | Read `plumb(2)`, `plumb(1)`, and `rio(4)`; no “copied” or “opened” success message until the actual operation succeeds |
| P2 | Portability to non-amd64 9front targets | Build and run on each claimed architecture; otherwise document amd64 as the only tested target |
| P2 | Performance of full lesson reflow during resize | Measure before introducing caches; layout cache is optional, not an M1 requirement |
| P2 | Maximum content sizes and memory ceiling on small systems | Enforce explicit limits, test malformed giant input, record actual memory use |

## 15. Research conclusions adopted by the design

1. **[PROPOSE]** Native `libthread` + `libdraw` channel input is the stable application core; `event(2)` is curriculum material.
2. **[PROPOSE]** Plain UTF-8 content and `bio` parsing are sufficient; no SQL, JSON library, browser, markup engine, or network service.
3. **[PROPOSE]** One render proc owns all `libdraw` calls. Worker procs communicate results through channels in later milestones.
4. **[PROPOSE]** All lesson/progress/search behavior is offline and inspectable as text files.
5. **[PROPOSE]** Build with `$objtype` and `mk`; no architecture-specific flags hard-coded in source.
6. **[PROPOSE]** Milestone 1 is deliberately limited to launch, navigation, offline browsing/reading, resize, errors, and clean exit. Compilation of learner code is not simulated and is deferred until the real runner exists.
