package community.mcpp.mcppls

import com.intellij.codeInsight.intention.IntentionAction
import com.intellij.ide.IdeEventQueue
import com.intellij.openapi.actionSystem.*
import com.intellij.openapi.application.ModalityState
import com.intellij.openapi.application.ReadAction
import com.intellij.openapi.editor.Editor
import com.intellij.openapi.editor.event.*
import com.intellij.openapi.fileEditor.FileDocumentManager
import com.intellij.openapi.fileEditor.OpenFileDescriptor
import com.intellij.openapi.keymap.KeymapUtil
import com.intellij.openapi.project.DumbAware
import com.intellij.openapi.project.DumbAwareAction
import com.intellij.openapi.project.Project
import com.intellij.openapi.util.Key
import com.intellij.openapi.vfs.VirtualFile
import com.intellij.platform.lsp.api.LspServer
import com.intellij.platform.lsp.api.LspServerManager
import com.intellij.platform.lsp.api.LspServerState
import com.intellij.psi.PsiFile
import com.intellij.util.concurrency.AppExecutorUtil
import org.eclipse.lsp4j.DefinitionParams
import org.eclipse.lsp4j.Position
import org.eclipse.lsp4j.TextDocumentIdentifier

// Nova can answer Go to Declaration in its backend before the platform asks LSP. Route only
// named imports and interface declarations to the server already responsible for the file.
private val moduleImport = Regex("""^\s*(?:export\s+)?import\s+([:\w.]+)\s*;""")
private val interfaces = setOf("cppm", "ccm", "cxxm", "c++m", "ixx", "mpp", "mxx")
private const val TITLE = "Go to Definition (mcppls)"

internal fun definitionColumn(line: String, column: Int, inInterface: Boolean): Int? {
    if (column !in 0..line.length) return null
    moduleImport.find(line)?.groups?.get(1)?.range?.let {
        return if (column in it.first..it.last + 1) it.first else null
    }
    if (!inInterface || line.trimStart().let { it.startsWith("//") || it.startsWith("*") || it.startsWith("/*") }) return null
    fun identifier(c: Char) = c == '_' || c.isLetterOrDigit()
    var start = column
    while (start > 0 && identifier(line[start - 1])) start--
    var end = column
    while (end < line.length && identifier(line[end])) end++
    if (end == start || !line.substring(end).trimStart().startsWith("(")) return null
    return start
}

private data class Site(val server: LspServer, val file: VirtualFile, val position: Position)
internal data class Destination(val file: VirtualFile, val offset: Int)

private fun site(editor: Editor, offset: Int): Site? {
    val project = editor.project ?: return null
    val doc = editor.document
    if (editor.isDisposed || offset !in 0..doc.textLength) return null
    val file = FileDocumentManager.getInstance().getFile(doc) ?: return null
    val line = doc.getLineNumber(offset)
    val start = doc.getLineStartOffset(line)
    val column = definitionColumn(doc.charsSequence.subSequence(start, doc.getLineEndOffset(line)).toString(),
        offset - start, file.extension?.lowercase() in interfaces) ?: return null
    if (!OneEngine.answers(project, file)) return null
    val server = LspServerManager.getInstance(project).getServersForProvider(McpplsServerSupportProvider::class.java)
        .singleOrNull { it.state == LspServerState.Running && ServerDescriptor.of(it).isSupportedFile(file) } ?: return null
    return Site(server, file, Position(line, column))
}

// Resolve the selected overload in the engine. A location link's targetSelectionRange is
// the identifier, whereas targetRange may start at the documentation preceding it.
internal fun definitionAt(editor: Editor, offset: Int): Destination? {
    val (server, source, position) = site(editor, offset) ?: return null
    val descriptor = ServerDescriptor.of(server)
    val params = DefinitionParams(TextDocumentIdentifier(descriptor.getFileUri(source)), position)
    val response = serverRequest(server, "textDocument/definition", 4000) { it.textDocumentService.definition(params) } ?: return null
    val (uri, start) = if (response.isLeft) {
        val item = response.left.singleOrNull() ?: return null
        item.uri to item.range.start
    } else {
        val item = response.right.singleOrNull() ?: return null
        item.targetUri to item.targetSelectionRange.start
    }
    val target = descriptor.findFileByUri(uri) ?: return null
    if (target == source && start == position) return null
    val document = FileDocumentManager.getInstance().getDocument(target) ?: return null
    if (start.line !in 0 until document.lineCount || start.character < 0) return null
    val beginning = document.getLineStartOffset(start.line)
    if (start.character > document.getLineEndOffset(start.line) - beginning) return null
    return Destination(target, beginning + start.character)
}

private fun jump(editor: Editor, offset: Int) {
    val project = editor.project ?: return
    val stamp = editor.document.modificationStamp
    ReadAction.nonBlocking<Destination?> { definitionAt(editor, offset) }
        .expireWith(project).expireWhen { editor.isDisposed || editor.document.modificationStamp != stamp }
        .finishOnUiThread(ModalityState.defaultModalityState()) { target ->
            if (editor.isDisposed || editor.caretModel.offset != offset || editor.document.modificationStamp != stamp) return@finishOnUiThread
            if (target != null) OpenFileDescriptor(project, target.file, target.offset).navigate(true)
            else {
                // Let CLion handle an unresolved or ambiguous request with its usual chooser.
                val actions = ActionManager.getInstance()
                actions.tryToExecute(actions.getAction(IdeActions.ACTION_GOTO_DECLARATION), null, editor.contentComponent, null, true)
            }
        }.submit(AppExecutorUtil.getAppExecutorService())
}

internal class DefinitionAction : DumbAwareAction() {
    override fun getActionUpdateThread() = ActionUpdateThread.BGT
    override fun update(e: AnActionEvent) {
        val editor = e.getData(CommonDataKeys.EDITOR)
        e.presentation.isEnabledAndVisible = editor != null && site(editor, editor.caretModel.offset) != null
    }
    override fun actionPerformed(e: AnActionEvent) {
        e.getData(CommonDataKeys.EDITOR)?.let { jump(it, it.caretModel.offset) }
    }
}

internal class DefinitionIntention : IntentionAction, DumbAware {
    override fun getText() = TITLE
    override fun getFamilyName() = TITLE
    override fun startInWriteAction() = false
    override fun isAvailable(project: Project, editor: Editor, file: PsiFile) = site(editor, editor.caretModel.offset) != null
    override fun invoke(project: Project, editor: Editor, file: PsiFile) = jump(editor, editor.caretModel.offset)
}

internal class DefinitionEditors : EditorFactoryListener {
    private val binding = Key.create<Binding>("mcppls.definition")
    // Re-read the active keymap so remapping Go to Declaration also changes this editor binding.
    private fun shortcuts() = KeymapUtil.getActiveKeymapShortcuts(IdeActions.ACTION_GOTO_DECLARATION).shortcuts
    private val keyboard = ShortcutSet { shortcuts().filter { it.isKeyboard }.toTypedArray() }
    private inner class Binding : EditorMouseListener {
        val action = DefinitionAction()
        private var pressed: Site? = null
        private var button = 0
        private var stamp = 0L

        override fun mousePressed(event: EditorMouseEvent) {
            pressed = null
            val click = event.mouseEvent
            if (event.isConsumed || event.area != EditorMouseEventArea.EDITING_AREA ||
                KeymapUtil.createMouseShortcut(click) !in shortcuts()) return
            pressed = site(event.editor, event.offset) ?: return
            button = click.button
            stamp = event.editor.document.modificationStamp
            // CLion dispatches the release shortcut before notifying editor listeners. Leave
            // the release itself intact and reserve just this gesture for the originating editor.
            IdeEventQueue.getInstance().blockNextEvents(click, IdeEventQueue.BlockMode.ACTIONS)
            event.consume()
        }

        override fun mouseReleased(event: EditorMouseEvent) {
            val source = pressed ?: return
            pressed = null
            val editor = event.editor
            if (event.isConsumed || event.mouseEvent.button != button || editor.isDisposed ||
                event.area != EditorMouseEventArea.EDITING_AREA || editor.document.modificationStamp != stamp ||
                source != site(editor, event.offset)) return
            event.consume()
            editor.caretModel.moveToOffset(event.offset)
            jump(editor, event.offset)
        }
    }

    override fun editorCreated(event: EditorFactoryEvent) {
        val editor = event.editor
        val file = FileDocumentManager.getInstance().getFile(editor.document) ?: return
        if (editor.project == null || file.extension?.lowercase() !in CXX_EXTENSIONS) return
        val listener = Binding()
        editor.putUserData(binding, listener)
        listener.action.registerCustomShortcutSet(keyboard, editor.contentComponent)
        editor.addEditorMouseListener(listener)
    }

    override fun editorReleased(event: EditorFactoryEvent) {
        val editor = event.editor
        val listener = editor.getUserData(binding) ?: return
        editor.putUserData(binding, null)
        editor.removeEditorMouseListener(listener)
        listener.action.unregisterCustomShortcutSet(editor.contentComponent)
    }
}
