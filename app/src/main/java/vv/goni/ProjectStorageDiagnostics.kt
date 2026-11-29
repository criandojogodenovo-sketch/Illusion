package vv.goni

import android.app.Activity
import android.content.Context
import android.content.ContextWrapper
import android.content.Intent
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.os.Process
import android.provider.DocumentsContract
import android.util.Log
import java.io.File
import java.io.IOException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch

/** Logcat only. Paths are diagnostic; never feeds a path back into either browser. */
object ProjectStorageDiagnostics {
    const val TAG = "IllusionStorage"
    private val io = CoroutineScope(Dispatchers.IO)

    @JvmStatic
    fun value(path: String?): String = when {
        path == null -> "<missing>"
        path.isEmpty() -> "<empty>"
        else -> "'$path'"
    }

    @JvmStatic
    fun probeOpenedProject(context: Context, location: String?) {
        val app = context.applicationContext
        io.launch {
            runCatching { probe(app, "editor-open", location, "", browser = false) }
                .onFailure { Log.e(TAG, "editor-open project=${value(location)} probe failed", it) }
        }
    }

    /** Called on Dispatchers.IO; the empty *relative* request is the project root. */
    @JvmStatic
    fun logBrowser(context: Context, source: String, receivedPath: String?) {
        runCatching {
            val project = activity(context)?.intent?.getStringExtra(VvProjects.EXTRA_PROJECT_URI)
            Log.i(TAG, "$source received=${value(receivedPath)} openedProject=${value(project)}")
            probe(context, source, project, receivedPath, browser = true)
        }.onFailure { Log.e(TAG, "$source received=${value(receivedPath)} probe failed", it) }
    }

    private tailrec fun activity(context: Context): Activity? = when (context) {
        is Activity -> context
        is ContextWrapper -> {
            val base = context.baseContext
            if (base == null || base === context) null else activity(base)
        }
        else -> null
    }

    private fun probe(
        context: Context,
        source: String,
        project: String?,
        requested: String?,
        browser: Boolean,
    ) {
        if (project.isNullOrBlank()) {
            Log.w(TAG, "$source cause=missing-project-location exists=not-probed " +
                "canRead=not-probed listFiles=not-probed")
            return
        }
        val uri = Uri.parse(project)
        if (uri.scheme == "content") {
            val resolved = runCatching { ProjectDocuments.rootDocument(uri) }.getOrElse {
                Log.w(TAG, "$source cause=invalid-project-tree project=${value(project)} " +
                    "exists=not-probed canRead=not-probed listFiles=not-probed", it)
                return
            }
            val target = when {
                !browser || requested == "" || requested == project || requested == resolved.toString() ->
                    resolved
                requested == null -> {
                    Log.w(TAG, "$source cause=missing-browser-parameter; probing opened project only")
                    resolved
                }
                requested == "/" -> {
                    Log.w(TAG, "$source cause=unexpected-system-root-request; probing opened project only")
                    resolved
                }
                requested == uri.path || requested == uri.encodedPath ||
                    requested == resolved.path || requested == resolved.encodedPath ||
                    requested.startsWith("/tree/") || requested.startsWith("/document/") -> {
                    Log.w(TAG, "$source cause=content-uri-converted-to-path; probing opened project only")
                    resolved
                }
                !validRelative(requested) -> {
                    Log.w(TAG, "$source cause=outside-or-invalid-project-path; probing opened project only")
                    resolved
                }
                else -> {
                    var document = resolved
                    for (part in requested.split('/')) {
                        val child = ProjectDocuments.find(context.contentResolver, document, part)
                        if (child == null) {
                            Log.w(TAG, "$source backend=SAF parent=$document name=${value(part)} " +
                                "exists=false canRead=false listFiles=not-probed")
                            return
                        }
                        document = child.uri
                    }
                    document
                }
            }
            probeSaf(context, source, target)
        } else if (uri.scheme == null && project.startsWith("/") && project != "/" &&
            !project.startsWith("/tree/") && !project.startsWith("/document/")) {
            // Legacy/raw path diagnostics only; a SAF URI is never passed to File.
            val root = File(project).canonicalFile
            val candidate = when {
                requested.isNullOrEmpty() || requested == project -> root
                validRelative(requested) -> File(root, requested).canonicalFile
                requested.startsWith("/") -> File(requested).canonicalFile
                else -> root
            }
            val inside = candidate == root ||
                candidate.path.startsWith(root.path + File.separator)
            if (!inside) Log.w(TAG, "$source cause=request-outside-project; probing opened project only")
            if (root.path == "/") {
                Log.w(TAG, "$source cause=unexpected-system-root-project exists=not-probed " +
                    "canRead=not-probed listFiles=not-probed")
                return
            }
            probeFile(context, source, if (inside) candidate else root)
        } else {
            val cause = when {
                project == "/" -> "unexpected-system-root-project"
                project.startsWith("/tree/") || project.startsWith("/document/") ->
                    "content-uri-converted-to-path"
                else -> "unsupported-project-location"
            }
            Log.w(TAG, "$source cause=$cause project=${value(project)} exists=not-probed " +
                "canRead=not-probed listFiles=not-probed")
        }
    }

    private fun validRelative(path: String): Boolean =
        path.isNotEmpty() && !path.contains('\\') && !path.contains(':') &&
            path.split('/').all { it.isNotEmpty() && it != "." && it != ".." }

    private fun probeSaf(context: Context, source: String, directory: Uri) {
        val readGrant = context.checkUriPermission(directory, Process.myPid(), Process.myUid(),
            Intent.FLAG_GRANT_READ_URI_PERMISSION) == PERMISSION_GRANTED
        val writeGrant = context.checkUriPermission(directory, Process.myPid(), Process.myUid(),
            Intent.FLAG_GRANT_WRITE_URI_PERMISSION) == PERMISSION_GRANTED
        val resolver = context.contentResolver
        val exists = runCatching {
            resolver.query(directory, arrayOf(DocumentsContract.Document.COLUMN_DOCUMENT_ID),
                null, null, null)?.use { it.moveToFirst() }
                ?: throw IOException("SAF document query returned a null cursor")
        }
        val listed = runCatching { ProjectDocuments.list(resolver, directory).size }
        val canRead = listed.isSuccess || (readGrant && exists.getOrDefault(false))
        val cause = when {
            exists.exceptionOrNull() is SecurityException || listed.exceptionOrNull() is SecurityException ->
                "provider-permission-denied"
            !readGrant && !canRead -> "no-read-uri-grant"
            listed.isSuccess && listed.getOrNull() == 0 -> "empty-directory"
            listed.isSuccess -> "ok"
            exists.getOrNull() == false -> "missing-document"
            else -> "provider-query-failed"
        }
        Log.i(TAG, "$source backend=SAF document=$directory readGrant=$readGrant writeGrant=$writeGrant " +
            "exists=${outcome(exists)} canRead=$canRead listFiles=${outcome(listed)} cause=$cause")
        exists.exceptionOrNull()?.let { Log.w(TAG, "$source SAF document query failed", it) }
        listed.exceptionOrNull()?.let { Log.w(TAG, "$source SAF child query failed", it) }
    }

    private fun probeFile(context: Context, source: String, directory: File) {
        val exists = runCatching { directory.exists() }
        val canRead = runCatching { directory.canRead() }
        val listed = runCatching { directory.listFiles()?.size }
        val external = directory.path.startsWith("/storage/") ||
            directory.path.startsWith("/mnt/media_rw/") || directory.path.startsWith("/sdcard/")
        val appSpecific = (context.getExternalFilesDirs(null).filterNotNull() +
            listOf(context.filesDir, context.cacheDir)).map { it.canonicalPath }
            .any { directory.path == it || directory.path.startsWith(it + File.separator) }
        val allFiles = Build.VERSION.SDK_INT >= 30 && Environment.isExternalStorageManager()
        val cause = when {
            listed.getOrNull() == 0 -> "empty-directory"
            listed.getOrNull() != null -> "ok"
            external && !appSpecific && !allFiles -> "possible-scoped-storage-or-missing-project"
            exists.getOrNull() == false -> "missing-or-inaccessible-project"
            else -> "directory-list-failed"
        }
        Log.i(TAG, "$source backend=File path=$directory allFiles=$allFiles appSpecific=$appSpecific " +
            "exists=${outcome(exists)} canRead=${outcome(canRead)} listFiles=${outcome(listed)} cause=$cause")
    }

    private fun outcome(result: Result<*>): String =
        result.fold({ it.toString() }, { "failed:${it.javaClass.simpleName}" })
}
