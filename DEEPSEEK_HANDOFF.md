# P9 Academy — DEEPSEEK_HANDOFF.md

## 1. Your assignment

You are DeepSeek CLI, the Stage 2 implementer. Build P9 Academy directly on disk on **actual 9front**, using native Plan 9 C and `libdraw`. You must be able to understand and execute the project from this file plus the four companion design documents; no earlier conversation is available or required.

**Initial implementation authorization: Milestone 1 only.** Implement the complete functional vertical slice defined below, build it, test it, document it, and stop. Do not generate a shallow version of all final features and do not add placeholder Search, Settings, Exercises, Progress, or Runner controls. Later milestones require a separate instruction after review.

Stage 1 contains no application source. You are responsible for Stage 2 source creation, but not for redesigning settled architecture. Where an installed 9front interface differs from research, verify the local interface, record the evidence, and make the smallest documented adaptation.

## 2. Read these documents in this order

1. `RESEARCH_NOTES.md` — verified native interfaces, source references, historical caveats, and unresolved on-target experiments.
2. `SPEC.md` — architecture, module contracts, storage, curriculum overview, project structure, testing, risks, and all milestones.
3. `UI_SPEC.md` — responsive native layout, visual language, inputs, view states, and `libdraw` implementation plan.
4. `CURRICULUM.md` — complete final syllabus and required seed lesson content.
5. `SPEC.md` §§10–16 again after implementation planning — structure, build, acceptance, and normative precedence.

Use labels correctly: verified 9front fact **[V9F]**, Plan 9 historical background **[VP9]**, assumption **[ASSUME]**, proposal **[PROPOSE]**, unresolved **[OPEN]**. Do not turn a proposal into an OS claim or copy a historical signature without checking the target.

## 3. Non-negotiable product constraints

- Native 9front application written in Plan 9 C.
- Graphics primarily through `libdraw`; application core uses `libthread`, `mouse(2)`, `keyboard(2)`, channels, and `alt` from the first milestone.
- Build with native `mk`, architecture variables, compiler, and loader.
- Offline-first; runtime content and examples are local files.
- No C++, Qt, QML, Electron, browser/DOM interface, HTML/CSS/JavaScript UI, Linux-specific APIs, APE, `pcc`, GNU Make, CMake, or host-side runtime dependency.
- No database, network account, telemetry, plugin framework, or GUI toolkit layered over `libdraw`.
- No fabricated compilation, progress, search results, exercise success, or file operations.
- No dead visible controls. Features not yet implemented are absent, not disabled decorations.
- Follow `style(6)` and nearby system source; readability is a product requirement.

The Stage 1 document reader, if present in the working delivery environment, is not part of the native application and must never be copied into the 9front source tree as an implementation dependency.

## 4. Target verification before writing application modules

Create `doc/target-baseline.md` and record actual evidence for:

1. 9front release/source revision and whether the tree is modified.
2. `$objtype`, `$cputype`, machine/VM, available memory if readily measurable, and `rio` environment.
3. Contents/meaning of `/$objtype/mkfile`, `/sys/src/cmd/mkone`, and the intended install variables.
4. Target `2c(1)`, `2l(1)`, `mk(1)`, `thread(2)`, `graphics(2)`, `mouse(2)`, `keyboard(2)`, `draw(2)`, `stringsize(2)`, `bio(2)`, `open(2)`, `malloc(2)`, `errstr(2)`, and `style(6)` readings.
5. Exact `Rune` declaration and UTF function declarations in target headers; do not copy a width from an old paper.
6. Exact `Mousectl`, `Keyboardctl`, `Alt`, channel, initialization, and close declarations.
7. Current wheel-button masks or named constants and raw/cooked mouse mode relevant to scrolling.
8. Default font observed through `$font` and behavior with nil font selection.
9. A small disposable native compile/link probe proving the selected `mk` approach, plus a separate disposable graphics/input probe if needed. Probes are development tests, not shipped P9 Academy features.

### P0 questions that must be resolved, not guessed

- Does the chosen `mkone` produce `$O.out`, another target, or require overrides?
- Which close/shutdown calls match the installed mouse/keyboard controllers?
- What are current scroll wheel bits, and how are resize messages delivered?
- How does `Bterm` ownership differ among `Bopen`, `Bfdopen`, and stack `Binit` on this revision?
- What warnings/format checks are already supplied by `$CFLAGS`?
- Does the proposed viewport clipping approach work on a `rio` window, or should visible-line selection/off-screen composition be used?

If a web research note and local documentation differ, local verified behavior wins. Add the difference and source path to `RESEARCH_NOTES.md` or `doc/target-baseline.md`; do not silently rewrite history.

## 5. Architecture you must preserve

### 5.1 Runtime model

- `threadmain` owns startup and the main event loop.
- One proc performs all `libdraw` calls and owns current UI/model controller state.
- Mouse, mouse-resize, and keyboard channels are selected with an `Alt` array.
- Input becomes explicit application actions; actions update models/navigation and request redraw.
- Milestone 1 uses full-frame redraw after accepted input. Do not introduce a dirty-region engine before measurement.
- On resize: `getwindow(display, Refnone)`, invalidate geometry/layout, recompute from `screen->r` and actual font metrics, clamp scroll, redraw.
- Later worker procs communicate typed results through channels. Do not start an exercise runner or speculative background system in M1.

### 5.2 Dependency direction

`main → app → views/actions → models`; UI drawing depends on model reads but models never depend on views. Parsers, navigation, catalog, and text-layout policy must be testable in console binaries without initializing graphics. Stable IDs cross route/model boundaries; cached pointers do not enter history or persistence.

### 5.3 M1 module responsibilities

| File/module | Implement in M1 |
|---|---|
| `main.c` | Native argument handling, content root selection, startup/shutdown, fatal status |
| `app.c` | App lifetime, action dispatch, redraw and clean event loop |
| `nav.c` | Dashboard/Courses/Lesson routes, bounded Back history, per-route scroll |
| `catalog.c` | Catalog/course/lesson summary loading, ID lookup, reference checks |
| `lesson.c` | Lazy structured lesson loading and bounded cache; no fake empty body |
| `parse.c` | Versioned line records, path/line errors, limits, UTF-safe handling |
| `example.c` if needed | Load source for inline read-only lesson example blocks; separate example route is M2 |
| `text.c` | Measured wrapping, clipping/ellipsis, content heights |
| `layout.c` | Wide/Medium/Compact rectangles and scroll clamping |
| `uikit.c` | Owned palette images, text/rule/row/scrollbar drawing |
| `viewdash.c` | Real installed counts and session Continue/Start action |
| `viewcourses.c` | Installed courses and lessons; no progress states until M3 |
| `viewlesson.c` | Structured content, inline read-only examples, objectives/outcomes/references |

Headers declare actual shared contracts. Do not create `runner.c`, exercise views, search, settings, or progress implementations as empty stubs. Their future responsibilities are already documented and need no placeholder files.

## 6. Milestone 1 content package

### 6.1 Required seed scope

Install **ten complete lessons**: **C01.l01 through C01.l05 and C02.l01 through C02.l05**. These form two complete courses and a self-contained prerequisite subgraph.

For each seed lesson:

- Expand the syllabus bullets into real instructional explanation suitable for a beginner.
- Preserve ID, title, difficulty, prerequisites, objectives, examples, exercises as descriptive references, and expected outcomes from `CURRICULUM.md`.
- Include local man-page/source references and native-context explanations.
- Include every listed code example as a real local source/build/transcript fixture with an example description. Buildable C must be compiled/tested on the target before being labeled buildable.
- Exercises are visible as written practice instructions in lesson content, but there is no interactive grading/attempt UI in M1. Do not draw Submit/Run controls.
- No “coming soon”, empty body, placeholder source, invented compiler output, or unsupported API claim.

The browser shows only these ten installed lessons and their two courses. Counts derive from parsed records. C03–C12 remain design content, not empty runtime entries.

### 6.2 Content format work

Before authoring all ten, write `doc/content-format.md` defining the exact M1 subset of the proposed grammar in `SPEC.md`: magic/version, headers, body directives, escaping, comments, source references, path normalization, UTF policy, maximum sizes, duplicate handling, and error messages. Keep the grammar small and forward-compatible.

Required M1 block support:

- heading and paragraph;
- objectives and outcomes lists;
- note/warning;
- example reference with title/description/safety label and local path;
- exercise-instruction reference as text, not an interactive control;
- reference item;
- project steps for C01.l05 and C02.l05.

Inline lesson example blocks load exact local source and render read-only with line numbers if practical. A separate full-screen example viewer, wrap preferences, annotations, and snarf/editor integration belong to M2/M6.

### 6.3 Validation

At catalog load, reject duplicate course/lesson IDs, unknown course file references, unsupported major version, invalid order/prerequisite IDs, and paths escaping the content root. Validate all seed prerequisite links even if missing later lessons are not installed; C01/C02 form a complete subgraph and need no forward references.

At lesson load, report file path and line for malformed records. One bad lesson must not make Dashboard/Courses unusable. Missing catalog is a clear startup failure. Missing example source shows a local content error in that block while preserving other lesson text.

## 7. Milestone 1 implementation sequence

Complete these work packages in order and build after each meaningful step.

### WP1 — Repository and native build skeleton

- Create the directory structure needed for M1 from `SPEC.md` §10; do not create future empty feature folders/files merely for appearance.
- Add root `mkfile`, `README.md`, and initial `doc/build.md` based on verified target behavior.
- Establish one native executable and a console test build path.
- Ensure `mk clean` never touches user content or `$home` state.
- Document development launch using `-c ./curriculum`; installed default is `/sys/lib/p9academy`.

**Gate:** clean native build succeeds; no host compiler or compatibility layer is invoked.

### WP2 — Parser, catalog, and seed content

- Implement bounded line reading with correct `bio` ownership and error propagation.
- Implement content/catalog models, cleanup, lookup, validation, and eight-entry lesson LRU only if the extra code remains clear; otherwise load one current lesson in M1 and document the deferred LRU as an intentional simplification requiring SPEC update. Do not claim an LRU that is absent.
- Author format documentation and tests before mass content entry.
- Add ten complete seed lessons and all referenced examples.
- Add valid, malformed, duplicate, truncated, unknown-version, bad-path, huge-line, invalid-UTF-policy, and missing-source fixtures under `tests/fixtures`.

**Gate:** console tests load the real seed catalog, resolve every seed lesson, and produce expected path/line failures for invalid fixtures.

### WP3 — Native graphics and input core

- Initialize `libdraw` with label and nil default font; check errors with `%r`.
- Allocate palette images once; borrow the global font correctly.
- Initialize mouse and keyboard after graphics and construct the `Alt` loop.
- Implement a blank native Dashboard frame, Quit/Delete, full redraw, and resize reattachment/reflow.
- Derive all metrics from `Font` and `screen->r`; implement Wide/Medium/Compact/Tiny behavior.

**Gate:** launch/resize/quit works under `rio` at all required sizes without parser/view features being stubbed into the loop.

### WP4 — Navigation and real views

- Implement Dashboard ↔ Courses, course selection, lesson opening, Back, route-specific scroll preservation, and in-memory session Continue.
- M1 Dashboard shows installed course/lesson counts and either Start (no lesson opened this session) or Continue (actual last-opened session lesson). It does not show persisted progress, bookmarks, percentages, or study streaks.
- Course browser shows two installed courses and ten real lessons. No `New/Open/Done` state until M3; use difficulty/effort/summary instead.
- Lesson viewer renders real blocks and read-only local examples with scrolling and next/previous where installed.
- Add Compact route behavior; primary content, Back, and Quit remain usable at 640×480 and in Tiny safeguard.

**Gate:** every visible row/action works with mouse and keyboard; no route leads to an unimplemented screen.

### WP5 — Hardening, documentation, and M1 audit package

- Add malformed-content graphical error view with Back and Reload only if Reload genuinely reparses/invalidates.
- Audit every allocation, descriptor, image, font, channel/controller, and exit path.
- Run console/integration tests and the manual UI matrix in §9.
- Complete `README.md`, `doc/build.md`, `doc/testing.md`, `doc/content-format.md`, and learner-friendly `doc/architecture.md` covering only real M1 code.
- Record deviations, unresolved questions, test evidence, and exact later work in the report template in §12.

**Gate:** all M1 acceptance criteria pass on actual 9front. Stop here.

## 8. Build and run requirements

The final `doc/build.md` must contain commands verified on the target, not generic Linux instructions. Expected native workflow:

- `mk` — build the application and any default content validation targets explicitly chosen.
- `mk test` — build/run non-graphical unit and integration tests.
- `mk clean` — remove generated native objects/binaries and disposable test work only.
- Development run — the produced native binary with `-c ./curriculum`; on amd64 this may be `./6.out -c ./curriculum` if verified `mkone` naming is used. Do not hard-code that name in documentation until the build proves it.
- Installed run — `p9academy` after the documented native install, using `/sys/lib/p9academy` by default.
- Optional fresh `rio` window — document only after verifying the local `window(1)` invocation.

Do not invent a `9c` convenience command, GNU compiler flags, `sudo`, `apt`, `make`, or a host-side content generator. Use `$CC`, `$LD`, `$O`, and `/$objtype/mkfile`; inspect `#pragma lib` behavior rather than adding guessed Unix linker flags.

A build report includes exact commands and status. “Should compile” is not a test result.

## 9. Milestone 1 acceptance and test script

### 9.1 Functional acceptance

All statements must be demonstrated:

1. Application launches from `rio` into a real native graphical window labeled P9 Academy.
2. Dashboard shows actual two-course/ten-lesson installed counts and a working Start or session Continue action.
3. Main navigation works in both directions with mouse and keyboard; Back restores route scroll/selection.
4. Course browser lists exactly installed seed content, and each of the ten lessons opens with complete local instructional content.
5. Every referenced example block displays exact local source or a truthful content error; no source is hard-coded into a view.
6. Content loads and functions with networking disabled/unavailable.
7. Scrolling works through keyboard, scrollbar, and verified wheel if supported; no action depends solely on wheel or a three-button mouse.
8. Resize works repeatedly at 1920×1080, 1440×900, 1280×800, 1024×768, 800×600, and 640×480, plus Tiny safeguard where testable.
9. Missing catalog fails clearly with nonempty status; malformed lesson reports path/line and permits Back; missing optional example does not crash the app.
10. Delete and visible Quit release resources and exit successfully; startup fatal errors return nonempty status.

### 9.2 Automated tests

At minimum:

- catalog/course/lesson valid parse and all required fields;
- every seed ID/prerequisite/reference and all ten lesson bodies;
- duplicate IDs/keys, unknown directives, unsupported version, bad references, escaping, CRLF if supported or explicitly rejected;
- truncated final line/block, empty file/body, overlong line/file, excessive blocks;
- absolute and `..` escaping content paths after native cleaning;
- allocation failure paths where test injection is practical;
- lesson/cache ownership and eviction if LRU is implemented;
- navigation open/back/history bound/scroll restore;
- text wrapping with synthetic measurements: empty, exact fit, long words, UTF multibyte, tabs/code, tiny width;
- layout breakpoint/scroll clamp calculations with pure geometry;
- real source byte comparison for example loading.

Tests print failing fixture and assertion context and return native exit status correctly. Do not claim automated graphical screenshot testing.

### 9.3 Manual native UI matrix

For each required resolution:

- launch, open Dashboard/Courses/every representative view;
- navigate entirely by keyboard, then entirely by button 1 plus visible controls;
- scroll shortest and longest lesson to both limits;
- shrink and enlarge while at top/middle/bottom; verify no stale hit target or clipped primary content;
- test default and enlarged fonts, long titles, UTF text, and code with tabs/long lines;
- open/back lessons at least 50 times while observing memory/descriptors with native tools;
- test button-2/button-3 only if menus are actually implemented;
- induce missing catalog, bad lesson, bad example, and content root permission failure;
- Quit from Dashboard, Courses, Lesson, and content-error page.

Record observed results in `doc/testing.md`, including anything not testable on the available hardware.

## 10. Native implementation traps to avoid

1. **Descriptor zero:** use `fd < 0` for failure; never `fd > 0` as the success condition.
2. **Wrong entry point:** application uses `threadmain`; small unthreaded test programs use native `void main`, not ISO `int main`.
3. **POSIX output/status:** use native print family, `exits`/`threadexitsall`, and string statuses; `%r` takes no error argument.
4. **Historical `Rune` assumptions:** use target types and UTF routines; never dump rune arrays as a portable file format.
5. **`Brdline` lifetime:** internal data is not guaranteed NUL-terminated and is overwritten by later buffer calls; use `Blinelen` or owned `Brdstr` appropriately.
6. **`Dir` ownership:** free allocated `Dir` values/arrays as documented; never read directory entries into an invented struct layout.
7. **Font ownership:** global `font` is borrowed; independently opened fonts are owned and freed. Never leave text without a valid fallback.
8. **Resize:** mouse resize event requires `getwindow`; changing only a saved width/height is insufficient.
9. **Coordinates:** `screen->r.min` need not be zero; use current rectangles for draw and hit testing.
10. **Input blocking:** do not call `wait` or read unbounded child output in the UI proc in later milestones.
11. **Warnings:** do not silence type/format warnings with arbitrary casts; correct the contract.
12. **Unsafe content paths:** normalize and confine every record-supplied path to the content root.
13. **False durability:** M1 writes no progress. Later save features must check every write/flush/close and retain recovery.
14. **Placeholder UX:** no nonfunctional menu items, fake loading bars, canned compiler output, or decorative progress charts.
15. **Dialect novelty:** use native extensions where they clarify system code, not to make the application harder to learn.

## 11. Work explicitly unfinished after M1

Do not implement these until separately authorized:

- **M2:** full-screen example viewer, annotations, outline, next/previous refinements, content Reload expansion, C03–C07 content.
- **M3:** durable progress, A/B snapshots, bookmarks, persistent Continue, completion controls, settings/reset, real Dashboard percentages.
- **M4:** offline full-text index, query language, filters, snippets, deep links.
- **M5:** interactive grading, exercise attempts, learner workspaces, real `mk` runner, supervisor, timeout/cancel/output bounds, security notice.
- **M6:** guided interactive models, workspace/snarf/plumb integrations, auto-step/reduced-motion behavior.
- **M7:** C08–C12 complete content, advanced native exercises/capstone, final hardening and portability claims.

You may leave design documents describing these future features, but source tree and UI must accurately represent M1.

## 12. Required M1 completion report

Stop after M1 and write `doc/M1_REPORT.md` with:

```text
Target and revision:
$objtype / $cputype:
Machine or VM:
Files created/changed:
Exact build command and result:
Exact test command and result:
Manual UI matrix result:
Seed lessons/examples validated:
Native APIs checked against local headers/manuals:
Allocator/descriptor/process/resource checks:
Deviations from SPEC/UI_SPEC/RESEARCH_NOTES and why:
Known defects or untested conditions:
Performance/memory observations (measured, not estimated):
Documentation updated:
Unfinished work (must match section 11):
Recommended Stage 3 audit focus:
```

Do not mark a criterion passed without evidence. If a required test could not run, mark it **not tested** and explain the environmental limitation. Do not proceed to M2 in the same response.

## 13. Later-milestone implementation priorities (reference only)

When authorized, preserve this order:

1. Complete reader/example correctness before persistence.
2. Persistence/search before native child execution.
3. Build a standalone real runner prototype and failure fixtures before integrating its UI.
4. Keep process execution honest, bounded, cancellable, and visibly non-sandboxed.
5. Add guided models with pure state-machine tests before native editor/plumb extras.
6. Treat curriculum completion as content engineering with validation, not copying syllabus bullets into lesson bodies.
7. Measure before caching/optimizing drawing or search.

Each later milestone must update tests and learner documentation with the feature; the developer should be able to understand and modify it independently.

## 14. Stage 3 audit expectations

Kimi will independently review your implementation against actual 9front and these documents. Expect checks for:

- native-only build/dependencies and truthful target evidence;
- API signatures, ownership, error returns, UTF handling, and style;
- complete M1 content rather than stubs;
- real channel-driven graphics/resize/navigation and responsive layouts;
- every visible control's behavior;
- malformed content, resource cleanup, and clean exit;
- absence of premature fake search/progress/exercise/runner features;
- tests that execute real logic and reports that distinguish pass/fail/not tested;
- consistency across all five design documents and implementation docs.

A visually polished window does not compensate for invented APIs, hard-coded lesson output, missing tests, or unreported unfinished behavior.
