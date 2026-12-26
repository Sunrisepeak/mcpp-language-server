# CLion plugin

C++20 named modules in CLion through mcpp-language-server: the plugin registers `mcppls` as a
language server for C and C++ using CLion's IntelliJ Platform LSP API.

The plugin starts its bundled server, selects the project that owns each file and connects the
server to CLion's navigation and completion actions. The server resolves C++ modules and symbols.

## Build

```bash
mcpp run --features clion -p devtools -- extension --editor clion
```

That puts the payload in place (assembled, or the one `--payload` names) and runs `gradle
buildPlugin` here with `-Pmcppls.payload=<payload>`: one package for every system, carrying the
payload at `mcppls-clion/payload/` (the server, the runner of each system, the clangd of each
platform and the openkal kit), written to `target/pack/mcppls-clion-<version>.zip`; a release does
the same. Without a payload, `gradle buildPlugin` makes a plugin that carries no server and starts
`mcppls` from PATH (a build for development).
Gradle is installed for you if it is missing — `xim:gradle` declares the JDK it runs on, so the one
package brings both.

`--features clion` is what asks for it. `[workspace.xlings.workspace]` is provisioned as a set, so an
unconditional Gradle entry would make every other `mcpp run` in this project wait for it — or fail,
on a machine whose index does not carry it. Behind the feature, it costs only the person building
this plugin.

The first build downloads the CLion SDK it compiles against, so it is long and needs the network.

## Install

```bash
mcpp run --features clion -p devtools -- extension --editor clion --install
```

That builds the package and unpacks it into the plugins directory of every CLion that has
run on this machine — what **Install Plugin from Disk** does — so restart CLion afterwards.
`--clion-dir DIR` names one plugins directory instead; `--plugin FILE` installs a package you
already have, such as a release's `mcppls-clion-<version>.zip`.

```bash
mcpp run -p devtools -- uninstall --editor clion
```

## Use

The plugin starts, in this order (`ServerLaunch.kt`):

1. `MCPPLS_SERVER`, a program's absolute path (development and tests);
2. the payload it carries, `<plugin>/payload`, as its `payload.json`'s entry for this platform says:
   the system's runner `libexec/okrun/<system>-<arch>/okrun` starting the server's image
   `bin/mcppls.okb`. A payload with no entry for this platform is refused, naming the platforms it
   carries; a runner or clangd that lost its executable bit in the installation gets it back;
3. `mcppls` on the PATH the IDE sees (`xlings install mcpp-language-server`, the openkal package or
   a single file), for a build without a payload.

With none of them, the plugin says so once per project and starts nothing.

The plugin declares `experimental.cxxModules` and reads one thing of the server's status: a
`kit-missing` issue. Without a compiler a project reads with the semantic kit of its target, and with
the openkal kit until that one is installed; the plugin then asks once per kit, in a balloon:
*Install* (the plugin runs the issue's `xlings install mcppls-kit-<target>@<version>` in the
background, and the server finds the installed kit within half a minute), *Always Install Kits*,
*Copy Command* and *Don't Ask Again*, and says once how the install ended. Tools | mcppls | *Ask Before
Installing Semantic Kits* takes the answers back (`KitInstall.kt`).

CLion 2026.1 and later are supported (`sinceBuild` 261). The plugin is built against CLion 2026.2.3.
CI also installs the same packaged ZIP in stable CLion 2026.1.5.2 and 2026.2.4.1 and checks the
language features in each running IDE. The Plugin Verifier separately checks the declared oldest
CLion and the build SDK.

## Go to definition

With mcppls running, use **Go to Declaration** (Ctrl+B or Ctrl+click on the default Windows
keymap) on a named import such as `import hello.greet;` or on a function declaration in a
module interface. **Go to Definition (mcppls)** is also in the editor context menu and the
Alt+Enter actions. The server resolves the selected overload, even when its definition is in
a separate implementation unit. If it has no unique destination, CLion handles the request.

## One engine per file

CLion has its own C/C++ engine, and two engines answering the same file means two lists of
completions and two sets of diagnostics. So a file is answered by one of them:

- a project CLion models itself -- a loaded CMake, compilation database or Makefile workspace, or a
  `CMakeLists.txt` at the project root -- is CLion's, and mcppls does not start for its files;
- every other project (mcpp, xmake, a plain folder of sources) is mcppls's. CLion's engine has
  little to say about those anyway: it does not know how they are built.

Settings | Tools | mcppls has a checkbox, **Also for projects CLion models**. With it on, mcppls
answers the first kind too, which is useful when the project's modules are what CLion cannot follow.
The setting applies to files opened afterwards.

### CLion's engine in the files mcppls answers

CLion's engine also analyses a folder no build system configures, with the default compiler, and it
answers a modelled project's files too when the checkbox above is on. So in the files mcppls answers,
problems and completions would come twice. The first time a project has such a file the plugin asks,
once: **Use mcppls only in this project**, **Always use mcppls only** (every project without an
answer of its own), or **Keep both**. Nothing is changed until it is answered (`OneEngine.kt`).

"mcppls only" keeps mcppls's completions and live templates (`McpplsOnlyCompletion.kt`). On Nova
the file keeps its inspection level, including semantic highlighting and quick fixes. Classic sets
the level to **Syntax** until both engines are restored.

Earlier versions could leave a file excluded from inspections on Nova after a restart. **Tools |
mcppls | Restore CLion's Engine in This Project** also restores recorded levels for those files.
Files excluded before mcppls lowered any levels have no such record and keep their setting.

Settings | Tools | mcppls changes the answer for every project and for this one; **Tools | mcppls**
has *Use mcppls Only in This Project* and *Restore CLion's Engine in This Project*. Every level the
plugin lowered is remembered with what it was before, and restoring puts that back, except in a file
whose level was changed since (with the Nova recovery described above). Another plugin that may run a language server for C and C++ — LSP4IJ,
the list is in `OneEngine.kt` — is named once per project with the way to turn its server off: a
plugin cannot stop another plugin's server.

"CLion models the project" is asked of CLion's workspace API (`CidrWorkspaceManager`), which lives in
its C/C++ plugin and is reached through an optional dependency (`mcppls-cidr.xml`): where that API is
missing or has changed, the plugin still loads and the `CMakeLists.txt` check alone decides.

## Keeping mcppls off for one project

To keep it off for one project whatever it is, open Settings | Plugins, find this plugin, and use
the arrow beside its checkbox to disable it for the current project only (the wording depends on the
IDE version; an IDE without that choice can only disable the plugin for every project). Reopen the
project for it to take effect.

## Resetting a workspace's cache

If preparation never finishes or clangd keeps crashing, a cache left by an earlier session may be the
cause. VS Code and Neovim have a command for it (the server does the deleting). This plugin has no
action for it yet — the IntelliJ platform's LSP API does not yet offer a stable way to send a server
its own command — so from a terminal, after closing CLion:

```bash
mcppls cache                      # the workspaces that have a cache, with their names and sizes
mcppls cache --clean <name>       # remove one by name prefix; `all` removes every workspace's
```

The logs are kept; the next start prepares the modules again from a clean state.

## Tests

```bash
cd editors/clion
MCPPLS_PAYLOAD=/path/to/payload gradle verifyPlugin test
```

`verifyPlugin` runs the Plugin Verifier against CLion 2026.1 and 2026.2.3. `test` starts a headless
CLion 2026.2.3 with the IntelliJ Platform test framework and opens the projects in
`src/test/fixtures/`: an mcpp package, where it asserts that the server is Running within a minute,
that the wrong import gets mcppls's diagnostic, that `import hel` completes `hello.greet`, and that
closing the project ends the process; and a CMake project, which gets no server by default and gets
one, with the one question, when the setting is on. Tests follow a named import and two overloads
to their definitions. They also check that "mcppls only" preserves inspections on Nova, lowers
Classic to Syntax, and restores recorded levels. What CLion's own engine answers for the same files
is printed to the log.
`MCPPLS_PAYLOAD` names this machine's payload, so the sandbox holds this system's package with the
payload inside it, and the plugin starts that payload's server as its `payload.json` says (the runner
and the okb); the PATH the tests see has neither `mcppls` nor `mcpp`. CI runs `verifyPlugin` on every pull request and
the tests when the change reaches the plugin, the protocol or the server, and on release branches,
nightly and releases (`.github/workflows/ci.yml`, `clion-verify` and `clion-e2e`). The CLion
downloads are about 1.9 GB each and are cached by version.

### The packaged plugin in stable CLion

The independent `integration-tests` build installs one packaged plugin ZIP in CLion 2026.1.5.2
and 2026.2.4.1. It does not compile the plugin against each IDE: both runs test the same distributed
bytes. CI packages the candidate ZIP once after the existing headless suite, then calls
`.github/workflows/clion-stable.yml` for both stable versions. An earlier regression reuses the
current Linux x64 release server build and preserves every public 0.0.19 engine and kit file when
packaging the current adapter. Both IDEs test that same ZIP. It waits
for the existing native build matrix, without depending on candidate engine admission or another
LLVM build. Its report names the adapter and server versions separately; this regression does not
qualify the final candidate image or payload. The final candidate payload still goes through both
stable IDEs after admission. The workflow can also test
a published release without rebuilding its server or clangd.

```bash
gradle --no-daemon -p integration-tests test \
  -PpluginZip=/path/to/mcppls-clion.zip \
  -PideVersion=2026.1.5.2 -Poutput=/path/to/results
```

A virtual display is needed on a machine without a desktop, for example `xvfb-run -a gradle ...`.
`-PideHome=/path/to/clion` reuses a complete local IDE distribution. The plugin ZIP must carry its
payload: the test's PATH supplies neither mcpp nor a language server.

The test opens a module project in the actual IDE. It checks the packaged server's initialize,
a missing-import diagnostic in the editor, a completion popup item marked as mcppls's, insertion of
that item, navigation by Ctrl+B in the focused editor to an exported declaration, and process cleanup
when the project closes. It confirms that the project actually uses mcppls-only before navigation.
A second project checks that CMake stays with CLion by default. The report contains only public
versions, the ZIP digest, the current fixed stage and the checks already passed. A failure prints its
stage to the console; raw IDE logs and project paths are not published.

### In a CLion with its engine running

Headless CLion's own engine does not answer in the tests (its completion and highlighting stay empty),
so what "mcppls only" does to it is checked by hand once per release, in CLion 2026.2 with Nova:

1. Open an mcpp project (`mcpp new hello`), open `src/main.cpp`, add `import missing.module;`. Answer
   *Keep both*: the wrong import is reported by mcppls and by CLion, and typing `std::` lists items of
   both engines.
2. Tools | mcppls | *Use mcppls Only in This Project*: the inspection widget keeps its level and
   the `std::` list holds mcppls's items and live templates. Both engines may report the import.
   Reopen the project and verify that inspections and semantic highlighting still work.
3. Tools | mcppls | *Restore CLion's Engine in This Project*: both engines offer completions again.
