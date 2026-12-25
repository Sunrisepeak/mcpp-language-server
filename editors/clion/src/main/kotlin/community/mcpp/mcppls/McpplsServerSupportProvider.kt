package community.mcpp.mcppls

import com.intellij.execution.ExecutionException
import com.intellij.execution.configurations.GeneralCommandLine
import com.intellij.notification.NotificationGroupManager
import com.intellij.notification.NotificationType
import com.intellij.openapi.application.ApplicationManager
import com.intellij.openapi.editor.colors.TextAttributesKey
import com.intellij.openapi.editor.event.EditorFactoryEvent
import com.intellij.openapi.editor.event.EditorFactoryListener
import com.intellij.openapi.fileEditor.FileDocumentManager
import com.intellij.openapi.project.BaseProjectDirectories.Companion.getBaseDirectories
import com.intellij.openapi.project.Project
import com.intellij.openapi.util.Computable
import com.intellij.openapi.util.Key
import com.intellij.openapi.vfs.VfsUtilCore
import com.intellij.openapi.vfs.VirtualFile
import com.google.gson.JsonObject
import com.intellij.platform.lsp.api.Lsp4jClient
import com.intellij.platform.lsp.api.LspServerDescriptor
import com.intellij.platform.lsp.api.LspServerNotificationsHandler
import com.intellij.platform.lsp.api.LspServerSupportProvider
import com.intellij.platform.lsp.api.customization.LspCompletionCustomizer
import com.intellij.platform.lsp.api.customization.LspCustomization
import com.intellij.platform.lsp.api.customization.LspSemanticTokensSupport
import com.intellij.psi.PsiFile
import org.eclipse.lsp4j.ClientCapabilities

// Starts `mcppls serve` for C and C++ files. Everything else — finding the build, preparing the
// modules, driving clangd — happens in the server, which is why this file is this short.
//
// A file is answered by one engine: a project CLion models is CLion's and mcppls does not start for
// it, unless Settings | Tools | mcppls says otherwise (ClionModel). In the files mcppls answers, CLion's
// own engine answers too until the user lets mcppls answer them alone (OneEngine).
internal val CXX_EXTENSIONS = setOf(
    "cpp", "cxx", "cc", "c++", "c",
    "h", "hpp", "hxx", "hh",
    "cppm", "ccm", "cxxm", "c++m", "ixx", "mpp", "mxx",
    "mcpp",   // mcpp's build programs, build.mcpp
)

private val TOLD_NO_SERVER = Key.create<Boolean>("community.mcpp.mcppls.toldNoServer")

// Whether this project was told that no server can start (once per project); the tests read it.
internal fun toldNoServer(project: Project): Boolean = project.getUserData(TOLD_NO_SERVER) == true

internal class McpplsServerSupportProvider : LspServerSupportProvider {
    override fun fileOpened(
        project: Project,
        file: VirtualFile,
        serverStarter: LspServerSupportProvider.LspServerStarter,
    ) {
        if (!OneEngine.answers(project, file)) return
        when (val launch = resolveLaunch()) {
            is Launch.Found -> serverStarter.ensureServerStarted(McpplsServerDescriptor(project, file))
            is Launch.Refused -> tellOnce(project, launch.reason)
            Launch.Missing -> tellOnce(
                project,
                "This build of the plugin carries no language server, and there is no mcppls on the PATH CLion sees. " +
                    "Install the plugin from the Marketplace (it carries the server for every system), or put mcppls on the " +
                    "PATH: `xlings install mcpp-language-server`, or the release's openkal package.",
            )
        }
    }

    private fun tellOnce(project: Project, reason: String) {
        if (project.getUserData(TOLD_NO_SERVER) == true) return
        project.putUserData(TOLD_NO_SERVER, true)
        NotificationGroupManager.getInstance().getNotificationGroup("mcppls")
            .createNotification("mcppls", reason, NotificationType.WARNING)
            .notify(project)
    }
}

// Every editor of a file, for OneEngine. The platform calls the provider's fileOpened to start a server, not for
// every file once one runs, so the files opened afterwards are seen here.
internal class McpplsEditorListener : EditorFactoryListener {
    override fun editorCreated(event: EditorFactoryEvent) {
        val project = event.editor.project ?: return
        val file = FileDocumentManager.getInstance().getFile(event.editor.document) ?: return
        if (project.isDisposed || !file.isInLocalFileSystem || file.extension?.lowercase() !in CXX_EXTENSIONS) return
        // Off the EDT: the decision reads the payload's manifest and CLion's workspace.
        ApplicationManager.getApplication().executeOnPooledThread {
            val answered = ApplicationManager.getApplication().runReadAction(Computable { !project.isDisposed && OneEngine.answers(project, file) })
            if (answered && resolveLaunch() is Launch.Found) OneEngine.fileOpened(project, file)
        }
    }
}

// In a repository without a build of its own, the server's source walk stops at a package's
// mcpp.toml. Start there. Look only along the opened file's path, from the outside in, so a
// workspace still owns its members and an existing build keeps its project-wide roots.
private val otherManifests = listOf("CMakeLists.txt", "xmake.lua", "meson.build", "compile_commands.json")

internal fun serverRoots(bases: Set<VirtualFile>, file: VirtualFile): Set<VirtualFile> {
    val base = bases.firstOrNull { VfsUtilCore.isAncestor(it, file, true) } ?: return bases
    val path = generateSequence(file.parent) { if (it == base) null else it.parent }
    for (directory in path.toList().asReversed()) {
        if (directory.findChild("mcpp.toml")?.isDirectory == false) {
            return if (directory == base) bases else setOf(directory)
        }
        if (otherManifests.any { directory.findChild(it)?.isDirectory == false }) return bases
    }
    return bases
}

private class McpplsServerDescriptor(project: Project, file: VirtualFile) :
    LspServerDescriptor(project, "mcppls", *serverRoots(project.getBaseDirectories(), file).toTypedArray()) {

    // The server sends `cxxModules/status` to a client that declares it (S3 3); the plugin reads the semantic kit's
    // part of it (KitPrompt) and nothing else.
    override val clientCapabilities: ClientCapabilities
        get() = super.clientCapabilities.apply {
            val modules = JsonObject().apply { addProperty("version", 1); addProperty("status", true) }
            val merged = (experimental as? JsonObject) ?: JsonObject()
            merged.add("cxxModules", modules)
            experimental = merged
        }

    // The server serves a plugin of its own series only (docs/92-release.md "Versions"), and refuses another naming both.
    override fun createInitializationOptions(): Any = JsonObject().apply {
        add("plugin", JsonObject().apply { addProperty("name", "clion"); addProperty("version", pluginVersion()) })
    }

    override fun createLsp4jClient(handler: LspServerNotificationsHandler): Lsp4jClient = McpplsLspClient(handler, project)

    // CLion can ask a running descriptor about files outside its roots, including siblings of a package.
    override fun isSupportedFile(file: VirtualFile) =
        file.extension?.lowercase() in CXX_EXTENSIONS && (roots.isEmpty() || roots.any { VfsUtilCore.isAncestor(it, file, true) })

    // ServerLaunch says where: MCPPLS_SERVER, the payload this plugin carries, then PATH. fileOpened starts no
    // server unless one is found, so a refusal here is a payload that changed since.
    override fun createCommandLine(): GeneralCommandLine = when (val launch = resolveLaunch()) {
        is Launch.Found -> GeneralCommandLine(launch.command + "serve")
        is Launch.Refused -> throw ExecutionException(launch.reason)
        Launch.Missing -> throw ExecutionException("no mcppls to start")
    }

    // mcppls's completion items carry a mark, which "mcppls only" keeps (McpplsOnlyCompletion).
    override val lspCustomization: LspCustomization = object : LspCustomization() {
        override val completionCustomizer: LspCompletionCustomizer = McpplsCompletionSupport()
        override val semanticTokensCustomizer = object : LspSemanticTokensSupport() {
            // 平台默认只为纯文本和 TextMate 文件请求语义标记，这里启用插件负责的 C++ 文件
            override fun shouldAskServerForSemanticTokens(psiFile: PsiFile): Boolean =
                psiFile.virtualFile?.let { OneEngine.answers(psiFile.project, it) } == true

            // 使用 CLion 的 C++ 配色项，让类型别名和结构体也能按当前主题着色
            override fun getTextAttributesKey(tokenType: String, modifiers: List<String>): TextAttributesKey? =
                when (tokenType) {
                    "class" -> TextAttributesKey.find("OC.CLASS_REFERENCE")
                    "struct" -> TextAttributesKey.find("OC.STRUCT_LIKE")
                    "type" -> TextAttributesKey.find("OC.TYPEDEF")
                    else -> super.getTextAttributesKey(tokenType, modifiers)
                }
        }
    }
}
