package community.mcpp.mcppls

import com.intellij.codeInsight.completion.CodeCompletionHandlerBase
import com.intellij.codeInsight.completion.CompletionType
import com.intellij.codeInsight.daemon.impl.HighlightInfo
import com.intellij.codeInsight.daemon.impl.analysis.FileHighlightingSetting
import com.intellij.codeInsight.daemon.impl.analysis.HighlightingSettingsPerFile
import com.intellij.codeInsight.lookup.LookupElementBuilder
import com.intellij.codeInsight.lookup.LookupElementDecorator
import com.intellij.codeInsight.lookup.LookupManager
import com.intellij.notification.Notification
import com.intellij.notification.Notifications
import com.intellij.openapi.application.ApplicationManager
import com.intellij.openapi.extensions.ExtensionPointName
import com.intellij.openapi.fileEditor.FileDocumentManager
import com.intellij.openapi.project.Project
import com.intellij.openapi.vfs.LocalFileSystem
import com.intellij.openapi.vfs.VirtualFile
import com.intellij.platform.lsp.api.LspServer
import com.intellij.platform.lsp.api.LspServerManager
import com.intellij.platform.lsp.api.LspServerState
import com.intellij.psi.PsiDocumentManager
import com.intellij.psi.PsiManager
import com.intellij.testFramework.PlatformTestUtil
import com.intellij.testFramework.TestApplicationManager
import com.intellij.testFramework.UsefulTestCase
import com.intellij.testFramework.fixtures.CodeInsightTestFixture
import com.intellij.testFramework.builders.EmptyModuleFixtureBuilder
import com.intellij.testFramework.fixtures.IdeaTestFixtureFactory
import com.intellij.testFramework.fixtures.impl.CodeInsightTestFixtureImpl
import com.intellij.testFramework.fixtures.impl.TempDirTestFixtureImpl
import com.jetbrains.cidr.project.workspace.CidrWorkspaceManager
import java.awt.event.InputEvent
import java.awt.event.MouseEvent
import java.io.File
import java.nio.file.Files
import java.nio.file.Path
import java.util.concurrent.TimeUnit
import org.eclipse.lsp4j.CompletionItem
import org.eclipse.lsp4j.CompletionList
import org.eclipse.lsp4j.CompletionParams
import org.eclipse.lsp4j.Position
import org.eclipse.lsp4j.jsonrpc.messages.Either

// mcppls inside a running CLion (plugin/CL-3 in the 0.0.8 part 2 plan): the platform's own test
// framework opens a real directory project in a headless CLion, whose sandbox holds this machine's
// package of the plugin with the payload CI built inside it (design 2026-10-29 §2), and the plugin
// starts that payload's server: its image, through the platform's runner, as its payload.json says.
//
// Four things are asserted of an mcpp project: the server is Running within a minute of opening a
// module, a wrong import gets mcppls's diagnostic, `import ` completes a module name from mcppls, and
// closing the project ends the process. The one-engine rule (McpplsServerSupportProvider, OneEngine):
// a CMake project is CLion's and gets no server; with the setting on it gets mcppls too and the one
// question; "mcppls only" preserves Nova inspections and keeps mcppls's diagnostics,
// and restoring puts back what was there. What CLion's own engine answers for the same file is
// printed, not asserted: headless CLion's engine does not answer (design 2026-10-29 §1.4).
class McpplsClionTest : UsefulTestCase() {
    private lateinit var fixture: CodeInsightTestFixture
    private lateinit var projectDir: Path
    private var closed = false
    private val settings get() = McpplsSettings.getInstance()
    private val project: Project get() = fixture.project

    override fun setUp() {
        super.setUp()
        TestApplicationManager.getInstance()
        settings.alsoForModelledProjects = false
        settings.engines = Engines.ASK
    }

    override fun tearDown() {
        try {
            settings.alsoForModelledProjects = false
            settings.engines = Engines.ASK
            if (::fixture.isInitialized && !closed) fixture.tearDown()
        } finally {
            super.tearDown()
        }
    }

    private fun open(kind: String, subdirectory: String = "") {
        // The fixture builder makes the project in a directory named after it, inside the one it is given.
        val parent = Files.createTempDirectory("mcppls-clion")
        projectDir = parent.resolve(kind)
        File(System.getProperty("mcppls.fixtures"), kind).copyRecursively(projectDir.resolve(subdirectory).toFile())
        val builder = IdeaTestFixtureFactory.getFixtureFactory().createFixtureBuilder(kind, parent, true)
        builder.addModule(EmptyModuleFixtureBuilder::class.java).addContentRoot(projectDir.toString())
        fixture = IdeaTestFixtureFactory.getFixtureFactory()
            .createCodeInsightFixture(builder.fixture, TempDirTestFixtureImpl())
        fixture.setUp()
    }

    // Closing the project is tearing its fixture down, which disposes it the way closing the window does.
    private fun closeProject() {
        closed = true
        fixture.tearDown()
    }

    private fun file(relative: String): VirtualFile =
        checkNotNull(LocalFileSystem.getInstance().refreshAndFindFileByNioFile(projectDir.resolve(relative))) { relative }

    private fun servers(): List<LspServer> =
        LspServerManager.getInstance(project).getServersForProvider(McpplsServerSupportProvider::class.java).toList()

    private fun waitFor(what: String, seconds: Int, condition: () -> Boolean) =
        PlatformTestUtil.waitWithEventsDispatching("$what did not happen within $seconds s", condition, seconds)

    private fun running() = servers().any { it.state == LspServerState.Running }

    // The pid of the mcppls this JVM started, from the process table: the plugin gives no handle. The
    // payload's server is its image, which the platform's runner runs (`okrun mcppls.okb serve`).
    private fun serverProcess(): ProcessHandle? = ProcessHandle.current().descendants()
        .filter { process ->
            val info = process.info()
            val arguments = info.arguments().orElse(emptyArray())
            val command = java.io.File(info.command().orElse("")).name
            // Windows can report the executable but no arguments for a native server.
            if (command.equals("mcppls.exe", ignoreCase = true)) arguments.isEmpty() || "serve" in arguments
            else "serve" in arguments && (command == "mcppls" || arguments.any { it.endsWith("mcppls.okb") })
        }
        .findFirst().orElse(null)

    // The passes run on the EDT here and dispatch events while they run, among them Nova's frontend setting a file's
    // level again as its backend reports it back (FrontendDaemonHost.setHighlightingSetting). In the IDE such a change
    // restarts the daemon; here the passes allow it (`canChangeDocument`), which doHighlighting() does not.
    private fun highlights(): List<HighlightInfo> {
        PsiDocumentManager.getInstance(project).commitAllDocuments()
        return CodeInsightTestFixtureImpl.instantiateAndRun(checkNotNull(fixture.file), fixture.editor, IntArray(0), true)
    }

    // What the platform's completion contributor for LSP sends and reads, asked of the server directly
    // (off the EDT, which the platform keeps free for the response to be handled).
    private fun mcpplsCompletions(): List<String> {
        val server = servers().firstOrNull() ?: return emptyList()
        val document = checkNotNull(fixture.editor.document)
        val file = checkNotNull(FileDocumentManager.getInstance().getFile(document))
        val line = document.lineCount - 1
        val params = CompletionParams(server.getDocumentIdentifier(file), Position(line, document.textLength - document.getLineStartOffset(line)))
        val answer = ApplicationManager.getApplication().executeOnPooledThread<Either<List<CompletionItem>, CompletionList>?> {
            server.sendRequestSync(20_000) { it.textDocumentService.completion(params) }
        }.get(30, TimeUnit.SECONDS)
        return (answer?.left ?: answer?.right?.items ?: emptyList()).map { it.label }
    }

    // The platform's own completion, which is CLion's engine's and, when mcppls runs, mcppls's too.
    private fun ideCompletions(): List<String> {
        val editor = fixture.editor
        editor.caretModel.moveToOffset(editor.document.textLength)
        CodeCompletionHandlerBase(CompletionType.BASIC).invokeCompletion(project, editor)
        return LookupManager.getActiveLookup(editor)?.items?.map { it.lookupString } ?: emptyList()
    }

    private fun describe(what: String) {
        println("CLION-ENGINE-EVIDENCE [$what] highlights: " + highlights().map { "${it.severity}:${it.description}" })
        val completions = try {
            ideCompletions().take(20).toString()
        } catch (e: AssertionError) {
            "none within the test framework's limit (${e.message})"
        }
        println("CLION-ENGINE-EVIDENCE [$what] completions: $completions")
    }

    // A payload of version 4 and earlier is one platform's: its `server` is what starts, the image through the runner it
    // names, or a program; a payload built for another system is refused; MCPPLS_SERVER comes first and PATH last.
    fun testThePayloadStartsWhatItsManifestNames() {
        val payload = Files.createTempDirectory("mcppls-payload").toFile()
        try {
            val bin = payload.resolve("bin").also { it.mkdirs() }
            val runner = bin.resolve("okrun").also { it.writeText("runner") }
            val image = bin.resolve("mcppls.okb").also { it.writeText("okb") }
            payload.resolve("payload.json").writeText("""{"platform": "linux-x64", "server": {"path": "bin/mcppls.okb", "runner": "bin/okrun"}}""")
            assertEquals(listOf(runner.path, image.path), serverCommand(payload, platform = "linux-x64"))
            assertTrue("the runner's executable bit is put back", runner.canExecute())
            assertEquals(Launch.Found(listOf(runner.path, image.path), "payload"), payloadLaunch(payload, "linux-x64"))
            assertTrue("another system's payload is refused", payloadLaunch(payload, "win32-x64") is Launch.Refused)
            image.delete()
            assertNull("an image that is not there is not started", serverCommand(payload, platform = "linux-x64"))
            assertTrue(payloadLaunch(payload, "linux-x64") is Launch.Refused)
            val program = bin.resolve("mcppls").also { it.writeText("program") }
            payload.resolve("payload.json").writeText("""{"server": {"path": "bin/mcppls"}}""")
            assertEquals(listOf(program.path), serverCommand(payload, platform = "linux-x64"))

            val elsewhere = File("/usr/bin/env")
            val onPath = { elsewhere }
            assertEquals(Launch.Found(listOf(program.path), "MCPPLS_SERVER"),
                resolveLaunch(mapOf("MCPPLS_SERVER" to program.path), payload, "linux-x64", onPath))
            assertTrue(resolveLaunch(mapOf("MCPPLS_SERVER" to "relative/mcppls"), payload, "linux-x64", onPath) is Launch.Refused)
            assertEquals(Launch.Found(listOf(program.path), "payload"), resolveLaunch(emptyMap(), payload, "linux-x64", onPath))
            assertEquals(Launch.Found(listOf(elsewhere.path), "PATH"),
                resolveLaunch(emptyMap(), payload.resolve("missing"), "linux-x64", onPath, "0.21.0") { "0.21.2" })
            assertTrue("a server on the PATH of another series is refused",
                resolveLaunch(emptyMap(), payload.resolve("missing"), "linux-x64", onPath, "0.21.0") { "0.20.0" } is Launch.Refused)
            assertEquals("a server that does not say its version is started", Launch.Found(listOf(elsewhere.path), "PATH"),
                resolveLaunch(emptyMap(), payload.resolve("missing"), "linux-x64", onPath, "0.21.0") { null })
            assertEquals(Launch.Missing, resolveLaunch(emptyMap(), null, "linux-x64") { null })
        } finally {
            payload.deleteRecursively()
        }
    }

    // One payload for every system (payload version 5): this platform's entry names the runner and the engine; a platform
    // the payload has no entry for is refused, saying which it carries.
    fun testOnePayloadStartsThisPlatformsRunner() {
        val payload = Files.createTempDirectory("mcppls-payload-one").toFile()
        try {
            val image = payload.resolve("bin").also { it.mkdirs() }.resolve("mcppls.okb").also { it.writeText("okb") }
            val runner = payload.resolve("libexec/okrun/linux-x86_64").also { it.mkdirs() }.resolve("okrun").also { it.writeText("runner") }
            payload.resolve("payload.json").writeText(
                """{"payload-version": 5, "server": {"version": "0.21.4", "path": "bin/mcppls.okb"}, "kit": {"name": "k", "path": "kit"},
                   "platforms": {
                     "linux-x64": {"runner": "libexec/okrun/linux-x86_64/okrun", "engines": {"clangd": {"version": "23", "path": "clangd/linux-x64/bin/clangd"}}},
                     "win32-x64": {"runner": "libexec/okrun/windows-x86_64/okrun.exe", "engines": {"clangd": {"version": "23", "path": "clangd/win32-x64/bin/clangd.exe"}}}}}""")
            assertEquals(Launch.Found(listOf(runner.path, image.path), "payload"), payloadLaunch(payload, "linux-x64", "0.21.0"))
            assertTrue("the runner's executable bit is put back", runner.canExecute())
            val other = payloadLaunch(payload, "linux-x64", "0.22.1")
            assertTrue("a server of another series is refused, naming both: $other", other is Launch.Refused &&
                other.reason.contains("0.21.4") && other.reason.contains("0.22.1") && other.reason.contains("mcppls@0.22"))
            val refused = payloadLaunch(payload, "darwin-arm64", "0.21.0")
            assertTrue("a platform the payload lacks is refused: $refused", refused is Launch.Refused &&
                refused.reason.contains("darwin-arm64") && refused.reason.contains("linux-x64, win32-x64"))
            assertNull("its runner is not there", serverCommand(payload, platform = "win32-x64"))
        } finally {
            payload.deleteRecursively()
        }
    }

    // The semantic kit of a target: the status's kit-missing issue, asked once per kit (KitPrompt).
    fun testTheSeriesOfAVersion() {
        assertEquals("0.21", seriesOf("0.21.3"))
        assertNull(seriesOf("2026.11.8.1"))
        assertNull(seriesMismatch("0.21.1", "0.21.0", "here"))
        assertNull(seriesMismatch("0.21.1", null, "here"))
        assertNotNull("the plugin knows its own version: '${pluginVersion()}'", seriesOf(pluginVersion()))
    }

    fun testAKitIsAskedAboutOncePerKit() {
        val status = com.google.gson.JsonParser.parseString(
            """{"issues": [{"code": "kit-missing", "message": "the semantic kit for x86_64-linux-gnu is not installed", "askInstall": true,
                "kit": {"target": "x86_64-linux-gnu", "package": "mcppls-kit-x86_64-linux-gnu", "version": "23.1.0",
                        "command": "xlings install mcppls-kit-x86_64-linux-gnu@23.1.0"}}],
               "kitInstall": {"outcome": "installed", "target": "x86_64-linux-gnu", "message": "installed", "at": "2026-10-30T00:00:00Z"}}""").asJsonObject
        val issue = checkNotNull(kitIssue(status))
        assertEquals("mcppls-kit-x86_64-linux-gnu@23.1.0", issue.key)
        assertEquals(KitAction.ASK, kitAction(issue, never = false, always = false, askedAbout = emptyList(), open = false))
        assertEquals(KitAction.INSTALL, kitAction(issue, never = false, always = true, askedAbout = emptyList(), open = false))
        assertEquals(KitAction.NONE, kitAction(issue, never = true, always = false, askedAbout = emptyList(), open = false))
        assertEquals(KitAction.NONE, kitAction(issue, never = false, always = true, askedAbout = listOf(issue.key), open = false))
        assertEquals(KitAction.NONE, kitAction(issue, never = false, always = false, askedAbout = emptyList(), open = true))
        assertEquals(KitAction.NONE, kitAction(issue.copy(askInstall = false), never = false, always = true, askedAbout = emptyList(), open = false))
        assertEquals("2026-10-30T00:00:00Z", kitInstallToTell(status, emptyList())?.at)
        assertNull(kitInstallToTell(status, listOf("2026-10-30T00:00:00Z")))
        assertNull(kitIssue(com.google.gson.JsonParser.parseString("""{"issues": []}""").asJsonObject))
    }

    // This machine's package carries the payload, and that is what the plugin starts.
    fun testTheSandboxPackageCarriesItsPayload() {
        if (System.getProperty("mcppls.carriesPayload") != "true") {
            println("no payload for this machine (MCPPLS_PAYLOAD unset): the package carries none here")
            return
        }
        val carried = checkNotNull(carriedPayload()) { "the plugin is loaded from a directory" }
        assertTrue("payload.json at ${carried.path}", carried.resolve("payload.json").isFile)
        val launch = resolveLaunch()
        assertTrue("the carried payload starts: $launch", launch is Launch.Found && launch.source == "payload")
    }

    // What "mcppls only" keeps: mcppls's items, through the decorators the platform wraps them in, and live
    // templates; nothing else.
    fun testMcpplsOnlyKeepsMcpplsItems() {
        assertFalse("another engine's item", keeps(LookupElementBuilder.create("other")))
        val marked = markAsMcppls(LookupElementBuilder.create("hello.greet"))
        assertTrue(keeps(marked))
        assertTrue("through a decorator", keeps(LookupElementDecorator.withInsertHandler(marked) { _, _ -> }))
    }

    // 检查类型在参数列表中的实际着色，覆盖原生 C++ 文件的语义标记请求
    fun testTypeReferencesUseCppColors() {
        open("mcpp")
        fixture.openFileInEditor(file("src/types.cpp"))
        val text = fixture.editor.document.text
        val resolver = text.lastIndexOf("Resolver")
        val endpoint = text.lastIndexOf("Endpoint")
        val packet = text.lastIndexOf("Packet")
        // clangd 也会用 class 标记 C++ 结构体
        val recordColors = setOf("OC.STRUCT_LIKE", "OC.CLASS_REFERENCE")
        waitFor("C++ colors on class, struct and type alias references", 120) {
            val colors = highlights()
            colors.any { it.startOffset == resolver && it.forcedTextAttributesKey?.externalName == "OC.CLASS_REFERENCE" } &&
                colors.any { it.startOffset == endpoint && it.forcedTextAttributesKey?.externalName in recordColors } &&
                colors.any { it.startOffset == packet && it.forcedTextAttributesKey?.externalName == "OC.TYPEDEF" }
        }
    }

    fun testOpeningTheRepositoryFindsThePackageThatProvidesTheModule() {
        open("mcpp", "apps/greeting")
        fixture.openFileInEditor(file("apps/greeting/src/scratch.cpp"))
        waitFor("a running mcppls", 60) { running() }
        val descriptor = servers().single().descriptor
        assertEquals(listOf(file("apps/greeting")), descriptor.roots.toList())
        Files.writeString(projectDir.resolve("outside.cpp"), "")
        assertFalse("the package does not answer for the rest of the repository", descriptor.isSupportedFile(file("outside.cpp")))
        waitFor("completion from the nested package", 120) { "hello.greet" in mcpplsCompletions() }
    }

    fun testTheWorkspaceKeepsItsMembersWhenOpenedDirectlyOrFromAbove() {
        open("mcpp", "tools/apps/greeting")
        Files.writeString(projectDir.resolve("tools/mcpp.toml"), "[workspace]\nmembers = [\"apps/*\"]\n")
        val workspace = file("tools/mcpp.toml").parent
        val member = file("tools/apps/greeting/src/scratch.cpp")
        assertEquals(setOf(workspace), serverRoots(setOf(file("")), member))
        assertEquals(setOf(workspace), serverRoots(setOf(workspace), member))
    }

    fun testMcppProjectIsMcpplss() {
        open("mcpp")
        fixture.openFileInEditor(file("src/broken.cpp"))

        // (1) the server is Running.
        waitFor("a running mcppls", 60) { running() }
        val process = serverProcess()
        assertNotNull("the mcppls process is a child of this CLion", process)
        println("MCPPLS-RUNNING servers=${servers().size} pid=${process?.pid()}")

        // (2) mcppls's diagnostic for the wrong import.
        waitFor("a diagnostic for `import missing.module`", 120) { highlights().any { it.description?.contains("missing.module") == true } }
        println("MCPPLS-DIAGNOSTICS " + highlights().map { "${it.severity}:${it.description}" })

        // (3) `import hel` completes the project's module.
        fixture.openFileInEditor(file("src/scratch.cpp"))
        var names = emptyList<String>()
        waitFor("a completion of `hello.greet`", 120) { names = mcpplsCompletions(); "hello.greet" in names }
        println("MCPPLS-COMPLETION " + names.take(20))

        // Nothing was decided, so the project was asked, once, and no level was changed.
        waitFor("the project asked about the engines", 30) { askedAboutEngines(project) }
        assertTrue(McpplsProjectSettings.of(project).lowered.isEmpty())

        // (4) closing the project ends the process.
        closeProject()
        waitFor("the mcppls process to exit", 30) { !process!!.isAlive }
    }

    // What CLion's engine alone says about the same files, for the plan's record (CL-4 evidence).
    fun testWhatClionAnswersAlone() {
        open("mcpp")
        fixture.openFileInEditor(file("src/broken.cpp"))
        waitFor("a running mcppls", 60) { running() }
        LspServerManager.getInstance(project).stopServers(McpplsServerSupportProvider::class.java)
        waitFor("mcppls to stop", 30) { !running() }
        describe("broken.cpp, CLion only")
        fixture.openFileInEditor(file("src/scratch.cpp"))
        describe("scratch.cpp, CLion only")
        println("CLION-WORKSPACE modelled=${ClionModel.models(project)} states=${CidrWorkspaceManager.getInstanceOrNull(project)?.workspaces?.values}")
    }

    // The optional dependency resolves inside CLion, so the workspace API is what answers, and it says
    // the mcpp project is not CLion's.
    fun testWorkspaceProbeIsRegisteredInClion() {
        open("mcpp")
        val probes = ExtensionPointName<ClionWorkspaceProbe>("io.github.sunrisepeak.mcppls.workspaceProbe").extensionList
        assertEquals(listOf(CidrWorkspaceProbe::class.java), probes.map { it.javaClass })
        assertFalse(probes.single().isModelled(project))
        // mcpp writes no project-root compile_commands.json unless the project asks for one (mcpp
        // 2026.10.26.2), so CLion loads no compilation database here and the project stays mcppls's.
        assertFalse("no root compile_commands.json in an mcpp project", java.io.File(project.basePath!!, "compile_commands.json").exists())
        assertFalse("the mcpp project is not CLion's", ClionModel.models(project))
    }

    // Issue #71, third item: an mcpp project as a person has it after `mcpp build` (CI builds the fixture with the mcpp
    // it tests against, before the suite) is not taken over by CLion's Compilation Database. mcpp keeps the database
    // under target/<triple>/<fingerprint>/ and writes none at the root since 2026.10.26.2, so CLion has nothing to load
    // and mcppls serves the project.
    fun testBuiltMcppProjectIsNotTakenOverByCompilationDatabase() {
        open("mcpp-built")
        val root = projectDir.toFile()
        if (System.getProperty("mcppls.fixturesBuilt") == "true") {
            assertTrue("the fixture was built by mcpp before the suite", File(root, "target").isDirectory)
        } else {
            println("mcpp-built was not built by mcpp here (MCPPLS_FIXTURES_BUILT unset): only the unbuilt project is checked")
        }
        assertFalse("no root compile_commands.json after mcpp build", File(root, "compile_commands.json").exists())
        fixture.openFileInEditor(file("src/main.cpp"))
        waitFor("a running mcppls", 60) { running() }
        assertFalse("CLion's Compilation Database did not take the mcpp project", ClionModel.models(project))
    }

    fun testCMakeProjectIsClionsByDefault() {
        open("cmake")
        fixture.openFileInEditor(file("src/main.cpp"))
        fixture.openFileInEditor(file("src/greet/greet.cppm"))
        assertTrue("CLion's project is the CMake one", ClionModel.models(project))
        // A server would start within moments of the first file opening; give it well beyond that.
        Thread.sleep(10_000)
        PlatformTestUtil.dispatchAllEventsInIdeEventQueue()
        assertTrue("no mcppls for a project CLion models", servers().isEmpty())
    }

    fun testCMakeProjectWithTheSwitchOnHasMcpplsAndOneQuestion() {
        settings.alsoForModelledProjects = true
        open("cmake")
        val notices = mutableListOf<Notification>()
        project.messageBus.connect(testRootDisposable)
            .subscribe(Notifications.TOPIC, object : Notifications {
                override fun notify(notification: Notification) {
                    if (notification.groupId == "mcppls") notices += notification
                }
            })
        fixture.openFileInEditor(file("src/main.cpp"))
        fixture.openFileInEditor(file("src/greet/greet.cppm"))
        waitFor("a running mcppls", 60) { running() }
        // The plugin's own decision to ask about the engines, made once per project. The balloon itself is the
        // platform's to deliver, and headless CLion's message bus did not always within 30 s (CI runs 36782178214,
        // 36797333606), so its count is only held to never more than one.
        waitFor("the project asked about the engines", 30) { askedAboutEngines(project) }
        val settled = System.currentTimeMillis() + 3_000
        while (System.currentTimeMillis() < settled) {
            PlatformTestUtil.dispatchAllEventsInIdeEventQueue()
            Thread.sleep(100)
        }
        assertTrue("one notice per project at most: $notices", notices.size <= 1)
    }

    fun testModuleDefinitionFromAnImportAndTwoOverloads() {
        // Mouse dispatch installs the application's hover listener. Initialize it
        // before the project fixture takes its snapshot of editor listeners.
        com.intellij.openapi.editor.EditorMouseHoverPopupManager.getInstance()
        open("mcpp")
        val source = projectDir.resolve("src")
        Files.writeString(source.resolve("math.cppm"), "export module hello.math;\nexport int twice(int i);\nexport int twice();\n")
        Files.writeString(source.resolve("math.cpp"), "module hello.math;\nint twice() { return 0; }\nint twice(int i) { return i * 2; }\n")
        val main = file("src/main.cpp")
        fixture.openFileInEditor(main)
        waitFor("a running mcppls", 60) { running() }
        val editor = fixture.editor
        val pos = editor.document.text.indexOf("greet;")
        assertTrue(pos > 0)
        editor.caretModel.moveToOffset(pos)
        assertTrue(DefinitionIntention().isAvailable(project, editor, fixture.file))
        val action = com.intellij.openapi.actionSystem.ex.ActionUtil.getActions(editor.contentComponent).single { it is DefinitionAction }
        val shortcuts = com.intellij.openapi.keymap.KeymapUtil
            .getActiveKeymapShortcuts(com.intellij.openapi.actionSystem.IdeActions.ACTION_GOTO_DECLARATION).shortcuts
        assertEquals(shortcuts.filter { it.isKeyboard }, action.shortcutSet.shortcuts.toList())
        println("MCPPLS-DEFINITION shortcuts=" + shortcuts.toList())
        fun checkTarget(index: Int, filename: String, line: Int) {
            val current = fixture.editor
            fun resolve() = com.intellij.openapi.application.ReadAction.nonBlocking<Destination?> { definitionAt(current, index) }
                .submit(com.intellij.util.concurrency.AppExecutorUtil.getAppExecutorService())
            var pending = resolve()
            waitFor("definition in $filename at line $line", 60) {
                if (!pending.isDone) return@waitFor false
                val hit = pending.get()
                if (hit == null) {
                    pending = resolve()
                    return@waitFor false
                }
                assertEquals(filename, hit.file.name)
                assertEquals(line, FileDocumentManager.getInstance().getDocument(hit.file)?.getLineNumber(hit.offset))
                true
            }
        }
        checkTarget(pos, "greet.cppm", 0)
        fixture.openFileInEditor(file("src/math.cppm"))
        val text = fixture.editor.document.text
        checkTarget(text.indexOf("twice("), "math.cpp", 2)
        checkTarget(text.lastIndexOf("twice("), "math.cpp", 1)
        checkDefinitionClick(text.lastIndexOf("twice("))
        assertNull(definitionColumn("// import hello.math;", 13, false))
        assertNull(definitionColumn("int twice();", 6, false))
        assertEquals(14, definitionColumn("export import hello.math;", 22, true))
    }

    // Dispatch through the installed editor binding. A press must leave the caret and editor
    // in place until the release, or CLion can run Go to Declaration in the destination.
    private fun checkDefinitionClick(offset: Int) {
        val editor = fixture.editor
        val manager = com.intellij.openapi.fileEditor.FileEditorManager.getInstance(project)
        val shortcut = com.intellij.openapi.keymap.KeymapUtil
            .getActiveKeymapShortcuts(com.intellij.openapi.actionSystem.IdeActions.ACTION_GOTO_DECLARATION)
            .shortcuts.filterIsInstance<com.intellij.openapi.actionSystem.MouseShortcut>().first { it.button == MouseEvent.BUTTON1 }
        fun send(id: Int) {
            val xy = editor.offsetToXY(offset)
            val modifiers = shortcut.modifiers or (if (id == MouseEvent.MOUSE_PRESSED) InputEvent.BUTTON1_DOWN_MASK else 0)
            val click = MouseEvent(editor.contentComponent, id, System.currentTimeMillis(), modifiers,
                xy.x + 1, xy.y + 1, xy.x + 1, xy.y + 1, 1, false, shortcut.button)
            editor.contentComponent.dispatchEvent(click)
            assertTrue("the editor handled the module click", click.isConsumed)
        }
        editor.caretModel.moveToOffset(0)
        send(MouseEvent.MOUSE_PRESSED)
        assertEquals(0, editor.caretModel.offset)
        assertEquals("math.cppm", manager.selectedFiles.single().name)
        send(MouseEvent.MOUSE_RELEASED)
        waitFor("one click opens the selected overload", 15) {
            manager.selectedFiles.singleOrNull()?.name == "math.cpp" && manager.selectedTextEditor?.caretModel?.logicalPosition?.line == 1
        }
    }

    fun testMcpplsOnlyPreservesNovaInspectionsAndRestoresClassic() {
        open("mcpp")
        val levels = HighlightingSettingsPerFile.getInstance(project)
        fun level(relative: String) = levels.getHighlightingSettingForRoot(checkNotNull(PsiManager.getInstance(project).findFile(file(relative))))
        val before = level("src/broken.cpp")
        val nova = checkNotNull(PsiManager.getInstance(project).findFile(file("src/broken.cpp"))).language.id == "C++"

        OneEngine.choose(project, Engines.MCPPLS_ONLY)
        fixture.openFileInEditor(file("src/broken.cpp"))
        waitFor("a running mcppls", 60) { running() }
        val expected = if (nova) before else FileHighlightingSetting.SKIP_INSPECTION
        waitFor("the level appropriate to this engine", 30) { level("src/broken.cpp") == expected }
        assertEquals(if (nova) null else before.name, McpplsProjectSettings.of(project).lowered[file("src/broken.cpp").url])
        waitFor("mcppls's diagnostic", 120) { highlights().any { it.description?.contains("missing.module") == true } }

        fixture.openFileInEditor(file("src/scratch.cpp"))
        waitFor("scratch.cpp at the same level", 30) { level("src/scratch.cpp") == expected }
        // The user sets scratch.cpp to None themselves.
        levels.setHighlightingSettingForRoot(checkNotNull(PsiManager.getInstance(project).findFile(file("src/scratch.cpp"))), FileHighlightingSetting.SKIP_HIGHLIGHTING)

        OneEngine.choose(project, Engines.BOTH)
        waitFor("broken.cpp back to its level", 30) { level("src/broken.cpp") == before }
        waitFor("nothing left to restore", 30) { McpplsProjectSettings.of(project).lowered.isEmpty() }
        assertEquals("the user's level stays", FileHighlightingSetting.SKIP_HIGHLIGHTING, level("src/scratch.cpp"))
    }

    fun testExplicitRestoreReclaimsOnlyRecordedNovaExclusions() {
        open("mcpp")
        val levels = HighlightingSettingsPerFile.getInstance(project)
        val remembered = checkNotNull(PsiManager.getInstance(project).findFile(file("src/broken.cpp")))
        val untouched = checkNotNull(PsiManager.getInstance(project).findFile(file("src/scratch.cpp")))
        if (remembered.language.id != "C++") return
        val settings = McpplsProjectSettings.of(project)
        settings.engines = Engines.MCPPLS_ONLY
        settings.lowered[remembered.virtualFile.url] = FileHighlightingSetting.FORCE_HIGHLIGHTING.name
        for (psi in listOf(remembered, untouched)) levels.setHighlightingSettingForRoot(psi, FileHighlightingSetting.SKIP_HIGHLIGHTING)
        OneEngine.choose(project, Engines.BOTH)
        waitFor("the recorded file restored", 30) { levels.shouldInspect(remembered) && settings.lowered.isEmpty() }
        assertEquals(FileHighlightingSetting.SKIP_HIGHLIGHTING, levels.getHighlightingSettingForRoot(untouched))
    }

    // "Always use mcppls only" is the application's answer: a project with none of its own follows it unasked.
    fun testEverywhereIsTheApplicationsAnswer() {
        open("mcpp")
        OneEngine.choose(project, Engines.MCPPLS_ONLY, everywhere = true)
        assertEquals(Engines.MCPPLS_ONLY, settings.engines)
        assertNull("the project follows the application", McpplsProjectSettings.of(project).engines)
        assertEquals(Engines.MCPPLS_ONLY, McpplsProjectSettings.of(project).effective)
        assertTrue(OneEngine.mcpplsOnly(project, file("src/broken.cpp")))
        assertFalse("not a C++ file", OneEngine.mcpplsOnly(project, file("mcpp.toml")))
    }
}
