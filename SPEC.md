# P9 Academy — SPEC.md

## 0. Document control

- **Product:** P9 Academy
- **Stage:** 1 of 3 — research, architecture, curriculum, interface design, and implementation handoff
- **Implementation owner in Stage 2:** DeepSeek CLI
- **Independent reviewer in Stage 3:** Kimi K3.1 Max
- **Target:** native 9front on Plan 9
- **Implementation language:** Plan 9 C
- **Graphics:** `libdraw`; threaded input through `libthread`, `mouse(2)`, and `keyboard(2)`
- **Runtime network requirement:** none
- **Stage 1 prohibition:** no application source code is supplied here

Labels follow `RESEARCH_NOTES.md`: **[V9F]** verified 9front fact, **[VP9]** Plan 9 background, **[ASSUME]** assumption to test, **[PROPOSE]** project decision, **[OPEN]** unresolved item. The installed target system supersedes web references.

## 1. Vision, scope, and non-negotiable requirements

P9 Academy is an offline native graphical learning environment that teaches the human developer to read, write, build, test, and modify real Plan 9 C. It is both a course and a codebase small enough to understand. The learner should ultimately be able to explain the application loop, content parser, persistence format, drawing layout, and exercise runner without treating any major component as magical.

### 1.1 Required capabilities at completion

1. Dashboard with real continuation and aggregate progress.
2. Course browser with prerequisites, difficulty, lesson status, and installed-content counts.
3. Lesson viewer with structured explanatory text, native code examples, references, and keyboard/mouse navigation.
4. Code example browser with source loaded from local files.
5. Practical exercises including knowledge checks and, later, real native build/test exercises.
6. Persistent progress, bookmarks, exercise attempts, and settings.
7. Offline search across installed curriculum content.
8. Settings with immediate, observable effects and safe fallback.
9. Interactive learning components whose behavior is deterministic and honestly identified as either an authored model or real program execution.
10. A complete 12-course, 72-lesson curriculum with projects and a capstone.

### 1.2 Exclusions

- No C++, Qt, QML, Electron, browser UI, HTML/CSS/JavaScript application interface, Linux-specific API, POSIX compatibility layer, or APE dependency.
- No remote account, telemetry, cloud synchronization, network-required content, advertisements, or external package manager.
- No SQL/database server, general GUI framework, universal object system, or plugin runtime.
- No pretended compiler, fabricated test output, random exercise result, hard-coded dashboard progress, or “sandbox” security claim.
- No automatic source execution in Milestones 1–4.

### 1.3 Success measures

**[PROPOSE]** The release is successful when:

- A new learner can go from first launch to building and inspecting a native Plan 9 C program using only installed content and local tools.
- Every visible control performs a real action or is not yet shown.
- A clean 9front build uses `mk` and native libraries only.
- Corrupt content/state produces a useful recoverable error rather than a crash or silently empty screen.
- All core logic except actual `rio` drawing has native automated tests.
- A developer can modify a lesson without recompiling, add a course using the documented format, and trace each screen to a small set of source modules.

## 2. Architectural decisions

### AD-1: Native, single executable, ordinary files

**Decision.** One `p9academy` executable, native Plan 9 C, static project modules linked through the normal 9front toolchain. Runtime curriculum is external text. No daemon is required for normal learning.

**Rationale.** Easy installation, offline use, straightforward debugging, and a direct relationship between source files and responsibilities.

### AD-2: `libdraw` with a channel-driven `libthread` core

**Decision.** The application starts with `threadmain`; one proc owns drawing and controller state. Mouse, resize, keyboard, and later worker results are multiplexed with `alt`. `event(2)` is taught in the curriculum but is not mixed into the application's input loop.

**Rationale.** The same loop accommodates real compiler execution later without replacing the architecture. All `libdraw` operations remain in one proc, avoiding display concurrency complexity.

**Constraint.** Blocking file parsing, compilation, and large searches must not run in a worker thread within the UI proc; `thread(2)` documents that a blocking system call blocks the entire proc. Milestone 1's small synchronous reads are acceptable; exercise execution uses a separate proc.

### AD-3: Simple view dispatch, no toolkit

**Decision.** An `App` value owns route, catalog, progress, settings, UI context, and transient status. A page enum selects view layout/draw/input functions. Shared UI helpers draw buttons, rows, scrollbars, badges, dialogs, and text. There is no inheritance, signal framework, or generic retained scene graph.

**Rationale.** A learner can follow input → action → model mutation → invalidation → draw. Views share primitives without hiding behavior behind framework conventions.

### AD-4: Content compiled by nobody, parsed predictably

**Decision.** Versioned line-oriented UTF-8 records describe courses, lessons, exercises, and interactive models. C examples remain real `.c` files and are displayed/read as bytes with UTF-aware line handling where appropriate. The runtime does not parse `CURRICULUM.md`.

**Rationale.** Content is diffable and editable in Acme/sam; adding text does not require a generator or C recompilation. A small custom parser is itself useful learning material.

### AD-5: Lazy lessons, bounded caches, search on demand

**Decision.** Startup loads only the catalog and course/lesson summary metadata. Opening a lesson parses its body. Keep at most eight parsed lesson bodies in a least-recently-used cache. The first full-text search builds an in-memory index from installed lessons; content changes during a run are detected by a content generation/stat check or an explicit Reload action.

**Rationale.** Predictable memory use and quick startup without premature optimization. The exact cache size is a proposal and can be changed in one configuration constant after measurement.

### AD-6: Explicit progress and recoverable snapshots

**Decision.** Opening a lesson records `opened`; completion occurs only through a clear Mark complete action or completion of a required course project rule defined in content. Dashboard percentages derive from actual installed lessons and saved records. Alternating validated A/B snapshots prevent one interrupted write from destroying all prior progress.

**Rationale.** Honest learning state and inspectable storage. No scrolling-based fake completion or fictional study time.

### AD-7: Real exercise execution, explicitly not a security boundary

**Decision.** Early exercise types are parsed and scored locally. Native build exercises invoke `mk` in a learner workspace through a supervisor proc and report captured output plus actual exit status. The application never infers success from a matching-looking string. Native learner code is not safely sandboxed merely by a private namespace; the interface says so before the first run.

### AD-8: Accessibility through equivalent operations and scalable metrics

**Decision.** Every mouse action has a keyboard route; scrolling also has visible controls. Layout derives from `screen->r` and font metrics. Compact layouts replace sidebars rather than clipping primary content. Motion is minimal and can be disabled. Color is never the sole indicator of status.

## 3. Runtime architecture

### 3.1 Control flow

1. Parse command-line options and establish paths.
2. Load settings and best valid progress snapshot; missing files mean first-run defaults, malformed files produce a visible warning.
3. Load and validate the content catalog. A missing/invalid catalog is a fatal startup error with path and `%r`/parser detail; an individual bad lesson is shown as a content error only when opened.
4. Initialize `libdraw`, fonts, palette images, mouse, and keyboard.
5. Compute initial layout and render Dashboard.
6. Repeat: wait with `alt`; translate input into an action; mutate only the relevant model; mark dirty regions/full frame; process worker result if present; redraw.
7. On Quit/Delete: request worker cancellation, persist dirty state, close input/display resources in documented order, release owned memory, and exit with nil status. Fatal errors produce nonempty status.

### 3.2 Modules and contracts

| Module | Purpose and responsibilities | Depends on | Communicates with |
|---|---|---|---|
| `main` | Option parsing, path selection, startup/shutdown sequence, fatal diagnostics | app, content, progress, draw/thread libraries | Calls `appinit`, `apprun`, `appshutdown`; owns no view behavior |
| `app` | Top-level `App` lifetime, action dispatch, dirty flag, modal/status queue, active worker handle | all model modules, nav, UI context | Single coordination point; views request actions rather than reaching into unrelated modules |
| `nav` | Page enum, selected IDs, back/forward history, per-page scroll preservation | stable content IDs | Returns navigation actions; never parses files or draws |
| `catalog` | Course and lesson summary model, lookup by stable ID, prerequisite validation, installed counts | parser, libc | Supplies immutable summaries to views, search, progress |
| `lesson` | Lazy body loading, eight-entry LRU, structured blocks, example/exercise references | parser, catalog | Returns owned cached lesson to lesson/search/exercise views |
| `parse` | Bounded line reader, key/value and block parsing, UTF/text helpers, path+line errors | `bio`, libc | Used by catalog, lesson, exercise, settings/progress readers; contains no curriculum policy |
| `progress` | Completion/opened state, attempts, bookmarks, last route, generation/checksum validation, A/B saves | libc file APIs, parser helpers | Queried by dashboard/course/lesson; emits save status |
| `settings` | Defaults, validated values, palette/font preferences, persistence | libc, parser | UI context applies settings; settings view edits through actions |
| `search` | On-demand token index, query parser, ranked results, snippets | catalog, lesson loader | Read-only; receives Reload invalidation |
| `example` | Example metadata and source loading, line map, related lesson | catalog/content paths | Lesson/example views; runner may copy source |
| `exercise` | Exercise definitions, answers for non-code types, attempts, deterministic grading | parser, progress | Exercise UI and runner; does not draw |
| `runner` (M5+) | Workspace preparation, real `mk` child, supervisor, timeout/cancel, bounded output, actual result | process/file APIs, channels | Sends typed result messages to app; no direct drawing |
| `text` | UTF-safe word wrapping, line breaking, ellipsis, code-line measurement, selection ranges | font/draw measurement | Used by layout and views; no file I/O |
| `layout` | Responsive rectangles, scroll clamping, hit-test geometry, font metrics | draw geometry, text | Produces per-frame view layout; no persistent widget objects |
| `uikit` | Palette/font ownership, fill/border/text/button/row/badge/scrollbar/dialog primitives | libdraw | Drawing only; action decisions remain in views/app |
| `viewdash` | Dashboard layout/draw/input mapping | read-only catalog/progress, nav actions | Continue, course selection, bookmark opening |
| `viewcourses` | Course list/filter and lesson list | catalog, progress | Opens valid installed lessons |
| `viewlesson` | Structured body, outline, scroll, references, completion | lesson cache, example/exercise actions | Opens examples/exercises; requests progress changes |
| `viewexample` | Source display, line navigation, metadata | example loader | Back to lesson; later real snarf/workspace actions |
| `viewexercise` | Prompt, answer/edit state, output, attempts, run/cancel | exercise, runner messages | Submits real answers/runs; records attempts |
| `viewsearch` | Query editing, filters, result navigation | search index | Opens result lesson/block |
| `viewsettings` | Settings controls, diagnostics, confirmed reset | settings/progress | Applies and saves actual settings |

**Dependency rule.** Views depend on models and action requests; models never depend on views. `libdraw` appears only below the UI/text boundary and startup, not in parsers, progress, search scoring, or exercise grading. This enables console tests.

### 3.3 Application state

`App` conceptually owns:

- content root, state directory, and parsed options;
- catalog and lesson cache;
- settings and progress;
- current route, bounded back/forward stacks, and per-route scroll offsets;
- UI context (display images, optional fonts, palette, metrics) and current layout generation;
- current transient notice and optional modal confirmation;
- search index lifetime and content reload generation;
- active exercise session/runner (M5+);
- shutdown and dirty flags.

Stable lesson/exercise IDs, not pointers into a cache, are stored in navigation and persistence. This prevents stale-pointer failures after cache eviction or content reload.

### 3.4 Actions and redraw policy

Actions are explicit events such as NavigateBack, OpenCourse, OpenLesson, Scroll, MarkComplete, ToggleBookmark, SetQuery, SubmitAnswer, StartRun, CancelRun, ApplySettings, and Quit. Input handlers produce actions; the app executes them and sets redraw need.

Milestone 1 redraws the complete window after each accepted action. Full redraw is simple and native `rio` backing store avoids implementing a window refresh system. Dirty rectangles and off-screen buffers are allowed only after profiling; the visual output must remain equivalent. Scrollbar drag and text editing may redraw every input event; no animation timer is required.

### 3.5 Error and notice channels

- **Fatal startup:** stderr and nonempty exit status before the UI exists, or a plain graphical fatal panel if graphics is already available.
- **Recoverable content:** an error page preserves navigation and shows path, line, and message; stderr logging is secondary.
- **Background operation:** typed result with operation ID; stale results after route/content reload are ignored.
- **Save warning:** persistent status strip until a successful save or explicit dismissal; no false “saved” indicator.
- **Learner failure:** normal exercise output with passing/failing status, never `sysfatal`.

## 4. Content and data model

### 4.1 Stable identifiers

- Course: `c01` through `c12`; opaque lowercase IDs, not array indices.
- Lesson: `c01.l01` style; stable even if display order changes.
- Example: `c01.l01.hello`; unique within the catalog.
- Exercise: `c01.l01.ex01`; unique within the catalog.
- Interactive model: `c05.l02.stack` etc.

Progress files use IDs only. Display titles and ordering may change without losing progress. Removing or renaming an ID requires a documented migration map.

### 4.2 Course summary fields

Format version, ID, order, title, subtitle, difficulty band, summary, estimated effort label (author estimate, not measured time), prerequisite course IDs, project ID/title, and ordered lesson IDs. Counts shown in the UI are calculated from actually loaded summaries, not duplicated numeric fields.

### 4.3 Lesson summary and body fields

Every lesson record contains:

- ID, course ID, order, title, difficulty (`introductory`, `developing`, `intermediate`, `advanced`, `capstone`);
- prerequisite lesson IDs (may refer to earlier courses);
- summary and author-estimated effort;
- learning objectives;
- explanation blocks;
- ordered example references and descriptions;
- ordered exercise references;
- expected outcomes;
- official reference labels/URLs or local manual names;
- optional interactive model and project metadata.

Body block types are deliberately small: heading, paragraph, note, warning, objective list, outcome list, code example reference, exercise reference, reference item, interactive reference, and project steps. Inline styling is limited to plain UTF text and inline code spans defined by the content grammar; no general Markdown/HTML evaluator.

### 4.4 Example fields

ID, title, description, relative source path, language (`plan9c`, `mkfile`, `rc`, `text`), expected build/run discussion, ordered line annotations, related manual pages, and safety label (`read-only`, `buildable`, `writes-files`, `creates-processes`, `changes-namespace`). The application displays source from the referenced file. Missing source is an error, not an empty code listing.

### 4.5 Exercise types

| Type | Available milestone | Real evaluation |
|---|---:|---|
| `check` | M5 | Authored multiple-choice selection compared with authored answer; explanation shown after submission |
| `predict` | M5 | Learner predicts output/value; normalized authored answer, with exact normalization documented per item |
| `trace` | M5/M6 | Ordered state values compared with authored trace; not presented as dynamic C execution |
| `edit` | M5 | Learner edits/copies a local starter file; manual checklist or external build test, according to definition |
| `build` | M5 | Actual workspace `mk test`/defined native target; captured compiler/test output and actual status determine pass/fail |
| `project` | M5+ | Multi-step local project with rubric, required files, and real test targets where supplied |

Attempts record exercise ID, attempt counter, result category, and optional score. For build attempts, save exit status category and timestamp only if a verified native time conversion/format is used; no fabricated duration. Full output remains in the workspace/session rather than growing the progress file indefinitely.

### 4.6 Interactive models

Authored models expose a small documented state machine: pointer/memory map, array index trace, descriptor table, namespace union, process tree, draw coordinate plane, or scheduler timeline. Content defines initial state, legal actions, transition rules, expected observations, and reset behavior. The runtime evaluates those authored rules. It must label the panel **Guided model**, distinguishing it from **Native run**, which means actual compiled code.

## 5. Offline storage specification

### 5.1 Paths

- Development content root: `curriculum/` in the project, selected with the proposed `-c` option for development runs.
- Installed default content root: `/sys/lib/p9academy`.
- User state root: `$home/lib/p9academy`.
- Learner workspace: `$home/lib/p9academy/work`.
- Application never writes into the installed curriculum tree.

**[PROPOSE]** Command-line surface: content root override, state root override for testing, and help/usage. Additional flags require handoff documentation and `arg(2)` parsing; no undocumented environment magic. Missing `$home` is a startup configuration error unless a state override is supplied.

### 5.2 Runtime content layout

The content root contains:

- `catalog` — content format/version and ordered course file references;
- `courses/<course-id>.course` — summary and ordered lesson references;
- `lessons/<lesson-id>.lesson` — complete lesson record;
- `examples/...` — real source and companion example metadata;
- `exercises/...` — exercise definitions, starters, test fixtures, and rubrics;
- `interactive/...` — guided model definitions;
- `manifest` — optional content release identity and format compatibility, not a network update mechanism.

Paths in records are relative, may not escape the content root after `cleanname` normalization, and may not be absolute. The parser rejects duplicates, unknown IDs, missing required fields, invalid references, unsupported format major versions, overlong records, and trailing malformed blocks.

### 5.3 Text grammar rules

**[PROPOSE]** The Stage 2 content format document must define this precisely before writing many lessons. Baseline grammar:

- First line identifies record type and major/minor version.
- Header fields use a named key, colon, and UTF value; first colon is the separator.
- Blank lines separate header and body.
- Body directives begin in column one with `@`; named blocks end with `@end`.
- Unknown directives are errors in the same major version, not silently discarded.
- `#` has no global comment meaning inside source/body blocks; comments exist only where explicitly defined.
- Text limits: 64 KiB per logical line, 512 KiB per lesson, 2 MiB per example source, and 4096 blocks per lesson. Exceeding a limit gives path/line context.
- Backslash escaping is limited and fully specified; no C-style interpreter is embedded in the parser.
- Files end with newline and are UTF-8. Invalid UTF policy is explicit: structural ASCII is checked strictly; display text may substitute `Runeerror` only with a content warning.

These are project limits, not Plan 9 limits.

### 5.4 Progress snapshots

State directory contains `progress.a`, `progress.b`, `settings`, and later small `notes/` only if notes are implemented. Each progress snapshot contains:

1. Magic/format version.
2. Monotonically increasing generation number.
3. Last route ID and page, if still resolvable.
4. One record per opened/completed lesson.
5. Bookmark IDs.
6. Exercise attempt aggregates.
7. Terminator and checksum over the exact defined payload bytes.

On startup, read both snapshots independently. Select the highest generation with valid structure, references that can be safely ignored if no longer installed, and checksum. If neither exists, use first-run defaults. If one is malformed, load the other and show a recoverable warning. If both are malformed, preserve them for diagnosis and start in memory with a warning; do not overwrite until the user chooses Save/continues past the warning.

On save, serialize fully to the older/invalid slot, flush and close with every operation checked, then toggle the active slot for the next save. A noncryptographic project checksum detects truncation/accidental corruption, not tampering. Generation overflow behavior must be defined and tested. No rename-based atomicity is claimed.

### 5.5 Settings and reset

Settings use a separate versioned key/value file. Unknown keys are preserved where practical or reported by version policy; invalid values fall back individually with a warning. Reset progress requires a modal confirmation and creates no fake backup claim: it increments a new empty valid snapshot only after successful write; old slot behavior is specified in `doc/storage.md`.

## 6. Search specification

- Query editing is local and keyboard driven; `/` focuses search from ordinary views.
- Scope filters: all, lessons, examples, exercises; optional course and difficulty filters.
- Indexed fields: title, summary, objectives, body, outcomes, example source/symbols, exercise prompt, and manual references.
- Query supports whitespace-separated AND terms and quoted phrases. No regex claim in the initial implementation.
- Matching is UTF-preserving with ASCII case folding; exact Unicode normalization/case folding is not claimed.
- Ranking is deterministic: title/ID match highest, then objectives/headings, example symbol, body/exercise text; earlier course order and lesson order break ties. Display matched field and a real source snippet.
- Empty query shows scope/filter controls and recent actual results/bookmarks, not fabricated “popular” lessons.
- A missing/corrupt lesson produces an indexed content warning and does not abort unrelated results.
- Index is memory-only and rebuilt after content Reload. No background network or database.

Automated tests cover phrase tokenization, ASCII case, rune boundaries, duplicate terms, ranking ties, missing files, stale index reload, and snippet clipping at rune boundaries.

## 7. Exercise execution and workspace safety

### 7.1 Workspace

Each exercise gets a deterministic directory under `work/` derived from its safe stable ID. Setup copies only declared starter/support files and writes no curriculum source. Clean/Rebuild actions operate only inside that verified workspace. Display the workspace path and commands/targets being run so the learner can reproduce them in a shell.

### 7.2 Runner protocol

A run request carries a unique operation ID, exercise ID, workspace path, and requested target. A supervisor proc creates the child, captures combined output through native descriptors/pipes, enforces the documented time/output limits, and sends chunks plus a final status through channels. The UI proc never blocks in `wait`, child output reads, or compilation.

Final result categories: passed, failed-build, failed-test, timed-out, cancelled, setup-error, and internal-error. Each must be derived from real events. Output is capped with a clear truncation notice; exit status remains authoritative. Cancel invalidates the operation ID so late output cannot alter a newer attempt.

### 7.3 Honest security statement

Before the first native run, show: “Exercise code is compiled and executed as your Plan 9 user. Review code before running it. P9 Academy’s workspace and namespace isolation are for organization, not a security sandbox.” Advanced curriculum later teaches stronger namespace construction, but no unverified isolation guarantee is added.

## 8. Curriculum overview

The complete syllabus is normative in `CURRICULUM.md`. Difficulty is progressive and prerequisites form a directed acyclic graph validated at load time.

| ID | Course | Lessons | Central practical outcome |
|---|---|---:|---|
| C01 | Orientation and the First Native Program | 5 | Build, run, inspect, and explain a native command |
| C02 | Values, Types, Operators, and Text | 5 | A checked unit/value conversion tool |
| C03 | Control Flow and Functions | 6 | A modular text statistics command |
| C04 | Arrays, Strings, and UTF | 6 | A rune-aware line/table utility |
| C05 | Pointers and Memory Management | 6 | A tested growable buffer with clear ownership |
| C06 | Structures and Data Structures | 6 | A native record index using owned vectors, lists, and an ID table |
| C07 | Plan 9 C Dialect and Craftsmanship | 5 | Refactor a program to native style, diagnostics, and `mk` discipline |
| C08 | Native Libraries and Robust Program Design | 6 | A buffered filter with formatting, argument, and error tests |
| C09 | Filesystems and the 9P Data Model | 6 | A recursive namespace/file inspector using `Dir` APIs |
| C10 | Processes, Namespaces, and Concurrency | 7 | A supervised pipeline and private-namespace experiment |
| C11 | `libdraw` and Interactive Graphics | 8 | A resizing keyboard/mouse drawing application |
| C12 | Advanced Systems Programming and Capstone | 6 | A small tested 9P service or equivalent systems capstone |
| **Total** | **12 courses** | **72** | **12 projects plus integrative capstone options** |

Milestone 1 ships only complete seed lessons, not empty placeholders. The authoritative seed pack is C01.l01–C01.l05 and C02.l01–C02.l05: two complete courses and ten lessons with no forward prerequisite references. Course counts derive from this installed subset. The final curriculum is added incrementally with automated validation.

## 9. Native UI summary

`UI_SPEC.md` is normative for geometry and interaction. Key requirements:

- Full-window application under `rio`; no simulated title bar or inner windows.
- Wide layout: persistent left navigation, contextual content header, central reading/workspace region, optional right outline.
- Compact layout: navigation becomes a top strip/drawer; outline becomes a toggled page; lesson/code never rely on horizontal screen clipping.
- Minimum tested sizes: 1920×1080, 1440×900, 1280×800, 1024×768, 800×600, and 640×480. Larger default fonts trigger compact breakpoints sooner.
- Every screen has a visible page title, keyboard discoverability, predictable Back, and a status area for real notices.
- Full redraw on resize after `getwindow`; scroll offsets clamp against newly measured content.
- No required bitmap assets. Text, lines, replicated solid images, and native fonts create the visual identity.

## 10. Project structure

```text
p9academy/
  mkfile                    native root build, install, test, clean targets
  README.md                 learner-oriented build/run/modify guide
  LICENSE                   project license, chosen before distribution
  SPEC.md                   this master specification
  CURRICULUM.md             complete normative syllabus
  UI_SPEC.md                native interface specification
  DEEPSEEK_HANDOFF.md        Stage 2 instructions and current work boundary
  RESEARCH_NOTES.md          evidence, references, unresolved questions
  src/
    main.c                  process entry, options, startup/shutdown
    app.c                   action dispatch and application lifetime
    nav.c                   routes and history
    catalog.c               course/lesson summary model
    lesson.c                body loading and bounded cache
    parse.c                 shared record parsing and diagnostics
    progress.c              progress/bookmarks/attempts and snapshots
    settings.c              defaults, validation, persistence
    search.c                offline index/query/ranking
    example.c               example metadata/source loading
    exercise.c              exercise models and non-native grading
    runner.c                real child supervision (M5+)
    text.c                  wrapping, measurement, clipping
    layout.c                responsive geometry and scrolling
    uikit.c                 shared native drawing primitives
    viewdash.c              dashboard view
    viewcourses.c           course/lesson browser
    viewlesson.c            lesson reader
    viewexample.c           source viewer
    viewexercise.c          exercise workspace view
    viewsearch.c            search view
    viewsettings.c          settings view
  include/
    p9academy.h             shared App/config/constants and top-level contracts
    content.h               catalog/lesson/example/exercise model declarations
    store.h                 settings/progress persistence contracts
    ui.h                    UI context/layout/view declarations
    runner.h                operation/result protocol (M5+)
  curriculum/
    catalog                 runtime content index and version
    manifest                content release identity/compatibility
    courses/                course records
    lessons/                lesson records
    examples/               native source and example metadata
    exercises/              definitions, starters, test fixtures, rubrics
    interactive/            guided state-machine definitions
  assets/
    README.md               asset policy; optional native cursor/image resources
  doc/
    architecture.md         learner walkthrough with module map
    content-format.md       exact grammar, limits, examples, validation rules
    storage.md              state formats, recovery, migrations
    build.md                verified target build/install instructions
    testing.md              test matrix and manual UI scripts
    target-baseline.md      actual 9front revision/architecture evidence
    references.md           curated manual/source reading order
    decisions/              short dated architecture decision records when changed
  tests/
    mkfile                  native test build/run targets
    unit/                   console tests for logic modules
    fixtures/               valid/corrupt/small/large content and state
    rc/                     native rc integration test scripts
    ui/                     manual `rio` resize/input/runner checklists
    work/                   disposable test workspaces, cleaned by targets
```

Small modules may be combined during Milestone 1 only when doing so improves learnability; public responsibilities and dependency direction must remain. `runner.c` and exercise views are not empty stubs in M1; they arrive with their milestone. `assets/` is intentionally almost empty: system fonts and drawn geometry are preferred.

## 11. Build, installation, and offline operation

- Root build includes `/$objtype/mkfile` and uses `$CC`, `$LD`, `$O`, and normal native variables.
- Default build produces the main executable without requiring content installation. Development run uses the local curriculum root.
- Install copies the binary to the selected native `BIN` location and curriculum to `/sys/lib/p9academy`, with an override for a non-system test prefix. It never silently overwrites user state.
- `mk clean` removes generated objects/binaries/test work only; it does not remove `$home/lib/p9academy`.
- `mk test` builds/runs console tests and native integration tests that do not need human drawing validation. UI checks follow documented manual scripts.
- All references needed at runtime are local. Online URLs in lessons are optional further reading; local man-page names and explanations carry the required content.

DeepSeek must verify exact `mkone` behavior and actual commands on 9front before writing `doc/build.md`; see `RESEARCH_NOTES.md` §4 and §14.

## 12. Development roadmap and acceptance gates

Each milestone ends only when its acceptance criteria and tests pass on actual 9front. No later visible feature is represented by a dead button in an earlier milestone.

### M1 — Functional native vertical slice

**Deliver:** launch/options, native `libdraw` window, threaded mouse/keyboard/resize loop, Dashboard, course/lesson browser, structured lesson viewer with inline read-only local examples, ten complete seed lessons (all C01 and C02), offline content loading, Back, scrolling, content errors, and clean Quit/Delete.

**Acceptance criteria:**

1. `mk` succeeds on the documented 9front target with no unintended host tools.
2. Launch from `rio` displays Dashboard with the P9 Academy identity and installed course/lesson counts.
3. Dashboard ↔ Courses navigation and Back work with mouse and keyboard.
4. Every listed seed lesson opens; headings, paragraphs, objectives, code references, and outcomes come from local content files.
5. Lesson scrolling, resize, compact layout, and scroll clamping work at all six test resolutions.
6. Disconnecting network access changes nothing.
7. Missing catalog fails clearly; malformed lesson reports path/line and allows Back.
8. Quit and Delete save no fictional state, release resources, and return success; forced content startup failure returns nonempty status.

**Testing:** parser unit tests; catalog reference tests; navigation model tests; malformed/truncated/duplicate fixtures; valgrind-like tools are forbidden as a substitute, use native allocator diagnostics/leak tooling; manual UI matrix including repeated resize, small window, three-button mouse, keyboard-only use, large `$font`, missing content, and 50 open/close cycles. Record actual target evidence.

### M2 — Example system and complete reader

**Deliver:** source viewer, line annotations, example metadata, local reference links, outline, content Reload, next/previous lesson, complete C01–C07 text/examples.

**Acceptance:** all installed examples display exact disk source; long lines have deliberate horizontal scrolling/wrapping mode; source errors are visible; annotations map to valid lines; Reload invalidates caches/search correctly; every C01–C07 lesson validates and renders. Tests include tabs, UTF, empty file, 2 MiB limit, long line, missing annotation line, cache eviction, and reload while viewing.

### M3 — Progress, bookmarks, dashboard, and settings

**Deliver:** opened/completed state, per-course percentages, Continue, bookmarks, last-route restore, A/B snapshots, palette/font preferences, reduced-motion option, confirmed reset.

**Acceptance:** dashboard values match independent fixture calculations; completion never occurs merely by scrolling; both snapshot corruption paths recover correctly; save failures remain visible; settings take real effect or clearly require restart; reset requires confirmation. Tests simulate interruption at each write stage, generation order, unknown IDs, read-only state directory, and first run.

### M4 — Offline search

**Deliver:** on-demand index, query editor, scopes/course/difficulty filters, ranked results, snippets, result deep links, content reload invalidation.

**Acceptance:** searches return only actual installed matches; opening a result reaches the correct lesson/block; no network access; corrupted unrelated content does not erase valid results. Automated query/ranking/snippet tests plus performance measurements on the full 72-lesson corpus; no claimed time limit until reference hardware is recorded.

### M5 — Exercises and real native runner

**Deliver:** check/predict/trace/edit/build/project exercise UI, workspaces, attempts, real `mk` execution, bounded output, timeout/cancel, failure categories, rubric display, and security notice.

**Acceptance:** a known-good fixture passes; compile-error, test-failure, timeout, output-flood, cancel, missing-tool, and unwritable-workspace fixtures produce their true categories; no status is inferred from output text; late results cannot complete a newer run; the UI remains responsive during a long build. Review all process/descriptor ownership and test on actual 9front.

### M6 — Guided interactive learning and native integrations

**Deliver:** pointer/array/descriptor/namespace/scheduler/draw guided models, reset/step controls, example-to-workspace action, verified snarf/plumb integration where available.

**Acceptance:** every transition follows its authored rule and has unit tests; Guided model and Native run labels are never interchanged; failed external integration is reported and offers a local fallback; keyboard can operate every model; models resize without losing state.

### M7 — Complete curriculum, capstone, hardening, and release

**Deliver:** all 72 lessons and 12 projects, C08–C12 examples/exercises, capstone rubrics, learner architecture guide, full validation, portability statement, final UI polish.

**Acceptance:** content validator reports zero errors; prerequisite graph is acyclic and resolvable; all native build tests pass or explicitly document environment prerequisites; no placeholder lessons/dead controls remain; full six-resolution keyboard/mouse matrix passes; fresh-profile and upgrade-state tests pass; source documentation lets a learner locate and modify every major component.

## 13. Testing strategy

### 13.1 Layers

1. **Pure unit tests:** parsing, paths, ID/reference validation, LRU, progress serialization/checksum, settings, navigation, search, grading, guided state machines, text wrap with measured test widths.
2. **Filesystem integration:** local content root, first-run state, permissions, truncation, reload, workspace setup, actual file bytes.
3. **Native process integration (M5+):** real compiler/mk fixtures, statuses, timeouts, cancellation, output caps, descriptors.
4. **Manual native UI:** `rio` launch, mouse buttons/wheel, keyboard-only navigation, resize storm, tiny window, font variants, redraw correctness, quit while busy.
5. **Soak:** repeated route changes, lesson cache churn, index rebuilds, snapshot saves, exercise runs; inspect descriptors and allocator behavior with native tools.

### 13.2 Required quality rules

- Tests return Plan 9 exit status strings correctly and print failing fixture/assertion context.
- Tests do not depend on POSIX shell, GNU diff flags, or host-only paths.
- Golden output tests normalize only explicitly documented environment-dependent paths; compiler wording is not treated as stable across 9front revisions.
- UI acceptance is evidenced by checklists and observations, not claims of automated screenshot coverage.
- Every bug fix adds a regression fixture when the logic is testable outside `rio`.

## 14. Learning-first maintenance rules

1. Prefer the straightforward implementation and measure before optimizing.
2. Keep app modules useful as reading companions to relevant courses; cross-link source paths in lesson references only after those files exist.
3. Document ownership at each public data structure and channel endpoint.
4. Do not hide a five-line native call behind a large abstraction.
5. Keep content authoring separate from runtime parsing policy; curriculum changes should not require parser changes.
6. Every advanced feature must have a small explanation in `doc/architecture.md` and a modification exercise.
7. Stage 2 proceeds milestone by milestone. DeepSeek must stop after the assigned milestone with a test report rather than generating a shallow entire academy at once.
8. Stage 3 reviews implementation against these documents and actual 9front behavior, not merely visual similarity.

## 15. Risks and mitigations

| Risk | Impact | Mitigation / decision point |
|---|---|---|
| Historical Plan 9 API detail differs from installed 9front | Build/runtime defects | P0 local header/manual probes; target baseline; no invented signatures |
| Custom text layout becomes a second editor/toolkit | Complexity and bugs | Small block grammar, no rich editor in M1, shared wrap/hit-test functions, deferred selection editing |
| Blocking child I/O freezes UI | Failed exercises and poor UX | Separate supervisor proc and channels from M5; output flood tests |
| Learner code damages user files | Safety/trust | Explicit non-sandbox warning, review-first workflow, workspace confinement for setup only, no privilege escalation |
| State corruption loses progress | Learner frustration | A/B validated snapshots, checked writes, recovery fixtures, exportable readable format |
| Font metrics break fixed layouts | Clipped UI | Metric-driven responsive layout and large-font tests, no fixed pixel row assumptions |
| Curriculum volume leads to stubs | Shallow learning | Milestone content gates, validator, complete seed lessons only, 72-lesson matrix in CURRICULUM |
| Search index uses excessive memory | Small-system slowdown | On-demand construction, measured full corpus, bounded snippets/postings if needed |
| Over-abstract architecture obscures native concepts | Violates core purpose | Direct models/actions/views, no plugin or GUI framework, learner documentation |
| Claimed portability exceeds testing | Misleading release | Claim only tested `$objtype` targets; add others only after native runs |
| Scope pressure causes one-pass implementation | Unverifiable result | Strict M1 gate and handoff stop condition; later milestones require separate instruction |

## 16. Cross-document normative map

- API facts and unresolved platform details: `RESEARCH_NOTES.md`.
- Product behavior, architecture, storage, and acceptance: this file.
- Lesson IDs, prerequisites, objectives, examples, exercises, outcomes, and projects: `CURRICULUM.md`.
- Screen geometry, colors, input, and `libdraw` realization: `UI_SPEC.md`.
- Stage 2 execution order, first milestone work packages, reporting, and prohibited shortcuts: `DEEPSEEK_HANDOFF.md`.

If documents disagree, do not improvise silently: record the conflict in the implementation report and apply this precedence for Stage 2: verified local 9front interfaces → `RESEARCH_NOTES.md` constraints → `SPEC.md` architecture → `UI_SPEC.md` presentation → curriculum content wording. Stage 3 must reconcile any approved deviation across all five documents.
