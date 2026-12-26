package community.mcpp.mcppls;

import com.intellij.platform.lsp.api.LspServer;
import com.intellij.platform.lsp.api.LspServerDescriptor;

// The Java view of LspServer keeps the 2026.1 getDescriptor() return type on
// newer CLion builds. Kotlin's property selects LspClientDescriptor instead,
// which the 2026.1 class loader cannot resolve.
final class ServerDescriptor {
    private ServerDescriptor() {}

    static LspServerDescriptor of(LspServer server) {
        return server.getDescriptor();
    }
}
