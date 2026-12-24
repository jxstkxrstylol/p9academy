# P9 Academy - Learning Notes

Working notes for the P9 Academy desktop app in this directory: what the
modules do, which contracts they share, how content and progress are stored,
how it was built and tested on this Linux host, and what could not be
verified here.

## Goal and shape

P9 Academy is a native Plan 9 C / libdraw desktop learning app with two
front ends:

- **9front build** (`mkfile` + `gfx_p9.c`): libdraw drawing, mouse/keyboard
  devices, `$home/lib/p9academy/p9academy.state`.
- **Native Linux X11 build** (`Makefile` + `gfx_x11.c`): plain `gcc` +
  `libX11` (plus `libXft` when available), no plan9port, no toolkit.

It presents a modern desktop academy: persistent 220 px left sidebar, metric
dashboard, course browser, 39 authored lessons across 12 curriculum stages
(78 exercises, 11 project exercises), editable Code Playground with local
compile/run, interactive Visual Lab (namespace bind tree + 9P message flow),
exercise tracker, progress view, and settings. Every view is drawn through an
offscreen backbuffer with rounded-rectangle cards/buttons/bars and short
event-driven animations (about 60 FPS only while animating, blocking at idle).

Everything above `gfx.h` is shared, portable Plan 9-style C: `main.c`,
`lesson.c`, `progress.c`, `port.c`, `playground.c`, `ui.c`, plus `port.h`,
`gfx.h`, `dat.h`, `fns.h`. Shared files use only `/* */` comments, `nil`,
`print/snprint/sysfatal`, declarations at the start of blocks, and no
variadic macros; `size_t` appears only in the Linux-only branch of `port.c`.
The only `#ifdef PLAN9` branches are thin libc/libbio/process/print shims in
`port.c`, `lesson.c`, `progress.c`, `main.c`, `ui.c`, `playground.c`, and
`gfx_p9.c`.

`index.html` was moved to `docs/mockup.html`; the application itself is pure
C.

## Platform boundary (`gfx.h`, `port.h`)

`gfx.h` is a small pixel/event contract; nothing above it names X11 or libdraw.

- Colors are `0xRRGGBBAA` dark-slate palette constants (`ColPaper`, `ColNav`,
  `ColPanel`, `ColRaised`, `ColAccent`, `ColBlue`, `ColAmber`, `ColError`, ...).
- Typography has five roles: `GfxFontBody`, `GfxFontBold`, `GfxFontHeading`,
  `GfxFontSmall`, `GfxFontMono`. Every backend supplies per-role height,
  ascent, width, and drawing (`gfx_text_role`, `gfx_textn_role`,
  `gfx_text_width_role`, `gfx_font_height_role`, ...). The legacy unqualified
  text calls delegate to the body role.
- Coordinates are window-local pixels; `(0,0)` is the drawable top-left.
  `gfx_p9.c` adds `screen->r.min` for libdraw and subtracts it from mouse
  coordinates on the way back.
- Drawing: `gfx_clear`, `gfx_fill`, `gfx_frame`, `gfx_line`, role-aware
  text, strict clip via `gfx_set_clip`/`gfx_reset_clip`, then `gfx_present`.
  Rounded rectangles are available via `gfx_fill_round_rect` /
  `gfx_stroke_round_rect` (radius `r`; falls back to plain rects when
  `r <= 0` or the box is smaller than `2*r`). UI uses `r=8` cards/code
  boxes, `r=6` buttons/sidebar pills, `r=4` progress bars.
- Animations: offscreen backbuffer (`Pixmap` on X11, recreated `Image *` on
  libdraw resize) blitted once per frame via `draw` + `flushimage`; a ~16 ms
  non-blocking tick runs only while animating and `gfx_wait_event` blocks at
  idle. RGB fades (~120 ms) on sidebar/buttons/cards, ease-out progress fills
  on Dashboard/Progress entry and lesson/exercise completion, plus Visual Lab
  packet pulse and Namespace bind pulse. Idle CPU stays under ~1%.
- Events: `GfxEvent` with `GfxEvMouseDown`, `GfxEvMouseUp`, `GfxEvMouseMove`,
  `GfxEvKey`, `GfxEvResize`, `GfxEvQuit`, `GfxEvWheel`, `GfxEvExpose`.
  Keys are abstract (`GKeyUp`, `GKeyDown`, `GKeyLeft`, `GKeyRight`,
  `GKeyHome`, `GKeyEnd`, `GKeyPageUp`, `GKeyPageDown`, `GKeyDelete`,
  `GKeyEscape`, `GKeyEnter`, `GKeyBackspace`, `GKeyTab`); printable ASCII
  arrives as its ASCII value. `ev->mods` carries `GfxModShift`,
  `GfxModCtrl`, `GfxModAlt`. Wheel delta is negative up, positive down.
- The shared UI expands every tab to 4 spaces before measuring or drawing
  (`expand_tabs_line` in `ui.c`), so code and playground buffers never depend
  on backend tab-stop widening.

`port.h` supplies error strings, diagnostics, the line reader `PFile`, whole-file
read/write, filesystem helpers, safe path joining, UTF-8 validation, local-day
helpers, and a child-command runner.

- On 9front: `<u.h>`, `<libc.h>`, `<bio.h>`; `PFile` wraps `Biobuf` with
  `Bopen`/`Brdstr`/`Bterm`. `p9today()` uses `time(nil)` in UTC;
  `p9run_command` uses `rfork`/`exec`/`wait`/`dup`/`chdir` and maps any
  nonempty child status to 1.
- On Linux: stdio/POSIX equivalents, `snprint` mapped to `snprintf`, and a
  local `smprint`. `p9run_command` uses `fork`/`execvp`/`waitpid` with
  stdout/stderr redirected to an output file; exit code 127 means exec failed.
- `p9remove`/`p9rmdir` tolerate missing paths. `p9mkdir_for_file` creates
  parent directories with mode 0775 (subject to umask).
- Relative content paths may not be absolute or contain `.`/`..` components;
  `p9path_join` refuses those. Code block `file:` fields are relative to the
  content root, so examples live at `lessons/examples/...`.

## Backends

### Linux: `gfx_x11.c`

- Opens a top-level X11 window. When built with `-DUSE_XFT` (auto-detected by
  `Makefile` through `pkg-config --exists xft`), it loads anti-aliased Xft
  faces for each role from fallback lists (DejaVu Sans, Liberation Sans, Noto
  Sans, `sans-serif`; DejaVu Sans Mono / Liberation Mono / `monospace` for
  code), with pixel sizes 14 body/bold, 23 heading, 11 small, 13 mono.
- If `USE_XFT` is not defined, or Xft/font loading fails at startup, the
  backend falls back cleanly to X11 core fonts (`fixed`/`9x15bold` for
  proportional roles, `fixed` for mono) and core `XDrawString` text drawing.
  It was syntax-checked warning-free both with and without `-DUSE_XFT`.
- A 64-entry color cache maps palette values to `XftColor`/`XAllocColor` over
  `DefaultColormap`. Xft text is UTF-8-aware; drawing copies tabs to spaces
  before measuring, and a shared helper measures/draws truncated text.
- Drawing targets an offscreen `Pixmap` backbuffer (recreated on resize and on
  `Expose`), blitted to the window once per frame with `XCopyArea`. Rounded
  rectangles use `XFillArc`/`XDrawArc` plus rectangles/lines.
- Animations run from a `select()` on `ConnectionNumber(dpy)` using
  `CLOCK_MONOTONIC` with `EINTR` handling; the timeout is armed (~16 ms) only
  while an animation is active and the wait blocks with no timeout at idle.
- Mouse buttons 1/2/3 map to button numbers 1/2/3 and bit mask 1/2/4; wheel
  buttons 4/5 become `GfxEvWheel`. Modifier state comes from X key state.
- `DestroyNotify` clears the stored window handle so `gfx_shutdown` never
  double-destroys a window closed by the user.
- `gfx_init` fails with `p9academy: graphics: cannot open X display (is DISPLAY
  set?)` and exit code 1 when no display is reachable.
- `gfx_wait_event` blocks in `XNextEvent`; expose events are reported and the
  UI redraws.

### 9front: `gfx_p9.c`

- Uses `initdraw`, `getwindow` remap on resize, `initmouse`, `initkeyboard`,
  and `alt` over the mouse/resize/keyboard channels. Drawing targets an
  offscreen `Image *back` (recreated from `screen->r` on resize); each frame is
  blitted with `draw(screen, screen->r, back, nil, back->r.min)` then
  `flushimage(display, 1)`. `gfx_fill_round_rect` composites two crossing
  rectangles and four `fillellipse` corner circles; `gfx_stroke_round_rect`
  clips `ellipse` outlines per corner quadrant with `replclipr`.
- A timer proccreated in `gfx_init` sends ~16 ms `alt` ticks only while the UI
  is animating; at idle `alt` blocks on mouse/resize/keyboard with no timer
  arm. Solid-color images are cached in a 64-entry table that is recycled as
  the whole cache when full (animated blends are unbounded).
- All five typography roles map onto the single font installed by `initdraw`;
  metrics and wrapping therefore match the native font while using the same
  layout code as Linux.
- Mouse buttons on 9front are bits 1/2/4 (left/middle/right); wheel up/down are
  `1<<3` and `1<<4` (`ScrollUpBit`, `ScrollDownBit`).
- Keyboard maps runes to the abstract `GKey*` codes, including `Khome`, `Kup`,
  `Kpgup`, `Kleft`, `Kright`, `Kpgdown`, `Kend`, `Kbs`, `Kdel`, `Kesc`,
  newline/tab, and ASCII; `Kshift`/`Kctl`/`Kalt` toggle `GfxMod*` bits tracked
  in `kbdmods` and attached to key/mouse events. `Kscrolloneup`/`down` produce
  wheel events.
- Start/teardown are thread-aware (`threadexitsall` on quit); mouse/keyboard
  controls are torn down in `gfx_shutdown`.

## Shared modules

### `main.c`

- Parses `-c root`, `-s statefile`, and `-h`/`-?`/usage. Unknown or malformed
  options print a single-line error and exit 2.
- Content root resolution: `-c` if given; otherwise `/sys/lib/p9academy` when
  `/sys/lib/p9academy/lessons/index` exists; otherwise `.` when
  `./lessons/index` exists; otherwise `/sys/lib/p9academy` (which then fails
  loading with exit 1 and a clear catalog error).
- State path resolution: `-s` if given; otherwise
  `$home/lib/p9academy/p9academy.state`, falling back to `$HOME` when `home`
  is absent (Linux), then `.`.
- Loads the catalog, loads saved progress, calls `ui_init_state`, then
  `gfx_init` with the default 1100x720 window. A missing state file is normal
  empty progress; a malformed state file produces a `StatusWarn` banner (also
  echoed on stderr), starts from empty progress, and is rewritten with valid
  empty state on quit or next save.
- Save failures mark `progress_unsaved`; if the final save at exit still fails,
  the app exits 1 and prints `could not save progress to ...`. Normal quit
  paths (`q`, `Delete`, Quit nav, window close) exit 0.
- The app always starts on the Dashboard. Its hero "Continue learning" card
  resolves the saved last-opened lesson (falling back to the first valid
  lesson) and its blue `Open lesson ->` button opens that target.

### `lesson.c`

- Strict, line-oriented parser for lesson files and the catalog index. Errors
  carry the 1-based offending line whenever the file was readable.
- Lesson grammar: first line `P9ACADEMY LESSON 1`, then required headers before
  the first block: `id:`, `title:`, `course:`, `course_title:`, `difficulty:`,
  `effort:`, `prereq:`, `summary:`. Duplicate or unknown headers are errors.
- Body blocks: `@section TITLE`, `@note`, `@warning`, `@code`, `@exercise`,
  `@objectives`, `@outcomes`, `@references`, each closed by `@end`.
  Required blocks (`@objectives`, `@outcomes`, `@exercise`, `@references`) are
  enforced as a bitmask; repeating blocks is accepted and every block renders
  in order. `@code` takes `title:`, `file:`, `lang:` (optional `desc:`);
  `@exercise` takes `type:` (check/edit/predict/trace/build/project),
  `title:`, `text:`.
- `lesson_load` validates `id` against the catalog's expected id, rejects text
  outside blocks, unknown directives, missing blocks, and unterminated blocks.
- `lesson_load_examples` loads each code block's `file:` relative to the
  content root, rejecting absolute/`..` paths, NUL bytes, invalid UTF-8, and
  files over `P9_MAX_SOURCE_BYTES` (2 MiB). Failures are per-block: they set
  `srcerr`/`srcerrmsg` on that block and render inside the code card without
  rejecting the lesson. All 21 example fixtures load cleanly.
- Catalog grammar: first line `P9ACADEMY INDEX 1`, then `@course` blocks with
  `id:`, `title:`, `summary:`, `meta:`, repeated `lesson: <path> <lesson-id>`
  lines, and `@end`. Limits: 16 courses, 64 lessons, 256 blocks per lesson,
  32 list items per block, 128 done ids, 128 solved ids, 180 activity days,
  32 history depth, 256 hit targets, 96 extracted exercises, 512 KiB lesson
  file, 64 KiB state file. A missing or invalid lesson file is still
  represented as an invalid `LessonMeta` so the UI can list it and offer
  Reload rather than crashing.

### `progress.c`

- State file is newline-terminated UTF-8 text:

```
P9ACADEMY STATE 1
last c01.l02
done c01.l01
done c01.l04
solved c01.l01.ex01
day 20810
```

- First line must be exactly `P9ACADEMY STATE 1`. Optional `last <id>`, zero or
  more `done <id>`, `solved <exercise-id>`, and `day <utc-day-number>` lines.
  IDs are lowercase `a-z0-9.`, at most 31 chars, not starting/ending with `.`;
  duplicates, non-increasing days, non-positive days, and malformed lines are
  rejected with a line number. Older files containing only `last`/`done`
  remain valid.
- Unknown-but-valid IDs are retained on save so temporarily removed content
  does not erase history. Lesson completion uses `progress_toggle`,
  `progress_is_done`, `progress_course_done`, `progress_total_done`;
  exercises use `progress_toggle_solved`, `progress_is_solved`,
  `progress_total_solved`; study activity uses sorted unique `days[]` with
  `progress_touch_day`, `progress_active_days`, and `progress_streak(today)`
  (consecutive run ending today or yesterday).
- Activity days are touched when a lesson is marked complete, an exercise is
  marked solved, or the Playground is run.
- `progress_save` is checked and reports write errors; it writes through
  `p9mkdir_for_file` + `p9writefile`.

### `playground.c`

- `playground_init` fills the editable buffer with platform-appropriate
  starter code (Linux: `#include <stdio.h>` and `printf`; 9front:
  `#include <u.h>`/`#include <libc.h>` and `print`/`exits`).
- `playground_run` writes the buffer to a per-process directory under `/tmp`,
  compiles and runs it locally, captures compiler diagnostics and program
  output (stdout+stderr) into `pg->compiler_out` / `pg->out`, records the exit
  code, and cleans up temporary files.
- Linux uses `gcc` (`playground_toolchain_name()` returns `gcc`); 9front uses
  `/bin/6c` then `/bin/6l` and returns `6c + 6l`. Errors and output
  truncation are reported in the buffer/err fields without crashing the app.

### `ui.c`

- All layout, hit-testing, scrolling, editing, and actions. Routes are
  `RouteDashboard`, `RouteCourses`, `RouteLesson`, `RoutePlayground`,
  `RouteVisualLab`, `RouteExercises`, `RouteProgress`, `RouteSettings`,
  backed by a history stack of route snapshots (`P9_MAX_HISTORY`).
- Sidebar: when `!tiny && W >= 820 && H >= 560 && W - 220 >= 560`, a
  persistent 220 px left column shows the `P9 Academy` badge, numbered nav
  items Dashboard, Courses, Playground, Visual Lab, Exercises, Progress,
  Settings (keys `1`-`7`), Back, a pinned bottom `Course progress` bar for the
  selected/last course, and Quit. Below those thresholds it falls back to a
  compact top navigation bar. Active route is highlighted.
- Dashboard: four metric cards (`Lessons completed`, `Exercises solved`,
  `Projects finished`, `Study streak`), hero `CONTINUE LEARNING` card with
  current course progress and blue `Open lesson ->` button beside a `Recent
  activity` feed, then `Stage progress` for all 12 courses with horizontal
  completion bars and `done/total` counts.
- Courses: installed course cards on the left (progress counts) and selected
  course detail + lesson rows on the right; reload support and diagnostics.
- Lesson view: header meta (difficulty, effort, prereq), wrapped prose
  sections, notes, warnings, code cards (tabs expanded to 4 spaces, loaded
  source or per-block load error), exercise cards, objectives/outcomes/
  references lists, and completion toggle. `m` toggles completion and saves;
  Enter primary action is undone -> toggle complete, completed with next ->
  open next, completed final -> none. Optional right-hand lesson outline only
  when the content area is at least 1080 px wide and 480 px tall.
- Code Playground: toolbar with `Run Code` (Ctrl+Enter / Enter primary),
  `Reset`, `Clear output`; editable, selectable buffer with line numbers,
  click-to-place cursor, drag selection, Shift+arrow selection, Ctrl+A,
  Backspace/Delete, Tab inserts 4 spaces, Enter inserts newline, printable
  characters typed. Keys are captured while the editor has focus (`q` types
  into the buffer; Escape releases focus so `q` quits). Output pane shows
  compiler diagnostics and program output; status bar reports toolchain/exit.
- Visual Lab: two interactive tabs. `Namespace / bind tree` has five toggle
  rows (`bind -c #s /srv`, `bind -c #p /proc`, `bind -a /usr/glenda/lib /lib`,
  `bind -b /n/wsys /dev`, `bind -a $home/bin /bin`) that add/remove nodes in
  the mount-tree diagram, and clickable tree nodes show detail text. `9P
  message flow` steps through 12 request/reply messages (Tversion/Rversion
  through Tclunk/Rclunk) with direction, message fields, explanatory note,
  Previous/Next/Reset controls, and a step list.
- Exercises: extracts exercises from every valid lesson with stable IDs
  (`<lesson-id>.exNN` from the title's first token, de-duplicated), shows
  counts and filters All / Open / Solved / Projects, and toggles solved state
  with persistence.
- Progress: per-stage and per-lesson completion with bars, solved exercise
  count, study streak/active days, and navigation into lessons.
- Settings: Comfortable/Dense line spacing, Hints ON/OFF for status hints,
  read-only environment info (content root, state file, toolchain, version),
  and two-step `Reset progress...` with inline Cancel / Confirm reset
  confirmation. Reset clears completed lessons, solved exercises, active days,
  and last lesson, rewrites the state file immediately, and leaves content and
  settings untouched.
- Tiny safeguard: `W < 480 || H < 320` keeps the compact UI usable and shows
  `More space improves this view.` once (sets `tiny_notified`), without
  overwriting a warning/error status.
- Input: `1`-`7` navigation, `q`/`Delete` quit (Ctrl+Q works even when the
  playground editor is focused), `Backspace`/`Esc` Back, arrows / PageUp /
  PageDown / Space / Home / End scroll, `m` toggles lesson completion,
  `Enter` activates hovered control or the route primary action. Clicks
  activate on release only if press and release share a control; controls
  have stable hit rectangles rebuilt during layout. Scrollbar supports thumb
  drag, trough clicks, and wheel events.
- Status messages stay until replaced by the next action; save-failure
  errors persist visibly as `ERROR` and control the final exit code.

## Content shipped

- `lessons/index`: 12 courses, 39 lessons.
  - `c01` Orientation and the First Native Program (introductory, 5 lessons):
    `01_orientation.txt` (`c01.l01`), `02_hello.txt` (`c01.l02`),
    `03_build.txt` (`c01.l03`), `04_errors.txt` (`c01.l04`),
    `05_p9info.txt` (`c01.l05`).
  - `c02` Values, Types, Operators, and Text (introductory, 3 lessons):
    `06_types.txt` (`c02.l01`), `17_runes.txt` (`c02.l02`),
    `18_literals.txt` (`c02.l03`).
  - `c03` Control Flow and Functions (introductory, 3 lessons):
    `07_control.txt` (`c03.l01`), `19_argbegin.txt` (`c03.l02`),
    `20_pipelines.txt` (`c03.l03`).
  - `c04` Arrays, Strings, and UTF-8 (developing, 3 lessons):
    `08_strings.txt` (`c04.l01`), `21_bytes.txt` (`c04.l02`),
    `22_buffers.txt` (`c04.l03`).
  - `c05` Pointers and Memory Management (developing, 3 lessons):
    `09_memory.txt` (`c05.l01`), `23_nilsafe.txt` (`c05.l02`),
    `24_growth.txt` (`c05.l03`).
  - `c06` Structures and Data Structures (developing, 3 lessons):
    `10_records.txt` (`c06.l01`), `25_init.txt` (`c06.l02`),
    `26_containers.txt` (`c06.l03`).
  - `c07` The Plan 9 C Dialect (advanced, 3 lessons):
    `11_dialect.txt` (`c07.l01`), `27_hygiene.txt` (`c07.l02`),
    `28_idioms.txt` (`c07.l03`).
  - `c08` Libraries and Errors (intermediate, 3 lessons):
    `12_libraries.txt` (`c08.l01`), `29_format.txt` (`c08.l02`),
    `30_bio.txt` (`c08.l03`).
  - `c09` Files and Namespaces (intermediate, 3 lessons):
    `13_files.txt` (`c09.l01`), `31_dirread.txt` (`c09.l02`),
    `32_meta.txt` (`c09.l03`).
  - `c10` Processes and Concurrency (advanced, 4 lessons):
    `14_processes.txt` (`c10.l01`), `33_execwait.txt` (`c10.l02`),
    `34_namespace.txt` (`c10.l03`), `35_threads.txt` (`c10.l04`).
  - `c11` Graphics with libdraw (intermediate, 3 lessons):
    `15_graphics.txt` (`c11.l01`), `36_backbuf.txt` (`c11.l02`),
    `37_input.txt` (`c11.l03`).
  - `c12` Advanced Systems Programming and Capstone (capstone, 3 lessons):
    `16_9p.txt` (`c12.l01`), `38_lib9p.txt` (`c12.l02`),
    `39_srvn.txt` (`c12.l03`).
- Prerequisites form a valid chain using installed IDs (`c01.l05` ->
  `c01.l04`, `c02.l01` -> `c01.l05`, ..., `c12.l01` -> `c11.l01`). All 39
  lessons parse cleanly and contain 78 exercises total; exactly 11 are project
  exercises (`c01.l05.ex01`, `c01.l05.ex02`, `c03.l03.ex02`, `c05.l03.ex02`,
  `c06.l03.ex02`, `c08.l03.ex02`, `c09.l03.ex02`, `c10.l03.ex02`, `c10.l04.ex02`,
  `c11.l03.ex02`, `c12.l03.ex02`).
- `lessons/examples/`: 46 fixtures referenced by code blocks (21 existing plus
  23 new): ... `c12_l02_srv.c`, `c12_l03_postmount.c`. All 46 load cleanly.

## Build commands and results on this host

Linux build (clean, zero warnings, Xft auto-detected):

```
cd /home/jxstkxrsty/Downloads/plan-9-c-application-design
make clean && make
```

Result: exit 0. Each shared `.c` compiles with
`gcc -O2 -Wall -Wextra -std=c99 -D_DEFAULT_SOURCE -DUSE_XFT
-I/usr/include/freetype2 ...`; link is
`gcc ... -o p9academy main.o lesson.o progress.o port.o playground.o ui.o
gfx_x11.o -lX11 -lXft`. `gfx_x11.c` also passes `-fsyntax-only -Wall -Wextra`
without `-DUSE_XFT` (core-font fallback path), zero diagnostics.

Unit harness (`/tmp/opencode/unit.c`, outside the project) linked with
`lesson.c progress.c port.c`:

```
gcc -O1 -g -Wall -Wextra -std=c99 -D_DEFAULT_SOURCE -I. \
  /tmp/opencode/unit.c lesson.c progress.c port.c -o /tmp/opencode/unit
/tmp/opencode/unit .
```

Result: exit 0, `unit: all checks passed`. It asserts 12 courses, 39 valid
lessons, 78 exercises, 11 project exercises, all 39 lesson loads + example loads,
objectives/outcomes/references on every lesson, progress add/remove/limits for
done and solved, sorted day insertion, streak edge cases (today, yesterday,
stale, earlier day), save/load roundtrip including `solved`/`day`, legacy-file
load, rejection of malformed/duplicate state records, missing state tolerance,
and path/UTF-8 helpers.

Xvfb (X11) checks with `DISPLAY=:99` and `xdotool`:

- Dashboard shows `0/39 across 12 stages`, `0/78`, `0/11 projects`, study
  streak; hero `CONTINUE LEARNING` card with `Open lesson ->`; stage progress
  bars. With seeded `last c12.l01`, dashboard reflects the c12 lesson.
- Courses lists 12 installed courses / 39 valid lessons and selection updates
  the lesson list; c02/c12 select cleanly.
- Lesson pages for `c01.l05` and `c12.l01` render prose, objectives, code
  cards with examples, and scroll; `m` marks complete and saves, Enter from
  the hero button opens the last-opened lesson.
- Playground: typed/replaced buffer, ran edited C (`puts("edited buffer")`)
  via Ctrl+Enter and saw exit 0; compiled an erroneous buffer and saw gcc
  diagnostics in output; Reset restored starter code; drag selection and
  Ctrl+A behaved; typing `q` into focused editor did not quit; Escape
  released focus so `q` quit. Screenshot with starter code showed
  `sum 1..10 = 55`.
- Visual Lab: switched to 9P tab, advanced steps with Enter/Next and reset,
  toggled third bind row (tree gained `/lib` bind node), selected node, and
  wheel-scrolled the tree.
- Exercises: All/Projects filters and Mark solved updated cards and persisted
  `solved c01.l01.ex01` to the state file.
- Settings: toggled Hints OFF/ON and Dense/Comfortable; reset flow required
  confirmation, Cancel kept progress and Confirm cleared the state file to
  `P9ACADEMY STATE 1` with status `OK All local progress reset - state file
  rewritten`.
- Responsive checks: 760x600 compact hides sidebar/outline and usable
  top-nav screens for Courses/Playground/Lab; 450x300 tiny shows compact UI
  plus one-time `More space improves this view.` notice; 1400x900 wide lesson
  shows the right-hand outline (threshold now content area >= 1080 wide and
  >= 480 tall).
- Exit matrix from earlier baseline still holds on this shared UI: `q`,
  `Delete`, mouse Quit, window close -> 0; malformed state -> warning + exit 0
  with rewritten state; failed save in read-only state directory -> exit 1.

## Language and portability checks

- Shared C files pass a strict pre-C99 declaration check on Linux with gcc
  (`-std=gnu89 -Wdeclaration-after-statement -Wall -Wextra -fsyntax-only
  -DPLAN9 -I/tmp/opencode/p9stub -I.`) for `main.c`, `lesson.c`, `progress.c`,
  `port.c`, `playground.c`, `ui.c`, and `gfx_p9.c` (no declaration-after-
  statement diagnostics). The only warning is a stub-artifact comparison of
  `w->msg` in `port.c` because the stub models `Waitmsg.msg` as an array.
- No `//` comments, C99 `for`-loop declarations, variadic macros, `bool`, or
  `inline` appear in shared sources or `gfx_p9.c`. `size_t` appears only in the
  `#else` Linux branch of `port.c`.
- `PLAN9`-mode check uses minimal stub headers in `/tmp/opencode/p9stub`
  (not in the project) for the 9front libc/libbio/libthread/libdraw/mouse/
  keyboard API.

## Caveats

- **9front build not compiled or run here.** This Linux host has no 9front
  `mk`, `8c`/`6c`, libdraw, libthread, or `rio`. `mkfile` and `gfx_p9.c` were
  only syntax-checked against stub headers and reviewed against 9front
  source/API knowledge. They must still be built and exercised on an actual
  9front machine.
- 9front-specific details to watch on first real build: `getwindow` remap
  coordinates and `screen->r.min` offset; wheel button bits 8/16 vs X11 4/5;
  `Brdstr` newline handling (`pfreadline` strips it); `rfork`/`exec` child
  redirection and wait-status mapping in `port.c`; Playground `6c`/`6l` output
  handling and temp path conventions; `gfx_p9.c` role functions all map to the
  single `initdraw` font; and `mkone` producing `./6.out` unless `mk install`
  is run.
- On Linux, Xft font matching depends on installed fonts; when unavailable
  the core-font fallback is used and metrics (and line wrapping) differ from
  the Xft layout. The 9front font is different again, so wrap points are
  layout-driven at runtime rather than fixed.
- The 1100x720 and 760x600 layouts intentionally hide the lesson outline
  (outline needs content area >= 1080x480, so roughly a 1300+ px window with
  sidebar); only wide windows show it. The persistent sidebar needs at least
  820x560 and leaves at least 560 px of content width.
- The project directory is not a git repository, so there is no commit/diff
  history in-tree.
