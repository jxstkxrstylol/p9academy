# P9 Academy — CURRICULUM.md

## 1. Curriculum contract

This is the normative syllabus for the final application: **12 courses, 72 lessons, 12 course projects, and an advanced capstone**. It teaches native Plan 9 C on 9front, not ISO C with renamed examples. Runtime lesson records must preserve the stable IDs used here.

Every lesson specifies title, difficulty, prerequisites, learning objectives, explanation topics, code example descriptions, practical exercises, and expected outcomes. Effort values are author estimates, not measured user time. Difficulty values are `introductory`, `developing`, `intermediate`, `advanced`, or `capstone`, matching `SPEC.md`.

### Learning rules

- Read the target system's local manual page beside each lesson. Web material is supplemental.
- Examples must compile with the documented native toolchain before being marked buildable.
- “Predict” and “trace” exercises use authored answers; “build” exercises run real tools and tests.
- No project requires a network service unless its lesson explicitly teaches networking; tests use local fixtures wherever possible.
- A learner may inspect any lesson, but the recommended route follows prerequisites. The application must not erase progress when a learner studies out of order.
- Source examples are described here, not supplied as Stage 1 application code.

## C01 — Orientation and the First Native Program

**Course prerequisite:** none  
**Course outcome:** explain the native programming environment and independently build, run, inspect, and diagnose a small command.  
**Course project:** C01.l05, `p9info`.

### C01.l01 — Plan 9 Is a Different Programming Environment
- **Difficulty / effort:** introductory / 35 minutes.
- **Prerequisites:** none.
- **Learning objectives:** distinguish native Plan 9 C from ISO/POSIX C; identify files, namespaces, `rio`, `rc`, Acme/sam, manual sections, and per-process resources.
- **Explanation topics:** the everything-is-a-file interface as a design model rather than a slogan; `/bin` unions; `$objtype`, `$home`, and `$user`; terminal versus CPU server; why APE is excluded from this course; how to use `man`, source, and examples together.
- **Code example descriptions:** `c01.l01.envmap`, a read-only native program that prints selected environment values and labels each as bytes/files rather than Unix emulation; `c01.l01.nsdemo`, a short accompanying `rc` session transcript showing how the visible `/bin` is assembled.
- **Practical exercises:** `c01.l01.ex01` (check) classify native Plan 9, APE, and Linux-specific examples; `c01.l01.ex02` (edit) create a personal environment map listing local manual paths, source paths, compiler names, and one question to verify.
- **Expected outcomes:** the learner can locate native documentation, explain why POSIX assumptions fail, and identify the architecture-specific tools used on their machine.

### C01.l02 — A Real Native Hello Program
- **Difficulty / effort:** introductory / 40 minutes.
- **Prerequisites:** C01.l01.
- **Learning objectives:** read the structure of a minimal native program; explain include order, entry point, formatted output, and exit status.
- **Explanation topics:** `<u.h>` before `<libc.h>`; `void main`; `print` versus `printf`; `nil`; `exits(nil)` and nonempty status strings; UTF source text; why returning an integer from `main` is not the native convention.
- **Code example descriptions:** `c01.l02.hello`, the smallest complete native greeting with success termination; `c01.l02.helloargs`, a variation that prints its argument count and arguments without yet introducing option macros.
- **Practical exercises:** `c01.l02.ex01` (predict) choose the output and `$status` for success and failure variants; `c01.l02.ex02` (build) modify the greeting to include a UTF rune, compile it natively, run it, and verify both exit statuses.
- **Expected outcomes:** the learner can explain every line of a small native program and produce a meaningful exit status.

### C01.l03 — Compilers, Objects, Loaders, and `mk`
- **Difficulty / effort:** introductory / 50 minutes.
- **Prerequisites:** C01.l02.
- **Learning objectives:** compile and link without hiding the two stages; use `$objtype` and a small `mkfile`; interpret object and executable names.
- **Explanation topics:** `6c`/`6l` and `8c`/`8l` examples; `.6`/`.8` objects; `/\$objtype/mkfile`; `$CC`, `$LD`, `$O`; header/library search and `#pragma lib`; `rc` recipes; warning and format checks; clean versus install targets.
- **Code example descriptions:** `c01.l03.twofiles`, two native source files with a public prototype, compiled separately and linked together; `c01.l03.mkfile`, an annotated native build file demonstrating dependencies and architecture variables.
- **Practical exercises:** `c01.l03.ex01` (trace) order source, object, loader, and executable artifacts; `c01.l03.ex02` (build) introduce a missing prototype and a stale dependency, diagnose both, then repair the declarations and `mkfile`.
- **Expected outcomes:** the learner can predict which files `mk` rebuilds and can perform the equivalent compiler/loader steps manually.

### C01.l04 — Errors Are Values, Strings, and Control Flow
- **Difficulty / effort:** introductory / 45 minutes.
- **Prerequisites:** C01.l03.
- **Learning objectives:** check native return values correctly; use `errstr`, `%r`, `werrstr`, and `sysfatal` appropriately; distinguish expected failure from programmer failure.
- **Explanation topics:** `-1` and nil error returns; descriptor zero is valid; `ERRMAX`; consuming versus preserving the error string; contextual diagnostics; empty versus nonempty process status; avoiding `perror` habits when `%r` is clearer.
- **Code example descriptions:** `c01.l04.openmiss`, a program that attempts to open a caller-named file and reports path plus `%r`; `c01.l04.libraryerr`, two functions showing how a low-level error gains context without being swallowed.
- **Practical exercises:** `c01.l04.ex01` (check) identify incorrect descriptor and nil checks; `c01.l04.ex02` (build) create success, missing-file, and permission-denied runs and verify messages and `$status`.
- **Expected outcomes:** the learner can write failures that are actionable and can preserve native error information across an abstraction boundary.

### C01.l05 — Project: `p9info`, an Inspectable Native Command
- **Difficulty / effort:** developing / 90 minutes.
- **Prerequisites:** C01.l01–C01.l04.
- **Learning objectives:** integrate environment access, output, errors, source decomposition, and `mk`; document a program so another beginner can reproduce it.
- **Explanation topics:** minimal command design; `getenv` and missing values; standard output versus standard error; testable success/failure paths; source comments that explain why; manual-page reading notes.
- **Code example descriptions:** `c01.l05.p9info`, a complete reference project that prints user, home, object type, and current argument values with well-defined missing-environment behavior; `c01.l05.p9info-tests`, a native test script exercising normal and missing-environment cases.
- **Practical exercises:** `c01.l05.ex01` (project) implement the command before comparing the reference, add one verified field, and write its `mkfile`; `c01.l05.ex02` (project) perform a clean build, induce one failure, record `$status`, and explain each source line aloud or in notes.
- **Expected outcomes:** the learner has independently produced a native command, build rules, diagnostics, and reproducible tests; C02 is unlocked in the recommended route.

## C02 — Values, Types, Operators, and Text

**Course prerequisite:** C01.l05  
**Course outcome:** choose native types deliberately, reason about representation and conversions, and format values without hiding overflow or encoding issues.  
**Course project:** C02.l05, `unitq`.

### C02.l01 — Native Scalar Types and Representation
- **Difficulty / effort:** introductory / 50 minutes.
- **Prerequisites:** C01.l05.
- **Learning objectives:** use native integer, character, pointer-sized, and 64-bit types; distinguish type width, signedness, and textual representation.
- **Explanation topics:** `uchar`, `ushort`, `uint`, `ulong`, `vlong`, `uvlong`, `uintptr`, `Rune`; `sizeof`; architecture-dependent definitions in `u.h`; object representation versus value; why a rune count is not a byte count.
- **Code example descriptions:** `c02.l01.typesizes`, a diagnostic program printing `sizeof` results and values using correct native formats; `c02.l01.uvlong`, examples of conversion boundaries and explicit casts with explanatory output.
- **Practical exercises:** `c02.l01.ex01` (predict) determine which declarations are appropriate for byte counts, file offsets, descriptors, and runes; `c02.l01.ex02` (build) run the size survey on the target and record which results are architecture facts rather than universal constants.
- **Expected outcomes:** the learner can select native types from API documentation and avoid hard-coding amd64 assumptions.

### C02.l02 — Integer Conversion, Limits, and Checked Arithmetic
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C02.l01.
- **Learning objectives:** recognize implicit conversion and overflow hazards; design checked addition/multiplication for size calculations.
- **Explanation topics:** promotion and conversion; signed versus unsigned comparisons; wraparound and undefined/implementation-sensitive behavior; overflow checks before allocation; correct native format flags for 64-bit values; zero and boundary cases.
- **Code example descriptions:** `c02.l02.checkedsize`, helper functions that validate element-count × element-size before returning a required allocation size; `c02.l02.conversions`, small contrasting cases with expected results derived on the target.
- **Practical exercises:** `c02.l02.ex01` (trace) evaluate boundary cases including zero, maximum accepted count, and overflowing count; `c02.l02.ex02` (build) add table-driven tests proving rejection occurs before allocation.
- **Expected outcomes:** the learner can write size calculations that fail explicitly instead of producing undersized buffers.

### C02.l03 — Operators, Bit Masks, and Native Flags
- **Difficulty / effort:** developing / 50 minutes.
- **Prerequisites:** C02.l02.
- **Learning objectives:** use precedence and bitwise operations accurately; interpret native flag sets such as open and directory modes.
- **Explanation topics:** arithmetic/bitwise/logical distinction; shifts and signed operands; `DMDIR`, `DMAPPEND`, `DMEXCL`, permission bits, `OREAD`/`OWRITE`/`ORDWR` and combinable flags; parentheses and native style.
- **Code example descriptions:** `c02.l03.modebits`, a formatter that turns a supplied mode into named native flags and octal permissions; `c02.l03.flagcheck`, table-driven examples distinguishing access mode from orthogonal flags.
- **Practical exercises:** `c02.l03.ex01` (predict) decode several modes and flag combinations; `c02.l03.ex02` (build) extend the formatter and test each bit independently plus meaningful combinations.
- **Expected outcomes:** the learner can read native mode tests without confusing bitwise and logical operators.

### C02.l04 — Floating Point, Characters, and Exact Comparisons
- **Difficulty / effort:** developing / 50 minutes.
- **Prerequisites:** C02.l02.
- **Learning objectives:** reason about floating-point approximation; distinguish byte characters, rune constants, and numeric values.
- **Explanation topics:** `double` calculations; comparison tolerance appropriate to a problem; NaN/infinity only as documented on the target; `%f`/`%e`/`%g`; `%c` versus `%C`; character constants and UTF input; avoiding floating point for file offsets and counts.
- **Code example descriptions:** `c02.l04.approx`, a measurement example showing why selected decimal values do not compare exactly; `c02.l04.runes`, output of byte and rune values with correct conversions and a discussion of encoding.
- **Practical exercises:** `c02.l04.ex01` (check) choose exact, tolerant, or inappropriate comparisons for given domains; `c02.l04.ex02` (build) write a small table of formatted numeric/rune values and validate it against `print(2)` and `rune(2)`.
- **Expected outcomes:** the learner can choose a numeric representation appropriate to the data and explain text output at the rune/byte boundary.

### C02.l05 — Project: `unitq`, a Checked Value Converter
- **Difficulty / effort:** developing / 110 minutes.
- **Prerequisites:** C02.l01–C02.l04.
- **Learning objectives:** combine types, parsing boundaries, arithmetic checks, flags, and output formatting in a useful native command.
- **Explanation topics:** defining accepted units and ranges; integer-only conversion where possible; handling malformed arguments without silent saturation; reproducible usage text; tests at domain boundaries.
- **Code example descriptions:** `c02.l05.unitq`, a reference converter supporting a small fixed set of byte/time/angular units with documented precision; `c02.l05.unitq-tests`, cases for zero, negative values where legal, overflow, unknown units, and UTF usage output.
- **Practical exercises:** `c02.l05.ex01` (project) implement conversion as separately testable functions and a thin command layer; `c02.l05.ex02` (project) add one unit family without duplicating arithmetic checks and demonstrate rejection of overflow.
- **Expected outcomes:** the learner can build a typed, tested command whose numeric failures are intentional and visible.

## C03 — Control Flow and Functions

**Course prerequisite:** C02.l05  
**Course outcome:** decompose native programs into clear functions and process real input with explicit control flow.  
**Course project:** C03.l06, `bytecount`.

### C03.l01 — Conditions, Truth, and Deliberate Branches
- **Difficulty / effort:** introductory / 45 minutes.
- **Prerequisites:** C02.l05.
- **Learning objectives:** write clear branch conditions; distinguish error, EOF, and valid zero; simplify nested decision logic.
- **Explanation topics:** native boolean conventions; comparison against nil/negative values; switch constraints; early returns for errors; avoiding assignment-in-condition accidents; preserving `errstr` across branch cleanup.
- **Code example descriptions:** `c03.l01.classify`, a function classifying native read results into data, EOF, and error; `c03.l01.branches`, equivalent nested and early-return versions for readability review.
- **Practical exercises:** `c03.l01.ex01` (predict) trace return categories for positive, zero, and negative reads; `c03.l01.ex02` (edit) refactor a nested classifier without changing its tests or error text.
- **Expected outcomes:** the learner can express all result categories exactly once and avoid treating EOF as failure.

### C03.l02 — Loops, Bounds, and Termination
- **Difficulty / effort:** introductory / 50 minutes.
- **Prerequisites:** C03.l01.
- **Learning objectives:** select loop structure from the invariant; handle short I/O and boundary indexes; prove termination.
- **Explanation topics:** `for`, `while`, and infinite event/read loops; off-by-one prevention; loop invariants; `break`/`continue` used sparingly; short reads/writes; counters with native types.
- **Code example descriptions:** `c03.l02.copyloop`, a byte copier that checks every read/write and handles short operations; `c03.l02.tablewalk`, bounded traversal with an explicitly stated index invariant.
- **Practical exercises:** `c03.l02.ex01` (trace) track offsets across short I/O fixtures; `c03.l02.ex02` (build) create fixtures for empty input, short reads, write failure, and exact buffer multiples.
- **Expected outcomes:** the learner can state why each loop terminates and why no byte or element is skipped.

### C03.l03 — Functions, Prototypes, and Module Boundaries
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C03.l02.
- **Learning objectives:** define ANSI-style prototypes; design small function contracts; separate public and private declarations.
- **Explanation topics:** required prototypes; `void` parameter lists; `static`; header ownership; input/output parameters; returning status versus result; `USED` for intentionally unused values; avoiding hidden global dependencies.
- **Code example descriptions:** `c03.l03.statsmod`, a two-file module with one public structure-free API and private helpers; `c03.l03.badproto`, a compile-failure fixture showing what the native compiler rejects.
- **Practical exercises:** `c03.l03.ex01` (check) identify missing prototypes and accidental external symbols; `c03.l03.ex02` (build) split a monolithic program and prove behavior is unchanged with the same input tests.
- **Expected outcomes:** the learner can navigate a multi-file native program and justify every externally visible function.

### C03.l04 — Native Command-Line Arguments
- **Difficulty / effort:** developing / 50 minutes.
- **Prerequisites:** C03.l03.
- **Learning objectives:** parse flags with native macros; produce consistent usage errors; separate options from remaining operands.
- **Explanation topics:** `ARGBEGIN`/`ARGEND`; `ARGF`/`EARGF` as documented; `argv0`; `argc`/`argv` after processing; usage exits; avoiding ad hoc Unix `getopt` assumptions; testable option tables.
- **Code example descriptions:** `c03.l04.argdemo`, a command with boolean and value-taking options plus operands; `c03.l04.argmatrix`, a transcript covering missing values, unknown flags, and operand boundaries.
- **Practical exercises:** `c03.l04.ex01` (predict) determine remaining arguments after valid and invalid option lists; `c03.l04.ex02` (build) add an option and tests without bypassing the native macros.
- **Expected outcomes:** the learner can implement idiomatic option handling and helpful nonzero-status usage failures.

### C03.l05 — Recursion, Decomposition, and Testable Logic
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C03.l03.
- **Learning objectives:** recognize when recursion clarifies a problem; separate computation from I/O; construct table-driven tests.
- **Explanation topics:** base and recursive cases; input-size limits; stack considerations; iteration alternatives; pure transformations; dependency injection through ordinary parameters rather than frameworks.
- **Code example descriptions:** `c03.l05.recwalk`, recursive and iterative versions of a bounded hierarchy calculation; `c03.l05.testtable`, native test cases with expected value and expected error category.
- **Practical exercises:** `c03.l05.ex01` (trace) complete call traces and identify the invariant; `c03.l05.ex02` (build) convert one recursive routine to iteration and show both pass identical boundary tests.
- **Expected outcomes:** the learner can choose recursion intentionally and test logic without a graphical or shell harness.

### C03.l06 — Project: `bytecount`, a Modular Text Statistics Command
- **Difficulty / effort:** developing / 120 minutes.
- **Prerequisites:** C03.l01–C03.l05.
- **Learning objectives:** integrate robust I/O loops, options, functions, and tests; state precisely which counts are bytes and which are ASCII-oriented.
- **Explanation topics:** lines/words/bytes definitions; stream processing with bounded memory; file operands and standard input; per-file and total errors; honest UTF limitations reserved for C04.
- **Code example descriptions:** `c03.l06.bytecount`, a modular native counter with explicit byte/line/ASCII-word semantics; `c03.l06.bytecount-tests`, empty, newline-free, blank-heavy, missing-file, and short-I/O fixtures.
- **Practical exercises:** `c03.l06.ex01` (project) implement the command and independently write its counting invariant; `c03.l06.ex02` (project) add a totals option and ensure one unreadable operand neither disappears nor prevents valid later operands from being reported.
- **Expected outcomes:** the learner has a reusable control-flow/module foundation and a precise utility ready for rune-aware enhancement.

## C04 — Arrays, Strings, and UTF

**Course prerequisite:** C03.l06  
**Course outcome:** manipulate bounded arrays and native strings while respecting the difference between bytes and runes.  
**Course project:** C04.l06, `runetable`.

### C04.l01 — Arrays, Indexes, and Compile-Time Extents
- **Difficulty / effort:** introductory / 45 minutes.
- **Prerequisites:** C03.l06.
- **Learning objectives:** use fixed arrays safely; calculate extents with `nelem`; distinguish array size from initialized/content length.
- **Explanation topics:** contiguous storage; index types; array parameters and decay preview; initializers; native designated index forms; sentinels versus explicit lengths; no bounds-checking illusion.
- **Code example descriptions:** `c04.l01.samples`, bounded aggregation over an array using `nelem`; `c04.l01.partinit`, initializers demonstrating zeroed and explicitly selected elements.
- **Practical exercises:** `c04.l01.ex01` (predict) identify valid indexes and `sizeof`/`nelem` results; `c04.l01.ex02` (build) add empty, full, and partially initialized array tests.
- **Expected outcomes:** the learner can iterate exactly the intended elements and explain when an array expression becomes a pointer.

### C04.l02 — Native Strings and Bounded Construction
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C04.l01.
- **Learning objectives:** manage NUL-terminated byte strings; use bounded native construction; detect truncation and destination-size errors.
- **Explanation topics:** `strlen`, comparison/search routines from native headers; `snprint`/`seprint`/`smprint`; `sprint` deprecation; ownership of allocated formatted strings; embedded NUL; capacities in bytes.
- **Code example descriptions:** `c04.l02.pathbuild`, construction of bounded display paths with checked results; `c04.l02.truncate`, examples showing UTF-aware truncation and why byte capacity is not rune capacity.
- **Practical exercises:** `c04.l02.ex01` (check) choose safe functions for fixed, end-pointer, and allocated destinations; `c04.l02.ex02` (build) test exact-fit, one-byte-short, empty, and multibyte-boundary cases.
- **Expected outcomes:** the learner can build strings without overflow or silently split UTF output.

### C04.l03 — Runes, UTF, and Character-Oriented Iteration
- **Difficulty / effort:** developing / 65 minutes.
- **Prerequisites:** C04.l02.
- **Learning objectives:** decode and encode runes; count characters independently from bytes; handle malformed UTF deliberately.
- **Explanation topics:** `Rune`, `UTFmax`, `Runeself`, `Runesync`, `Runeerror`; `chartorune`, `runetochar`, `utflen`, `utfrune`; forward iteration and incomplete trailing sequences; not writing rune arrays as portable external data.
- **Code example descriptions:** `c04.l03.runewalk`, a decoder printing byte offset, rune value, and encoded length; `c04.l03.badutf`, fixtures containing valid multibyte, malformed, and truncated sequences.
- **Practical exercises:** `c04.l03.ex01` (trace) complete a byte/rune offset table; `c04.l03.ex02` (build) produce rune and byte counts for supplied files and document the selected malformed-input policy.
- **Expected outcomes:** the learner can process native UTF text without treating every byte as a character.

### C04.l04 — Fields, Tokens, and Ownership During Parsing
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C04.l02.
- **Learning objectives:** split input with native field/token helpers; identify destructive mutation and retained-pointer lifetimes.
- **Explanation topics:** `getfields`, `gettokens`, and `tokenize` as documented; maximum field arrays; delimiters and empty fields; modifying a buffer in place; copying data that must outlive the parse; rune-safe delimiters.
- **Code example descriptions:** `c04.l04.fields`, a parser for simple records showing input mutation and field-count limits; `c04.l04.fieldlife`, contrasting valid stack-scope use with an invalid retained pointer.
- **Practical exercises:** `c04.l04.ex01` (predict) determine tokens for repeated delimiters and overflow counts; `c04.l04.ex02` (build) parse fixture records and reject excess/missing fields without reading stale pointers.
- **Expected outcomes:** the learner can explain exactly which buffer owns each parsed field and when that field becomes invalid.

### C04.l05 — Lines, Dynamic Text, and Array/Buffer Boundaries
- **Difficulty / effort:** intermediate / 60 minutes.
- **Prerequisites:** C04.l03, C04.l04.
- **Learning objectives:** process arbitrarily sized input within explicit application limits; use allocated lines without losing ownership.
- **Explanation topics:** `Brdline` versus allocated `Brdstr`; `Blinelen`; delimiters and EOF; application line limits; accumulating arrays of strings; cleanup on partial parse failure.
- **Code example descriptions:** `c04.l05.lineload`, a bounded line reader that records source line numbers and frees every allocated line; `c04.l05.lineerrors`, fixtures for final unterminated lines, blank lines, huge lines, and read errors.
- **Practical exercises:** `c04.l05.ex01` (trace) assign ownership after every parse branch; `c04.l05.ex02` (build) add a maximum line/file policy and test cleanup after failure in record N.
- **Expected outcomes:** the learner can build a small robust text loader with explicit limits and complete cleanup.

### C04.l06 — Project: `runetable`, a Rune-Aware Table Utility
- **Difficulty / effort:** intermediate / 130 minutes.
- **Prerequisites:** C04.l01–C04.l05.
- **Learning objectives:** combine arrays, UTF, token ownership, and bounded output; upgrade `bytecount` concepts without ambiguous semantics.
- **Explanation topics:** display columns versus byte columns; rune widths are not assumed to be terminal cell widths; input schema; per-line diagnostics; deterministic alignment using measured rune counts, not graphical font claims.
- **Code example descriptions:** `c04.l06.runetable`, a utility that parses simple UTF tables and reports byte/rune/field statistics with safe truncation; `c04.l06.runetable-tests`, multilingual, malformed, blank, and oversized fixtures.
- **Practical exercises:** `c04.l06.ex01` (project) implement the utility and a golden test table; `c04.l06.ex02` (project) add a rune-aware summary to `bytecount` while retaining its original byte-oriented options.
- **Expected outcomes:** the learner can choose byte or rune semantics explicitly and write tests that expose accidental mixing.

## C05 — Pointers and Memory Management

**Course prerequisite:** C04.l06  
**Course outcome:** reason about addresses, ownership, allocation failure, growth, and native memory diagnostics.  
**Course project:** C05.l06, `p9buf`.

### C05.l01 — Addresses, Indirection, and Lifetime
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C04.l06.
- **Learning objectives:** read pointer declarations; distinguish pointer value, pointed-to value, and storage lifetime; recognize dangling pointers.
- **Explanation topics:** address/dereference operators; nil; automatic/static/allocated storage; returning pointers; pointer parameters for outputs; aliasing; native pointer formatting.
- **Code example descriptions:** `c05.l01.lifetimes`, annotated valid and deliberately invalid examples kept in separate nonexecuted fixtures; `c05.l01.swap`, output parameters and aliasing cases.
- **Practical exercises:** `c05.l01.ex01` (trace) draw memory at each statement; `c05.l01.ex02` (check) classify pointers as valid, nil, dangling, or indeterminate without running invalid examples.
- **Expected outcomes:** the learner can explain why a pointer is valid for a particular interval, not merely what address it prints.

### C05.l02 — Pointer Arithmetic and Array Relationships
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C05.l01.
- **Learning objectives:** relate array indexing to pointer arithmetic; use end-pointer iteration; avoid out-of-object arithmetic.
- **Explanation topics:** element-sized arithmetic; pointer subtraction and differences; `a+i` versus byte offsets; begin/end conventions; pointers to pointers for dynamic arrays; const-qualified intent without assuming native compiler enforcement.
- **Code example descriptions:** `c05.l02.endwalk`, equivalent index and end-pointer traversals; `c05.l02.byteview`, inspected object bytes used only for representation education, not type-punning production logic.
- **Practical exercises:** `c05.l02.ex01` (trace) compute element and byte offsets; `c05.l02.ex02` (edit) rewrite a parser using begin/end pointers and prove empty/singleton behavior.
- **Expected outcomes:** the learner can select clear pointer iteration without violating array boundaries.

### C05.l03 — Allocation, Zeroing, and Ownership
- **Difficulty / effort:** intermediate / 60 minutes.
- **Prerequisites:** C05.l01.
- **Learning objectives:** use `malloc`, `mallocz`, `calloc`, and `free`; handle null results; establish single-owner cleanup.
- **Explanation topics:** native allocator signatures; `malloc(0)` behavior; `free(nil)`; uninitialized versus zeroed memory; allocation tags conceptually; ownership transfer; partial initialization cleanup; no auto-`emalloc` abstraction until needed.
- **Code example descriptions:** `c05.l03.owner`, a small owner object with paired create/destroy functions; `c05.l03.failpath`, fault-injected setup failures showing cleanup of already-owned fields.
- **Practical exercises:** `c05.l03.ex01` (check) assign ownership at each call boundary; `c05.l03.ex02` (build) add deterministic allocation-failure injection and verify all partial states are released.
- **Expected outcomes:** the learner can state who frees every allocation and test that statement under failure.

### C05.l04 — Reallocation and Growable Arrays
- **Difficulty / effort:** intermediate / 65 minutes.
- **Prerequisites:** C05.l02, C05.l03.
- **Learning objectives:** grow arrays without losing the original pointer; choose capacity policies; preserve invariants after failure.
- **Explanation topics:** `realloc` special cases; temporary result pointer; count/capacity invariant; geometric versus exact growth; multiplication overflow; pointers invalidated by movement; shrinking policy.
- **Code example descriptions:** `c05.l04.grow`, a growable integer array with checked capacity changes; `c05.l04.growthtrace`, a guided model of pointer/capacity transitions including simulated allocation failure.
- **Practical exercises:** `c05.l04.ex01` (trace) update pointer/count/capacity through growth and failure; `c05.l04.ex02` (build) test zero initial capacity, maximum capacity, append failure, and iteration after movement.
- **Expected outcomes:** the learner can implement growth without leaks, stale pointers, or invariant damage.

### C05.l05 — Memory Diagnostics and Defensive Interfaces
- **Difficulty / effort:** intermediate / 60 minutes.
- **Prerequisites:** C05.l03.
- **Learning objectives:** detect memory defects with native facilities; design interfaces that expose misuse early.
- **Explanation topics:** `poolcheck(mainmem)`, `POOL_NOREUSE`, allocator tags, `leak(1)`, Acid/trump references; assertions for internal invariants; canaries only as test fixtures; sanitizers are not assumed to exist.
- **Code example descriptions:** `c05.l05.pooldemo`, an intentionally defective test-only program and its corrected counterpart; `c05.l05.leakhunt`, a documented native diagnostic session with expected categories rather than revision-specific output wording.
- **Practical exercises:** `c05.l05.ex01` (build) reproduce and repair use-after-free, overrun, double-free, and leak fixtures independently; `c05.l05.ex02` (edit) add ownership assertions without converting recoverable user input errors into aborts.
- **Expected outcomes:** the learner can use native diagnostics to locate memory defects instead of guessing from crashes.

### C05.l06 — Project: `p9buf`, a Tested Growable Buffer
- **Difficulty / effort:** intermediate / 150 minutes.
- **Prerequisites:** C05.l01–C05.l05.
- **Learning objectives:** build a reusable buffer API with explicit ownership, bounded growth, and fault-tested cleanup.
- **Explanation topics:** data/length/capacity invariants; append/reserve/reset/free contracts; binary versus NUL-terminated views; integer overflow; allocation failure injection; documentation as part of the interface.
- **Code example descriptions:** `c05.l06.p9buf`, a small two-file growable byte buffer module; `c05.l06.p9buf-tests`, unit tests covering all growth, append, reset, and failure paths.
- **Practical exercises:** `c05.l06.ex01` (project) implement the module and use it to load bounded lesson-like text; `c05.l06.ex02` (project) extend it with rune-aware line iteration without exposing internal capacity ownership.
- **Expected outcomes:** the learner owns a comprehensible memory module suitable for later content parsing and search work.

## C06 — Structures and Data Structures

**Course prerequisite:** C05.l06  
**Course outcome:** model native records and choose simple data structures with explicit invariants and ownership.  
**Course project:** C06.l06, `recordex`.

### C06.l01 — Structures, Typedefs, and Record Ownership
- **Difficulty / effort:** developing / 55 minutes.
- **Prerequisites:** C05.l06.
- **Learning objectives:** declare native structures and matching typedefs; distinguish value and pointer semantics; design create/destroy contracts.
- **Explanation topics:** tags/members; copying structures containing pointers; shallow versus deep copies; alignment and `sizeof`; public versus private representations; structure tags in native style.
- **Code example descriptions:** `c06.l01.record`, an owned text record with value and allocated fields; `c06.l01.copykinds`, safe deep-copy and intentionally annotated shallow-copy demonstrations.
- **Practical exercises:** `c06.l01.ex01` (trace) identify shared allocations after different copies; `c06.l01.ex02` (build) implement clone/destroy and test that clones have independent lifetimes.
- **Expected outcomes:** the learner can copy records without accidental double ownership or hidden sharing.

### C06.l02 — Linked Lists and Self-Referential Structures
- **Difficulty / effort:** intermediate / 60 minutes.
- **Prerequisites:** C06.l01.
- **Learning objectives:** implement singly linked lists; maintain head/tail/next invariants; free partial lists correctly.
- **Explanation topics:** self-referential declarations; insertion/removal; pointer-to-pointer link updates; iteration and mutation; empty/singleton lists; when a dynamic array is simpler.
- **Code example descriptions:** `c06.l02.list`, an owned list with append, remove, find, and clear operations; `c06.l02.linktrace`, a guided pointer diagram for deletion at head/middle/tail.
- **Practical exercises:** `c06.l02.ex01` (trace) perform link updates before reading the reference; `c06.l02.ex02` (build) test all deletion positions and failure during list construction.
- **Expected outcomes:** the learner can reason about links independently and choose lists only when their tradeoffs help.

### C06.l03 — Dynamic Arrays of Records
- **Difficulty / effort:** intermediate / 60 minutes.
- **Prerequisites:** C05.l04, C06.l01.
- **Learning objectives:** store records contiguously; handle movement and nested ownership; sort/search with deterministic ordering.
- **Explanation topics:** count/capacity per record array; `realloc` invalidating record pointers; stable IDs versus addresses; linear and binary search prerequisites; native sorting facilities only after checking the installed manual.
- **Code example descriptions:** `c06.l03.recordvec`, an owned dynamic record array with index-based references; `c06.l03.stale`, a guided demonstration of why a retained record pointer becomes invalid after growth.
- **Practical exercises:** `c06.l03.ex01` (check) choose IDs, indices, or pointers for several lifetimes; `c06.l03.ex02` (build) replace stale pointers with IDs and test forced reallocation.
- **Expected outcomes:** the learner can use contiguous storage without confusing position, identity, and address stability.

### C06.l04 — Hash Tables and Native Key Design
- **Difficulty / effort:** intermediate / 70 minutes.
- **Prerequisites:** C06.l02, C06.l03.
- **Learning objectives:** build a small chained hash table; define stable string hashing and equality; resize safely.
- **Explanation topics:** buckets and load factor; noncryptographic hash limitations; collision chains; owned keys versus borrowed keys; deterministic tests despite table layout; denial-of-service consideration for untrusted keys.
- **Code example descriptions:** `c06.l04.idtable`, a string-keyed table using owned IDs and list buckets; `c06.l04.collide`, fixtures forcing collisions without relying on randomized behavior.
- **Practical exercises:** `c06.l04.ex01` (trace) insert colliding records and resize by hand; `c06.l04.ex02` (build) test duplicate IDs, missing keys, removal, resize, and destruction.
- **Expected outcomes:** the learner can explain table performance and correctness without treating hashing as magic or cryptography.

### C06.l05 — Function Pointers and Narrow Generic Interfaces
- **Difficulty / effort:** advanced / 65 minutes.
- **Prerequisites:** C06.l01.
- **Learning objectives:** declare/call function pointers; use callbacks for comparison or visitation; constrain `void *` designs.
- **Explanation topics:** function type syntax; callback signatures; user context pointers; type erasure costs; native graphics error callbacks as a real use; avoiding a generic container framework.
- **Code example descriptions:** `c06.l05.visit`, record traversal with a callback and context; `c06.l05.compare`, interchangeable ordering functions with explicit total-order rules.
- **Practical exercises:** `c06.l05.ex01` (predict) parse callback declarations and invocation order; `c06.l05.ex02` (build) add reverse order and stable tie-breaking without changing storage code.
- **Expected outcomes:** the learner can use a small callback where it improves reuse and reject it where direct code is clearer.

### C06.l06 — Project: `recordex`, a Native Record Index
- **Difficulty / effort:** advanced / 170 minutes.
- **Prerequisites:** C06.l01–C06.l05.
- **Learning objectives:** integrate text loading, records, vector storage, ID lookup, ordering, and complete ownership.
- **Explanation topics:** file schema validation; duplicate IDs; stable identity after vector growth; hash index lifecycle; deterministic listing; query callbacks only where justified; failure rollback.
- **Code example descriptions:** `c06.l06.recordex`, a local record browser command with add/list/find/query operations; `c06.l06.recordex-tests`, malformed records, collisions, duplicates, growth, and leak checks.
- **Practical exercises:** `c06.l06.ex01` (project) implement the index using the learner's `p9buf`; `c06.l06.ex02` (project) add a second sort order and prove stored IDs and lookup results remain stable across growth.
- **Expected outcomes:** the learner can build and modify a real data-oriented native module rather than isolated structure demos.

## C07 — Plan 9 C Dialect and Craftsmanship

**Course prerequisite:** C06.l06  
**Course outcome:** read native system code fluently and make deliberate use—and deliberate avoidance—of dialect features.  
**Course project:** C07.l05, `nativefmt` refactor.

### C07.l01 — Anonymous Substructures and Native Initializers
- **Difficulty / effort:** advanced / 65 minutes.
- **Prerequisites:** C06.l06.
- **Learning objectives:** recognize unnamed substructures/unions and pointer promotion; use native compound/designated initializers accurately.
- **Explanation topics:** promoted members and ambiguity; typedef-tag access; native structure-valued expressions; index/member initializer forms; portability boundaries; examples in `draw.h` and system structures.
- **Code example descriptions:** `c07.l01.embed`, a geometry-like outer structure embedding an inner record and demonstrating member/pointer promotion; `c07.l01.initializers`, equivalent historical and `=` initializer spellings.
- **Practical exercises:** `c07.l01.ex01` (predict) resolve promoted members and identify ambiguous cases; `c07.l01.ex02` (build) simplify a native record initializer and compare generated behavior with table tests.
- **Expected outcomes:** the learner can read common native declarations without mistaking them for ISO C syntax.

### C07.l02 — The Native Preprocessor and Compiler Pragmas
- **Difficulty / effort:** advanced / 60 minutes.
- **Prerequisites:** C07.l01.
- **Learning objectives:** work within the simplified preprocessor; interpret library/source/vararg checking pragmas; replace conditional-compilation sprawl.
- **Explanation topics:** supported directives; why `#if` is not assumed; `#pragma lib` and `#pragma src`; architecture separation through files and `mk`; full preprocessor as a conscious exception; include order and search.
- **Code example descriptions:** `c07.l02.pragmas`, annotated native headers showing library metadata and checking declarations; `c07.l02.twoconfigs`, behavior selection through ordinary constants/functions rather than nested conditional blocks.
- **Practical exercises:** `c07.l02.ex01` (check) identify unsupported or unnecessary preprocessor patterns; `c07.l02.ex02` (edit) remove a conditional-compilation web while preserving tested behavior and readable build rules.
- **Expected outcomes:** the learner can make a small native module easier to compile, inspect, and port across Plan 9 architectures.

### C07.l03 — Native Style, API Shape, and System-Source Reading
- **Difficulty / effort:** intermediate / 55 minutes.
- **Prerequisites:** C06.l06.
- **Learning objectives:** apply `style(6)` meaningfully; read a system command from entry point to helpers; write idiomatic error-returning functions.
- **Explanation topics:** formatting and naming; declarations and automatic initialization convention; comments that explain why; small functions; `-1`/nil errors and `errstr`; reading nearby source before introducing abstractions.
- **Code example descriptions:** `c07.l03.readcmd`, a guided map through a short 9front command and its `mkfile`; `c07.l03.restyle`, a behavior-preserving before/after readability exercise.
- **Practical exercises:** `c07.l03.ex01` (edit) apply style without blindly reformatting dialect constructs; `c07.l03.ex02` (check) explain each function contract and ownership decision in the selected system command.
- **Expected outcomes:** the learner can approach unfamiliar native source with a repeatable reading method.

### C07.l04 — Cross-File Contracts, Headers, and Format Checking
- **Difficulty / effort:** advanced / 65 minutes.
- **Prerequisites:** C07.l02, C07.l03.
- **Learning objectives:** design stable native headers; enable compiler checking for variadic functions; prevent type/format drift.
- **Explanation topics:** one declaration per public function; `#pragma varargck` purpose and scope; compiler format warnings; native print flags versus ISO assumptions; header dependencies; avoiding unnecessary exposed internals.
- **Code example descriptions:** `c07.l04.checkedapi`, a small module with a variadic reporting function and corresponding compiler-check metadata; `c07.l04.formatbugs`, compile fixtures that demonstrate caught mismatches.
- **Practical exercises:** `c07.l04.ex01` (build) repair every warning without casts that merely silence the compiler; `c07.l04.ex02` (edit) narrow a public header and verify all dependent modules still build.
- **Expected outcomes:** the learner can use native compile-time checks as documentation and defect prevention.

### C07.l05 — Project: `nativefmt`, a Readability and Reliability Refactor
- **Difficulty / effort:** advanced / 140 minutes.
- **Prerequisites:** C07.l01–C07.l04.
- **Learning objectives:** refactor an intentionally Unix-flavored program into native form; preserve behavior through tests; explain every dialect choice.
- **Explanation topics:** replacing compatibility-layer assumptions; native output/status/errors; headers and build metadata; avoiding dialect features merely for novelty; review checklists and regression tests.
- **Code example descriptions:** `c07.l05.nativefmt`, before/after versions of a small record formatter with equivalent test fixtures; `c07.l05.review`, an annotated architecture decision record explaining retained and removed abstractions.
- **Practical exercises:** `c07.l05.ex01` (project) complete the refactor independently before inspecting the reference; `c07.l05.ex02` (project) review another variant for ownership, errors, format types, style, and unnecessary portability layers.
- **Expected outcomes:** the learner can modernize native code thoughtfully rather than transliterating POSIX C.

## C08 — Native Libraries and Robust Program Design

**Course prerequisite:** C07.l05  
**Course outcome:** compose native formatting, buffered I/O, parsing, custom formats, and regular expressions into reliable commands.  
**Course project:** C08.l06, `log sieve`.

### C08.l01 — The Native Print Family in Practice
- **Difficulty / effort:** intermediate / 55 minutes.
- **Prerequisites:** C07.l05.
- **Learning objectives:** select descriptor, buffer, end-pointer, allocated, and rune formatting interfaces; check output errors and ownership.
- **Explanation topics:** `print`, `fprint`, `snprint`, `seprint`, `smprint`, and rune variants; `%r`, `%C`, `%S`, numeric flags; buffer-end calculations; when not to construct unbounded output; UTF precision semantics.
- **Code example descriptions:** `c08.l01.outforms`, one report emitted through several APIs with a comparison of return values; `c08.l01.outputfail`, a write-failure fixture proving formatting success is not file-output success.
- **Practical exercises:** `c08.l01.ex01` (check) select the safest interface for each destination; `c08.l01.ex02` (build) propagate a real output failure through a reporting module without overwriting its cause.
- **Expected outcomes:** the learner can generate native text safely and handle destination errors explicitly.

### C08.l02 — Buffered I/O with `bio`
- **Difficulty / effort:** intermediate / 65 minutes.
- **Prerequisites:** C08.l01.
- **Learning objectives:** open/initialize/terminate `Biobuf` values correctly; process lines, runes, and binary chunks; understand buffer ownership.
- **Explanation topics:** `Bopen`, `Bfdopen`, `Binit`, `Binits`; `Brdline`/`Brdstr`; `Bgetrune`; `Bprint`/`Bwrite`; `Bflush`/`Bterm`; internal pointer invalidation; short/error behavior and descriptor ownership on the installed 9front.
- **Code example descriptions:** `c08.l02.bioreport`, a filter reading records and emitting buffered output; `c08.l02.biolife`, ownership diagrams for each initialization method.
- **Practical exercises:** `c08.l02.ex01` (trace) track buffer validity after successive calls; `c08.l02.ex02` (build) test long lines, final partial lines, flush failure, and repeated open/close for descriptor leaks.
- **Expected outcomes:** the learner can use `bio` efficiently without copying stale internal pointers or leaking descriptors.

### C08.l03 — Robust Numeric and Record Parsing
- **Difficulty / effort:** intermediate / 65 minutes.
- **Prerequisites:** C04.l04, C08.l02.
- **Learning objectives:** validate complete numeric fields and record schemas; distinguish malformed input from I/O failure; avoid partial silent conversions.
- **Explanation topics:** native conversion routines as documented in `atof(2)`/related pages; end pointers and range checks; delimiter handling; line/column diagnostics; bounded fields; transactional record commit.
- **Code example descriptions:** `c08.l03.numparse`, checked conversion helpers with explicit trailing-data and range policy; `c08.l03.records`, a line parser that commits a record only after all fields validate.
- **Practical exercises:** `c08.l03.ex01` (predict) classify empty, partial, overflowing, signed, and whitespace-containing inputs; `c08.l03.ex02` (build) create malformed-record tests and ensure prior valid records remain well-defined.
- **Expected outcomes:** the learner can reject ambiguous input rather than accepting a convenient prefix.

### C08.l04 — Custom Format Verbs with `fmtinstall`
- **Difficulty / effort:** advanced / 70 minutes.
- **Prerequisites:** C07.l04, C08.l01.
- **Learning objectives:** implement a narrow custom formatter; understand `Fmt` inputs/outputs; integrate native format checking.
- **Explanation topics:** `Fmt` structure and output routines; `fmtinstall`; argument extraction; width/precision policy; existing `Pfmt`, `Rfmt`, directory-related format examples; collision/registration discipline.
- **Code example descriptions:** `c08.l04.idfmt`, a custom stable-ID formatter with defined precision behavior; `c08.l04.pointfmt`, a walkthrough of native point/rectangle formatting as library reading.
- **Practical exercises:** `c08.l04.ex01` (predict) format values under width/precision variants; `c08.l04.ex02` (build) add tests for nil, invalid IDs, UTF output, and repeated formatting.
- **Expected outcomes:** the learner can extend native formatting locally without building a parallel string framework.

### C08.l05 — Native Regular Expressions and Stream Matching
- **Difficulty / effort:** advanced / 65 minutes.
- **Prerequisites:** C08.l02.
- **Learning objectives:** compile/execute native regular expressions; handle compilation/match errors; apply expressions to line streams without overusing them.
- **Explanation topics:** `regexp(2)` interfaces on the target; compilation lifetime; match/submatch semantics; UTF behavior as documented; when `strstr` or a small parser is clearer; anchoring and empty matches.
- **Code example descriptions:** `c08.l05.refilter`, a line filter with caller-supplied expression and clear invalid-pattern diagnostics; `c08.l05.rematches`, a table of patterns and expected match boundaries.
- **Practical exercises:** `c08.l05.ex01` (predict) choose matches for anchored, empty, and multilingual inputs; `c08.l05.ex02` (build) test invalid patterns, no match, match at EOF, and multiple submatches using current native semantics.
- **Expected outcomes:** the learner can use native regular expressions precisely and choose simpler tools when appropriate.

### C08.l06 — Project: `logsieve`, a Buffered Native Filter
- **Difficulty / effort:** advanced / 170 minutes.
- **Prerequisites:** C08.l01–C08.l05.
- **Learning objectives:** combine options, streams, checked records, optional regex selection, custom formatting, and failure-aware output.
- **Explanation topics:** filter pipeline design; streaming memory bounds; input versus output errors; stable text output; test fixtures independent of current timestamps; reusable modules and direct shell reproducibility.
- **Code example descriptions:** `c08.l06.logsieve`, a complete local log filter with field/range/regex selection and formatted summaries; `c08.l06.logsieve-tests`, valid/malformed/long/UTF records and output failure cases.
- **Practical exercises:** `c08.l06.ex01` (project) implement the filter with bounded memory and full diagnostics; `c08.l06.ex02` (project) add a custom summary formatter and prove the command behaves correctly in a native pipeline.
- **Expected outcomes:** the learner can design a robust native library-based command ready for filesystem and process integration.

## C09 — Filesystems and the 9P Data Model

**Course prerequisite:** C08.l06  
**Course outcome:** manipulate native files/directories/metadata and explain how path operations relate to file servers and 9P.  
**Course project:** C09.l06, `nswalk`.

### C09.l01 — Descriptors, Offsets, and Complete I/O
- **Difficulty / effort:** intermediate / 55 minutes.
- **Prerequisites:** C08.l06.
- **Learning objectives:** manage descriptor lifetimes and offsets; implement copy/read-exact/write-all semantics without assuming full transfers.
- **Explanation topics:** descriptors 0/1/2 as conventions; valid descriptor zero; current offset; read zero/negative; short writes; `readn`; close-on-exec and close-on-remove flags introduced conceptually; device files versus regular files.
- **Code example descriptions:** `c09.l01.fullcopy`, a checked native copier with explicit offset/error behavior; `c09.l01.fdtrace`, a guided descriptor/offset table through opens, reads, writes, and closes.
- **Practical exercises:** `c09.l01.ex01` (trace) update offsets for short transfers; `c09.l01.ex02` (build) test empty files, short-I/O fixtures, closed descriptors, and output failure.
- **Expected outcomes:** the learner can write complete I/O loops that work for more than ideal regular-file reads.

### C09.l02 — Open, Create, Permissions, and Removal
- **Difficulty / effort:** intermediate / 65 minutes.
- **Prerequisites:** C09.l01.
- **Learning objectives:** select access modes and flags; create files/directories safely; explain native permissions and exclusive creation.
- **Explanation topics:** `open`, `create`, `close`; `OTRUNC`, `OCEXEC`, `ORCLOSE`, `OEXCL`; `DMDIR`; owner/group/other modes; union-directory creation; create/truncate behavior; no `fopen` mode strings.
- **Code example descriptions:** `c09.l02.newfile`, a safe output-creation example that refuses accidental overwrite; `c09.l02.perms`, a fixture inspecting modes before/after create within a disposable directory.
- **Practical exercises:** `c09.l02.ex01` (predict) determine whether each call creates, truncates, or fails; `c09.l02.ex02` (build) test exclusive creation, read-only directories, directory modes, and cleanup.
- **Expected outcomes:** the learner can make file-creation side effects intentional and testable.

### C09.l03 — Seeking and Positional I/O
- **Difficulty / effort:** intermediate / 55 minutes.
- **Prerequisites:** C09.l01.
- **Learning objectives:** use `seek`, `pread`, and `pwrite`; handle `vlong` offsets; avoid shared-offset races.
- **Explanation topics:** offset origins; positional operations and 9P requests; nonseekable streams; negative/error results; offset overflow; concurrent users of one descriptor; directory seek restrictions.
- **Code example descriptions:** `c09.l03.patchrecord`, a fixed-record inspector using positional reads/writes with bounds checks; `c09.l03.sharedfd`, a two-worker demonstration contrasting seek+read with `pread`.
- **Practical exercises:** `c09.l03.ex01` (trace) compute offsets across relative seeks and positional calls; `c09.l03.ex02` (build) test start/end/beyond-EOF, pipes, and large-offset formatting without requiring a huge disk fixture.
- **Expected outcomes:** the learner can select positional I/O where shared seek state would be incorrect.

### C09.l04 — `Dir`, Qids, and File Metadata
- **Difficulty / effort:** advanced / 65 minutes.
- **Prerequisites:** C09.l02.
- **Learning objectives:** retrieve/free `Dir` values; interpret modes, lengths, times, names, type/dev, and Qids; modify selected attributes with `nulldir`.
- **Explanation topics:** `dirstat`/`dirfstat`; allocated associated strings; `Dir` versus machine-independent stat buffers; Qid path/vers identity; `DMDIR`; `nulldir` don't-care fields; `dirwstat` rename/metadata policy.
- **Code example descriptions:** `c09.l04.fileinfo`, a metadata report using correct native types/formats; `c09.l04.touchmeta`, a disposable example changing only selected fields after `nulldir`.
- **Practical exercises:** `c09.l04.ex01` (check) identify ownership and don't-care mistakes; `c09.l04.ex02` (build) verify metadata before/after content changes and safe rename inside a test directory.
- **Expected outcomes:** the learner can inspect native file identity/metadata without treating `Dir` as a plain disk struct.

### C09.l05 — Directory Reads, Trees, Unions, and Namespaces
- **Difficulty / effort:** advanced / 75 minutes.
- **Prerequisites:** C09.l04.
- **Learning objectives:** use `dirread`/`dirreadall`; traverse without symlink assumptions; understand union ordering and namespace-dependent results.
- **Explanation topics:** allocated entry arrays; EOF versus error; variable-length entries; recursion depth/path limits; cycles avoided by policy rather than Unix inode assumptions; `bind` union order overview; `/proc/pid/ns` as an inspection source.
- **Code example descriptions:** `c09.l05.dirlister`, bounded recursive listing with path/entry cleanup; `c09.l05.unionview`, a guided namespace experiment showing two directories bound at one mount point.
- **Practical exercises:** `c09.l05.ex01` (trace) predict lookup/create order for `MBEFORE`, `MAFTER`, and `MREPL`; `c09.l05.ex02` (build) test empty directories, deep trees, unreadable entries, UTF names, and interrupted traversal.
- **Expected outcomes:** the learner can inspect a real namespace while handling partial failure and memory ownership.

### C09.l06 — Project: `nswalk`, a Native Tree and Metadata Inspector
- **Difficulty / effort:** advanced / 180 minutes.
- **Prerequisites:** C09.l01–C09.l05.
- **Learning objectives:** build a recursive inspector with filters, useful diagnostics, bounded resources, and optional positional record output.
- **Explanation topics:** traversal policy; path construction with `cleanname`; stable IDs in output; Qid/mode/size reports; union visibility; per-entry versus fatal errors; no Linux `find` option emulation required.
- **Code example descriptions:** `c09.l06.nswalk`, a complete native inspector supporting depth/type/name filters and machine-readable records; `c09.l06.nswalk-tests`, a fixture namespace with nested directories, unions, UTF names, and permissions.
- **Practical exercises:** `c09.l06.ex01` (project) implement traversal and metadata output using previous modules; `c09.l06.ex02` (project) add namespace snapshot comparison and explain differences caused by bindings versus file changes.
- **Expected outcomes:** the learner can reason from user-level path operations to the file-server-backed namespace they observe.

## C10 — Processes, Namespaces, and Concurrency

**Course prerequisite:** C09.l06  
**Course outcome:** construct and supervise processes, pipelines, namespaces, and channel-based native programs without hidden sharing.  
**Course project:** C10.l07, `p9pipe`.

### C10.l01 — `rfork` and the Process Resource Model
- **Difficulty / effort:** advanced / 70 minutes.
- **Prerequisites:** C09.l06.
- **Learning objectives:** create processes with explicit sharing; compare `fork` and selected `rfork` flags; predict descriptor, environment, namespace, note, and memory effects.
- **Explanation topics:** `RFPROC`, `RFFDG`, `RFNAMEG`, `RFENVG`, `RFNOTEG`, `RFMEM`, `RFNOWAIT`, `RFREND`; parent/child return values; process versus thread terminology; resource ownership after duplication.
- **Code example descriptions:** `c10.l01.rforkmap`, a safe experiment printing resource changes on both sides of selected forks; `c10.l01.sharetable`, a guided matrix for flag combinations.
- **Practical exercises:** `c10.l01.ex01` (predict) determine visibility of descriptor/environment/namespace changes; `c10.l01.ex02` (build) run isolated fixtures and compare observations with `fork(2)`.
- **Expected outcomes:** the learner can choose flags from desired sharing semantics instead of copying a fork incantation.

### C10.l02 — Execution, Waiting, and Exit Status
- **Difficulty / effort:** advanced / 65 minutes.
- **Prerequisites:** C10.l01.
- **Learning objectives:** execute a native program; wait for and interpret `Waitmsg`; distinguish setup, exec, and child failures.
- **Explanation topics:** `exec`/`execl`; descriptor inheritance and `OCEXEC`; parent/child control flow; `wait`/`waitpid`; string status and child pid; `RFNOWAIT` tradeoffs; avoiding zombies conceptually in native terms.
- **Code example descriptions:** `c10.l02.runwait`, a supervisor that executes a fixed local helper and reports actual status; `c10.l02.execfail`, fixtures for missing executable, child failure, and successful empty status.
- **Practical exercises:** `c10.l02.ex01` (trace) label which process executes each line; `c10.l02.ex02` (build) test all status paths and ensure the supervisor never prints success before wait confirms it.
- **Expected outcomes:** the learner can supervise one child accurately and expose its real result.

### C10.l03 — Pipes, Descriptor Duplication, and Pipelines
- **Difficulty / effort:** advanced / 75 minutes.
- **Prerequisites:** C10.l02.
- **Learning objectives:** create native pipes; connect child input/output with `dup`; close unused ends; reason about EOF and deadlock.
- **Explanation topics:** `pipe`; `dup`; descriptor table sharing; two-child pipelines; close propagation; bounded versus streaming output; standard error separation; backpressure and full pipes.
- **Code example descriptions:** `c10.l03.pipeline`, a two-stage local pipeline with explicit descriptor diagrams; `c10.l03.eofcase`, fixtures demonstrating why an inherited write end prevents EOF.
- **Practical exercises:** `c10.l03.ex01` (trace) track every descriptor end before/after fork/exec/close; `c10.l03.ex02` (build) repair a hanging pipeline and add early-failure tests for both children.
- **Expected outcomes:** the learner can construct a pipeline whose termination follows from descriptor ownership.

### C10.l04 — Notes, Alarms, Interruption, and Cancellation
- **Difficulty / effort:** advanced / 70 minutes.
- **Prerequisites:** C10.l02.
- **Learning objectives:** handle asynchronous notes safely; implement timeouts and cancellation; avoid claiming ordinary signals semantics.
- **Explanation topics:** `notify`, `atnotify`, `noted`; note groups; `alarm`; `postnote`; `/proc` control/note files; interrupted syscalls; idempotent cleanup; child trees and the limits of a simple timeout design.
- **Code example descriptions:** `c10.l04.timeout`, a supervised helper with documented timeout/cancel behavior; `c10.l04.noteflow`, an event timeline showing note delivery and handler return choices.
- **Practical exercises:** `c10.l04.ex01` (predict) select handler outcomes for ignored/resumed/restarted notes according to the manual; `c10.l04.ex02` (build) test sleeping, CPU-bound, and child-spawning fixtures and record any unresolved group-cancellation limitation.
- **Expected outcomes:** the learner can design cooperative/native cancellation and identify cases requiring stronger supervision.

### C10.l05 — Private Namespaces with `bind` and `mount`
- **Difficulty / effort:** advanced / 80 minutes.
- **Prerequisites:** C09.l05, C10.l01.
- **Learning objectives:** construct a copied namespace; bind directories with selected union semantics; explain mount descriptors and why isolation is contextual.
- **Explanation topics:** `RFNAMEG`; `MREPL`, `MBEFORE`, `MAFTER`, `MCREATE`; `mount`/`unmount`; `auth` descriptor only at conceptual level here; `/srv`; `/mnt/term`; namespace file format reading; `RFNOMNT` and its documented limits.
- **Code example descriptions:** `c10.l05.privatens`, a child-only namespace experiment that leaves the parent unchanged; `c10.l05.mountmap`, before/after namespace listings for disposable binds.
- **Practical exercises:** `c10.l05.ex01` (trace) predict path resolution after each bind; `c10.l05.ex02` (build) run a fixture command under two namespace arrangements and compare its file view.
- **Expected outcomes:** the learner can use namespaces as an explicit program interface rather than a global system configuration afterthought.

### C10.l06 — `libthread`, Channels, and I/O Procs
- **Difficulty / effort:** advanced / 85 minutes.
- **Prerequisites:** C10.l01, C10.l03.
- **Learning objectives:** distinguish threads and procs; communicate with channels and `alt`; keep blocking I/O out of a cooperative UI proc.
- **Explanation topics:** `threadmain`; `threadcreate`/`proccreate`; `chancreate`, `send`, `recv`, `Alt`; cooperative scheduling; shared memory across procs and synchronization need; `ioproc`; `threadexitsall`; operation IDs and stale-result prevention.
- **Code example descriptions:** `c10.l06.worker`, a supervisor proc streaming bounded child output to a coordinator through channels; `c10.l06.altdemo`, mouse-like, timer-like, and worker messages multiplexed without browser/thread abstractions.
- **Practical exercises:** `c10.l06.ex01` (trace) schedule cooperative operations and identify blocking-proc mistakes; `c10.l06.ex02` (build) test output flood, worker early exit, cancel, and late messages after a new operation.
- **Expected outcomes:** the learner can build the concurrency foundation used by P9 Academy's exercise runner.

### C10.l07 — Project: `p9pipe`, a Supervised Pipeline Laboratory
- **Difficulty / effort:** advanced / 210 minutes.
- **Prerequisites:** C10.l01–C10.l06.
- **Learning objectives:** integrate child creation, pipeline setup, namespace selection, status collection, timeout, output bounds, and channel reporting.
- **Explanation topics:** reproducible local helper commands; resource cleanup matrix; structured result categories; operation identity; no security-sandbox overclaim; manual versus native-run observations.
- **Code example descriptions:** `c10.l07.p9pipe`, a native supervisor for a fixed two-stage pipeline with private-namespace option and typed results; `c10.l07.p9pipe-tests`, success, exec failure, test failure, blocked output, timeout, cancel, and descriptor-leak fixtures.
- **Practical exercises:** `c10.l07.ex01` (project) implement the supervisor and demonstrate every result category; `c10.l07.ex02` (project) add a third stage while preserving EOF/cancellation proofs and test coverage.
- **Expected outcomes:** the learner can independently reason about and modify a real concurrent native subsystem.

## C11 — `libdraw` and Interactive Graphics

**Course prerequisite:** C10.l07  
**Course outcome:** create resizing native graphical programs with measured text, resource ownership, and mouse/keyboard/channel input.  
**Course project:** C11.l08, `sketch9`.

### C11.l01 — The First `libdraw` Window
- **Difficulty / effort:** intermediate / 60 minutes.
- **Prerequisites:** C10.l07 (the graphical preview may be read after C01.l02, but build exercises use the full prerequisite route).
- **Learning objectives:** initialize and terminate a native display connection; explain global `display`, `screen`, `_screen`, and `font`; draw a first frame.
- **Explanation topics:** include order with `draw.h`; `initdraw` arguments/errors; label and `$font`; current `rio` window versus `newwindow`; `closedisplay`; `flushimage`; no custom title bar; clean quit before adding input complexity.
- **Code example descriptions:** `c11.l01.firstdraw`, a minimal native window painting distinct regions and waiting for a documented key; `c11.l01.drawlife`, a resource-lifetime diagram from initialization through shutdown.
- **Practical exercises:** `c11.l01.ex01` (check) identify incorrect initialization and cleanup sequences; `c11.l01.ex02` (build) launch in `rio`, verify the window label/content, induce display-init failure, and exit cleanly.
- **Expected outcomes:** the learner can explain a complete small graphical lifecycle and distinguish window images from screen-manager policy.

### C11.l02 — Points, Rectangles, Images, and Color
- **Difficulty / effort:** intermediate / 70 minutes.
- **Prerequisites:** C11.l01.
- **Learning objectives:** calculate native geometry; draw lines/borders/fills; allocate/free images and use replication effectively.
- **Explanation topics:** `Point`, `Rectangle`, `Rect`, `Pt`, `Dx`, `Dy`, `addpt`, `subpt`, `rectaddpt`, `ptinrect`; image coordinates; `draw` source point behavior; `allocimage`, `RGB24`/`RGBA32`, `0xRRGGBBAA`; replicated one-pixel palette images.
- **Code example descriptions:** `c11.l02.grid`, a metric-driven panel/grid drawn with solid replicated images and borders; `c11.l02.spritepoint`, visual cases explaining source/mask alignment and `ZP`.
- **Practical exercises:** `c11.l02.ex01` (trace) compute destination/source rectangles for several offsets; `c11.l02.ex02` (build) implement a palette and resize-safe grid, checking every image allocation and freeing owned images.
- **Expected outcomes:** the learner can construct native UI geometry without hard-coded screen coordinates or color-channel guesses.

### C11.l03 — Fonts, UTF Text, and Measurement
- **Difficulty / effort:** intermediate / 70 minutes.
- **Prerequisites:** C11.l02, C04.l03.
- **Learning objectives:** draw UTF text; measure strings; derive line layout from font metrics; load optional fonts with fallback.
- **Explanation topics:** global font versus `openfont` ownership; `height`/`ascent`; `string`, `stringbg`, rune variants; `stringsize`/`stringwidth`; baseline and top-left coordinates; ellipsis at rune boundaries; no assumed fixed character width.
- **Code example descriptions:** `c11.l03.textpanel`, a panel drawing measured headings, UTF paragraphs, and clipped labels; `c11.l03.fontfallback`, settings-like loading that retains the global font if an optional path fails.
- **Practical exercises:** `c11.l03.ex01` (predict) calculate line positions from supplied font metrics; `c11.l03.ex02` (build) test proportional/fixed fonts, long UTF strings, small widths, and invalid font paths.
- **Expected outcomes:** the learner can make text layout survive font and content variation without clipping by assumption.

### C11.l04 — Simple Input with `event(2)`
- **Difficulty / effort:** intermediate / 70 minutes.
- **Prerequisites:** C11.l01.
- **Learning objectives:** implement an unthreaded mouse/keyboard loop; handle `eresized`; distinguish button press/release and rune input.
- **Explanation topics:** `einit`, `event`, `Event`, `Emouse`, `Ekeyboard`; application-provided `eresized(int new)`; `getwindow(Refnone)`; full redraw; `emenuhit` where useful; Delete/visible quit; flush behavior.
- **Code example descriptions:** `c11.l04.eventdraw`, a small event-driven canvas with resize and keyboard commands; `c11.l04.eventtrace`, a guided table of mouse/keyboard/resize events and state transitions.
- **Practical exercises:** `c11.l04.ex01` (trace) predict redraw/getwindow behavior on each event; `c11.l04.ex02` (build) test press-drag-release, repeated resize, Delete, and keyboard-only operation at 800×600 and 640×480.
- **Expected outcomes:** the learner can write a complete simple native event loop before introducing concurrency.

### C11.l05 — Threaded Mouse, Keyboard, and Resize Channels
- **Difficulty / effort:** advanced / 80 minutes.
- **Prerequisites:** C10.l06, C11.l04.
- **Learning objectives:** use `initmouse`, `initkeyboard`, `Mousectl`/`Keyboardctl`, and `alt`; maintain one drawing owner; handle resize without stale geometry.
- **Explanation topics:** `threadmain`; mouse `c` and `resizec`; keyboard rune channel; `Alt` termination; input procs; close/cleanup; wheel constants verified locally; adding worker results without polling; differences from `event(2)`.
- **Code example descriptions:** `c11.l05.channeldraw`, the C11.l04 program rebuilt around channels with identical visible behavior; `c11.l05.workerdraw`, a worker producing model updates while only the main proc draws.
- **Practical exercises:** `c11.l05.ex01` (check) identify blocking and cross-proc drawing mistakes; `c11.l05.ex02` (build) run long-worker, resize, cancel, and quit tests and verify late worker messages are ignored.
- **Expected outcomes:** the learner can understand and modify the exact UI architecture selected for P9 Academy.

### C11.l06 — Reflow, Clipping, Scrolling, and Hit Testing
- **Difficulty / effort:** advanced / 85 minutes.
- **Prerequisites:** C11.l03, C11.l05.
- **Learning objectives:** derive responsive rectangles; implement bounded scrolling; map mouse positions to visible content after reflow.
- **Explanation topics:** layout generation; content versus viewport height; scroll clamping; keyboard/page/wheel increments; clip rectangles; hit regions rebuilt after layout; compact breakpoints driven by measured width; preserving route state across redraws.
- **Code example descriptions:** `c11.l06.reader`, a structured document viewer with wrapped paragraphs, code blocks, scrollbar, and outline; `c11.l06.layouttests`, pure geometry tests using injected measurements.
- **Practical exercises:** `c11.l06.ex01` (trace) recompute scroll/hit regions after a shrink; `c11.l06.ex02` (build) test six resolutions, large fonts, empty/short/huge content, wheel/keyboard equivalence, and drag outside the scrollbar.
- **Expected outcomes:** the learner can implement a responsive native reader without a retained widget toolkit.

### C11.l07 — Images, Cursors, Menus, and Rendering Discipline
- **Difficulty / effort:** advanced / 75 minutes.
- **Prerequisites:** C11.l05.
- **Learning objectives:** manage image/font/cursor resources; use native menus/cursor changes appropriately; decide when buffering or dirty regions are justified.
- **Explanation topics:** `loadimage`/external images as documented; `setcursor`; `menuhit` or `emenuhit` according to input model; `flushimage`; `rio` backing store; off-screen images only after measurement; avoiding per-frame allocation and flicker.
- **Code example descriptions:** `c11.l07.imagepanel`, an image/viewer panel with resource cleanup and fallback placeholder; `c11.l07.renderbench`, a measurement harness comparing full redraw with a cached static layer without claiming universal performance results.
- **Practical exercises:** `c11.l07.ex01` (check) audit resource ownership across resize and errors; `c11.l07.ex02` (build) measure both rendering paths on the target and retain the simpler one unless evidence supports caching.
- **Expected outcomes:** the learner can optimize graphics deliberately and preserve native `rio` conventions.

### C11.l08 — Project: `sketch9`, a Resizing Native Drawing Application
- **Difficulty / effort:** advanced / 240 minutes.
- **Prerequisites:** C11.l01–C11.l07.
- **Learning objectives:** integrate model/view separation, channel input, text/geometry, persistence-ready commands, and comprehensive resize testing.
- **Explanation topics:** stroke/point model bounds; keyboard command map; visible palettes/status; undo as model operations; optional local save format; no inner window manager; clean worker/display shutdown.
- **Code example descriptions:** `c11.l08.sketch9`, a small drawing application with mouse strokes, keyboard tools, resize, undo/clear confirmation, and optional local text save; `c11.l08.sketch9-tests`, model tests plus a detailed `rio` interaction checklist.
- **Practical exercises:** `c11.l08.ex01` (project) implement the application without embedding model mutations in drawing helpers; `c11.l08.ex02` (project) add one guided tool and prove it remains usable by keyboard and at 640×480.
- **Expected outcomes:** the learner can independently design, debug, and extend a substantial native graphical application.

## C12 — Advanced Systems Programming and Capstone

**Course prerequisite:** C11.l08  
**Course outcome:** reason about 9P services, network-facing file interfaces, authentication boundaries, and production-quality native systems; complete and defend a substantial capstone.  
**Course projects:** C12.l05 design gate and C12.l06 implementation/defense.

### C12.l01 — 9P2000 Messages and `Fcall`
- **Difficulty / effort:** advanced / 85 minutes.
- **Prerequisites:** C09.l04, C10.l05, C11.l08.
- **Learning objectives:** explain client/server message flow; identify version, attach, walk, open, read/write, clunk, and stat operations; use native conversion helpers safely.
- **Explanation topics:** 9P2000 framing; tags/fids/Qids; `Fcall`; `convS2M`/`convM2S` and size checks as documented; `read9pmsg`; error replies; offsets/counts; why file operations need not be local disk operations.
- **Code example descriptions:** `c12.l01.fcalltrace`, an offline decoder/inspector for captured fixture messages, never a fabricated kernel protocol; `c12.l01.sessionmap`, a guided walk from path lookup to data read and clunk.
- **Practical exercises:** `c12.l01.ex01` (trace) assign fid/tag/Qid state through a session; `c12.l01.ex02` (build) decode valid, truncated, oversized, wrong-version, and unknown-message fixtures with exact bounds checks.
- **Expected outcomes:** the learner can relate familiar namespace operations to concrete 9P exchanges and safely parse protocol data.

### C12.l02 — User-Level File Servers with `lib9p`
- **Difficulty / effort:** advanced / 100 minutes.
- **Prerequisites:** C12.l01.
- **Learning objectives:** model a small file tree; implement request handlers with `Srv`, `Req`, and `Fid`; post/mount a local test service using documented APIs.
- **Explanation topics:** `lib9p` request lifecycle; fid cloning/walk rules; `respond`/`responderror`; directory reads; open mode checks; `postmountsrv` or selected documented entry point; authfile policy; avoiding blocking unrelated requests.
- **Code example descriptions:** `c12.l02.memfs`, a minimal read-only educational file server exposing a greeting, metadata, and directory; `c12.l02.memfs-tests`, native client walks, reads, stats, bad paths, invalid opens, and unmount cleanup.
- **Practical exercises:** `c12.l02.ex01` (trace) track `Req`/`Fid` ownership and response exactly once; `c12.l02.ex02` (project) add one mutable bounded file with correct truncation, offset, permissions, and error behavior.
- **Expected outcomes:** the learner can implement and test a real user-level file interface rather than merely describe 9P.

### C12.l03 — Network Programming as File and Dial Interfaces
- **Difficulty / effort:** advanced / 90 minutes.
- **Prerequisites:** C10.l03, C12.l01.
- **Learning objectives:** use native network connection/dial conventions; build bounded request/response I/O; expose or consume services without POSIX socket assumptions.
- **Explanation topics:** `/net` and network device conventions; `dial(2)`/`announce(2)` as documented; connection/control/data files; deadlines via native process/note facilities; protocol framing; local-only test listeners; DNS/CS only at the level supported by installed manuals.
- **Code example descriptions:** `c12.l03.dialecho`, a bounded native client/server pair tested on a local address with explicit setup prerequisites; `c12.l03.netpath`, an annotated map of network paths and control writes.
- **Practical exercises:** `c12.l03.ex01` (predict) identify which file/operation performs each connection step; `c12.l03.ex02` (build) test refused connections, partial frames, oversized messages, EOF, timeout, and clean shutdown without external internet access.
- **Expected outcomes:** the learner can build a small native networked tool and explain why no BSD socket layer is necessary.

### C12.l04 — Authentication, Factotum, and Security Boundaries
- **Difficulty / effort:** advanced / 90 minutes.
- **Prerequisites:** C10.l05, C12.l02, C12.l03.
- **Learning objectives:** identify where authentication enters mount/dial flows; use factotum-facing libraries only as documented; distinguish namespace organization from security isolation.
- **Explanation topics:** `auth(2)`, `amount`, `fauth` concepts; `factotum(4)` role; user/group permissions; hostowner implications; credential lifetime; `RFNOMNT` limits; trust boundaries in learner exercise runners; secure error reporting without secret leakage.
- **Code example descriptions:** `c12.l04.authmap`, an offline annotated authentication flow using fake documentation fixtures rather than fake successful authentication; `c12.l04.mountauth`, an optional environment-gated experiment whose skipped status and prerequisites are reported honestly.
- **Practical exercises:** `c12.l04.ex01` (check) classify organizational, permission, authentication, and security controls; `c12.l04.ex02` (edit) threat-model the P9 Academy native runner and revise its warnings/setup without claiming a sandbox.
- **Expected outcomes:** the learner can state what each native mechanism does and does not protect and can design tests that do not counterfeit authentication.

### C12.l05 — Capstone Design: Protocol, Ownership, Failure, and Tests
- **Difficulty / effort:** capstone / 120 minutes plus project work.
- **Prerequisites:** C12.l01–C12.l04.
- **Learning objectives:** choose a bounded advanced project; specify interfaces, state, errors, concurrency, and acceptance tests before implementation.
- **Explanation topics:** candidate projects (educational 9P notebook FS, offline package/content FS, supervised build farm over local namespaces, graphical namespace explorer); minimal viable protocol; ownership tables; threat model; test doubles versus real integration; documentation and reproducibility.
- **Code example descriptions:** `c12.l05.capstonedesign`, a complete annotated design exemplar for a small read/write notebook file server; `c12.l05.reviewkit`, checklists and failing fixture designs for protocol, process, filesystem, and graphics capstones.
- **Practical exercises:** `c12.l05.ex01` (project) submit architecture, request/state diagrams, milestone plan, and at least twelve concrete acceptance cases; `c12.l05.ex02` (project) implement the smallest end-to-end vertical slice and have its failure paths reviewed before feature expansion.
- **Expected outcomes:** the learner can defend a realistic native systems design and prove a thin slice before writing breadth.

### C12.l06 — Capstone Implementation and Independent Review
- **Difficulty / effort:** capstone / 300+ minutes.
- **Prerequisites:** C12.l05 accepted design gate.
- **Learning objectives:** complete the selected capstone; diagnose integration failures; document operation and limitations; independently review another implementation.
- **Explanation topics:** iterative native builds; protocol/concurrency soak tests; memory/descriptor/process cleanup; malformed input and cancellation; installation/offline operation; user and maintainer documentation; evidence-based performance decisions; final architecture walkthrough.
- **Code example descriptions:** `c12.l06.capstone`, a reference notebook file server with bounded mutable files, native client tests, and a small graphical status inspector; `c12.l06.audit`, an independent audit report mapping claims to source and test evidence.
- **Practical exercises:** `c12.l06.ex01` (capstone) deliver source, `mkfile`, tests, operator guide, threat/limitation statement, and demonstration on actual 9front; `c12.l06.ex02` (capstone) audit a second implementation, reproduce one failure, propose a minimal fix, and explain every major module without author assistance.
- **Expected outcomes:** the learner can design, implement, test, explain, audit, and independently modify a native Plan 9 systems project—the final objective of P9 Academy.

## 13. Prerequisite and project map

The recommended spine is:

`C01 → C02 → C03 → C04 → C05 → C06 → C07 → C08 → C09 → C10 → C11 → C12`.

C11.l01 may be offered as an explicitly labeled early reading preview after C01.l02, but its assessed build route retains C10.l07 as prerequisite so concurrency and cleanup are understood. There are no forward lesson prerequisites inside a course. Course project lessons gate the next course in the recommended route; browsing remains available for self-directed learners.

### Project progression

1. **C01 `p9info`:** native environment, build, diagnostics.
2. **C02 `unitq`:** representation, checked arithmetic, boundaries.
3. **C03 `bytecount`:** control flow, functions, options, stream loops.
4. **C04 `runetable`:** arrays, ownership, UTF-aware processing.
5. **C05 `p9buf`:** reusable memory-safe growable storage.
6. **C06 `recordex`:** records, stable identity, lists/vectors/tables.
7. **C07 `nativefmt`:** dialect fluency and behavior-preserving refactor.
8. **C08 `logsieve`:** native libraries and robust filter design.
9. **C09 `nswalk`:** real filesystem/namespace inspection.
10. **C10 `p9pipe`:** processes, descriptors, cancellation, channels.
11. **C11 `sketch9`:** native interactive graphics and responsive layout.
12. **C12 capstone:** real service/system design, implementation, and audit.

## 14. Content completion and validation requirements

For every lesson ID above, the runtime content package must include:

- all fields listed in this document, with expanded instructional prose rather than copying only the syllabus bullets;
- at least one locally stored code example or guided source-reading artifact;
- every referenced exercise with authored answer/rubric or real test target;
- local manual references and expected outcomes;
- valid prerequisite IDs and no cycles;
- difficulty and course mapping identical to this syllabus.

A lesson with “coming soon”, a dead example path, a placeholder exercise, or invented API output is not complete and must not be presented as installed content. Seed milestones intentionally install a subset; only M7 requires all 72. The content validator must check example/exercise uniqueness, file existence, project linkage, and the twelve project gates in addition to basic syntax.
