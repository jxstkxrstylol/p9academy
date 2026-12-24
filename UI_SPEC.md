# P9 Academy — UI_SPEC.md

## 1. Design intent and evidence labels

P9 Academy should feel like a carefully made Plan 9 instrument: dense enough for programmers, calm enough for sustained reading, entirely native to `rio`, and understandable from its drawing code. The interface uses text, geometry, spacing, and a restrained palette rather than imported widget art. It does not imitate a browser, mobile app, title-bar toolkit, or dashboard made of decorative cards.

All operating-system statements marked **[V9F]** refer to the native interfaces researched in `RESEARCH_NOTES.md`; measurements, palettes, breakpoints, controls, and component designs are **[PROPOSE]** unless explicitly called **[OPEN]**. Installed font metrics and actual `screen->r` always win over example numbers.

## 2. Visual language

### 2.1 Principles

1. **Content is the primary shape.** Lessons occupy the visual center; navigation supports rather than frames every line with decoration.
2. **Native geometry.** Rectangles, one-pixel rules, solid replicated images, native fonts, and real whitespace create hierarchy. Rounded cards, shadows, gradients, and custom window chrome are unnecessary.
3. **Words supplement color.** Lesson state is `New`, `Open`, or `Done`; exercise state is text as well as color; selected rows have a marker and border, not just a subtle tint.
4. **One clear action region.** Header navigation, content, and bottom/status commands have stable roles across screens.
5. **No dead affordances.** A control appears only when its milestone behavior exists. Unavailable prerequisites are explanatory text, not buttons leading nowhere.
6. **Motion is subordinate.** Screen transitions are immediate model changes and full redraws. Guided model auto-step is optional and stops under reduced motion.

### 2.2 Palette

Numeric colors are proposals in native `0xRRGGBBAA` form, consistent with 9front examples. Allocate one-pixel replicated `RGB24`/`RGBA32` images as appropriate after checking `allocimage(2)`. Do not allocate colors per frame.

| Role | Light paper (default) | Dark instrument | Use |
|---|---|---|---|
| `paper` | `0xF3F1EAFF` | `0x141917FF` | Main background |
| `panel` | `0xE7E9E1FF` | `0x202724FF` | Navigation, metadata, code gutters |
| `raised` | `0xFBFAF5FF` | `0x29312DFF` | Selected input/result surfaces |
| `ink` | `0x202724FF` | `0xE8ECE6FF` | Primary text |
| `muted` | `0x5B6760FF` | `0xA8B2AAFF` | Secondary text; never tiny disabled text |
| `rule` | `0xB9C1B8FF` | `0x435047FF` | Hairlines and separators |
| `accent` | `0x176B57FF` | `0x76CAA9FF` | Current route, focus, primary action |
| `accentwash` | `0xCBDDD1FF` | `0x294A3CFF` | Selected row background |
| `amber` | `0x955813FF` | `0xE0AD62FF` | Warnings, prerequisite notes |
| `error` | `0x9E3932FF` | `0xF08C82FF` | Real failures, never ordinary wrong-answer shaming |
| `codepaper` | `0x18201DFF` | `0x0E1210FF` | Source background |
| `codeink` | `0xE4EAE3FF` | `0xE4EAE3FF` | Source text |
| `codemuted` | `0x91A59AFF` | `0x91A59AFF` | Line numbers/comments where legible |

A high-contrast setting uses paper/ink pairs closer to black/white, removes muted text for essential information, thickens focus/rules to two pixels, and retains textual state markers. Contrast must be checked visually on the actual display; no unmeasured accessibility certification is claimed.

### 2.3 Typography

**Milestone 1:** use the global `font` established by `initdraw(nil, nil, "p9academy")` for all roles. Hierarchy comes from uppercase short labels, color, spacing, and placement. This avoids guessing an installed font file.

**Later settings:**

- `Interface font`: optional path loaded with `openfont`; failure preserves the prior valid font and displays an error.
- `Code font`: optional fixed-width path; fallback is the interface font with a visible “proportional code font” diagnostic only in Settings, not on every lesson.
- `Title font`: optional larger face for Dashboard/Lesson titles; fallback is interface font.

No font is scaled as a bitmap by P9 Academy. Every role derives its line height from the actual `Font.height` and baseline from `Font.ascent`. Text widths come from `stringwidth`/`stringsize` or rune variants. Do not assume that `Font.height` equals glyph height or that a proportional font has a representative fixed character width.

Recommended content limits are measured, not hard-coded: prose targets the width of a 66–78 character reference line in the active interface font; code targets 80 `0` glyphs in the active code font before offering wrap/horizontal scroll. Long unbroken UTF tokens are clipped at rune boundaries with an ellipsis and remain available through horizontal navigation/full-value display.

### 2.4 Spacing units and shape

Define per font load:

- `U` = interface `font->height`.
- `G` = max(4, `U/2`), the standard gap.
- `P` = max(8, `3*U/4`), panel padding.
- `ROW` = `2*U + G`, standard interactive row height.
- `SMALLROW` = `U + 2*G`, metadata/compact action row.
- Hairline = 1 pixel at ordinary scale; 2 pixels for high-contrast focus.

All divisions that could produce zero are clamped. Inputs and scrollbars use minimum practical hit extents derived from `U`, not a fixed 44-pixel mobile convention. Native buttons are rectangular text rows with `P` horizontal padding, a one-pixel border, and at least `SMALLROW` height. Primary actions use `accentwash`, an accent left bar, and an action verb. There are no icon-only controls; a small geometric marker may accompany a text label.

## 3. Window, coordinate, and responsive model

### 3.1 `rio` behavior

- **[V9F]** `initdraw` establishes the application's `screen` image in the current graphical window under `rio`; `newwindow` is optional native behavior, not a requirement.
- **[PROPOSE]** Normal launch occupies the current window and sets label `p9academy`. Documentation may recommend launching through the verified native `window` command for a fresh window. The app does not request a fixed 1920×1080 window or resize itself on startup.
- `rio` owns external placement, stacking, hide/delete, and its own menus. P9 Academy draws no title bar, fake minimize buttons, or overlapping internal windows.
- On every mouse resize-channel message, call `getwindow(display, Refnone)`, invalidate all cached rectangles and text layouts, recompute, clamp scroll/focus geometry, and draw the full frame. Failure is fatal only if reattachment is genuinely unrecoverable; report `%r`.
- Quit is available in the persistent app menu and through Delete. Cleanup follows `SPEC.md`; `threadexitsall(nil)` ends the threaded application after resource shutdown.

### 3.2 Coordinates

Use a local layout origin at `screen->r.min`. All rectangles are translated back into screen coordinates before hit testing/drawing; mouse coordinates are never assumed to start at `(0,0)`. `W = Dx(screen->r)` and `H = Dy(screen->r)`. Every panel is calculated from the current window rather than saved absolute coordinates.

### 3.3 Layout families

Breakpoints use both pixels and measured font size so large fonts compact sooner. Let `ZW = stringwidth(font, "0")`.

- **Wide:** `W >= 1120` and `W >= 72*ZW`. Persistent left navigation; optional right contextual column.
- **Medium:** not wide, but `W >= 820` and `W >= 52*ZW`. Narrower persistent navigation; contextual column moves into main content or a toggle.
- **Compact:** everything else. Navigation becomes a top route strip; secondary columns become separate routes/panels; primary content stays full width.
- **Tiny safeguard:** if `W < 480` or `H < 320`, retain a fully usable Compact emergency view: title, one route menu, scrollable primary content, and Quit. Show a one-time “More space improves this view” notice, not a blocking demand to resize.

Required test sizes are 1920×1080, 1440×900, 1280×800, 1024×768, 800×600, and 640×480, repeated with default and enlarged configured fonts.

### 3.4 Reference geometry

These examples explain proportions; they are not constants:

| Element | Wide at 1920×1080 | Medium at 1024×768 | Compact at 640×480 |
|---|---|---|---|
| Route navigation | Left, about `16*U` wide, clamped 220–300 | Left, about `13*U`, clamped 184–240 | Top strip, `SMALLROW` high; More menu for routes |
| Header | Main top, `2*U + 2*G` | Same | Up to two lines; breadcrumb collapses to current title |
| Context/outline | Right, 240–320 wide where useful | Inline disclosure or separate Outline route | Separate Outline panel |
| Content padding | `2*P` outer, `P` within blocks | `P + G` outer | `P` outer, `G` within dense rows |
| Status/command strip | Bottom of main, `SMALLROW` | Same | Bottom, one line; overflow enters Commands menu |
| Prose width | Measured 66–78 character target | Available width minus `2*P` | Full available width |

Do not preserve empty side columns at small sizes. At 640×480, a lesson must still show its title, several lines of content, scroll controls, and Back without horizontal page scrolling.

## 4. Application shell and navigation

### 4.1 Wide shell

1. **Left route rail:** product wordmark `P9 / ACADEMY`, routes Dashboard, Courses, Search, Settings as implemented; current course/lesson context below a rule; native content/state diagnostics at bottom.
2. **Main header:** breadcrumb or page title on the left; context actions on the right; second line only for a real filter/status.
3. **Main viewport:** current route's content.
4. **Context column (optional):** lesson outline, course details, exercise rubric, or search filters. Never a decorative empty sidebar.
5. **Bottom status/command strip:** transient/persistent real notices on the left; next relevant keyboard hint or operation state on the right.

In M1 the rail contains Dashboard and Courses only. Search, Settings, Exercises, and bookmarks do not appear as disabled stubs.

### 4.2 Compact shell

The top strip shows current route and a `Routes` action. Activating Routes replaces the content viewport with a full list, not a tiny drop-down over clipped content. A bottom strip retains Back and the most relevant action. Secondary information opens as Outline, Details, Filters, or Commands pages with explicit Back. History stores the subroute so Delete/Escape behavior stays predictable.

### 4.3 History and focus

- Open actions push a route containing stable IDs and optional block/line anchor, not model pointers.
- Back returns to the prior route and restores its scroll/focus; Forward is available through the Commands menu and keyboard when a forward entry exists.
- History is bounded (proposal: 32 entries). When full, discard oldest entries while retaining the current route.
- Route changes preserve independent scroll positions for Dashboard, each course, each lesson, each example, and current search results.
- Focus is an application-owned logical target drawn with an accent rectangle/underline. On navigation, focus moves to the page title or first meaningful action, never to an off-screen control.
- Screen transition is atomic: execute action, update route/model, lay out, redraw. There is no delayed slide during which clicks land on the previous page.

## 5. Dashboard

### 5.1 Purpose

Answer three questions with real data: Where was I? What is installed? What have I completed?

### 5.2 Wide layout

- **Greeting band:** `P9 Academy`, concise “Native Plan 9 C, offline on 9front”, current content release/path in muted text. No fake learner name or daily streak.
- **Continue row:** if a resolvable last-opened lesson exists, show course eyebrow, lesson title, `Open`/`Done` status, and `Continue`; otherwise show `Start with C01.l01` when installed. If no lessons are installed, show content diagnostics instead.
- **Course progress list:** one row per installed course with ID, title, difficulty, completed/installed lesson counts, project status, and a segmented text/line indicator. Percent denominator comes from installed lessons and is visible on demand.
- **Two contextual columns below:** `Bookmarks` (actual saved items) and `Next recommended` (first incomplete lesson whose prerequisites are complete). Empty states explain how to create a bookmark or choose any course; they do not invent recommendations.
- **Content health:** small textual line such as `10 lessons · local content · no network required`; errors open a diagnostic panel.

### 5.3 Compact layout

Order becomes Continue → Courses → Next recommended → Bookmarks → Content health. Each is a full-width section. Progress rows wrap title above counts; no three-column squeeze.

### 5.4 Interactions

- Button 1/Enter opens Continue, a course, bookmark, or recommendation.
- Arrow keys move through rows; Home/End select first/last; Page keys scroll.
- `M` on a lesson never toggles completion from the Dashboard accidentally; completion is changed in the lesson or a confirmed edit dialog.
- Course progress bars are drawn as a rule with a completed segment plus `n/N`; zero and 100% have explicit labels.

## 6. Course browser

### 6.1 Wide and medium

A split browser uses a course list (roughly 36% of content width) and selected-course lesson list/details (remaining width). The course list displays installed course ID, title, difficulty, `done/total`, and prerequisite state. The lesson pane displays ordered lesson rows with number, title, difficulty, state, effort estimate, and prerequisite marker.

The selected course header contains summary, prerequisites, course project, and `Open next lesson`. Selecting a locked-in-recommended-route lesson still opens its preview, but shows `Recommended after <lesson>`; it is not artificially prohibited.

### 6.2 Compact

Course list and selected-course lesson list are separate routes. Choosing a course pushes its lesson list. The header retains course ID and Back. Filters become a full-width disclosure above the list.

### 6.3 Filtering and ordering

Final-version filters: All, Not started, In progress, Done, Has exercises, Projects; difficulty and course prerequisites remain readable text. Filter result counts are real. An empty filter displays `No installed lessons match` and `Clear filters`. Default order follows curriculum `order`, never lexical title order.

### 6.4 Row interaction

Button 1 selects on press and opens only if release occurs on the same row; double-click is not required. Enter opens selected lesson. Space toggles selection expansion where details exist. A button-2 course/lesson menu may offer Open, Bookmark, Mark complete (with immediate visible state), and Copy ID only after each operation is implemented.

## 7. Lesson viewer

### 7.1 Structure

Header: `C05 / L04`, title, difficulty and effort, Back, previous/next where installed. Optional right Outline lists headings, Objectives, Examples, Exercises, Outcomes, References, and Project.

Body blocks:

1. Summary and prerequisites.
2. Objectives in a lightly filled panel.
3. Explanation headings/paragraphs, notes/warnings, and guided models.
4. Example rows with title, description, safety label, and source reference.
5. Exercise rows with attempt state and real action.
6. Expected outcomes.
7. Local manual/source references; online URLs are secondary selectable text only when external opening exists.
8. Completion row with explicit `Mark complete` / `Completed — mark open` and Next lesson.

### 7.2 Reading and scrolling

- Prose wraps on rune boundaries with a preferred whitespace break; long tokens use measured splitting without corrupting UTF.
- Paragraph spacing is `G`; heading top spacing is `U`; code/example blocks use their own measured line height.
- Vertical scroll offset is in pixels within laid-out content. Page Up/Down moves 85% of viewport height then clamps; arrows move one content line; Home/End move to limits.
- On resize, preserve the top visible block ID and relative offset where possible, then clamp. This avoids jumping to a different concept after reflow.
- A native-style scrollbar shows viewport thumb and extent; button 1 drags, clicking trough pages, buttons provide single-step alternatives. Wheel support uses installed 9front constants after verification and is never the only method.
- Deep links from search select the target block, scroll it into view, and draw a persistent accent left rule until another action. No timed flash is necessary.

### 7.3 Completion and bookmarks

`Mark complete` writes actual progress and updates row/dashboard counts. Save failure keeps the in-memory change visibly marked `unsaved` with persistent error; it never reports durable success. Bookmark toggles appear in header and menu with `B` shortcut outside text editing. Completion is never inferred from reaching the bottom.

### 7.4 Content error page

A malformed lesson displays title/ID if known, `Could not load lesson`, path, parser line, plain diagnostic, `Back`, and `Reload content`. It does not render an empty lesson or crash the whole catalog. A missing referenced example is shown as an error row only when its content is requested; the rest of the lesson remains readable.

## 8. Code example viewer

### 8.1 Layout

Header contains example ID/title, originating lesson, source path, language, and safety label. Toolbar contains Wrap/No wrap, line-number toggle, and—in later milestones—Copy to workspace, Snarf, or Open in editor only when those native actions are verified. Body uses `codepaper`, line-number gutter in `panel`-compatible tone, source in `codeink`, and optional annotation rail.

### 8.2 Source behavior

- Bytes displayed are loaded from disk; source is not embedded in view code.
- Newlines are normalized only for display mapping, with original line numbers retained. Tabs expand at documented display tab stops without changing the underlying file.
- No-wrap mode supports horizontal pixel/character scrolling; wrap mode uses continuation markers and preserves source line numbers.
- Syntax highlighting, when added, is a small lexical scanner for comments, quoted strings/runes, numbers, preprocessor lines, and identifiers. It is explicitly not a C parser; ambiguous text falls back to `codeink`.
- Clicking an annotation or search match reveals the referenced line and shows its explanation. Invalid annotations are content errors.
- Empty files display `Empty source file (0 bytes)`; oversized files are rejected with the configured limit and path, not truncated without notice.

### 8.3 Keyboard

Arrows scroll; Page/Home/End follow viewer semantics; `W` toggles wrap; `L` toggles line numbers; `[`/`]` move between annotations; Backspace returns to the lesson at the example block. During any text-entry dialog these letters remain text, not shortcuts.

## 9. Exercise interface

### 9.1 Common states

Every exercise page has an explicit state machine:

`Overview → Answering/Workspace ready → Checking/Running → Result`, with `Cancelled`, `Setup error`, and `Content error` where applicable. Route changes do not erase an answer; starting a new run invalidates older operation IDs.

The header shows exercise ID, type, related lesson, attempt count, and previous best actual result. The prompt/rubric remains accessible while answering/running. A bottom output/status region distinguishes learner result from application error.

### 9.2 Knowledge checks and prediction

Multiple-choice options are full text rows with a geometric selection marker and letter label. Prediction/trace answers use a bounded native text-entry control with rune editing, left/right/home/end, backspace/delete, selection only if implemented fully, and visible capacity/error state. Enter submits only when valid; Ctrl/Shift+Enter behavior must not be invented for multiline input. Explanations appear after actual grading. Retry resets the current answer but retains attempt history.

### 9.3 Native code exercises without a fake IDE

P9 Academy does not require implementing a general text editor. For build/project exercises the screen shows:

- workspace path and source file list;
- starter/source viewer with Reload from disk;
- exact native target/action to be run and security notice;
- `Open in editor` through verified plumb integration, plus a visible manual fallback: “Edit this path in Acme/sam, return, choose Reload”;
- `Run`, `Cancel` while active, `Clean` only with confirmed workspace scope;
- output pane and final result category.

This is a deliberate native workflow, not a missing web code-editor feature. Single-line/small `edit` exercises may use the bounded in-app field where practical. No Run button exists before M5.

### 9.4 Running and results

Wide layout divides source/workspace and output roughly 55/45 with a draggable or keyboard-adjustable split; Compact uses `Source` and `Output` subroutes while a persistent `Running` indicator remains visible. Output preserves stdout/stderr as combined ordered runner data only if the implementation truly combines them; otherwise label channels honestly.

Result panels use explicit categories: `Passed`, `Build failed`, `Tests failed`, `Timed out`, `Cancelled`, `Setup error`, `Internal error`. Show real child status where available and output-truncation notices. Color never turns an output string containing “ok” into a pass. The learner can always open the workspace manually and reproduce the target.

## 10. Search

### 10.1 Entry and editor

`/` opens Search from non-editing views and focuses the query. Wide Search has query/header, filter rail or contextual column, and result list. Compact order is query → Filters disclosure → results. The editor supports rune input, cursor movement, backspace/delete, Home/End, Escape to clear/leave according to a visible state rule, and Enter to execute. Search on each keystroke is optional only after measurement; default is explicit Enter plus a `Search` action.

### 10.2 Results

Each result displays type (`Lesson`, `Example`, `Exercise`), course/lesson context, title, matched field, and a real snippet with matched terms emphasized. Score numbers are diagnostic-only and hidden by default. Result ordering is deterministic as specified in `SPEC.md`.

Filters include scope, course, and difficulty; `Clear` restores all. Empty query shows instructions and actual bookmarks/recent destinations, not canned popular topics. No results shows the query, active filters, and correction actions. Index construction has a real busy state if nontrivial; if synchronous and brief, no fake progress bar is shown.

Opening a result pushes its deep-link route and preserves the query/results scroll for Back.

## 11. Guided interactive components

Guided models appear inline in lessons or full-screen for small windows. Each has:

- title and `Guided model` label;
- current state diagram drawn with native geometry/text;
- legal actions (`Step`, named operation, `Reset`, optional `Auto-step`);
- event/trace log derived from actual transitions;
- current objective and authored explanation;
- keyboard equivalents and no drag-only requirements.

Models include memory cells/pointers, arrays, descriptor tables, process trees, namespace unions, scheduler queues, and draw rectangles. Model state survives ordinary redraw/resize but resets only on explicit Reset or content reload with confirmation if modified. Auto-step uses a worker timer message and stops on route change, user step, or reduced-motion setting. Guided model transitions are never labeled as compiler execution.

## 12. Settings and diagnostics

Settings is a categorized single scroll page, not nested modal windows:

1. **Appearance:** Light paper, Dark instrument, High contrast; optional interface/code/title font paths; Apply with live valid fallback.
2. **Behavior:** reduced motion, source wrap default, line numbers, restore last route, confirm destructive actions.
3. **Storage:** actual state directory, last successful snapshot generation if known, Save now, Reset progress with confirmation.
4. **Content:** actual content root, format/release identity, lesson/example counts, Reload, validation errors.
5. **Shortcuts:** complete contextual keyboard reference.
6. **About:** offline/native statement, project version/content version, reference document names.

Changes are not marked Saved until persistence succeeds. Invalid font paths preserve the current usable font and display `%r`/path. Reset progress requires a modal containing the exact scope and leaves settings intact. Content root changes are command-line/development configuration unless a complete safe reload UI is implemented; do not show an editable path that does nothing.

## 13. Dialogs, notices, and focus rules

- Confirmations are application-drawn modal panels centered within the current `screen`, with a solid contrasting backdrop and explicit action buttons. They are not new `rio` windows.
- While modal, mouse/keyboard input outside is ignored except documented Cancel; Tab cycles only modal controls. Escape cancels; Enter activates the safe/default action only when clearly intended. Destructive confirmation is never preselected.
- Notices have three levels: information (auto-expiring only if nonessential), warning (persistent until state resolves/dismiss), and error (persistent until acknowledged). A screen reader is not assumed; all notices are text.
- Busy operations never display invented percentages. Use `Running`, elapsed time only if measured with a verified clock, output activity, and Cancel.
- Menu behavior uses native `Menu`/`menuhit` where it fits the threaded model; otherwise application-drawn full route lists follow the same hit/focus rules. Button-2 and button-3 menu roles are documented consistently.

## 14. Keyboard and mouse specification

### 14.1 Global keyboard map outside text editing

| Key/action | Result |
|---|---|
| Delete | Clean application quit, after worker cancellation/save handling |
| `?` | Shortcut/help route |
| `/` | Search, once implemented |
| `1`, `2`, `3`, `4` | Dashboard, Courses, Search, Settings for visible implemented routes |
| Backspace | Back; never used to delete model data outside an editor |
| Tab / Shift+Tab | Next/previous focus target, using verified key representation |
| Arrow keys | Move selection or scroll, according to focused region |
| Enter | Activate/open/submit current control |
| Page Up / Page Down | Scroll focused viewport by 85% |
| Home / End | Start/end of focused list/document |
| Space | Page down in reader; select/toggle in a focused option |
| `B` | Toggle bookmark on lesson/result where supported |
| `M` | Mark current lesson complete/open, with immediate real status |
| `W`, `L` | Wrap and line numbers in source viewer |
| Escape | Close modal/menu, leave search editing, or Back from secondary panel |

Exact rune/key constants come from installed `keyboard.h` and `keyboard(2)`; the table is semantic, not permission to guess numeric values. Shortcuts are ignored while typing except documented editor navigation and Escape.

### 14.2 Mouse

- **Button 1:** select, activate on release in same control, drag scrollbar/splitter, place text cursor where editing exists.
- **Button 2:** context menu for current course/lesson/example/exercise; no essential action is exclusive to it.
- **Button 3:** application navigation/commands menu where it does not conflict with `rio`; all entries also available through Routes/Commands.
- **Wheel:** vertical scroll after local 9front verification; Shift+wheel may horizontal-scroll source only if tested. Keyboard and visible scrollbar remain complete alternatives.
- Press-drag-release outside cancels activation. Dragging beyond a scrollbar clamps and continues until release; route changes during drag cancel the drag.

No hover-only help or actions. Pointer movement with zero buttons may update a focus preview only if it does not steal keyboard focus.

## 15. Drawing and implementation plan

### 15.1 Frame order

The single UI proc draws:

1. `paper` across `screen->r` using a replicated solid image.
2. Navigation/shell panels and rules.
3. Main header and context column.
4. Current view background and only visible laid-out blocks/rows.
5. Scrollbars and focus/selection markers.
6. Bottom status/commands.
7. Modal/menu overlays last.
8. Flush when needed; input waiting commonly flushes as documented, but explicit flushing is used where the event path does not guarantee visibility.

M1 uses full redraw and no off-screen frame. Cache only static wrapped-layout results keyed by lesson ID, content generation, width, and font generation. Any key change invalidates the cache.

### 15.2 Native primitive mapping

| UI need | Native approach |
|---|---|
| Solid panels/progress | `draw` from replicated one-pixel `Image` values |
| Rules/focus | `line`, `border`, or narrow filled rectangles |
| Text | `string`/`stringbg`; rune/counted variants as needed |
| Measurement | `stringsize`, `stringwidth`, `Font.height/ascent` |
| Geometry | `Rect`, `Pt`, `Dx`, `Dy`, rectangle/point helpers |
| Scrolling content | Recomputed block rectangles plus clipping; only visible blocks drawn |
| Menus | Native `Menu`/threaded `menuhit` where compatible, or drawn route lists |
| Resize | Mouse resize channel → `getwindow(..., Refnone)` → full reflow |
| Shutdown | Close input/workers, free owned fonts/images/models, `closedisplay`, thread exit |

**[OPEN] Clipping:** verify `replclipr`/destination `clipr` behavior for the window and nested viewports on the target. A UI clip wrapper must save/restore state strictly. If direct window clipping is unsuitable, draw scrolling content into an owned off-screen `Image` and composite its visible rectangle. Do not use private `_string` merely to obtain clipping.

### 15.3 Text layout

A pure layout layer accepts text, font-measure callbacks or concrete measured font data, available width, and block style; it emits positioned lines and content height. Console tests can use fixed synthetic widths, while integration tests use actual fonts. Layout never calls file I/O or mutates lesson content.

Code and prose use separate block measurers. Vertical layout is linear in visible document blocks; caching is optional. Horizontal hit testing maps mouse positions to line/block IDs after subtracting scroll offset. Ellipsis helpers decode UTF safely and never leave a partial rune in a constructed UTF string.

### 15.4 Resource ownership

- UI context owns palette images and any fonts opened by path.
- Global default `font` is borrowed; do not call `freefont` on it as if owned.
- Optional off-screen images are recreated after relevant display/size changes and freed exactly once.
- Views do not retain `Image *` across display reinitialization unless UI context explicitly preserves validity.
- Mouse/keyboard controllers have one initialization and one shutdown owner.
- No allocation in low-level draw primitives if a stack rectangle or precomputed value suffices; allocation failure in layout produces a visible recoverable view error where possible.

## 16. Transition, busy, empty, and failure inventory

Every view must implement these states where applicable:

| View | Empty | Busy | Recoverable failure | Success detail |
|---|---|---|---|---|
| Dashboard | First run gives real first lesson; no bookmarks explains action | None in M1; real load state if needed | Content/state warning strip | Continue/progress computed from records |
| Courses | No installed courses gives content path help | Catalog load state | Invalid course reference lists diagnostic | Filters and selection are real |
| Lesson | No body blocks is content error | Lesson load state | Path+line panel, Back/Reload | Anchor, completion, next navigation |
| Example | Explicit zero-byte state | Source load state | Missing/limit/read error | Exact disk source and annotations |
| Search | Instructions for empty query; no-match state | Real index build only | Per-file warning, valid results retained | Ranked deep links/snippets |
| Exercise | Prompt/setup instructions | Real checking/running state | Setup/build/test/timeout/cancel categories | Attempt persisted with truthful result |
| Settings | Defaults on first run | Save/validate only while occurring | Invalid field and save error, old value retained | Actual live appearance/behavior |

No spinner runs without work, no percentage advances on a timer, and no canned output is shown as a native run.

## 17. UI acceptance checklist

### Milestone 1

- [ ] Dashboard/Courses/Lesson render using only local data and the global native font.
- [ ] Mouse and keyboard can launch, navigate, open every seed lesson, scroll, go Back, and Quit.
- [ ] Resize reconnects with `getwindow`, redraws all content, and never leaves stale hit rectangles.
- [ ] Wide, Medium, Compact, and Tiny safeguard preserve primary content and Back/Quit.
- [ ] Large configured `$font` causes metric-driven compaction rather than clipping.
- [ ] Empty, malformed, missing, and over-limit content have visible path-specific states.
- [ ] No Search/Settings/Exercise controls are visible before their real milestones.

### Final release

- [ ] All six resolutions and large-font variants pass every screen, modal, menu, and editor test.
- [ ] Full keyboard-only course completion path exists, including guided models and native-run controls.
- [ ] Three-button and wheel mouse behavior is tested; alternatives work without those buttons.
- [ ] Progress, search, settings, examples, exercises, and deep links reflect actual model/file/process state.
- [ ] Repeated resizing, cache eviction, content reload, output flood, cancellation, and quit-while-running leave no stale drawing, stale result, or resource leak.
- [ ] The interface remains recognizably native: no browser chrome, fake window manager, remote dependency, or ornamental animation obstructing learning.
