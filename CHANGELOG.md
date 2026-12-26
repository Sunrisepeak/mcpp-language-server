# Changelog

Notable changes to mcpp-language-server. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/); each release is one dated section, and a
release's notes are that section.

Versions are three-part semantic versions, `X.Y.Z`: `X.Y` is the series of the server and every editor plugin,
`Z` the patch of a plugin alone (docs/92-release.md "Versions"). Any change to the server is a series release,
`## [X.Y.0]`; a change confined to one plugin is that plugin's patch, `## [<plugin> X.Y.Z]` (`vscode`, `clion`,
`zed`, `claude-code`).


## [0.26.0] — 2026-12-25

### Fixed

- **CLion follows named module imports and interface declarations to their definitions.** The
  editor uses the Go to Declaration shortcuts and offers Go to Definition (mcppls) from the
  editor menu and context actions. The server resolves overloads across module units. A
  Ctrl+click completes once on mouse release, so Nova cannot immediately jump back.
- **CLion Nova retains native inspections when mcppls supplies completions.** The plugin no longer
  lowers C++ files to Syntax on Nova, where reopening them could disable highlighting altogether.
  The restore action recovers previously recorded levels for affected files.
- The MSVC command translator preserves system include directories supplied as
  `-isystem<directory>` or `-isystem <directory>`. Indexed dependency headers resolve
  in mcpp projects whose compiler is cl.exe (#110).
- **Opening a repository in CLion could leave a nested mcpp package without module completion.**
  If the repository has no build of its own, the plugin now starts mcppls at the package containing
  the opened file. An enclosing mcpp workspace still owns its members.
- The macOS musl build of the packaging tools uses zstd's codec without the dictionary trainer,
  whose Apple `qsort_r` call is incompatible with musl.

## [clion 0.25.1] — 2026-12-02

### Fixed

- **Class names, struct names and type aliases showed as plain identifiers in CLion's C++ files**
  ([#105](https://github.com/Sunrisepeak/mcpp-language-server/issues/105)). The platform asks a language server
  for semantic tokens in plain-text and TextMate files only, so the C++ files mcppls answers got none, and the
  platform's own mapping paints the generic `type` and `struct` tokens as ordinary identifiers anyway. The plugin
  now asks for the tokens in every file mcppls answers (OneEngine) and maps `class`, `struct` and `type` to CLion's
  C++ colors (`OC.CLASS_REFERENCE`, `OC.STRUCT_LIKE`, `OC.TYPEDEF`): a class imported from another module, a
  struct and a `using` alias take the theme's class and typedef colors, with both engines and in "mcppls only"
  alike ([#106](https://github.com/Sunrisepeak/mcpp-language-server/pull/106)).

## [0.25.0] — 2026-11-26

A new series, because the server changed: its payload carries a new engine (mcppls-clangd 0.0.24,
`23.1.0-mcppls.13`), and a change to the server is a series release (docs/92-release.md "Versions"). Every component
is `0.25.0`. The plan was a patch of the server and of VS Code, `0.24.2`; it was never published and the number is
not used.

### Fixed

- **A module that includes `<Windows.h>` for a 32-bit Windows target (`i686-windows-msvc`) did not build, and neither
  did anything that imports it** ([#100](https://github.com/Sunrisepeak/mcpp-language-server/issues/100)). The module
  worker failed with "MS-style inline assembly is not available: target MC unavailable" in `winnt.h`
  (`Int64ShllMod32` and its siblings use `__asm` blocks under `_M_IX86`), and every module downstream of it
  failed with it, while `mcpp build --target i686-windows-msvc` built the same code. The report took it for an engine
  built without the X86 target; it has always had one. clang parses `__asm` with the target's MC and assembly
  parser, which clangd did not register: the editor hid the error, but a module build cannot, because clang writes no
  module interface once an error was reported. Fixed in the engine (mcppls-clangd 0.0.24, `23.1.0-mcppls.13`, patch
  0049), which the payload now carries; the product only gained its tests: the conformance fixtures
  `compdb-i686-asm` (a module with an `__asm` block for `i686-pc-windows-msvc`, on Linux) and
  `compdb-clangxx-msvc-i686-windows-h` (the report's `<Windows.h>` module, built by clang++ first, on Windows).
  A mistake inside an `__asm` block can now be reported in the editor as the compiler reports it; before, the
  whole block was accepted. **Not on an arm64 host** (Apple silicon, Linux arm64): the engine's image for it ended by
  SIGBUS at startup with the libraries linked (found by this repository's CI on the first candidate: the server's
  `report`, the VS Code suite and the proot job), whose cause is not found, so the arm64 engine is as before and a
  module with an `__asm` block for a 32-bit Windows target still does not build there. `mcppls.buildDiscovery.mcppTarget` was not at fault and the target handling is unchanged.
  Design: `.agents/docs/2026-11-26-issue-100-engine-batch-design.md`.

## [vscode 0.24.1] — 2026-11-23

### Fixed

- Carries server 0.24.1: no false "no type named 'align_val_t' in namespace 'std'" with the MSVC STL (#97).

## [server 0.24.1] — 2026-11-23

### Fixed

- **"no type named 'align_val_t' in namespace 'std'", and modules that "did not compile", in projects on the MSVC
  STL whose headers use aligned allocation** ([#97](https://github.com/Sunrisepeak/mcpp-language-server/issues/97)).
  Slint 1.19 is one: its `vtable.h` calls `::operator new(size, std::align_val_t)` as C++17 allows, and the project
  builds. mcppls gave every MSVC STL unit `-fno-aligned-allocation` (`WA-CLANGD-005`), a workaround for a clang 23.1.0
  defect that made `align_val_t` ambiguous in the MSVC STL's `std` module (llvm-project#218152). The flag also takes
  `__cpp_aligned_new` away, and `vcruntime_new.h` then declares no `std::align_val_t` and no aligned
  `operator new`/`delete`. The bundled engine has carried the upstream fix of that defect (llvm-project#219151, in
  clang 23.1.1) in every release; the workaround was kept only because it was retired by the LLVM base version, which
  the maintained engine (`23.1.0-mcppls.<n>`) does not change. It is retired for the maintained engine now, and MSVC
  STL units keep aligned allocation, as the build does. With a clangd of the line that lacks the fix (an upstream
  23.1.0 named with `mcppls.clangd`), the workaround stays and also defines `__cpp_aligned_new`, so the standard
  library still declares what such headers use. The first session after the upgrade builds `std` and the modules of
  an MSVC STL project once more, since their commands change.

## [0.24.0] — 2026-11-22

### Fixed

- **clangd restarted, and every module was prepared again, when `import std` came into a file or left it**
  ([#95](https://github.com/Sunrisepeak/mcpp-language-server/issues/95)). The standard library's units are built
  with the arguments of one unit of the project, its representative: the first unit that imported `std` and was no
  module interface, read from the edit buffer as well. In a package whose `build.mcpp` imports `std` beside the
  targets (HuxerUI's, with a host toolchain the targets share), typing `import std;` into `main.cpp` made it the
  representative at once, and saving it without the import moved `std` back to a build program's unit; the two
  commands differ (`-I`, `-g`, warnings), so each move restarted clangd ("units are compiled with other arguments
  (std.compat.cppm)"), freed the other command's BMIs and prepared all modules again -- four times in six minutes in
  the report, and into the restart backoff. Now the representative is chosen by set, then by unit, from what the
  build describes: a set of the targets before a set of build programs, a set in which some unit imports `std` as
  the build database states it before one in which none does, then the database's order; in the set, its first unit
  that is no interface, whatever it imports. An edit buffer never moves it, and it leaves a set only when the set's
  last importer of `std` does. The report names it (`plan.stdFollows`), and the log says when it moves (`std follows
  … now (was …)`). The first session after the upgrade can build `std` once more, where the unit it follows is
  another one. A new conformance case drives the reported shape with mcpp's own build database: 0.23.0 restarts
  clangd at each save, 0.24.0 never.
- **An open file a build rule transforms was a second provider of its module: `ambiguous-module`, the workspace
  `degraded`, and Format Document did nothing** (#95). With `[build] sources = []` and a rule that generates the
  compiled unit from the file you edit (HuxerUI's `hcg`), mcpp's build database describes only the generated copy;
  the open original declares the same module. It is now a *shadowed source*: not an issue, the state stays `ready`,
  the file carries an information diagnostic and the status a `shadowed-source` notice that names the unit standing
  for it and, when the build database's `ide.generated` (S1 §7.2) names the file as the step's input, the step
  (`generated-from`; `outside-build` for a stale copy or a file no `sources` pattern covers). It stays out of
  clangd's database as before (two files declaring one module make clangd choose one); mcppls's own engine answers
  it. The server now reads `ide.generated`, and a stated `origin` (S1 0.4.0, proposed in
  mcpp-community/mcpp#1004) is taken over the step's inputs once a producer writes it.
- **Format Document formats a file clangd is not given.** Formatting depends on the text, the file's name and the
  `.clang-format` above it, not on the file's semantic state. A file left out of clangd's database (a shadowed
  source, a second provider, a file another context reads) is formatted by clangd under a scratch name in the same
  directory (`<name>.mcppls-format.<ext>`, never written to disk), opened for the one request and closed after it;
  nothing clangd says about that name reaches the editor. A file set aside because it ended clangd or kept it busy
  is still not given to clangd in any form; when formatting answers nothing, the log and a `not-formatted` notice say
  why, once per file.

## [0.23.0] — 2026-11-12

### Fixed

- **clangd ended on every module unit that includes a library header, on Windows 11 24H2**
  ([#86](https://github.com/Sunrisepeak/mcpp-language-server/issues/86)). The bundled clangd ended by
  `0xC000001D` (illegal instruction) on the first build of any module unit that includes a header in
  its global module fragment, imports a module and uses a type of the header -- on Windows builds
  26100 and 26200, and on no earlier one. Its include analysis identified a used include by the file
  entry of the include's resolved path; under the runner an open file and its name had two
  identities on those builds, the lookup came back empty, and the dereference trapped in the image's
  hardened standard library, without a word. Since `23.1.0-mcppls.11` (mcppls-clangd 0.0.22) the engine
  marks an include by the ID it was entered with; unused-include hints keep working. The two
  identities themselves are corrected in openkal-windows 0.22.0 (a 32-bit and a 64-bit volume serial
  number), which a later platform pin brings to the runner. For 0.22.0 and earlier, a `.clangd`
  with `Diagnostics: { UnusedIncludes: None, MissingIncludes: None }` avoids it
  (docs/50-troubleshooting.md).
- **No refactoring was offered: "No code actions available" on a class's name, an expression, `auto`**
  ([#89](https://github.com/Sunrisepeak/mcpp-language-server/issues/89)). clangd's refactorings
  ("Define constructor", "Declare implicit copy/move members", "Extract to function", "Expand macro"
  and the rest) are units that register themselves when clangd starts; the bundled engine's image was
  linked from clangd's libraries alone and carried none of them, on every system, since the engine is
  an ok image. A request for code actions was answered with the fixes of its diagnostics and
  otherwise with an empty list; the server passed on what it was given. The engine is
  `23.1.0-mcppls.12` (mcppls-clangd 0.0.23), whose image links them, and which is not packaged unless
  it answers such a request.
- **A file that ends clangd costs the session that file, not the engine.** The reports of #86 showed
  the server's own part in the loop: every exit was recorded as `-1`; the files set aside were the
  ones last asked about (in an editor at rest, every visible file -- `main.cpp`, which could not
  reach the fault, while the file that did stayed); and a file set aside went back on an edit, on
  "the modules it imports were built again" (built again by the restart), and in every new session,
  each return one more engine start. Now:
  - the exit keeps the number the system gave it and its name: `clangd ended by an illegal
    instruction (0xC000001D) while building src/ui/monitor_view.cppm`, `SIGSEGV (signal 11)`
    elsewhere; `lastExit` and the `engine-exit` event carry `exitCode`, `exitCondition`,
    `endedByEnvironment`, and where the runner reports a fault (Linux, macOS) its condition and
    frames as image offsets;
  - the suspect is the file whose build was in flight when clangd ended. One such file is set aside
    at that first exit; several, or none, cost each a strike as before; a clangd ended from outside
    (killed, terminated) is nobody's;
  - a file that ended clangd is kept in a crash ledger in the workspace's cache and goes back once
    a term (2, 4, 8, 16 minutes, an hour, a day), whatever happens meanwhile: an edit, a rebuilt
    module, a changed command and a new session make it eligible and nothing more. After a second
    exit an unchanged file is not tried again until it or its modules' sources change. **Restart
    clangd** tries it again at once; a build that does not end clangd clears the record; another
    engine starts clean. The status names the file, the count and the condition
    (`file-ended-engine`).
- **A session keeps a reserve of engine starts.** The sandbox's table of granted directories (64 a
  server process, a slot per read-only grant per start, none returned up to openkal-windows 0.21.0
  and its Linux and macOS counterparts) is counted: while three starts are left the server makes no
  restart by itself -- clangd is paused (`engine-paused`), mcppls's own engine answers, and the
  three are the person's. The refused start says how many starts were made (it said "33" for 17: a
  generation counter), is written to the log each time (it reached only the status and a bundle),
  and offers **Restart Server**, which restores the table in a second. openkal-windows 0.22.0
  returns the slots; the count stays as the backstop until the platform pin has it.
- **A kept answer sent while clangd was between an exit and its restart** was answered `cancelled`
  to the editor, and the server could write to memory it had freed (found by the new `engine-trap`
  fixture): the job is finished before its engine requests are detached.
- A released payload's `build.dirty` was `true` for the lock file the build tool rewrites; it now
  means a tracked source differs, and names the files. The semantic-kit log line no longer reads as
  the project's target when it is the host's default.
- **`mcppls query symbol` could answer without the definition, and `query refs` with "no symbol
  named ...", when its own start was slow** (a cold machine, or a first query beside a session that
  had just begun). A query by name waits for clangd's index before it asks; it knew the index's
  report by any progress report, and the server's own ("loading", "preparing modules", shown when a
  start takes long enough to be worth showing) counted as one. The query then asked a clangd that had
  not read its database yet, and answered with what the module index alone knows -- the declaration.
  Only an engine's reports count now. CI met it as the first round of `stability` on a fresh runner;
  a failed `cli` check of the conformance runner now says what the command printed.
- **On macOS a file could stay without its modules for the whole session after a cold start**: no
  definition or hover across an import, and "module ... could not be built: Failed to open lock file
  anchor ..." until the file was edited. clangd builds several files' prerequisites at once when a
  session starts, and the lock that orders builds of one module sometimes cannot be opened then (the
  engine's code since mcppls-clangd 0.0.20; met in 1 to 2 of 81 stability rounds on darwin-arm64
  with this release's engine, none with 0.22.0's). Nothing about the project is wrong and the same
  build asked again succeeds: the server no longer records it as the file's module failure, and asks
  clangd to build that file again half a second later (`forceRebuild`), up to three times until the
  sources change. The race itself is follow-up in the engine.

### Added

- `engines[].details`: `buildsInFlight`, `crashLedger`, `startBudget` (starts made, slots spent,
  starts left, the reserve, `paused`), `fileIdentity` (`consistent` or `split`, the engine's own
  word on whether an open file is the node its name refers to), and under `lastExit` `reproduce`:
  the `clangd --check=<file>` command that builds the suspect alone as the session does.
- Status issues `file-ended-engine`, `engine-paused`, `engine-restart-withheld` (S3, additive).
- Conformance `code-actions` (every system), as a client that declares code action literals: the
  refactorings on a class's name, a selected expression and `auto`, in a source file and a module's
  interface unit, each one carried out -- the action's command goes to clangd and the edit clangd asks
  the client to apply holds the text. The runner's new check `code-action` does what an editor does
  with an action, and the runner answers `workspace/applyEdit`.
- Conformance `engine-trap` (Linux, macOS): a clangd ended by a signal whenever it builds one file
  -- the file is set aside at the first exit and named with the condition, the others keep clangd,
  an edit does not send it back, a second session does not hand it to clangd, three starts in all.
  `clangd-crash-closure` follows the ledger's rule. The conformance cases also run on
  `windows-2025` (Windows build 26100): every Windows row ran on build 20348, where #86's fault
  cannot occur. One case stays on the old image alone, `cmake-msvc-std`, whose own project does not
  build with the new image's CMake 4.4.5.

### Changed

- A file set aside after clangd crashed on it no longer goes back the moment the modules it imports
  are built again (0.0.17 W5, #59 U7a); that makes it eligible, and it goes back when its term ends.
- The tests are mtest 0.6.3's: the library (`mcpplibs.mtest`, `mcpplibs.mtest.manifest`) and the engine
  CI runs the cases with (`.github/versions.env`).
- CI: a pull request that names an engine candidate (`packaging/engine-candidate.json`) is tested
  with it, or its run is red. Since the engine's run has one artifact (mcppls-clangd 0.0.21) the
  payload job looked for the part where it no longer was and assembled the payload from the lock's
  engine without a word; `mcppls-devtools payload --candidate` now refuses to run without an engine.

## [0.22.0] — 2026-11-11

### Fixed

- **An include completion's second quote** ([#80](https://github.com/Sunrisepeak/mcpp-language-server/issues/80),
  the half 0.21.0 left). clangd's include item replaces the closing quote an editor auto-paired in
  its *insert* range only; its *replace* range ended at the cursor, so an editor accepting in
  replace mode (VS Code's `Replace (Tab)`) wrote the quote twice. Both ranges now end together, and
  an include line is never answered from the word cache, whose key cannot say when a header list
  changed -- the engine's own answer serves it, fresh or at most five seconds late.
- **A session ran out of engine starts** ([#86](https://github.com/Sunrisepeak/mcpp-language-server/issues/86),
  Windows and Linux alike). The sandbox that holds an engine to its directories keeps a fixed table of
  them and never returns a slot (openkal 0.20.0, measured on both systems), one slot per read-only
  grant per start; the reporter's Windows machine spent nine a start and the session's eighth start
  failed whole, `granting C:/Program Files: out of memory`. A start now grants what its system's
  driver truly adds to every compile and nothing more -- none on Windows (the plan names each
  toolchain; the MSVC and SDK roots are flags mcppls injects), `/usr` alone on Linux (the GCC
  driver's implicit include root), macOS' conventional list (its SDK and system frameworks, found
  by convention) -- and neighboring read-only grants merge, never into a volume root or the
  person's home: a start spends two or three slots and a session holds an order of magnitude more
  starts. A compiler named by a bare name resolves through PATH to its installation, and a start
  that still fails names the cause and the recovery in its status issue.

## [0.21.0] — 2026-11-08

- **Versions are a series and a patch.** `X.Y` is shared by the server and every editor plugin, `Z` is each
  component's own, so a plugin's fix is released alone (`vscode-v0.21.1`) and every marketplace still sees its
  versions rise. 0.0.21 is released as 0.21.0, continuing the count (0.0.*N* is series 0.*N*). A plugin states its
  version in `initializationOptions.plugin`, and a server of another series refuses `initialize` naming both and
  the install that matches; VS Code and CLion also check the server they are about to start. `mcppls-devtools
  version` gains `--series X.Y`, `--bump <component>` and `--print --component`; the release manifest names each
  asset's component, and a component's release carries its own files.
- **CI follows the change.** A table of components (`.github/components.tsv`) decides which jobs a pull request
  runs: a change of the server runs everything, a change of one plugin runs that plugin's jobs over the payload
  main already built for the same server, a change of the documentation runs the documentation's checks. Main,
  nightly and release runs run everything.
- **The tests are mtest's, from the directory to the line** (mtest 0.5.2, mcpp 2026.11.9.1). `tests/` holds them by
  kind: `unit/` the unit tests, `cts/` the conformance cases (`mcppls-cts`), `bench/` the measurements
  (`mcppls-bench`), `harness/` how the cases drive the server. An object is a case and its type is its kind
  (`UTest`, `CTS`, `Bench`), and what a case needs follows its name: the platforms it runs on, the machine it holds,
  the bounds of its metrics. A unit test file declares objects and no `main`; a file that starts copies of itself
  declares what a copy does (an mtest `child`). The files of a directory are one program, run as a process per file
  of its cases: the server's 44 unit test programs are one (`unit`), linking what each process reaches, with the two
  that run again with a cache of their own in `tests/isolated/`; devtools' and the harness's are one each. Every run
  is kept in mtest's store, reported in each job's summary and over every job (`unit tests (report)`). The conformance cases are written by topic (`mcpp.cpp`,
  `targets.cpp`, `cmake.cpp`, `xmake.cpp`, `inferred.cpp`, `engine.cpp`, `editing.cpp`), each fixture and each of its
  variants one line (`@polling`, `@plain`, `@vscode`, `@neovim`, `@zed`, `@warm` for a second session on the first
  one's cache, `@linked` for a workspace reached through a symbolic link). mtest lists, selects, schedules and
  records them, two at a time, divided between a platform's parts by the times main's last run measured; each failed
  check is a failure of its case, named by its id; a failing case runs once more with the server's log, which `mtest
  explain` names; a second attempt of a CI job runs only the cases that failed. A case checks that every fixture that
  bounds a time holds the machine. The fixture lists of the conformance job, its wrapper script and `mtest.toml` are
  gone, as are the in-repository harness of the unit tests and `mcppls-devtools bench`.
- **The measurements are cases with bounded metrics.** A session's start, cold and warm on one cache, bounds its first
  navigation (15 s and 5 s; the median of five, 12 s and 5 s, for a release); the review fixtures bound each rule's
  precision and recall; the semantic tokens of a large file, the agent task benchmark's data, an agent's runs and the
  user-experience scenarios' stages report what they measure. The store keeps every metric, and a CI job shows each
  beside main's history and its bounds (`mtest analyze trend`). The runner's `--navigation-budget`,
  `timing_evidence.py` and `mcppls-devtools measure summary` are gone: the bounds are stated by the cases.
- A fixture that needs CMake 4.4 states it (`requires-cmake`), and the runner puts that CMake first on the PATH of its
  prepare steps only; the measures a run writes record each check's `optional` and checks that could not run.

The bundled engine is [mcppls-clangd 0.0.21](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.21)
(`23.1.0-mcppls.10`), its ok image built with zlib as the native engines are, so it reads the index shards an engine
with zlib writes. Built with mcpp 2026.11.9.1 over openkal-platform 0.24.4 and mcpplibs.os 0.4.1; the workspace
requires mcpp 2026.11.9.1, under which a Mach-O image links its C library first, and CI finds a target's outputs
under the identity the request selects (`aarch64-macos` from Linux is `aarch64-macos-musl`).

### Fixed

- **MSVC installed outside Program Files** (#81). The image's engine is given the directories of the MSVC
  toolchain and the Windows SDK a command selects (`-Xmicrosoft-visualc-tools-root`, `-Xmicrosoft-windows-sdk-root`
  and clang-cl's `/winsysroot`, `/vctoolsdir`, `/winsdkdir`), so a Visual Studio under `D:/VisualStudio2026` has
  its headers read: 0.0.20 gave the engine only its `modules/` directory, and `vcruntime.h`, `excpt.h` and the
  STL's headers were not found, `std` became a stand-in.
- **A line logged while the process ends.** The log's state is never destroyed, so a detached thread (a daemon's
  connection, a reader of a child's output) that writes a line after `main` returns finds it whole; such a write
  ended a test image on Linux arm64 with SIGSEGV.
- **Index shards one engine wrote, another reads.** The 0.0.20 image read shards that an engine with zlib had written
  (the native engine of 0.0.19 and earlier, or another clangd) and discarded each one ("Compressed string table, but
  zlib is unavailable") before indexing again. The 0.0.21 image reads them, and each engine now keeps its database,
  index shards and module builds in a cache context of its own identity (`clangd-<version>-<platform>-<digest>`); the
  contexts other engines left are removed when an engine starts (docs/50-troubleshooting.md).
- **The image asks what a native build asks.** In the ok image, 0.0.18 to 0.0.20 checked neither whether the cache is
  on a Windows Dev Drive nor whether a Linux server runs under PRoot, without a word: mcpplibs.os 0.3 answered both only
  in a native build. Over mcpplibs.os 0.4.0 the image asks the system it runs upon (`os::on<P>`), so the Dev Drive note
  and PRoot's module builds in workers apply to every release (docs/50-troubleshooting.md).
- **One closing quote after an include completion** ([#80](https://github.com/Sunrisepeak/mcpp-language-server/issues/80)).
  clangd's include completion replaces the closing quote or bracket an editor typed after the cursor. A completion
  the server answers from an earlier answer for the same word (a word's complete list, a late answer) ended every
  edit at the cursor, so the editor's quote stayed and `#include "foo.h""` was written. An edit that reaches past
  the old cursor now reaches as far past the new one while the line after the cursor is unchanged, and an include
  line is never answered from kept answers, whose words are the code's identifiers.

### Added

- **S6, the payload manifest** (`docs/specs/s6-payload.md`): payload versions 4 and 5, and the rule by which a client
  starts the server — the host's entry and `<runner> <server.path>`, a refusal naming the platforms a payload serves,
  a refusal of a version the client does not implement. The schema and examples (the published 0.0.19 and 0.0.20
  manifests) are validated with the other specifications.

### Changed

- libarchive and xxHash are their mwrap modules (`mcpplibs.mwrap.libarchive`, `mcpplibs.mwrap.xxhash`), and no
  source or test includes a header: the operating system is mcpplibs.os's and the C library mcpplibs.mwrap.libc's.
  The archive tests' probe of the C library's `open` and `fstat`, written for a Windows image fault since fixed,
  is gone; the archive writer exercises both on every system. `mcppls-devtools check os-surface` reports a header.
- The platform is one release, `openkal-platform@0.24.4` (its okrun enters an image in its convention's
  floating-point state, so the server's image reads a JSON number on Windows as on the other systems), and every dependency is one release named by its identity in one table
  (`mcpplibs.os = "0.3.1"`, `mcpplibs.mwrap.libarchive = "3.8.7"`); mcpp 2026.11.8.1 or later builds mcppls.
- The workspace's shared tables are `[workspace.toolchain]`, `[workspace.profile.release]` and
  `[workspace.xlings.workspace]`, and one `[workspace.dependencies]` holds every shared version.
- Every file a release distributes holds ok images, the engine included, and CI tests them as such: the server's
  unit tests are built once as ok images and run on each of the four systems through its runner (`openkal-test`).
  Native programs are test tools; the native server's and the tools' unit tests run on linux-x64, and on every
  platform in a manual CI run with `native`. An engine candidate is the engine PR's ok image part, `clangd-openkal`.
- Tests that start copies of themselves start them as the system names this program (`self_command`): an ok image
  through its loader.

## [0.0.20] — 2026-11-06

The bundled engine is [mcppls-clangd 0.0.20](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.20)
(`23.1.0-mcppls.9`) as its ok image `clangd.okb` on every system, each of which it passed mcppls-clangd's acceptance
against the native clangd on (parse time at most 1.3 times, resident memory above it by at most the image's size, as
many modules built at once, and on macOS the SDK found for a command that names none; `openkal-acceptance.json`): one
engine of both architectures, started by the payload's runner. On Linux the engine
therefore needs nothing of the system: glibc and musl distributions, old and new, run it alike. One package serves every system and architecture: one payload, one
VSIX, one CLion plugin. A project is read without a compiler with the semantic kit of its target, and the payload
carries the openkal kit, with which any target's code reads with the standard library (ecosystem design 2026-10-29
§9). Built with mcpp 2026.11.5.1 over openkal-platform 0.24.0 and mcpplibs.os 0.3.0 for every target, ok
images included; the runner each system's payload carries releases the image file once the
image is loaded and verifies an okb's chunk digests on several processors at once.

### Performance qualification

- Engine 0.0.20 has a temporary Linux x64 cold-CPU exception: at most 1.25
  times native CPU and at most 3.0 additional CPU seconds in the unchanged
  304-unit warm-prime workload. Version 3 accounting is required. The original
  1.15 target and strict failure remain visible separately from release
  eligibility; other performance and correctness gates are unchanged. The
  exception applies only to this engine release and the server carrying its
  exact published bytes. The qualifying product CI measurement met the original
  1.15 target, so the exception was not applied. It expires for the next engine version. The
  [performance investigation](https://github.com/Sunrisepeak/mcpp-language-server/issues/77)
  records the server/engine OKE and OKB measurements and deferred optimization.
- Windows native and image engines use different module paths. Historical
  cold readiness was 11.667 to 16.534 seconds; warm readiness was 9.361 to
  5.344 seconds. These workload-specific results are not a general latency
  guarantee. Final server/editor UX checks remain required; the CPU exception
  does not waive failed interactions or debugger compatibility checks.

### One package for every system

- **One payload** (`payload.json` version 5): the server's okb of both architectures (`bin/mcppls.okb`), the runner
  of every system it runs on by itself (`libexec/okrun/<system>-<arch>/okrun[.exe]`, from the tree `mcpp pack --target
  openkal --mode self-contained --systems all` writes), the clangd of every platform (`clangd/<platform>/`, with its
  identity and integrity files) and the openkal kit. Its entry of a platform names the runner and the engine; the
  server, the VS Code extension, the CLion plugin, Neovim, Zed and the conformance runner take the entry of the
  platform they run on, and refuse a payload without one, naming the platforms it carries. Measured: 298 MiB, 86 MiB
  compressed, against four payloads of 26 to 42 MiB compressed each.
- **One VSIX** (`mcppls-<version>.vsix`, no target platform) and **one CLion plugin** (`mcppls-clion-<version>.zip`,
  no per-system variants), each carrying the payload. Open VSX lists the VSIX as universal.
- **The server for the command line** is the openkal tree `mcppls-<version>-openkal.zip`: the launchers `bin/mcppls`
  (POSIX) and `bin/mcppls.exe` (Windows; the `.cmd` is gone), both images and the runner of Linux x86_64 and aarch64,
  macOS arm64 and Windows x86_64; its `mcpp-package.json` says where it runs (`runs_on`). The xlings descriptor is one
  asset for the three systems, each naming the architectures `runs_on.self` covers.

### The engine as an ok image

- **A platform's engine may be `clangd.okb`** (S4-4-12; mcpp design 2026-10-30 part 2 §25.3): a platform whose row of
  `packaging/payload.lock.json` names `mcppls-clangd-openkal` uses the ok image of the engine, which the platform's
  runner starts. The payload carries the image once (`clangd/openkal/`), every entry that selects it names it with
  `engines.clangd.runner`, and its identity names `openkal`; the server verifies it as it verifies a native engine,
  and starts it, its version probe and `mcppls check` through the runner. `payload --clangd openkal=DIR` replaces the
  lock's image, as `--clangd <platform>=DIR` replaces a native engine. Every row of the lock names it (`openkal-acceptance.json`
  of mcppls-clangd 0.0.19): parse time 0.60 to 1.10 times the native clangd's, resident memory 8 to 51 MiB above it.
  The image reached that through four corrections beneath mcppls, each in the layer that owns it (ecosystem design
  2026-10-30 part 2 §25.9): LLVM answered no physical cores for the image's target, so it prepared one module at a time
  where the native clangd prepares two (openkal 0.19's `kal_task_cores`, and `kal_task_set_priority` for background
  threads); every program's identifier was 1, so a module lock named its reader as its owner (openkal-musl 0.24); on
  macOS each thread-local access of the image made a system call (openkal-macos 0.17.1), 1.25 to 1.96 times the native
  parse time before and 0.90 to 1.00 after; and on macOS clangd found no SDK for a command that names none, which the
  standard library module needs (the openkal series asks `xcrun`, as every Apple build of clangd does). On Linux the
  image builds modules in process, as every engine does on macOS and Windows: isolated module workers, and the owned
  cache bound that is theirs, are the native Linux engine's, and the bound given to the image failed every module build
  (the bench's warm completion found nothing to complete). The conformance runner starts a payload's image engine
  through its runner.

### What the engine spends and what it reaches

- **`mcppls.resources`** (`balanced`, `performance`, `economy`; mcpp design 2026-11-03 part 4 §16): what the engine
  spends the machine for. The engine and every module worker it starts read it (openkal 0.23,
  `KAL_SPAWN_RESOURCES_*`), and each layer acts on it within itself: the runner keeps an image's prepared data and
  the snapshot of its initialisers for performance and balanced and reads a start's pages ahead for performance; the C
  library's allocator gives memory back after a second for performance and at once for economy. mcppls's own
  automatic values follow it: clangd's workers (`engine.workers=auto`) are every hardware thread for performance and
  two for economy, and the cache budget (`cache.maxBytes`, unset) is 8G and 1G. `balanced`, the default, keeps every
  value of 0.0.19.
- **An ok-image engine is given what it reads and writes** (`mcppls.grants`; part 4 §9.3). The runner of `clangd.okb`
  is started with the project (writable, the directory the engine runs in), mcppls's caches, the temporary directory
  and the runner's caches (writable), the engine's own files (read-only and unchanging), the package stores, the
  system's roots, and every directory the engine database names (read-only); a directory reached through a link is
  given under both names. A database that later names a directory the engine was not given starts it again with it.
  `mcppls.grants` adds directories (a path read-only, `rw:<path>` writable), or gives the runner's own default, the
  whole file system (`all`). `mcppls.engine.confine` has the system hold the engine to them as well (Landlock on
  Linux, the sandbox on macOS); Windows cannot, and there the engine is held by openkal alone and the log says so.
  `mcppls report` lists the directories of each start.
- **A module is rebuilt when a header is created earlier on its search path** (mcppls-clangd 0.0.20, openkal 0003):
  the engine's module workers record the names they found absent, and a BMI whose absent name now exists is built
  again. clang's own validation reads the BMI's inputs, of which such a header is not one.
- **An ok-image engine's fault report is kept** with a crash's (openkal 0.23): `openkal: fault: ...` and a line per
  frame, named from the image, are never left out of the log and go into the crash report.

### The status of a workspace, for any program

- **`mcppls status [--root <dir>] --format json`** (S3 section 8) prints the state of the servers serving a workspace
  without starting an engine: this mcppls (version, platform, payload, capabilities), the workspace (the best state
  among the live instances, the engine and its restarts, the semantic kit and the command that installs a missing one,
  the mcpp the server ran, the problems), each live instance (process, editor, state, since) and mcppls's actions
  under each editor's own id: twenty, and `installKit` with its target while the kit is missing (S3-8-7). A running server states its last `cxxModules/status` beside its `instance.json`; an
  instance whose process is gone is not counted. mcpp's IDE plugins read it instead of an extension's API object
  (mcpp design 2026-10-30 part 2 §5.2).
- **CLion: Tools | mcppls | Restart the Language Server** and **Reset the Workspace Cache**, the JetBrains ids
  `mcppls status` names.
- **A build tool runs for the root it is started in** (S2-6-8): `XLINGS_PROJECT_DIR`, which an editor started from
  another project's terminal inherits and a version manager's shim reads where the directory has no pin, is not passed
  to it. A root without a pin ran the other project's pinned mcpp.

### Installing on every system

- **The release check refuses a payload path that would pass Windows' 260 characters** under the deepest
  directory the payload is installed in (D3); the install checks run in a user directory with a space and a name
  that is not ASCII (D5) and read `mcppls status` from the installed payload.
- **docs/00-install.md states what Windows and macOS may ask**: SmartScreen and antivirus products and the
  unsigned runner (D4), the quarantine mark of a browser's zip and how to remove it (D6), and that an update while a
  server runs takes effect at the editor's next start (D8). mcpp design 2026-10-30 part 2 §10.

### The semantic kit of a target

- **Kits are chosen per project target** (S4 revision, kit version 2): the target's own kit when installed, else the
  host's, else the openkal kit of the host's architecture; a target an mcpp project asks for chooses again. A kit of
  several targets gives each its include directories in its own order (`targets`).
- **The openkal kit is in the payload**: libc++ 22.1.8 headers and the `std` and `std.compat` module sources,
  openkal-musl's headers and the generated headers of x86_64 and aarch64, 19 MiB, made from mcpp's build database of
  each openkal target. Without a compiler, offline and before the host's kit is installed, a project reads with it:
  `import std` and the standard library work; the system's own headers (`windows.h`, glibc's and the Linux kernel's)
  and macros (`_WIN32`, `__linux__`) do not. The status says what is missing and the command that installs it
  (`kit-missing`), and the state stays ready. A kit's libc++ is the version its headers carry (S4-4-5): the openkal
  kit's is not clangd's, and it is taken whatever the engine's version.
- **The target kits** (`mcppls-kit-x86_64-linux-gnu`, `-aarch64-linux-gnu`, `-x86_64-w64-mingw32`,
  `-arm64-apple-darwin`; macOS still uses the installed SDK) are xlings packages and release assets for a machine
  without the network. With the person's consent the kit of the project's target is installed in the background
  (`xlings install mcppls-kit-<target>@<version>`): by the server when VS Code asks (`mcppls.installKit`), by the
  plugin itself in CLion. The server looks for the missing kit every 30 s and reads the project with it once it is
  there, however it was installed.
- **Both editors ask, once per kit**: *Install*, *Always Install Kits*, *Copy Command*, *Don't Ask Again*; nothing
  waits for the answer, and how the install ended is told once (`kitInstall`). *C++ Modules: Ask Before Installing
  Semantic Kits in This Workspace* (VS Code) and Tools | mcppls | *Ask Before Installing Semantic Kits* (CLion) take
  the answers back. The CLion plugin now declares `experimental.cxxModules` and reads the status for this.

### Built once, tested on every system

- CI builds every platform's programs and unit tests once on Linux and runs the archived tests on Linux x86_64 and
  aarch64, macOS arm64 and Windows x86_64 (`mcpp test --no-run --archive`, `mcpp test --archive`), in both profiles;
  the server is packed once (`--pkg-format zip,okb`), the single files cover every leg and system with one command,
  and the payload, the VSIX and the CLion plugin are made once. The conformance fixture `kit-openkal` reads a project
  with the openkal kit and no target kit installed.
- `mcppls-devtools payload` assembles the one payload (`--server-image`, `--server-tree`, `--clangd <platform>=DIR`);
  `kit --openkal` makes the openkal kit, `kit --platform P --archive DIR` a target kit and its release archive, `kit
  --verify` checks a kit; `release xlings` renders the descriptors from a release's assets; `check platforms` holds
  the new CI jobs and the lock's kit names.
- **mcpp 2026.10.30.1, openkal-platform 0.18.0 and mcpplibs.os 0.2.3.** The workspace requires mcpp 2026.10.30.1,
  whose `mcpp pack` holds the legs it names and whose `mcpp test --archive` runs a leg on every system, and selects
  openkal-platform 0.18.0 with mcpplibs.os 0.2.3, which pins its openkal-linux: openkal-linux 0.18.3 (directory handles with `O_PATH`: programs start under Android's `run-as`),
  openkal-musl 0.22.9 (`pread`, `pwrite` and their vector forms) and openkal-llvm-runtime 0.16.9 (`thread_local`
  destructors in an ok image). The openkal kit is `mcppls-kit-openkal-0.18.0`; its libc++ is 22.1.8, as before.

## [0.0.19] — 2026-10-29

The bundled engine is unchanged ([mcppls-clangd 0.0.17](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.17),
`23.1.0-mcppls.5`). The CLion plugin carries its server, as the VS Code extension does, and keeps CLion's own engine
out of the files mcppls answers when the user says so; completion offers the code templates of `main`.

### Code templates for `main`

- **`auto main() -> int { }` and `int main() { }` are offered as code templates** at file scope, where a declaration
  begins and what was typed is a prefix of `main`, alone or after the template's type (`ma`, `int ma`, `auto ma`):
  a declaration no semantic engine offers, since nothing declares it yet. To an editor that supports snippets the
  cursor is left in the body; otherwise the template is inserted as written. None in a file that declares `main`
  already, in a named module unit (`main` cannot be attached to a module), inside braces, comments, literals or
  preprocessor lines (S3-6.4). The templates are one table in their own module, `mcppls.engine.native.templates`,
  merged with clangd's answer as the module-syntax keywords are; `cxxModules/report` counts templates answered
  without the engine beside the keywords' count. The conformance fixture `completion-templates` holds the rules,
  through a new check kind, `completion-item`, that reads one item's fields.

### CLion: one package per system, the server inside

- **Each system has a package of its own**, `mcppls-clion-<version>-<platform>.zip` for `linux-x64`, `linux-arm64`,
  `darwin-arm64` and `win32-x64`, carrying that platform's payload (the server's okb and runner, the pinned clangd and
  the semantic kit) at `mcppls-clion/payload/`; nothing else is installed. Its `plugin.xml` depends on the system's
  `com.intellij.modules.os.*` and `com.intellij.modules.arch.*`, by which the JetBrains Marketplace gives CLion 2026.1
  and later the package of its own system. The 0.0.18 archive held the plugin alone (25 992 bytes), and its listing
  told the user to put a payload's `bin/` on PATH, where there is no `mcppls`.
- **CLion 2026.1 and later** (`sinceBuild` 261, the first IDE the Marketplace does this for); the Plugin Verifier checks
  2026.1 and 2026.2.3.
- **The server is the one the package carries**: `MCPPLS_SERVER` (development and tests), then `<plugin>/payload` as its
  `payload.json` says, then `mcppls` on PATH for a build without a payload. A payload built for another system is
  refused with what to install; a runner or clangd that lost its executable bit in an installation gets it back, and
  the packages keep the bit. With no server the plugin says so once per project instead of failing to start.
- `mcpp run --features clion -p devtools -- extension --editor clion` builds this system's package;
  `--payloads DIR` builds one per platform it holds (the release does). `--install` unpacks the package; the server
  Zed falls back to (`<user data>/mcppls/payload`) is no longer installed for CLion and goes with Zed.
- CI's CLion test runs the sandbox of this system's package, with nothing on PATH, so what it starts is the server the
  package carries; the release checks install each platform's package and have its server answer a project.
  `mcppls-devtools check platforms` holds the CLion build's platforms to the lock.

### CLion: one engine per file

- **CLion's own engine also analyses a folder no build system configures**, with the default compiler, so in the files
  mcppls answers its problems and completions came twice. The first time a project has such a file the plugin asks,
  once: *Use mcppls only in this project*, *Always use mcppls only*, or *Keep both*; nothing changes until it is
  answered. Settings | Tools | mcppls holds the answer for every project and for this one, and Tools | mcppls has *Use
  mcppls Only in This Project* and *Restore CLion's Engine in This Project*.
- **"mcppls only"** sets those files' highlighting level to Syntax (the inspection widget's level, which CLion Nova's
  frontend passes to its backend, so it reports syntax errors alone there; the platform's inspections stop) and keeps
  the completion list to mcppls's items and live templates. Syntax colouring, gutter icons and mcppls's diagnostics
  stay. Every lowered level is remembered and restoring puts it back, except where the user changed it since.
- Another plugin that may run a language server for C and C++ (LSP4IJ) is named once per project, with the way to turn
  it off. The question replaces the notice that both engines answer a modelled project when "Also for projects CLion
  models" is on.

## [0.0.18] — 2026-10-27

The bundled engine is unchanged ([mcppls-clangd 0.0.17](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.17),
`23.1.0-mcppls.5`). This release moves the server onto [mcpplibs.os](https://github.com/mcpplibs/os), ships it as
one okb of both architectures that every system's runner starts, builds over openkal-platform (mcpp 2026.10.27.1),
and follows the build record mcpp writes.

### Colours of large files

The semantic tokens of a file need clangd's syntax tree of the whole file; a completion needs only its preamble and
the text. In a 10 000-line file importing three modules the first completion came at 0.66 s and the colours at 2.96 s,
and every edit sent the whole file's tokens again, 1 015 373 bytes (`tokens-large-file`, mcpp design 2026-10-28 §11.1).

- **Colours come at once and follow the text.** The server keeps clangd's last tokens of each open file, moves them
  with every edit (a token the edit touches waits for clangd) and answers from them at once; a
  `workspace/semanticTokens/refresh` follows within 20 ms when clangd's answer differs from what the editor shows.
  After an edit the answer comes in 0.02 s (was 0.97 s, the typing pause and the rebuild). An editor that cannot be
  refreshed waits for clangd, as before.
- **A file opened again is coloured before clangd has read it.** The tokens of a saved text are kept on disk
  (`tokens/` in the workspace's cache, the newest 1000 within 64 MiB), under a key of the text, the command, the
  versions of mcppls and clangd, and the module interfaces the file reads; any other key is a miss. A warm open of
  the large file has clangd's colours at 0.05 s, before its first completion at 0.15 s (were 0.76 s and 0.22 s).
- **An edit sends the change, not the file.** Every whole answer carries a `resultId`, and `full/delta` is answered
  with one edit: 71 bytes after inserting a line.
- **A range is cut from the whole**, at once, so `range` is declared whether or not clangd answers range requests.
- Merging clangd's tokens with mcppls's own is one pass over each (was a comparison of every pair), without JSON in
  between.
- `cxxModules/report` counts the answers by kind (`semanticTokens.answers`), the kept files' hits and writes, the
  refreshes and the server's own time per answer. `mcppls-devtools bench tokens` measures the fixture, and CI's
  bench-validate job holds the criteria: on a warm open the colours come no later than the first completion, an edit's
  answer is under 5% of the file's, and every change reaches the editor by refresh.

### One server for every system

- **Every payload and VSIX carries the same server: one okb** (`bin/mcppls.okb`, openkal's universal image package,
  the image of x86_64 and of aarch64), **started by the platform's runner beside it** (`bin/okrun`), as
  `payload.json`'s `server` says (`path`, `runner`). The images are built once, and CI checks that every okb shipped is
  that one, byte for byte, and that each VSIX's runner starts it on its own system ("one okb, every runner", on Linux
  x64 and arm64, macOS arm64 and Windows x64). VS Code, Zed, CLion and Neovim start the runner with the okb before the
  server's own arguments; the test harnesses (`mcppls-conformance run --server`, `bench`, `stress`) take the okb and
  start it the same way.
- **The server for the command line is one package**, `mcppls-<version>-openkal.zip`: both images, the launchers
  `bin/mcppls` and `bin/mcppls.cmd`, and the runner of Linux x86_64 and aarch64, macOS arm64 and Windows x86_64, so it
  needs nothing installed. CI packs Linux's and Windows' runners on Linux and macOS's on macOS, and joins the two with `mcpp pack --merge`.
- **Or one file**: `mcppls-<version>-<system>-<arch>` (`linux-x86_64`, `linux-aarch64`, `macos-aarch64`,
  `windows-x86_64.exe`), the platform's carrier with the image inside, which runs it from memory.
- These replace the per-architecture `.oke` assets and the program of each system carrying its image (M3). The
  xlings server archive of each platform is that platform's single file.
- The server names what starts it again (`review`, the workspace daemon, the login shell's environment report) as
  the system does, an image's loader included, and finds its payload around its image.

### mcpp projects

- **The compile database a build left is found where mcpp 2026.10.26.2 puts it.** That mcpp writes no
  project-root `compile_commands.json` unless the project asks for one; when mcpp cannot be asked, mcppls reads the
  database named by `target/.last-result.json` and the configuration's `result.json`, and an older mcpp's root copy
  only when that record is missing (#71).
- **A build in a terminal, an agent's shell or an IDE refreshes the project model.** `target/.last-result.json`,
  which every build rewrites, is one of the inputs mcppls watches.

### The platform layer

- **mcppls keeps no operating-system layer of its own.** Files, processes, the environment, directories, loopback
  connections and the standard streams are mcpplibs.os's, called directly; `modules/os` and `modules/platform` are
  removed. What was generic went into mcpplibs.os 0.2.1: the bounded run (a hard bound, a grace, a drain, output
  limits), the threads of a program, environment entries as a started program's overrides, a bounded read, the
  canonical name of a file. What is mcppls's own stays here, in two small members: `modules/base` (its cache
  directory, its payload names, `file_stamp`, `make_executable`) and `modules/toolrun` (the login shell's
  environment, offline and recorded runs, and the rule that a program is never found through a relative PATH
  entry). The system is a value (mcpplibs.os's `host()`), never a preprocessor branch, so the same source builds
  for a system and as an image.
- **The server builds over a C library on openkal on every system.** On macOS and Windows the Linux, macOS and
  Windows units of mcpplibs.os 0.2.0 included the SDK's headers and passed `path::c_str()` to Win32, which a
  C library on openkal does not provide; 0.2.1 declares what it calls itself.
- **Removed workarounds.** WA-PLATFORM-001 (the Darwin pipe protection): openkal-macos ignores SIGPIPE for its own
  writes. The early PRoot start by `execve` and the patched copy of openkal-linux under `vendor/`: openkal-linux
  0.18 starts programs that way from the first start under PRoot, and keeps every register PRoot rewrites. The
  Win32 declarations for process times and identity, and the Windows loopback reads in slices: mcpplibs.os
  answers both on every system, and openkal-windows' sockets carry both directions at once.
- **A process's CPU time and identity are known on every system**, Windows and macOS included, from openkal's
  program information instead of `/proc` and `ps(1)`. A workspace lease an older server wrote names its start in
  another scheme and is judged by whether its process is alive, so an upgrade never takes over a live server's
  workspace.
- On Windows a program found on PATH by a bare name is never the extension-less file beside its `.cmd` shim.

### Building mcppls

- **One platform for every target** (mcpp SPEC-013): the workspace selects openkal-platform 0.17.3 for Linux, macOS
  and Windows, whose hosted arrangement is openkal-musl and openkal-llvm-runtime over the system's openkal, and mcpp
  selects it for the ok images (`<arch>-openkal`). No member declares a C library, a C++ run-time, okld, okrun or a
  link any more; `[workspace.package] mcpp = ">=2026.10.27.1"` makes an older mcpp refuse instead of building
  without them. CI also builds every build program of the graph as an ok image
  (`--host-platform openkal-platform@0.17.3`) on the three systems.
- **A payload's server is the image form by default.** `mcppls-devtools payload` packs the okb
  (`mcpp pack --pkg-format okb`) and a self-contained universal package of this system, and carries the okb and
  this system's runner; `--server-image` and `--server-runner` name them for another platform, and `--server` still
  carries a program. `payload --verify` checks both forms.
- CI finds the platform's tools as mcpp names them (`mcpp toolchain install --target`, `mcpp self env --target
  … --format json`), and spells the container `--pkg-format`.
- The toolchain is `llvm@23.1.3`, the LLVM of openkal-platform's version group.
- The CLion tests open an mcpp project as it is after `mcpp build` and check that CLion's Compilation Database does
  not take it (#71).

## [0.0.17] — 2026-10-24

The bundled engine is [mcppls-clangd 0.0.17](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.17)
(`23.1.0-mcppls.5`), released together with this version. This release is about following an mcpp build target,
what an idle or a crashed clangd costs you, and typing imports with autosave on.

### The engine

- **An idle clangd does next to nothing.** The engine kept the memos of a project's module checks on disk by building
  the JSON of all of them every 30 seconds, and only then finding nothing had changed. It now writes only when a memo
  changed (engine patch 0036): over ten idle minutes clangd uses about a tenth of the CPU it did. Its memory can still
  grow while idle; see Known issues.
- The engine's module workers work in sanitizer builds again (0037), which is how the engine's own nightly tests the
  module paths for memory errors; and its releases publish the unstripped clangd for Linux and macOS beside the
  stripped one, so a crash's stack can be named.

### Typing and saving

- **Typing an import with autosave on no longer asks the build tool at every pause.** A save that changes a file's
  imports asks for the project model again; while that file is still being typed in, the request now waits until it
  has been quiet for two seconds (never more than thirty), so a typed import is one run of mcpp, not one per save,
  and the status no longer turns `loading` and back every couple of seconds (#59 U15).

### When clangd exits

- **A clangd that is killed (or stops with no crash report) no longer takes the file you are typing in away from it
  for two minutes.** An exit that names no file is a strike against the files clangd was working on, not a verdict:
  only a second such exit on the same file within ten minutes sets it aside (#59 U9).
- **A file clangd crashed on goes back to it once the modules it imports are built again**, instead of after its
  whole two-minute term: what it crashed on may have been one of those modules, half rebuilt. It goes back once for
  each such build; another crash sets it aside for a doubled term, as before (#59 U7a).
- A slow completion (two seconds and more) is recorded with where its time went -- waiting before the engine was
  asked, the engine, and what came after -- in the report's events and in diagnostic bundles.

### xmake

- **mcppls no longer breaks your own `xmake` build.** With GCC, xmake keeps each unit's module mapper file in its
  temporary directory under a name only the source's relative path decides, and your builds read it. mcppls's
  private run rewrote those files to name its own build directory, where nothing is built, and your next
  incremental build failed with `failed to read compiled module` until you ran `xmake` again (#69). Its xmake now
  runs with a temporary directory of its own (`XMAKE_TMPDIR`), beside the configuration and build directories it
  already had.
- **A project whose xmake description failed once no longer stays inferred, without its packages' include paths,
  in every later session** (#68). xmake's module scan cache is updated only by a build; mcppls describes without
  building and configured its state again in place, so after a target was added (or, with xmake 3.1.1, after you
  switched mode) every `xmake project -k compile_commands` failed with `dependfile ... not found`. The private
  state is now a cache: made again from nothing whenever xmake itself, any `xmake.lua` or your `xmake.conf`
  changes, and once more when xmake says it is out of date. Resetting the workspace cache removes the private
  states of build tools too (xmake, CMake, Meson), so a reset is a fresh start. The first description after the
  upgrade takes a second or two longer.
- Both are xmake's own behaviour as well, recorded with reproductions in #24 (UP-X1, UP-X2).

### Build targets

- **mcpp analysis follows the target explicitly published in the root compilation database.**
  A unique project target is passed to `mcpp emit build-database`; missing, conflicting or opaque
  commands leave target resolution to mcpp with an explanation. No build-directory timestamps or
  architecture macros are used to guess. `mcppls.buildDiscovery.mcppTarget` can fix a workspace's
  target or use `project` to keep mcpp's defaults. This follows the target, rather than recovering
  the CDB's profile, features or complete toolchain; the compile-commands provider still uses the
  complete database directly.
- Target selection runs off the language-server event loop. Changes are applied through one
  selection snapshot; an old producer response cannot replace a newer target. The status bar and
  report distinguish the adopted platform, its source and a requested target that is not applied.
- Cross-target compiler probes keep the target arguments, and a host build-program set no longer
  decides the target-side profile. Cached mcpp models are provisional until the current producer
  confirms them; a model for another target cannot be adopted as a warm cache. Producer capability
  records also follow executable identity and project selection inputs. Models cached by older
  versions without target-selection identity are regenerated once after upgrade.
- Windows 8.3 and long directory names share the same project ownership for target selection,
  producer validation and profile selection; rewriting a CDB with another spelling no longer
  makes its project units disappear from target selection. Declared workspace members also retain
  ownership through literal or one-level glob directory aliases. Original paths and arguments are kept.
- Untrusted mcpp roots keep their source-scan fallback: target selection neither starts project
  tools nor repeatedly discards their inferred model while waiting for a target it cannot select.

### Reliability and measurements

- A successful producer description can acknowledge a watched source's lexical imports even
  when preprocessing excludes some of them from the active graph. Body-only saves then avoid
  repeatedly describing the same structure; changed directives, failures and in-flight edits
  retain conservative rediscovery.
- An existing source file named as an LSP workspace folder is ignored in favor of the client's
  valid directory roots. Zed file worktrees no longer make clangd start with a source file as
  its working directory.
- Child-connection messages are encoded by the writer, after an owned snapshot is queued.
  Large JSON serialization no longer runs on the caller's event loop; FIFO order, framing and
  UTF-8 replacement are preserved. A writer encoding failure ends the connection without terminating the server.
- A workspace publishes its status after every participating engine finishes applying a plan.
  Synchronous engine callbacks no longer expose the new profile before that application completes.
  Timeline measurements retain compact transition timestamps and the busiest minute's evidence.
- Typing measurements retain bounded request timestamps and the slowest successful reply,
  together with the existing before/after server reports. Sampling, timeout and latency budgets
  are unchanged; truncated or recent evidence is identified explicitly.
- Renaming a symbol owned by mcpp's read-only engine interface is refused even from project
  references when the compiler returns only project edits. Definition and declaration ownership
  are checked before edits; unresolved or stale ownership returns an error without partial changes.

- Completion and signature-help answers arriving after a cached fallback now teach the file's
  existing adaptive wait using the entire engine request, including the foreground wait. Slow
  background answers no longer disappear from that history or report only their final tail.
  The existing wait limits and completion-completeness rules are unchanged.
- **The conformance runner writes valid UTF-8 measurements.** Bounded text no longer cuts a
  multibyte character; malformed external bytes are replaced at the artifact boundary. A failed
  measurement or evidence write reports an error and fails the run instead of aborting or passing.
- Cold/warm module-reuse checks wait for explicit engine work to finish before inspecting cache
  files. A navigation answered from the previous session's cache can otherwise expose a partially
  written BMI read copy. Missing work state or an expired wait fails; navigation budgets and the
  zero-rebuild assertion remain unchanged.
- Module builds completed inside a preparation closure count as real activity for stall detection,
  without incrementing the completed-prime counter. Resource and configuration measurements keep
  the engine activity and rebuild evidence needed to distinguish ongoing work from a stall.
- A replacement configuration database waits until the retiring engine has exited before a new
  engine starts, so old dependency closures cannot consume the next configuration's commands.
  Configuration-undo measurements also wait for explicit preparation and indexing work to finish.
- Applying a model after module preparation finishes schedules its implementation indexing sweep
  again, so changed definitions outside the open files remain discoverable.
- After a cache write failure, fixing the disk and restarting clangd restores analysis directly;
  changing the project again is no longer needed to recover the failed plan.
- The Termux nightly binds its script directory into the inner Debian rootfs, so the job can reach
  the server checks, and uses the official package source instead of a randomly picked mirror. The Zed
  smoke test uses a preinstalled clangd through Zed's own lookup instead of a GitHub download.
- On Windows with MSVC, an mcpp project that uses `import std` needs mcpp 2026.10.5.2 or later; for a 32-bit target it
  is not available with Clang at all (Clang has no coroutines on 32-bit x86 MSVC, so the MSVC STL's `std` module
  cannot be built), and such a project is read with the semantic kit (docs/20-projects.md). A conformance fixture that
  needs a newer mcpp than CI's pinned one declares it (`requires-mcpp`).
- Packaging downloads a GitHub release asset with curl when its HTTP client (tinyhttps 0.3) cannot read GitHub's
  answer: since 2026-10 the redirect carries a 9.2 KB header line, over the client's 8 KB limit. The download is
  verified against the lock the same way. This is the release pipeline only; the server makes no such downloads.
- **A change can be measured without being built again.** A manual nightly can test the payloads a pull request's CI
  already built (`payload-run`), run only the ux rounds (`scope`), run their edits stage several times in new server
  sessions (`ux-repeat`), and run a released server beside them on the same machines (`ux-baseline`), compared by
  `mcppls-devtools measure compare`; a manual nightly of a branch can test a candidate engine (docs/92-release.md).
  A released server that does not report its background work fails the checks that wait for it at once, instead of
  after their 15-minute bound.

### Known issues

- **clangd's memory can grow while idle** (#59 U13). On one of the nightly's two real projects, when the allocator
  had just given memory back before the idle ten minutes, clangd's resident memory rose by about half over them with
  almost no CPU; 0.0.16 did the same. The memo writes were not the cause (above), and a local run of the same
  sequence does not reproduce it. 0.0.18 looks at it with the engine's own memory accounting.
- **The slowest completion while typing with autosave is about 0.2 s slower than in 0.0.16** on the nightly's
  machines (one request in about 125, still well inside the 3-second budget; the 95th percentile is unchanged). It
  is probably where a deferred project reload now lands; a local comparison did not reproduce the difference.

## [0.0.16] — 2026-10-14

The bundled engine is unchanged: [mcppls-clangd 0.0.16](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.16)
(`23.1.0-mcppls.4`). This release is about what clangd does while you type and while nothing happens at all, and about
`build.mcpp` beside the mcpp extension.

### Typing

- **clangd checks the file you are typing in once you pause, not at every key.** Each version still goes to clangd
  (completion and signature help are answered as before), but without its diagnostics wanted; once the keys stop for a
  little longer than the file takes to build (0.3-1 s), the latest version is asked for with them. The semantic colours,
  highlights, code actions, hints, symbols and folding of the file -- which make clangd build the latest version
  whatever it is asked -- wait for the same pause, the latest of each; one a later key replaced is answered "content
  modified", which VS Code drops silently. Typing `std::vec`, deleting it, `arr`, `fin` in a file with Qt headers and
  `import std`: clangd builds the file 3 times instead of 16, and spends about 43% less CPU. The errors of half-typed
  text no longer flicker; they appear once you pause. `build.mcpp` and module units (what their importers read) are
  checked at every key, as before.
  `mcppls.engine.diagnosticsWhileTyping`: `auto` (the default) or `always` (0.0.15's behaviour).

### Idle

- **A build input written again with the same bytes is no change.** mcpp rewrites the lock of a build program's
  synthesised package on every run and names it among the inputs to watch (mcpp-community/mcpp#807): with a
  `build.mcpp`, the project was described again every two seconds of an idle session. A changed or created build file
  or producer input whose content is what the last description read is now ignored, whether the editor's watcher or
  mcppls's own polling reports it.
- **A place clangd answered with nothing is not asked again** until a file or the plan changes. While clangd was idle,
  mcppls asked it every half second, without end, for a completion that came back empty (a place in a file whose
  imports did not compile).

### build.mcpp and failed modules

- **A module that failed because of an error in something it imports is named.** clang begins such an error with
  `In module 'std' imported from <unit>:<line>:` or `In file included from <unit>:<line>:`; mcppls took the file the error
  is in for the unit that failed, found no module for it, and dropped the failure, so an importer said only
  "Module file '.../module-hints/M.pcm' not found". The importer now says which module did not compile and why. Where
  the failed unit is none the plan names, the importer still says what failed; where nothing is known, it says clangd
  built no BMI for the module and that the log says why.
- **`.mcpp` files are this extension's whatever language another extension gives them.** A companion extension that
  names `build.mcpp` a language of its own (mcpp-vscode up to 0.6.0) kept the file from mcppls, since VS Code matches a
  file name before an extension; the client now selects `**/*.mcpp` as well, and the server treats such a file as C++.
- **A companion extension can show which other C++ language services are active.** The extension's API has
  `otherCppFeatures()`: the active services (C/C++ IntelliSense, clangd, ccls), whether each has a setting to turn off,
  and whether `mcppls.restoreOtherCppFeatures` has anything to put back. mcpp-vscode 0.7.0 shows it as a row with a
  button.

## [0.0.15] — 2026-10-13

The bundled engine is [mcppls-clangd 0.0.16](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.16)
(`23.1.0-mcppls.4`): 35 patches, three of them new. This release is about answering at once what was answered before:
clangd stays the one source of correctness, and mcppls decides what an earlier correct answer is worth now.

### Answers in under half a second

- **What clangd answered before stands in while it is slow.** Completion, hover, signature help and go-to-definition
  keep clangd's answers under the place they were for, the type of what is before the `.` (learned from clangd in the
  background), and the name before the `::` with its aliases spelled out -- so `std::` asked in one file is answered in
  another, and a list typed away and asked for again is there at once. When clangd is slower than
  `mcppls.answer.budget` (450 ms), the kept answer goes out, and clangd's own replaces it as you type on; where clangd
  has lately answered a file within its usual budget, mcppls waits just past clangd's pace instead, so clangd's complete
  list is what goes out. A kept list goes out complete only when nothing it depends on changed; a request you cancel
  goes on in the background and is kept for the next time. Kept answers survive a restart
  (`mcppls.answer.cache`: `on`, `memory`, `off`). While clangd is idle, mcppls asks it in advance for the places after
  a `.`, `->` or `::` near the cursor that have no answer yet (`mcppls.answer.prefetch`).
- **You do not see it.** A list given so looks like clangd's own. Only an item mcppls doubts -- a member of a class
  whose text changed since -- carries a small `·` after its description, and the members the class's text added or
  removed are corrected in the list (`mcppls.completion.provenance`: `subtle`, `off`, `verbose`). A jump is given from
  an earlier answer only while the file it lands in is as it was, or the declaration is found there again exactly once.
- **A list that came up empty comes back by itself.** When a completion after `.`, `->` or `::` had almost nothing in
  time and clangd's answer arrives while you are still at the same place, VS Code shows the list without a keystroke
  (`cxxModules/completionReady`, S3 5.9).
- **Agents and the command line are told which answers are which.** A symbol or references result that rests on a
  kept answer says so in `provenance` (`authoritative`, the source, how old, whether the file that declares it
  changed). `fresh: true` (MCP) and `--fresh` (`mcppls query symbol|refs|calls`) wait for clangd's own answers;
  verify, impact and review always do; `mcppls.answer.agent: authoritative` makes every query wait.

### The engine

- **A check that found a module's inputs as they were holds for 10 s** while no file change is reported
  (`--module-input-recheck`): an importer of 25 modules no longer re-checks every input at every completion, which cost
  0.7-1.0 s on Windows. A save, a change on disk the editor reports or an edit with dirty headers checks again at once.
- **A file that imports no module completes as without module support.** Sema no longer loads the preamble's
  declarations the index already has (a header-heavy file: 0.6-0.7 s per completion to about 0.4 s); an import typed
  since, or brought in by a header, is still loaded.
- **Completion and signature help have two slots of their own** (`--interactive-actions`), instead of queueing behind
  other files' builds while modules are prepared.
- With 15 GiB or more, eight ASTs of files you switch between are kept; with 31 GiB or more, twelve.

### Seeing what happens

- The log says, at `info`, only the answers worth reading: one given from an earlier answer while something it depends
  on changed, and clangd's answer when it differed from what went out (`diff=-<n>/+<n>`). The report's `answers` counts
  how often, how fast and how often clangd's answer differed. See the troubleshooting guide.

### Documentation

- A new guide, [Laying out a module project](docs/25-module-projects.md): wrapper modules for heavy headers, each header
  in one place, `import std` without standard `#include`s, a minimal global module fragment, bodies in implementation
  units, no re-export chains, and why each makes a large mixed project faster to build and to complete in.

## [0.0.14] — 2026-10-13

The bundled engine is [mcppls-clangd 0.0.15](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.15)
(`23.1.0-mcppls.3`): 32 patches, three of them new. This release is about Windows: opening a project again and completion
as you type, where every check that a module is still good is a file operation that opens the file.

### Completion as you type

- **A module that includes `<windows.h>` no longer carries all of it.** A module's BMI kept every declaration of an
  `extern "C"` block its global module fragment includes, used or not, and nearly all of `<windows.h>` -- and of a C
  library's headers -- is in such blocks. The engine leaves the unused ones out, as it already did for a namespace's: a
  module unit that includes `<windows.h>` builds a BMI of kilobytes instead of megabytes, and a completion in a file
  that imports many of them reads only what they use (`::` in a file importing 25 of them: 2.2 s before, 0.3 s now).
- **A completion list comes whole.** clangd gives up to 1000 items instead of 100, so a list whose matches fit is
  complete and the editor filters it as you type instead of asking again at every key. A client that asks at every key
  anyway is answered from the word's complete list at once. In a file whose modules include Qt, the requests while a
  word is typed went down by about two fifths.
- **Checking a module costs less where its headers come from a package or the system.** A header of an mcpp or xlings
  package version -- the toolchain's own, such as llvm-mingw's `<windows.h>`, or a library's -- is checked by the
  version's install markers instead of one by one; system headers, the Windows SDK's and Visual Studio's included, once
  per session, as clang itself skips them. Your project's files are checked at every request, as before.
- **On Windows, preambles are kept in memory** with 16 GiB or more, instead of being written to the temporary
  directory and scanned there. New setting `mcppls.engine.preambleStorage` (`auto`, `disk`, `memory`).

### Opening a project again

- **What the last session learned is kept.** Which BMIs were up to date and what each module unit imports are written to
  the workspace cache and read back by the next session, each checked again before it is used, so a second opening
  checks instead of hashing every input and preprocessing every module unit again.
- **The files you last worked in are ready first.** The five files last opened or edited are opened in clangd as soon as
  it starts, before the editor asks; the editor takes them over as they are. With 16 GiB or more, six ASTs of files you
  switch between are kept instead of three.

### Seeing what happens

- A slow completion (200 ms or more) in a module importer says in the log where its time went; the log says what the
  last session left and which package stores are checked by their markers. On Windows, a cache that is not on a Dev
  Drive is said once, in the log and the overview (`about.cacheDevDrive`); see "Windows: a cache on a Dev Drive" in the
  troubleshooting guide. mcppls changes no security setting.

### Fixes

- A cache sweep asked for by category (`mcppls.sweepCache` with `categories`) ran none of them.
- A completion clangd answered late was not let go of when its word was given up.
- Two test programs never reported their failures; they do now.

## [0.0.13] — 2026-10-12

The bundled engine is [mcppls-clangd 0.0.14](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.14)
(`23.1.0-mcppls.2`): 29 patches, four of them new. This release is about seeing what happens, opening a project
again quickly, and editing without one failure taking the rest down.

### Completion and modules

- **Completion answers while modules are still being built.** In a file that imports modules, completion
  waits for the file's first preamble at most 600 ms and for a module the file newly imports at most 250 ms.
  Past that it answers with what there is, marked incomplete, so the editor asks again as you type and the
  imported names come once they are built. Completion used to wait for every missing module: minutes on a
  large Windows project while its modules were prepared.
- **One module that does not compile leaves the others** (#47). The files importing it keep every other
  module, `std` included; the import of the failed module says `module M did not compile: <its first error>`,
  and the error is in the default log too. The module is tried again once its source changes. With an older
  engine, its importers are answered by mcppls's own engine as before (`WA-CLANGD-014`).
- **Typing in a module unit keeps completion fast.** clangd scanned a module unit whole on every keystroke and
  every completion, its global module fragment's headers (`<windows.h>`, Qt) preprocessed again each time; it
  now keeps the scan while the body is typed in. On Windows, completion in a module unit being typed into, with a
  file importing it open, had come up to mcppls's one-second deadline.
- **A file typed into without a pause is not taken for one clangd will not finish** (#53). clangd builds such a
  file version after version under one "parsing" status; each version is now timed on its own, and a build that
  really never ends is still found.

### build.mcpp

- **A build program that does not compile leaves the project its complete description.** A half-typed
  `build.mcpp`, or one mcpp fails to compile or run for a reason of its own, no longer takes the targets' flags
  and generated units away. The state stays ready with a `build-program-failed` notice, mcpp's error is a
  diagnostic on `build.mcpp` at its line, and clangd is not restarted. The next complete description is taken.
- **A changed `build.mcpp` is applied once it is saved, left alone for two seconds, and compiles in the
  editor.** Describing the project compiles and runs the build program; a run for every autosave was the
  cost. The status says `build-program-held` while it waits. New setting `mcppls.buildProgram.apply`
  (`auto`, or `manual` with **C++ Modules: Apply build.mcpp**, `mcppls.applyBuildProgram`).
- **An include the build has not generated yet says so**: build once (**Build in Terminal**) and it has its
  semantics.

### Opening a project again

- **A checkout keeps the cached model.** The model cache records each input's content: a branch switch or a
  restored file that rewrites the build description with its own bytes leaves the cache fresh, where every
  warm start of a large Windows project began "older than its inputs" after one. When an input did change,
  the log names it.
- Together with the kept description above, a warm start no longer describes the project differently from
  the session before when mcpp fails midway, which made its modules be built again under other commands.

### Seeing what happens

- **Versions in the overview.** The status and the report carry `about`: the server, the editor package, the
  engine and how often it was restarted, the kit and the mcpp in use, with no paths (S3-4-31). VS Code's hub
  opens with them (click to copy) and the running state. An editor package that started a server other than
  its own is called out (`version-mismatch`).
- **A default log says why.** One line per start says what it cost (model, engine, first diagnostics, first
  completion, modules built and why, restarts, ready); the report keeps the last five starts. mcppls-clangd
  says why each module is rebuilt and what each file's modules cost; every ten minutes of use a health line
  sums up requests and the engine. clangd's command echo after every file build is kept at debug, and its
  errors are limited apart from its chatter. Restarts say whether they count against clangd. A turn of the
  timers that holds the event loop says which part held it. `docs/50-troubleshooting.md` lists the lines.
- Watched-file changes that are not files no longer make clangd refuse the whole notification (#53).
- The mcpp version is kept with mcpp's answer, so every describe reports it.

## [0.0.12] — 2026-10-11

The bundled clangd is now **mcppls-clangd**: LLVM 23.1.0 with 25 patches for C++ modules
([mcppls-clangd 0.0.12](https://github.com/Sunrisepeak/mcppls-clangd/releases/tag/v0.0.12),
reporting `23.1.0-mcppls.0`). Each patch maps to rows of the upstream-defects register (issue #24)
and carries a drop condition. The payload pins the engine by its binary SHA-256 and its source
identity, and the server checks both before it trusts what the engine declares.

### Completion on files that import modules

- **Completion answers from the semantic parser, quickly.** On the Qt project fixture (12 contexts,
  3 starts × 30 rounds each, Linux x64), warm completion has p95 53–91 ms and completion right after
  an edit 133–168 ms. In the same measurement, completion after an edit is at least twice as fast
  as with stock clangd 23.1. Completion loads from imported modules only the names that can match
  what was typed, shares the draft's verified imports, and lists each constructor overload once. Module importers still answer about 30 ms slower than the same
  project written with headers once warm; that gap is open.
- **Files that include heavy headers and import modules keep their preamble.** A file that
  includes Qt or `<windows.h>` and imports modules (whose own global module fragments include them
  too) used to be parsed in full, headers and all, for every request: about 0.6 s per completion
  for a Qt importer with stock clangd and before this release, and seconds per update with
  `<windows.h>`. Its headers are now kept in a preamble that is checked against every input it
  read, on Linux, Windows and macOS: 0.05 s per completion on the same Qt file. New conformance
  fixtures `ux-modules-qt` (Linux) and `ux-modules-windows` (Windows) hold answers, latency while
  typing, crashes and stalls on such projects.
- **Typing an import, or editing a module the file imports, no longer waits on a rebuild.**
  Completion on an import line, or on a blank line among the imports, uses the modules it has. An
  import nothing in the project builds keeps them too. After a dependency is edited, completion
  waits up to 250 ms for its rebuild and otherwise answers from the modules as they were, while
  the rebuild goes on. A cached dependency scan no longer reads every header again.
- **Unsaved edits count.** Dependency scans read the request's own buffers. A cached scan or BMI
  verdict is reused only after every input it observed replays unchanged, including `__DATE__`-like
  builtins and files that did not exist.

### Building modules

- **Prerequisite modules build as one bounded, cancellable graph.** Independent modules compile in
  parallel within a shared limit. A cycle fails before any BMI is built, and closing a document
  cancels its waits. A module change rebuilds only the modules that depend on it.
- **On Linux, module compilers run in supervised worker processes.** They stop when clangd dies,
  are admitted against a shared memory budget, and the files they leave are collected once nothing
  holds them.
- **Malformed module directives recover in place.** A missing `;` is reported on the directive
  that lacks it, and a directive after a missing BMI no longer derails the rest of the file. The
  product's own relocation of that diagnostic (WA-CLANGD-006) retires for an engine that declares
  the fix.
- **An import of a module nothing provides is reported, and the file keeps answering.** A module
  unit whose import resolves to nothing no longer stalls clangd or the files that import it. For
  an engine that declares this (`unresolved-import-recovery`), the product stops giving such an
  import in a file that provides no module a stand-in, and stops setting a file aside while an
  autosave has such an import on disk (WA-CLANGD-013). Typing an import with autosave on no longer
  rewrites the engine database at each name it passes through. A module unit's own unresolved
  import still gets a stand-in, once the unit has not been edited for a few seconds, so its
  importers keep their features (WA-CLANGD-002).
- **A module built again to the same bytes keeps the modules that import it.** A BMI that was
  lost, evicted or damaged is built again, and when its bytes are the same its importers are
  reused instead of being rebuilt one by one (ux-mcpp: 42 importers after one lost module).
  Reusing a cached module no longer looks at every slot of the cache, which made each of a
  request's prerequisites cost about 12 ms, and a file's last prerequisites stay with the engine
  between requests, so typing an import no longer copies every module it needs again (1-2 s for a
  completion right after an autosave).
- **The module cache follows the workspace's cache budget.** On Linux, mcppls-clangd's own module
  cache gets three quarters of `mcppls.cache.maxBytes` (at least 1 GiB; unbounded when the budget
  is) instead of a fixed 1 GiB, past which module builds waited for room: a profile change with
  its modules beside the first profile's stalled the files that needed them.
- **Reusing a dependency scan no longer reads every header again.** A header that is on disk with
  the identity, size and modification time the scan saw, and was last modified well before it, is
  taken as unchanged, as clang does for a module's inputs. A hit on the standard library module's
  scan used to read and hash each libc++ header.

### mcpp's build programs

- **`build.mcpp` has the features of target code (#51).** From mcpp 2026.10.11.1 the build database
  describes the build programs: `build.mcpp`, the libraries of `[build-dependencies]` and mcpp's
  engine interface (`import mcpp;`), in sets of the `build-program` configuration. `build.mcpp` is
  read as C++ with the arguments mcpp compiles it with, so navigation, hover, completion and
  diagnostics reach its libraries and the engine interface. Every editor integration treats `.mcpp`
  files as C++.
- **The targets and the build programs stay apart.** The default context reads a package in both
  `[dependencies]` and `[build-dependencies]` as the targets build it, and the context
  `<package>:build` reads the build programs as mcpp compiles them; build programs with a toolchain
  of their own, as in a cross build, are read there and say so. A target that imports `mcpp` or a
  library of `[build-dependencies]`, and a `build.mcpp` that imports a module of the targets, get an
  error at the import, as mcpp refuses them.
- **The engine interface is read-only.** Formatting, code actions and renames never edit
  `<MCPP_HOME>/engine/<version>/modules`, and VS Code opens it read-only.
- With an mcpp older than 2026.10.11.1, `build.mcpp` is not read, and a note in it names the mcpp
  that describes it.

### Editing

- **Formatting has an mcpp fallback.** `mcppls.format.fallbackStyle` (default `auto`): a project
  without `.clang-format` that is an mcpp project formats in the pinned mcpp style. A named style
  overrides it, and a project `.clang-format` always wins. Other projects keep clangd's default.
- **Compiler extensions complete.** Attribute syntax, cleanup functions and, on Windows targets,
  SEH constructs are offered where they are valid.
- `textDocument/semanticTokens/range` is answered, and `misc-const-correctness` no longer suggests
  `const` for a range a pipeline consumes.

### Fixes

- **"preparation-stalled" no longer fires the moment preparation starts again (#49).** Preparation
  that had finished a while earlier and was given modules again — a model reloaded, a file opened
  that imports a module nobody had prepared — measured its stall clock from the previous run's
  last progress. It reported "made no progress for a minute (34/39 done)" seconds after starting,
  and wrote a diagnostic bundle.
- A file mcppls's own engine answers for a while (its module does not compile) is no longer taken
  for one clangd will not finish once it goes back, and a syntax error in a file the editor opened
  outside the workspace is no longer reported as a project issue.

### VS Code

- **A server that crashes while starting recovers cleanly.** Recovery waits for the failed start
  to settle, then starts a fresh client through the same queue as a manual restart, under the same
  crash budget. A failed protocol write closes the connection instead of leaving an unhandled
  rejection (WA-VSCODE-003, WA-VSCODE-004). A crash report keeps the log path the server announced.

### Platforms and compatibility

- **linux-arm64 runs on far more systems.** Its clangd is the maintained engine built on an
  Ubuntu 20.04 floor, so it needs glibc 2.31 (Ubuntu 20.04, Debian 11, RHEL 9 and later) instead
  of 2.34 and GCC 12's libstdc++.
- **linux-x64's bundled clangd now needs glibc 2.31.** Stock clangd needed 2.18. On an older system
  (Ubuntu 18.04, Debian 10, RHEL 8) the bundled clangd cannot start. mcppls then keeps its own
  module-level features and says why in its status, and `mcppls.clangd` can point at another
  clangd.
- **macOS needs 12 or later** (was 11): the engine is built for macOS 12.
- An external server or clangd keeps working as before. Intel macOS still has no bundled build.

## [0.0.11] — 2026-10-04

### Completion

- **Completion comes up in files that import modules.** On such a file clangd 23.1 answers every
  completion in 0.95–1.05 s even when the BMIs are long built and cached (upstream defect UP-25,
  issue #24) — just past the 1 s answer budget, which cancelled the engine's answer at the line and
  answered with the fallback instead; after `.`, `->` or `::` the fallback is empty by design, so
  the popup sometimes never came at all. The budget now follows the file: where the core engine
  keeps answering just past the budget, completion and signature help wait up to 2.5 s for those
  answers instead of cancelling them — and where the engine answers rarely or quickly (a broken
  module rebuilding, a fan-out save, an ordinary file), the budget, the fallback and the
  user-experience scenarios calibrated on them stay exactly as they were.

## [0.0.10] — 2026-10-03

A workspace's module cache grew without bound when clangd kept crashing: every crash left its
copy-on-read copies behind, the only cleanup was clangd's own three-day garbage collection on
atime, and a real machine reached **64.36 GiB in 26.5 hours** — 97.1% of it copies, and three
orphaned instance directories holding 94.5%. mcppls now owns the whole cache the way it already
owned the module locks: what a dead generation left is swept before the next one starts, the cache
lives under a budget, and what it is doing is visible (plan 2026-10-02, `C-7…C-13`, `X-6`).

### The cache is bounded

- **A new clangd generation starts in a swept cache.** Before clangd starts — at server start and
  at every in-session restart — a background sweep removes the versioned copy-on-read copies the
  previous generation left, keeping every published BMI, and keeps what it removes older than the
  new generation's start so a concurrent start can never lose a copy it is about to write.
- **The cache lives under a budget.** `mcppls.cache.maxBytes` (4 GB a workspace) and
  `mcppls.cache.totalBytes` (16 GB over all workspaces): copies and dead instance directories go
  first, oldest-used first and only where no instance has the workspace open, and a cache that
  cannot fit without its published BMIs is reported, never pruned of them.
- **Instances describe themselves.** Every server writes `instance.json` with a heartbeat into the
  directory it works in, and a directory whose heartbeat expired is renamed aside by the lease tick
  and removed in the background. A live guest is protected by its own heartbeat even when the
  owner's lease is gone — the hole the old `cache --prune` fell into. Leftovers of 0.0.9, which
  wrote nothing, wait 24 hours (`mcppls.cache.instanceGrace`) before they are taken.
- **Windows can finally tell a dead owner from a live one** (`process_identity`): a pid another
  process has since taken no longer reads as the same server, so a crash-and-restart within the
  lease expiry no longer spawns a second instance directory there. Deletions count what they could
  not remove, and the count is visible — nothing fails silently.

### The cache is visible

- **One status item, two native surfaces.** The status bar's C++ Modules item carries the cache as
  a segment under a character budget (`mcppls.statusBar.maxLength`, default 36): hover for a
  read-only card in three zones — the project (state dot, module and unit counts, the real
  preparation progress), the cache (one table: a coloured dot-matrix bar a class and a bold
  total row against the budget, the bars tiny self-drawn SVGs because hover text cannot carry
  colour), and the actions (sweep, open logs & reports, copy the agent prompt) above the
  repository link — click for the hub, a QuickPick in four
  groups (overview, clean, diagnostics, feedback), every entry with its codicon, one primary action
  (**Sweep the Module Cache**, with an eye button for a dry run), a `Details` drill-down into the
  largest modules and an `Open a directory…` drill-down into the three places a report names. No
  webview, no side bar, no new UI surface.
- **The sweep command.** `mcppls.sweepCache` (extension: `mcppls.sweepWorkspaceCache`) removes what
  no engine holds — copies, trash, dead instance directories, and stale command directories only by
  explicit request where no engine is live — without stopping an engine and without a rebuild;
  `mcppls cache --prune` is the same rules on the CLI, with `--dry-run`, `--older-than`,
  `--max-size` and an instances-only report. The classified numbers
  (`canonical` / `copies` / `instances` / `trash`) replace the old "each module may be stored twice"
  guess, in the CLI, in the status, and behind the new `cxxModules/cache` request.
- **A task book for a local AI agent.** The hub copies the agent prompt — verified facts, the
  read-only checks each with what healthy looks like, the output contract (a verdict, the evidence,
  what could be done without deleting), and a bug branch that asks the developer first and only
  then drafts the issue itself, shows the draft for approval, and never uploads logs or bundles;
  `mcppls cache --prompt agent|issue` prints the same text anywhere else.
- **The editor speaks the display language.** English and 简体中文: the manifest through
  `package.nls*`, the runtime words through `l10n/` bundles, with key-parity tests holding the two
  together; the server's logs, CLI and prompts stay English. A `bundlesDirectory` field joins
  `cxxModules/cache`'s `paths`, so a client never guesses where a diagnostic bundle lands.
- **Hardened by the pre-release review.** A 0.0.9 instance working beside a 0.0.10 one keeps its
  cache: the lease tick now gives an undescribed instance directory the same 24-hour grace the
  sweep does, and a reset no longer deletes the resetting instance's own `instance.json` (the
  heartbeat that says it is alive). The sweep command and a stale `cxxModules/cache` walk the
  tree off the event loop — the reply arrives when the work is done, and no request or lease
  renewal waits behind minutes of filesystem work; every sweep, background or interactive, is one
  at a time with later ones coalesced. An unreadable process identity (another user's process on
  Windows, a failed `ps` on macOS) no longer reads as a dead lease owner — only a definite answer
  releases a lease early. A crashed clangd no longer pins its generation's start forever, so
  `staleCommands` sweeps are possible again after a crash. Clock steps back no longer reap every
  live instance. Budget settings that do not parse are rejected whole (`1.5G` is not `1G`) and
  logged; deletions count what they could not take instead of what they attempted; a dry run
  changes nothing the server remembers; a multi-root sweep answers with the sum over its roots.

## [0.0.9] — 2026-10-02

Completion on a project without modules as fast as plain clangd's, and the rest of issue #37. clangd's
modules support made every completion in a header-heavy project about three times slower (vulkan-hpp:
259 ms at the median through mcppls, now 97 ms); a project that uses no modules now gets clangd without
it. A view that cannot be const is no longer said to be, settings no longer show `undefined`, an xmake
project no longer starts with a configuration that must fail, a download that is needed says what it is
and what else helps, and a fetch you ask for reports how it ended. A second editor window, or a server
left behind by a reload, no longer makes the next one start cold. The analysis and the plan are
`.agents/docs/2026-10-01-0.0.9-plan.md`.

### Completion and diagnostics

- **Completion on a project without modules is as fast as plain clangd's again** (issue #37). clangd's
  modules support scans a file's module dependencies again for every completion; on vulkan-hpp that took
  completion from 82 ms to 254 ms at the median, 869 ms at worst, in sources and headers alike. A project
  whose plan has no module unit, no module import, no `import std` and no stand-in now gets clangd without
  `--experimental-modules-support`; the verdict is kept for the next session, and the first plan that uses
  modules restarts clangd with it (workaround `WA-CLANGD-009`, UP-23 in issue #24). Through mcppls, the
  same completions went from 259 ms to 97 ms at the median.
- **No "can be declared 'const'" for a view that cannot be const** (issue #37). clang-tidy 23.1's
  `misc-const-correctness` says so of a variable holding a filter, drop_while, chunk_by or split view, or
  a view built on one, although none of them has a const `begin()`; that diagnostic is dropped and the
  check's others are kept (workaround `WA-CLANGD-010`, UP-22 in issue #24).

### Starting

- **A second instance plans with the owner's model at once** (issue #37). A server that finds the
  workspace served by another instance works in a private directory; it now reads the owner's cached
  project model, read only, instead of planning from scanned sources and restarting clangd when the
  build tool answered (3 to 4.4 s of slow first requests on vulkan-rt).
- **A server whose editor is gone leaves.** The client's process id from `initialize` is watched (Linux
  and macOS, when the process is visible at the start); once it is gone the server exits as if its input
  had closed, and the next server owns the workspace instead of starting cold beside a leftover one.
- **clangd waits for a build tool that is known to answer soon.** With no cached model, clangd started
  on the model scanned from sources after 2.5 s and was restarted when the build tool answered, building
  its preambles twice. How long each build tool took is now kept per workspace, and clangd waits up to
  1.2 times that (at most 5.5 s more); mcppls's own engine answers meanwhile, as before.
- **A clangd restart no longer holds the event loop.** The old clangd is stopped on its own thread and
  the new one starts once it is gone; a clangd building a preamble takes 2.4 to 3.9 s to exit, and every
  request waited for it (446 ms and 1803 ms in the reporter's logs, up to 2.5 s).

### Settings

- **The settings screen no longer shows `undefined`, and `engine.workers` takes effect.**
  `mcppls.engine` and `mcppls.buildDiscovery` were plain values that were also the parents of other
  settings, and VS Code drops a child's default when its parent is a plain value:
  `mcppls.engine.workers` showed `undefined` and "Value must match regex", and the build discovery
  checkbox showed unchecked. They are now `mcppls.engine.name` and `mcppls.buildDiscovery.mode`. The
  old names still apply in every editor, Neovim and Zed `init_options` included; VS Code offers once to
  move your values to the new names and changes nothing until you click. `mcppls.engine.workers` now
  reaches the server, accepts `auto` or 1 to 99 (empty means `auto`), and a change restarts it. A `null`
  in `initializationOptions` means not set, and in `didChangeConfiguration` returns the setting to its
  default; the bundle no longer reports "compiler as the wrong kind of value" for an unset compiler.

### Build tools

- **xmake no longer starts with a configuration that must fail.** mcppls asks `xmake f --help` which
  options it takes and passes on only the `xmake.conf` keys on that list. The keys xmake wrote there
  itself (`proxy`, `dotnet`, `dotnet_sdkver`) were passed back, `xmake f` refused them, and every start
  ran it twice and showed a wrong "run `xmake f -c`" notice.
- **A needed download says what it is and what else works.** The message says these are packages xmake
  would fetch or build for the project's requirements (build tools included, such as `libtool` or
  `libpthread-stubs` for a library built from source), that the run stayed offline, and that installing
  them with the system package manager works too. A run with the network allowed whose install fails
  reports `producer-install-failed` with xmake's error lines and its install log, instead of "stayed
  offline" and an offer to download the same thing again. Missing packages found by `xmake project` are
  reported the same way.
- **A download you asked for says how it ended, and can be allowed for a workspace.** After "Download
  and Continue", the status carries the outcome (S3 `onlineRun`), and VS Code tells it once: fetched, or
  failed with what failed and buttons for the log and the terminal. "Always Download in This Workspace"
  fetches every download the build description needs without asking, while the build tool still runs
  offline otherwise; "C++ Modules: Ask Before Downloading in This Workspace" takes it back. Nothing is
  written into the project.

### Diagnostic bundle and tests

- **A slow request shows whose time it was.** The report's `requests.<method>` splits the requests an
  engine answered into `engineP50Ms`/`engineP95Ms` (the engine's own time) and
  `overheadP50Ms`/`overheadP95Ms` (what mcppls added).
- The conformance suite talks to clangd directly for two canaries: WA-CLANGD-009 (completion with
  `--experimental-modules-support` more than 1.8 times slower on a heavy header) and WA-CLANGD-010 (the
  filter view's const advice). New fixtures `no-modules` and `tidy-const-views`, and a ux scenario,
  `ux-heavy-headers`, that holds completion through mcppls to 1.3 times clangd's own plus 30 ms on a
  project without modules (it fails with WA-CLANGD-009 turned off: 530 ms against 56 ms).

### Packaging

- **A released payload is no longer marked `dirty`.** Its build record counted files the build itself
  leaves in the checkout; only a tracked file that differs from the commit counts now.

## [0.0.8] — 2026-10-01

Completion that shows up. In VS Code 1.125 and later with Copilot (built into VS Code) or another
inline completion, the completion list stayed closed while you typed -- the editor waited for the
inline completion and did not even ask the server -- which read as "no keyword or variable
completion"; C and C++ now open it as you type, beside the grey text. Writing a module with autosave
no longer takes the module you are writing from clangd every few seconds, and a completion clangd
does not answer always has the file's words. A partial build description brings its stand-ins in one clangd
restart instead of one per module, the provisional model no longer prepares the project's modules,
and a clangd crash keeps what an upstream report needs. The analysis and the plan are
`.agents/docs/2026-09-30-0.0.8-plan.md`.

In a large project, completion no longer falls further behind with every save until it stops
showing: units mcppls opened to prepare modules are closed once built, a completion clangd answers
late reaches the word it was asked in, and a clangd that keeps every file queued without finishing
anything is restarted. xmake projects follow `xmake.lua` and your own `xmake f` without mcppls writing
anything into the project, and a build that names no C++ standard gets C++23 for its modules, the
standard `import std` is for. CLion (built for 2026.2.3) and Zed are opened for real in CI, and in
CLion a file is answered by one engine. That second part is `.agents/docs/2026-10-01-0.0.8-part2-plan.md`.

### Completion

- **The completion list opens while you type in C and C++, alongside inline completions.** VS Code
  1.125 changed `editor.quickSuggestions` to `{"other": "offWhenInlineCompletions"}`: with an
  inline-completion provider installed, the list was not opened while grey text showed, and otherwise
  only after 750 ms without a keystroke. On the reporter's project the server received 24 completion
  requests in 18 minutes of editing, and none while they reproduced it; it answered them in 21 ms at
  the median. The VS Code extension now sets `{"other": "on"}` as the language default of `[cpp]` and
  `[c]` (workaround `WA-VSCODE-002`, with a canary that fails once VS Code's own default changes);
  other languages keep the editor's default, a `[cpp]` / `[c]` value of yours wins, and one you set for
  every language is overridden with a line in the log saying how to keep it.
- **A completion clangd did not answer is never empty.** A file clangd does not serve (set aside,
  contained, clangd backing off after crashes) and a completion clangd answered with an error get the
  words of the file nearest the cursor and the keywords, as an incomplete list -- not on an import
  line, where only module names belong.
- **Completion in a file clangd rebuilds slowly still arrives.** Past its 1 s budget a completion
  got the file's words and clangd's request was cancelled, so the next keystroke queued behind the
  same rebuild and missed its budget too: on a large Qt and modules project, 25 of 48 completions got
  only words, and in some files clangd's never came. clangd's late answer now keeps working for up to
  10 s, the requests you make while typing the same word wait for it, and it reaches them as soon as it
  comes, its edits ending at each cursor; moving on to another word cancels it. Nobody waits for the
  kept request, so its running out is not a timeout.
- **Saving no longer rebuilds modules nothing open needs.** Each unit mcppls opens in clangd to
  prepare a module was kept open until all preparation was done, and clangd checks every open file
  again on each save: with autosave, the modules behind 15 such units (70 on xlings) were rebuilt at
  every pause, on the workers the file you typed in was waiting for. They are closed as soon as their
  module is built; the BMI stays in clangd's module cache on disk and is reused.

### Writing modules

- **The module you are writing keeps clangd.** With autosave, a module saved mid-edit does not
  compile, and containment took the module's own file from clangd together with its importers -- no
  completion, one error with no position instead of the real ones -- until the next save handed it
  back: in 92 s of writing a module it happened 18 times and half the completions in it were empty.
  The unit whose compile failed now always stays with clangd, which reads it from the editor with its
  real errors and completion. Its importers are contained as before while it does not compile (keeping
  them with clangd made clangd rebuild the modules between at every save, and on xlings an importer had
  no diagnostics for minutes); their completion now has the file's words. New fixture
  `module-edit-autosave`; ux scenario U16.
- **No "preparation stalled" while you edit the module being prepared.** An edit to a source that a
  module being prepared is built from counts as progress; the report lists the preparation units
  running, since when, and what clangd says of each.
- **The status stays ready through a save.** Once the workspace has settled, modules rebuilt because
  of an edit make it *preparing* again only when that lasts 30 s.

### Build descriptions and clangd

- **A partial model's stand-ins arrive together.** clangd reports the modules it cannot find one per
  session, so a partial model (a workspace member whose build program failed) brought its stand-ins in
  one clangd restart each -- four rounds of about 26 s on GalTranslPP. The modules whose units clangd
  already could not scan (a header or the command) are taken with the first report: one replan, one
  restart.
- **The provisional model prepares only the standard library.** With nothing cached, the project's
  modules were built with the kit's commands and built again with the build tool's a few seconds
  later. They are now prepared once the build tool's model is in. (clangd on Windows still crashes on
  GalTranslPP's files while the provisional model serves them: those are the files' own builds, not
  preparation; issue #34.)
- **A clangd busy for minutes without finishing anything is restarted.** A file clangd keeps queued
  is waiting for a worker, and was left to wait; after a module imported by much of a project was
  rewritten with autosave, clangd kept every core busy for more than fifteen minutes with every open
  file queued and nothing done, which the stuck watch (next to no CPU) did not see. A file queued for
  four minutes while clangd finished nothing for three now restarts it as a recovery, with an incident.
  The cause, named by that incident: a module's importer closed in clangd while its build ran --
  containment closes importers of a module that does not compile -- sometimes leaves the build's thread
  spinning with nobody to answer, and three such threads take all of clangd's workers. On Linux a
  worker thread at a full core for half a minute on a file clangd has not said it was building
  restarts clangd at once.
- **Modules of a build that names no C++ standard are read as C++23.** xmake writes no `-std` when
  `xmake.lua` sets no language, and clangd read `import std` with Clang's own gnu++17, which has no
  modules -- it could not even scan GCC's `std.cc`, while GCC 16 built it. Module units whose build
  names no standard are now read as C++23, the standard `import std` is for (the log says so once, and
  the report's `plan.standardAssumed`); a standard the build names is followed. Other units that name
  none are read with their compiler's own default where it differs from Clang's (GCC 16: gnu++20), and
  module units a build puts below C++20 are said once.
- **A standard library module that does not compile says so.** A scan failure of `std`'s own unit,
  or of a unit outside the workspace, was taken for a half-typed file and ignored; it is now an issue
  naming the module and clangd's first error.
- **A clangd crash keeps what an upstream report needs**: LLVM's stack dump as clangd printed it and
  the clangd binary's version and SHA-256, in the incident and in the report's `lastExit` (the
  released clangd carries no symbols).

### xmake

- **xmake describes the project whenever it can run.** mcppls runs xmake privately and no longer
  reads a `compile_commands.json` of yours first, so edits to `xmake.lua` (a late `set_languages`, a
  new target) reach the model with nothing to regenerate. The file is read only when xmake cannot run
  (xmake not on PATH, `mcppls.buildTool: off`, the private run failing on a project it never
  described); then it is watched, and a notice says once when it is older than your `xmake.lua`. Set
  `mcppls.buildTool` to `off` to read your own file on purpose. A project that used to read its own
  file may get one model replacement on the first start after upgrading.
- **Your own `xmake f` choices are followed.** mcppls reads `.xmake/<plat>/<arch>/xmake.conf` (read
  only) and configures its private run with the same platform, architecture, mode, toolchain and
  project options, so a debug project is described with `-O0 -g` rather than release flags. An option
  xmake refuses is left out with a notice, and nothing is ever written into your project.
- A `compile_commands.json` a tool is rewriting is read again a second later (up to five times)
  instead of being reported as invalid and raising a model-stale issue for a moment.
- The scanned-sources model shown while the build tool is still working no longer says the workspace
  is untrusted.

### Editors

- **CLion: one engine per file.** A project CLion models itself (a loaded CMake, compilation
  database or Makefile workspace, or a `CMakeLists.txt` at the root) is answered by CLion's own
  engine, and mcppls starts for every other project, so a file no longer gets two lists of
  completions and two sets of diagnostics. Settings | Tools | mcppls, "Also for projects CLion
  models", turns mcppls on for those too and says once per project that both engines answer.
- **CLion 2026.2.3.** The plugin is built against CLion 2026.2.3 and still loads in 2025.2 and later;
  the Plugin Verifier checks both on every pull request, and a headless CLion 2026.2.3 test (the
  server runs, a wrong import is diagnosed, `import ` completes a module name, closing the project
  stops the server) runs on release branches, nightly and pull requests that reach the plugin.
- **Zed in CI.** A real Zed (Linux, pinned stable, software Vulkan) opens a project and must
  initialize mcppls, send it the open file and receive diagnostics, with the recommended
  `language_servers` setting and with Zed's defaults, where both servers run; quitting Zed must leave no
  mcppls. The extension's choice of server is covered by `cargo test` on every pull request. The Zed
  README and the editors page make putting mcppls first and clangd off an install step.

### Diagnosis and CI

- The diagnostic bundle records the editor settings that decide whether completion shows while you
  type (`client.editor` in `environment.json`), and the report when each method was last answered
  (`requests[*].lastAt`), how much was edited (`documents`), how often completion fell back to the
  file's words (`completion.wordsWithoutCore`), and the preparation units running and since when.
- `mcppls-devtools measure budgets` gives each scenario's numbers over many runs (median, 95th
  percentile, largest, 1.3 x the 95th percentile); nightly's `ux-budgets` job runs it over the night's
  rounds, for budgets set from measurements.
- The Open VSX release check waits up to ten minutes for a VSIX to be listed.
- The report names the ten slowest files and, per file, how many completions got only words
  (`slowestFiles`), what building each file cost clangd (`engines[].details.buildTimes`: preambles,
  imported modules, AST builds) and how often clangd's late completions were used (`completion.late`).
- clangd's include cleaner stays on in module units: a new fixture, `include-cleaner-modules`, holds
  that in a module interface's global module fragment, an implementation unit and an importer it
  reports no header something uses; the troubleshooting page says how to turn it off (`.clangd`).
- Conformance: fixtures `xmake-basic`, `xmake-late-config`, `xmake-user-mode`, `xmake-no-standard` and
  `compdb-midwrite` (the Linux job installs xmake and GCC 16 from xlings), and the runner's checks
  `engine-command`, `status-never`, `write-midway` and `diagnostic-code-lines`.

## [0.0.7] — 2026-09-30

Stability and speed while you write. A person's request is answered within a budget (completion in
a second) instead of waiting up to 30 s behind clangd, background work waits until you pause, and
a restart the build description needs waits until you stop typing. A clangd that keeps crashing is
backed off instead of given up, stale module locks no longer stall preparation, and a warm start no
longer rebuilds every BMI (#30). `std` is no longer built with the project's macros, which gave
GalTranslPP "no member named 'views' in namespace 'std'". Android under Termux works (#32). When
mcppls cannot recover by itself it saves a diagnostic bundle, says where, and VS Code offers a
prefilled report, a cache reset or turning mcppls off for that workspace.
The analysis, the measurements and the plan are `.agents/docs/2026-09-30-stability-performance-plan.md`.

### Responsiveness

- **Requests have a budget.** Completion and signature help wait 1 s for clangd, hover 2 s,
  go-to-definition 10 s. Past it mcppls answers with what it has -- for a completion the words of the
  file nearest the cursor, as an incomplete list the editor asks again for as you type; for a hover
  while modules are being prepared, a line that says so -- and clangd's request is cancelled. On
  GalTranslPP completion took 29.9 s at the median. `mcppls report` counts per method which engine
  answered.
- **clangd gets the machine's threads but one** (2 to 8, fewer with little memory), no longer a
  quarter of the cores; module preparation takes every worker but one while a file you opened waits
  on it, half of them otherwise. `mcppls.engine.workers` overrides the count.
- **Background work waits for a pause.** Implementation units are built for clangd's index one at a
  time, only after 10 s without typing, opening a file or asking for anything, and typing pauses it.
- **Restarts wait for you to stop typing.** A restart for a changed build description, or for work
  clangd would not let go of, waits until typing has paused 3 s (60 s at most). A crash or a clangd
  that stopped answering still restarts at once.
- **Editing does not rerun the build tool.** A saved source whose module declaration and imports are
  unchanged only updates the index; mcpp is asked again only when a build file, another input or a
  source's module structure changes, and edits that keep coming are one run.
- **The build tool's deadline follows the project.** 5 minutes the first time, then three times the
  last run (1 to 10 minutes), instead of a fixed 60 s: GalTranslPP's `mcpp emit build-database` takes
  53-79 s on a 4-core runner, so every session there ran on scanned sources.

### Stability

- **A warm start rebuilds nothing (#30).** The cached model lost the options derived from the build
  database, so clangd got other commands after every restart and rebuilt every module; preparation
  now also records which command each module was built with.
- **`std` is built as the build tool builds it (GalTranslPP).** It was compiled with a
  representative unit's arguments, `-D`s and all; GalTranslPP defines `_RANGES_`, MSVC STL's own
  `<ranges>` header guard, which left `std` without `std::views`. Only the standard library's
  configuration macros (`_ITERATOR_DEBUG_LEVEL`, `_GLIBCXX_ASSERTIONS`, `_LIBCPP_HARDENING_MODE`, ...)
  are kept now; the dropped ones are logged.
- **A clangd that keeps crashing is not given up.** Five exits in five minutes back it off for 1, 2,
  4, then 8 minutes (`engine-crash-loop`, with Restart clangd); mcppls's own engine answers meanwhile,
  and the crash issues clear once clangd has stayed up a minute. 0.0.6 left the session on keyword
  completion until you restarted by hand.
- **Stale module locks are cleared.** A clangd killed while building a module left its lock, and on
  Windows the next clangd waited for it forever (preparation stuck at 12/25 for eight minutes). Locks
  are removed before clangd starts, and one another process holds is removed when clangd says it waits
  on it.
- **Guards no longer mistake a busy clangd for a stuck one.** A timeout behind the server's own
  background work does not set its file aside; "file is queued" does not count as no progress; the
  disk-safety wait follows how long the file took to build; a stand-in replacing a stand-in is no
  change; a unit opened in the background that takes longer than two minutes to build, while clangd goes
  on preparing modules and answering, is left alone instead of restarting clangd (on GalTranslPP that
  restart came every two minutes and preparation never finished). A file set aside and handed back while
  you type turns the status degraded only after 30 s.
- **A server restarted after a crash takes its workspace back at once**: the lease records its owner's
  process, so a dead one is not waited out.
- **A first open is not spoiled by the provisional model.** Until the build tool answers, sources are
  read with the kit's commands; a module clangd could not find that way (xlings: a unit that did not scan
  without the build's include paths) was given a stand-in in the build tool's plan too, and 49 modules
  stayed unprepared until a file changed. What clangd concludes under the provisional model now stays
  with it.
- **Typing on Windows no longer waits for clangd to read.** Everything sent to clangd was written from the
  server's one event loop, and a clangd reading slowly -- a busy 4-core Windows machine, a pipe of a few
  kilobytes, and with a half-typed import the whole file in every change -- held that loop for 11 to 13 s
  an edit on GalTranslPP: completions budgeted at 1 s reached the editor after 8 to 60 s. What is sent to
  clangd now waits on a thread of its own.
- **The event loop says when it is held.** A turn of the server's loop that takes 250 ms or more is logged
  with what it was spent on, and `mcppls report` counts how long client messages waited and what writing
  to the client cost (`server.eventLoop`). That is how the stall above was found.

### Recovery

- **Reset This Workspace's Cache** (VS Code, `:McpplsResetCache` in Neovim, the server command
  `mcppls.resetCache` for other clients) stops the root's engines, removes its cache and starts again;
  nothing to find and delete by hand. A folder reached through a symbolic link or a short name (every
  macOS temporary directory, `RUNNER~1` on Windows) is found as well.
- **Old BMIs are pruned.** Each unit keeps the BMIs of its two newest commands; older ones are removed
  in the background when clangd starts. `mcppls cache --prune` does it for every workspace no server
  has open.
- **What cannot be recovered from is captured when it happens.** A crash loop, a clangd that cannot
  start or run, a corrupt installation or preparation that stopped making progress writes a redacted
  diagnostic bundle at once (`<cache>/bundles/auto-<code>-<time>.zip`, the newest five, never uploaded)
  and the log says where it is and where to report it. VS Code shows one notification: **Report
  Issue...** (a prefilled bug report, and the bundle revealed for you to attach), **Restart Server**,
  **Reset This Workspace's Cache**, **Turn Off in This Workspace**, **Show Logs**. A server that crashes
  three times in three minutes is not restarted forever; the extension keeps a crash report.
- **`mcppls.enable = false`** keeps mcppls off in one workspace, so a project it cannot serve does not
  mean uninstalling it; the status item turns it back on. Zed, CLion and Neovim have their own ways,
  in their READMEs.
- **Issue forms**: the bug report asks for what the extension prefills and a maintainer needs; there is
  a feature request form.

### Platforms

- **Android under Termux (#32).** termux's PRoot answers `execveat` with a directory handle with ENOSYS,
  and its seccomp fast path left a register rewritten after `openat`: the server could not start
  clangd ("not supported") and failed to read files ("outside every preopened directory"). The vendored
  openkal-linux 0.15.1 falls back to `execve`, the server prefers it under PRoot and reports the sandbox
  (`server.sandbox`); an engine that cannot be started there is `engine-start-failed`, with why.
- **Code - OSS and VSCodium** run the extension's end-to-end suite in CI, as VS Code does.

### Editors

- The extension's description starts with its name: "mcppls - C++20/23 named modules that just
  work: ...".
- The palette command Reset This Workspace's Cache and the server's `mcppls.resetCache` have different
  ids: `vscode-languageclient` registers every command a server advertises, and the same id made the
  client fail to start ("command 'mcppls.resetWorkspaceCache' already exists").

### Specifications

- **S3:** an issue may carry `bundle`, a diagnostic bundle the server wrote for it by itself; it is
  redacted, stays on the machine, and a client offers once, without blocking, to report it (S3-4-22 to
  S3-4-25). `mcppls.resetCache` (section 5.6, S3-5.6-1 to S3-5.6-3); the codes `engine-crash-loop`,
  `engine-start-failed`, `preparation-stalled` and `payload-corrupt`; the report's `server.sandbox`. All
  additive; protocol version 1.

### Also

- Conformance fixtures: `reset-cache`, `mcpp-emit-edits`, and user-experience scenarios with response
  budgets on pinned mcpp and xlings checkouts (`ux-mcpp`, `ux-xlings`; the `ux` CI job on every pull
  request, three rounds a night): first responses, typing with and without autosave, fan-out saves,
  build-graph changes, killing clangd or the server, stale locks, a truncated module file, a git checkout,
  idle CPU and memory, the status timeline. The budgets were calibrated on the CI runner's first rounds;
  the plan's record says why each one moved. `clangd-cannot-load` checks the automatic bundle. CI adds `code-oss-e2e`, `proot` (the server under termux's PRoot on x64
  and arm64) and a nightly Termux job.
- Upgrading: the first start after installing 0.0.7 describes the project again (the model cache's
  format changed) and may build its modules once; every warm start after that rebuilds nothing. Settings,
  caches and editor configuration need no change.
- Deferred: Windows CPU readings for the stuck-clangd watch (K-1), lower priority for clangd (R-9),
  symbolized crashes (K-3; clangd still crashes on Windows under the provisional model, and is backed off
  with a bundle written), moving a broken module cache aside by itself (C-3).

## [0.0.6] — 2026-09-27

Go-to-definition reaches implementation units, even when you never opened them. A Qt project's
`ui_*.h` is found, its forms and resources no longer confuse clangd, and a bad moment no longer moves
the whole project to another standard library. xmake and meson projects are described like CMake and
mcpp ones, never by writing into your project, and a build description that needs a download no longer
leaves you waiting: the project is served at once, you are asked once in a notification you may ignore
forever, and building in your own terminal is picked up by itself. Every setting now has one
definition and one generated reference.
The analysis, the measurements and the plan are `.agents/docs/2026-09-27-qt-demo-navigation-discovery-plan.md`.
Upstream defects behind this are registered in issue #24 (UP-08, UP-17, UP-M4, UP-M5).

### Navigation

- **Definitions in implementation units are reached.** clangd's background index compiles a module
  unit without building the modules it imports, so a definition in an implementation unit was indexed
  apart from its declaration, or not at all, until that file had been open: in mcpp's own `prepare`
  module go-to-definition stayed on the declarations for as long as it was measured. mcppls now builds
  implementation units through clangd's foreground, a few at a time (WA-CLANGD-008): the units of an
  opened file's module and of the modules it imports first, a unit changed on disk (a `git pull`, another
  program, a coding agent) again, the rest once clangd is idle. On mcpp's source the same requests now
  land in the `.cpp` from the first answer. `mcppls.index.primeImplementationUnits = off` turns it off.
- **A definition clangd cannot link is found by name.** The search a definition request starts opens the
  units that define the name first, not the first four by file name; when clangd still answers with the
  declaration, the definition found in the module's units is the answer (same name, scopes and parameter
  types, never a guess). Asked on a definition, you still go back to the declaration.
- **An implementation unit that does not build says so** (`implementation-unreadable`): usually a missing
  header, which is why its definitions cannot be reached.

### Projects and build tools

- **Qt and other build rules (mcpp-community/mcpp#724).** A rule's inputs (`.ui`, `.qrc`, `.ts`) are no
  longer given to clangd as C++. The files a rule generates are read from your project's own `target/`
  when a build has written them; otherwise the status says which are missing and offers **Build in
  Terminal**, and the model reloads by itself once they appear. On qt-demo, `main.cpp` went from a fatal
  missing `ui_mainwindow.h` to no diagnostic at all.
- **xmake and meson are supported.** xmake is asked with its own `xmake project -k compile_commands`
  (nothing is compiled) and meson with `meson setup`, both into mcppls's cache, offline; your project
  directory stays untouched (checked file by file). Both are L3. `check`, `query` and the project
  boundaries now know `xmake.lua` and `meson.build`, and a subproject's own `CMakeLists.txt`,
  `xmake.lua` or `meson.build` belongs to the project above it.
- **CMake follows your presets and never downloads without asking.** A preset's `binaryDir` is looked
  for, and mcppls's private configure uses the preset's generator, toolchain file and cache variables.
  That configure is disconnected from its first run (`FETCHCONTENT_FULLY_DISCONNECTED`), where 0.0.5 let
  the first one download.
- **A download is asked about once, and never waited for.** When the build description needs something
  that is not on the machine, the project is served from its sources at once; a notification offers
  **Download and Continue** (the build tool may reach the network, this once), **Run in Terminal** or
  **Don't Ask Again**, and may stay unanswered forever. Meanwhile the description is asked again offline
  after 30 s, 1 and 2 minutes and every 5 after, and at once when a build file changes, so a build you
  run in your own terminal upgrades the project by itself. A partial answer from mcpp whose missing
  member needs a download gets the same offer.
- **The first model comes sooner.** With nothing cached, the build tool has 2.5 s (was 10) before the
  project is served from its sources by both engines; its model replaces that one in one switch that
  never counts against clangd's restart budget.
- **`mcppls.buildDiscovery = off`** detects no build system at all; `mcppls.buildDiscovery.providers`
  leaves out single ones.

### Engine

- **The standard library is not replaced by a bad moment.** A report that `std` has no unit, from a
  clangd that had not read the database the unit had just joined, moved qt-demo from libstdc++ to the
  bundled libc++ and restarted clangd twice. Such a report is now weighed against the database clangd
  has read, and the kit replaces the toolchain's `std` only when std's own unit fails to compile or does
  not exist.

### Settings

- **Every setting has exactly one definition** (`src/config/settings.cppm`), from which the command line,
  `initializationOptions`, `workspace/didChangeConfiguration`, `mcppls report` and the reference in
  [docs/30-settings.md](docs/30-settings.md) (both languages) are derived; a test holds them and the VS
  Code settings to it. `mcppls settings` prints the reference. A value outside a setting's vocabulary
  falls back to its default and is reported, never applied. New: `buildDiscovery`,
  `buildDiscovery.providers`, `buildDiscovery.askBeforeDownload`, `index.primeImplementationUnits`, and
  command-line spellings for `compiler` and `semanticKit`. A settings change that only needs the model
  reloaded is applied without a restart.

### Specifications

- **S3:** a `producer-needs-download` issue may carry `askOnline`, and `mcppls.describeOnline` describes
  the project once with the network; a client offering it never blocks on the question and ignores an
  answer that comes after the need is gone (S3-4-16 to S3-4-21). `project.source` gains `xmake` and
  `meson`; the report carries the settings in effect. All additive; protocol version 1.

### Also

- Conformance fixtures: `mcpp-partition-definition`, `mcpp-rules-generated`, `mcpp-emit-provisioned`,
  `mcpp-emit-partial-download`, `build-discovery-off`, `cmake-fetchcontent-offline`; `mcpp-emit-needs-download`
  covers the offer and the online description.
- mcpp 2026.9.27.1 cannot build this repository (mcpp-community/mcpp#725); CI stays on 2026.9.26.1.

## [0.0.5] — 2026-09-26

Issue #23 is fixed: modules are built again for projects compiled with LTO for the MSVC ABI. An
autosave of a half-typed `import` no longer stalls clangd, restarts can no longer leave it stuck, a
project mixing C++23 and C++26 reads both, and one command exports everything a problem report needs,
with your name, paths and secrets replaced.
The analysis of #23 with its Windows measurements is `.agents/docs/2026-09-26-issue-23-lto-module-scan.md`;
the plan, its decisions and what was measured is `.agents/docs/2026-09-26-issue-23-fix-plan.md`.
clangd's own defects behind all of this are registered in issue #24.

### Engine

- **Modules are built again under LTO for the MSVC ABI (issue #23).** clangd's module scan failed on
  every unit with the driver's `LTO requires -fuse-ld=lld`, so no module was built, imports were not
  found, and on Windows clangd then crashed until it was given up on. Every command mcppls gives
  clangd now compiles only (`-c`), which no link-phase check can fail; `-flto` and the rest of your
  command stay as they are. clangd rebuilds its module cache once, the first time a project is opened.
- **An autosave of a half-typed import no longer stalls clangd.** clangd reads a file's imports from
  its text on disk, not from the editor, so `import hello.` saved by `files.autoSave` spun a clangd
  worker at a full core (it crashed clangd on Windows), past the 0.0.4 workaround, and every request
  for the file waited behind it until clangd was restarted; an import of a module that does not exist
  yet, saved, deadlocked it the same way.
  - Every save and watched change is checked: such a file is answered by mcppls's own engine until it
    is saved again, and the status says so as a problem of the code being typed, staying *ready*.
  - A build clangd began on it just before is given 1.5 s to finish, else clangd restarts without it.
  - A module nothing provides that a save put on disk gets its stand-in within a second.
  - Measured on the hello project: 0 CPU for every clangd thread over 20 s with `import hello.` on
    disk, where 0.0.4 used a full core.
- **A crash sets aside the file clangd names.** clangd says which file it crashed on; that one is set
  aside, instead of whatever was asked about or edited in the last ten seconds (in #23, the wrong
  file). The exit code, the file and, on Windows, the exception code are in the report and the status.
- **Restarts are backed off, never refused.** Each reason has its own budget of three restarts in ten
  minutes: the database changing, recovering a clangd that stopped answering, and clangd exiting. Past
  it, the next one waits 1, 2, 4, then 8 minutes, so a stuck clangd always comes back; in 0.0.4 it
  stayed stuck until the window aged out.
  - **C++ Modules: Restart clangd** restarts it at once and is never counted.
  - Switching the toolchain, the profile or the context is not counted either.
- **Fewer restarts while typing.** A stand-in coming or going no longer restarts clangd, nor does a
  changed command of a file clangd does not have, and a restart the database asks for waits two seconds
  so the changes that follow share it. The stand-in given to a module clangd could not find is no
  longer taken for a new provider, which dropped it again and restarted clangd. A change to a file's
  imports is planned once the file has been quiet for two seconds.
- **clangd starts with the build tool's model.** A project whose build system was found no longer
  gives clangd a model guessed from its sources while the build tool runs, which clangd then had to
  unlearn (in #23, three crashes on it before the real model came). mcppls's own engine answers
  module features meanwhile, for up to a minute.
- **A build tool's partial answer is used.** mcpp now describes every workspace member it can plan,
  with an `error` naming each one it could not (S2 0.3.0; mcpp-community/mcpp#699). Before, one
  member's failure lost the whole database, which is why issue #23's CI read GalTranslPP from scanned
  sources. The rest is used, and the status names the missing member by its build description
  (`producer-partial`).
- **A command clangd rejects is said so.** When clangd's module scan fails on a command, the status
  names the first rejection in the compiler's words, as an environment problem; a missing header, as
  the project's.
- A source saved with a UTF-8 byte order mark still declares its module. When no build tool describes
  a project, `vcpkg_installed/`, `vcpkg/`, Conan and xmake caches and vendored vcpkg packages are not
  scanned, so their modules no longer show up as ambiguous.

### Diagnostics

- A directive missing its `;` is reported on the directive, not on the code after it
  (`WA-CLANGD-006`).
- An import typed and not saved yet, of a module in the project, is information ("module 'X' is in
  the project; clangd loads it once the file is saved"), not a `module not found` error
  (`WA-CLANGD-007`).

### C++26

- **A C++26 file can import what a C++23 one built.** A module's BMI is only imported under the
  standard it was built with, so in a project mixing C++23 and C++26 the C++26 files lost `import std`
  and every module ("C++26 was disabled in precompiled file"). The module units of a context are now
  read with one standard, the newest they name; plain units keep their own, and the status profile
  names the standard (`standard`, S3).
- **Sources nothing describes are read as C++26** with the semantic kit, GCC 14 and later, and Clang 17
  and later (C++23 before), so C++26 library names such as `std::saturating_add` are there.
- Contracts (P2900) and reflection (P2996) are not in clang 23 and show clang's errors; VS Code colors
  `contract_assert`, and `pre` and `post` as contract specifiers.

### Completion and coloring

- **A space after `import ` or `export import ` opens the module list** in VS Code; spaces anywhere
  else never reach the server. Setting `mcppls.completion.triggerOnSpace` (default on). Other editors
  can opt in with `initializationOptions.completion.triggerOnSpace: true`.
- **Module keywords come from mcppls**, merged with clangd's: `import`, `export import`, `module;`,
  `export module`, `module` and `module :private;`, each where it can start a declaration, and still
  there when clangd is stuck or restarting. Accepting `import` opens the module list. No name is
  suggested after `export module `.
- The `export` of every export declaration (`export namespace`, `export {`, `export int f()`) is
  colored like the one of `export module`.

### Reports and diagnostics bundle

- **C++ Modules: Export Diagnostic Bundle** (`mcppls report --bundle out.zip`, `workspace/executeCommand`
  `mcppls.exportBundle`): one zip with the report, the environment, recent server logs, incidents and
  the engine database, written locally and never uploaded.
  - Your home directory becomes `~`, your user and host names `<user>` and `<host>`, and tokens,
    passwords, keys and e-mail addresses `<redacted>`.
  - If anything is left after that, the bundle is not written at all, and the editor offers to retry
    with project paths hidden.
  - Source files are never included; crash dumps only on request.
- The diagnostic report is redacted the same way by default (`cxxModules/report` `redact`, S3-5.5-3).
- **Incidents.** A crash, a stuck or spinning clangd, a file set aside, a restart held back and a
  broken workaround premise each leave a directory under the workspace's cache (`incidents/`, the
  newest twenty, for a week). It holds clangd's latest log (clangd now logs at `info`, into memory
  only), the files' editor-versus-disk lines and which clangd thread was busy.
- Every change of the engine database is logged with what changed. The status buttons say what they
  do (Restart clangd, Export Diagnostic Bundle).

### Build

- The macOS server runs on macOS 11 again (it said 14.0), built with mcpp 2026.9.26.1.

### Known limits

- clangd's own defects are worked around, not fixed: `import a.` (UP-01, whose upstream fix is
  deferred), imports read from disk (UP-14), and a Windows crash on some units with correct commands
  (UP-13). The last one is contained: the file clangd names is set aside. Issue #24 tracks each.

### Testing

- New conformance fixtures, each failing on 0.0.4: `typing-autosave`, `clangd-crash-context`,
  `compdb-rejected-command`, `mcpp-emit-wait`, `compdb-lto-msvc`, `inferred-bom`, `inferred-cxx26`,
  `compdb-mixed-standards`, `mcpp-emit-partial`, `completion-keywords` and `diagnostic-bundle`.
- `diagnostic-code` checks take a line, a severity and codes that must be absent; `completion-contains`
  takes a trigger character.

## [0.0.4] — 2026-09-25

Typing an `import` no longer freezes the editor, the status bar says whose problem it is, and
`import` is colored. The investigation, the plan and its measurements are in
`.agents/docs/2026-09-25-import-hang-status-highlight.md`.

### Engine

- **Typing a dotted import froze everything.** clangd 23.1 never finishes a file in which a module
  name ends in `.` at the end of its line (`import hello.`, `export module a.`): it spins at a full
  core, and every later version of the file waits behind it. Typing `import hello.greet;` went
  through that text every time. The feature requests for the file went unanswered for 30 s at a
  time, and the status turned *degraded*. On Windows, the same text crashed clangd instead. clangd is now given that line with `;` right after the
  dot, which it reports at once as the error it is; nothing else about the text changes.
  Measured: every keystroke answered within 0.4 s, where 0.0.3 answered nothing for 30 s.
- **A file clangd will not finish is found and recovered even while the user keeps typing.** Before,
  the guards took a busy clangd for a compiling one, and an edit to the file postponed setting it
  aside for two minutes; the edit that caused the hang, and the edits fixing it, kept postponing it.
  - A file's build now has a budget: five times its own last build, never under 20 s.
  - Past the budget, with the editor waiting on the file, clangd is restarted at once, past the
    restart cap if need be.
  - The file goes to mcppls's own engine, which gives module-level features, and returns to clangd
    as soon as its text is anything other than the text clangd stopped on.
  - Event `engine-spin`.
- **Workarounds for clangd's own defects are registered in one place**
  (`src/engine/clangd/workarounds.cpp`). Each entry has the versions it applies to, the upstream
  defect, and when it can go. The report lists the ones in use (`engines[].details.workarounds`),
  and `--disable-workaround WA-CLANGD-<n>` turns one off.
- **Half-typed imports no longer churn the engine database.** A module nothing provides, imported
  by a file changed in the last five seconds, gets its stand-in only once the file is quiet; a
  unit that provides a module still gets its stand-in at once. A name that is no module name
  (`hello.`, as a build tool's scan of a file saved mid-edit can report) is never planned.

### Status

- **A problem in your code is a diagnostic, not a lost feature.** A missing `;`, an import of a
  module nothing provides, or a module that does not compile is reported where it is, in the
  Problems list, and the status stays *ready*. *degraded* now means the server lost something, and
  it says what and where, for example "clangd stopped responding on main.cpp; module-level features
  only for it until it changes". Status issues carry a `category` (`code`, `engine`,
  `environment`, `project`; S3).
- A change to *degraded* is shown only once it has lasted three seconds, so a condition that passes
  by itself never flickers in the status bar.

### Editors

- **`import`, `module` and `export` are colored**, and so are module names:
  - The server sends semantic tokens for module syntax, which clangd sends none for (a custom type
    `module`, with `namespace` for clients that do not ask for it), with and without clangd.
  - The VS Code extension adds a grammar that colors them as you type, since VS Code's own C++
    grammar leaves `import` uncolored.
  - Settings: `mcppls.semanticTokens.modules` in VS Code, `semantic_tokens_modules` in Neovim.
- **Other C++ extensions** can be turned off, or back on, at any time:
  - Commands *Turn Off Other C++ Language Features* and *Restore Other C++ Language Features*, in
    this workspace or everywhere.
  - A notice when one becomes active later.
  - The C/C++ extension's debugger keeps working.
  - Neovim has `disable_conflicting`.

### Known limits

- clangd 23.1 also never finishes a file in which `import std;` comes before an `export import` of
  something nothing provides. Only a file outside the project, holding such ill-formed code, gets the
  command that exposes it. mcppls sets such a file aside after two minutes, and the defect is to be
  reported upstream with the first. `.agents/docs/2026-09-25-import-hang-status-highlight.md` §13 has
  the details.

### Testing

- Conformance kinds `type-text` (a line typed one key at a time, each step answered in time, the
  status never turning *degraded*) and `clangd-check` (a workaround's canary).
- Fixtures on every platform:
  - `typing-import`;
  - `typing-import-spin`: the real spin, with the workaround off, recovered within its budget;
  - `workaround-canaries`: it fails once a clangd update fixes the defect.
- `module-faults` and `failure-at-base` now expect *ready*, naming their code issues.

## [0.0.3] — 2026-09-24

Linux arm64 is a platform, the extension is on Open VSX and is found by searching *mcppls*, and a
clangd that cannot run no longer leaves an editor stuck at start. The plan and its measurements are
in `.agents/docs/2026-09-24-0.0.3-plan.md`.

### Platforms

- **linux-arm64**: `mcppls-linux-arm64.vsix` and `payload-linux-arm64.tar.gz`, for VS Code on arm64
  Linux, and for Remote-SSH, Dev Containers and WSL on arm64 machines. The server is static; the
  clangd is LLVM's own 23.1.0 build, which needs glibc 2.34 and a GCC 12 libstdc++: Ubuntu 22.04+,
  Debian 12+ and openEuler 24.03+ (tested), Fedora 36+ (by package versions). On older systems
  (Ubuntu 20.04, Debian 11, RHEL/Rocky 8 and 9, openEuler 22.03, Amazon Linux 2023) the status says
  so and mcppls's own module features remain. `docs/00-install.md` lists them.
- The platforms a release ships are the rows of `packaging/payload.lock.json`; the extension, the
  release manifest and every per-platform CI job are checked against them
  (`mcppls-devtools check platforms`). A server knows its platform from its OS and its architecture,
  so an arm64 Linux server calls itself `linux-arm64`.

### Engine

- A clangd that dies before its handshake no longer holds the server's `initialize`: before, an
  editor waited for good (still unanswered after 330 s), with no features and no reason given. Now a
  second such exit answers it with mcppls's own features, and a loader's refusal on clangd's
  standard error (a library, or a version of one, missing) is issue `engine-incompatible` at once:
  status *error*, the loader's message quoted, no restarts, since none can help.

### Editors

- The VS Code extension and the CLion plugin carry the mcpp mark as their icon.
- The extension is found by searching *mcppls* (it was in none of the fields a store indexes), and
  by *c++ modules*, *cxx modules*, *ixx* and a few more.
- **Open VSX**: Cursor, VSCodium, Windsurf and other VS Code-compatible editors install it from there.
  A release reaches Open VSX when it is published (`publish-openvsx.yml`), after the same local
  verification that precedes the VS Code Marketplace upload.

### Testing

- Conformance fixture `clangd-cannot-load` (a stand-in clangd that fails the way the loader does, on
  every host) and the runner's `initialize-within`. linux-arm64 is cross-built, assembled,
  conformance-tested and end-to-end tested in VS Code on an arm64 runner, like every other platform.

## [0.0.2] — 2026-09-23

A module that does not compile, an old pinned mcpp or a stale compile database no longer leaves a
project stuck: measured on xlings with its pinned mcpp 2026.8.8.4, 0.0.1 never left *preparing*,
timed requests out at 10 s and kept four cores busy; 0.0.2 is ready in 8 s with no timeouts. The
findings and the plan are in `.agents/docs/2026-09-22-real-project-experience.md`.

### Engine

- A module clangd cannot compile affects only what imports it: those files are answered at once by
  mcppls's own engine, carry one `module-failed` diagnostic on the import that leads there, and are
  not prepared or sent to clangd again until the failed module's own source or command changes.
  Everything else keeps clangd.
- A module that does not compile is never a reason to restart clangd, nor is a file clangd is slow
  on while it rebuilds after a change to that file or to a module it imports (the restart waits
  until that change is two minutes old and is still needed); an edit elsewhere in the project does
  not excuse it, and clangd answering nobody is contained whatever was edited. Restarts are capped
  at three in ten minutes (`engine-restart-capped`), and modules known to fail are not prepared
  again after one.
- Every request is answered: one a person waits for (hover, definition, completion and the like)
  waits for clangd at most 30 s in all, whether clangd is starting, the file is waiting for its
  database, or its modules are being prepared, and is then answered by mcppls's own engine. Before,
  a request queued while clangd started or while its file was held had no limit at all.
- A clangd that is stuck, not busy, is restarted within seconds: it left a request unanswered,
  answered nothing else, and used next to no CPU for five seconds. clangd 23.1 has been seen to
  hang this way after a module's source changed twice within a second, answering nothing for
  minutes; a long compile keeps a core busy and is left alone. Linux and macOS (Windows gives the
  server no process times).
- A hover that would show nothing while the modules a file imports are still being built says so,
  the way it already did while mcppls prepares them: silence reads as "there is nothing here".
- The status settles: preparation that makes no progress for a minute ends in *degraded*, naming
  what failed (`modules-doomed`, `preparation-stalled`), instead of *preparing* for good.
- clangd's own `E[` lines are logged as warnings and its `I[`/`V[`/`D[` chatter at debug; a module
  clangd could not build is a warning; each stand-in is named in the log with its reason.
- A request on a file clangd has not been given yet waits for it instead of being answered empty,
  and can be cancelled; a late clangd publish no longer replaces a `module-failed` diagnostic.

### Project model

- An untrusted workspace no longer reads a `compile_commands.json` or build database a trusted
  session (or another build) already left on disk; it is L4 (sources only) by definition, as the
  docs always said.
- An mcpp that cannot `emit build-database` no longer means immediately configuring the project (or
  giving up): mcppls looks for a newer mcpp installed elsewhere on the machine and, if one advertises
  it, asks that one instead, read-only — the project still builds with the mcpp it pins. The status
  and `mcppls check` say "described by mcpp X (the project pins Y)".
- A compile database entry naming a file that no longer exists is dropped rather than breaking the
  model; the status notes it as stale. A module a dependency's build generates is looked for where
  builds leave it (the project's own build directory, mcpp's build-database cache) before mcppls
  falls back to an empty stand-in.
- `cxxModules/status` gained `project.tier` (spec S3-4-8, S3-4-9): which kind of source described
  the project (the README's L1..L4), independent of `project.level` (S1's own document-conformance
  number). The status bar and the Neovim plugin now show `L<tier>`, never `level`, which the two
  numbers sharing a range made easy to misread as the same thing.
- Scanning and a file opened while browsing no longer fold a nested project's own sources (a
  conformance fixture, a vendored copy, an example with its own `mcpp.toml` or `CMakeLists.txt`) into
  the workspace's model.
- The tier says how a model was obtained: an mcpp project described through mcpp's
  `compile_commands.json` is L3, not L1. A model is never replaced by one of a worse tier; the one in
  hand is kept and marked possibly stale.

### Testing

- `mcppls-conformance` has a `stress` check — seeded random use (opening and switching files, hover,
  definition, references, completion, symbols) with budgets for timeouts, p90, stalls, CPU and
  memory — and client profiles (`--client vscode|neovim|zed|plain`).
- New fixtures: a module generated at build time (with a current, an old and a negotiated mcpp), a
  100-module chain whose base does not compile, and pinned real projects: this repository and xlings,
  as committed and with its old mcpp pin. The mock mcpp can be too old for `emit build-database`.
- `mcpp run -p devtools -- stress` runs the matrix and compares against a baseline; Neovim and the
  VS Code suite each have a stress scenario; CI runs the failing-base fixture and the stress checks
  on Linux, macOS and Windows and the generated-module fixtures on Linux and macOS (their mock mcpp
  is POSIX-only), each client profile at least once per platform, and the real projects nightly and
  before a release.
- A fixture that fails prints the last lines of the server's own log, so a failure seen only in CI
  says what the server was doing meanwhile.

### Editors

- Neovim: a Lua plugin in `editors/nvim` (Neovim 0.10 or later) that starts mcppls for C and C++
  buffers through Neovim's own LSP client, by `require('mcppls').setup()` or, on 0.11 and later,
  `vim.lsp.enable('mcppls')`; `:McpplsStatus`, `:McpplsRestart`, `:McpplsReload`, a statusline
  component, and a one-time warning when clangd or ccls attaches beside it. CI runs it on Neovim
  0.10.4, 0.11.5 and 0.12.5 on Linux, and 0.10.4 and 0.12.5 on macOS and Windows.

## [0.0.1] — 2026-09-22

The first public release. Every artifact is a file on the GitHub release page; its `MANIFEST.md` says
what each one is and how to install it, and `SHA256SUMS` covers them all. The VS Code extension is
also on the VS Code Marketplace as `sunrisepeak.mcpp-language-server`; nothing is on Open VSX or the xlings index
yet.

### Module semantics on any compiler

- mcpp, CMake (`FILE_SET CXX_MODULES`), a bare `compile_commands.json`, or sources alone are
  normalized into one module description (L1–L4), with that toolchain's `std` — GCC, Clang, MinGW,
  clang-cl and MSVC, including MSVC STL's `import std`.
- A pinned clangd 23.1 is driven with it; mcppls's own engine adds module-name navigation, `import`
  completion, the module graph, and diagnostics for unresolved, ambiguous and cross-module partition
  imports.
- One payload per platform — the server, clangd and the semantic kit — so `import std` resolves even
  with no usable compiler on the machine. Its files are checked against their hashes at startup.

### It is never held by what it starts

- Build tools, compiler probes, CMake and git run in a process unit of their own, with deadlines that
  end the whole unit and bounded reads.
- Runs the server starts itself are offline (`mcppls.buildTool`); when a download is needed, the
  status says what is missing and offers to run the build tool in your terminal.
- Build tools get the login shell's environment on POSIX. The last session's model is cached with a
  fingerprint of its inputs and used at once, then confirmed in the background.

### Faults stay where they are

- A module nothing provides gets a stand-in unit, so one broken module does not take its importers
  with it. clangd restarts only when an imported module's unit changes, behind a rate gate; a file
  clangd stops answering is set aside and answered by mcppls's own engine.
- Degradation is visible in the status, and one diagnostic report — `mcppls report`, or "Collect
  Diagnostic Report" in VS Code — carries the model, the plan, the engines and the recent external
  runs. Logs outlive the editor.

### For coding agents and CI

Semantic queries, post-edit verification and change review over MCP (`mcppls mcp`, `--daemon` to
share a workspace) and the command line: symbols, references and callers followed through module
imports, fresh diagnostics, cross-toolchain verification, and review findings with evidence as SARIF,
LSP diagnostics or Markdown. Model-backed review is optional, off by default, and never done by the
server process itself.

### Editors

- VS Code (a VSIX per platform, carrying its payload), Zed, CLion, Claude Code and GitHub Copilot CLI.
- Built from source, every plugin is one command: `mcpp run -p devtools -- extension --editor
  vscode|zed|clion --install`, and `uninstall` to remove it. Zed's recommended last step stays its
  own palette action (`--link` does it from the command line).
- The VS Code extension writes the server's log at the level of each line; a healthy start is no
  longer shown as errors.

### Specifications

S1 build database, S2 discovery, S3 LSP extensions for modules, S4 semantic kit and S5 semantic
queries, versioned separately, with rule identifiers traced to tests, conformance checks or code.
