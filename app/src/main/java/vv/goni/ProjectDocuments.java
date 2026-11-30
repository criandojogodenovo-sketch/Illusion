package vv.goni;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

/** SAF IDs are opaque. Retain the original /tree/ grant even for nested projects. */
final class ProjectDocuments {
    private ProjectDocuments() {}

    static Uri rootDocument(Uri location) {
        List<String> parts = location.getPathSegments();
        if (!ContentResolver.SCHEME_CONTENT.equals(location.getScheme())
                || location.getAuthority() == null || !DocumentsContract.isTreeUri(location)
                || (parts.size() != 2 && (parts.size() != 4 || !"document".equals(parts.get(2))))) {
            throw new IllegalArgumentException("Expected a SAF project tree or document under a tree");
        }
        String id = parts.size() == 2 ? DocumentsContract.getTreeDocumentId(location)
                : DocumentsContract.getDocumentId(location);
        return DocumentsContract.buildDocumentUriUsingTree(location, id);
    }

    static final class Child {
        final Uri uri;
        final String name;
        final String mime;

        Child(Uri uri, String name, String mime) {
            this.uri = uri;
            this.name = name;
            this.mime = mime;
        }

        boolean isDirectory() {
            return DocumentsContract.Document.MIME_TYPE_DIR.equals(mime);
        }
    }

    static List<Child> list(ContentResolver resolver, Uri directory) throws IOException {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(
                directory, DocumentsContract.getDocumentId(directory));
        try (Cursor cursor = resolver.query(children, new String[] {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE
        }, null, null, null)) {
            // Null/error/loading is NOT empty (e.g. find-before-create must not
            // interpret an incomplete list as proof a document does not exist).
            if (cursor == null) throw new IOException("SAF child query returned a null cursor");
            List<Child> out = new ArrayList<>();
            while (cursor.moveToNext()) {
                String id = cursor.getString(0);
                String name = cursor.getString(1);
                String mime = cursor.getString(2);
                if (id == null || id.isEmpty() || name == null || name.isEmpty()) {
                    throw new IOException("SAF child is missing its document ID or display name");
                }
                out.add(new Child(DocumentsContract.buildDocumentUriUsingTree(directory, id),
                        name, mime != null ? mime : "application/octet-stream"));
            }
            Bundle extras = cursor.getExtras();
            if (extras != null) {
                String error = extras.getString(DocumentsContract.EXTRA_ERROR);
                if (error != null) throw new IOException("SAF child query: " + error);
                if (extras.getBoolean(DocumentsContract.EXTRA_LOADING)) {
                    throw new IOException("SAF provider is still loading children");
                }
            }
            return out;
        }
    }

    static Child find(ContentResolver resolver, Uri directory, String name) throws IOException {
        return find(list(resolver, directory), name);
    }

    static Child find(List<Child> children, String name) throws IOException {
        Child match = null;
        for (Child child : children) {
            if (child.name.equals(name)) {
                if (match != null) throw new IOException("Ambiguous SAF display name: " + name);
                match = child;
            }
        }
        return match;
    }

    static Uri create(ContentResolver resolver, Uri parent, String mime, String name) throws IOException {
        Uri created = DocumentsContract.createDocument(resolver, parent, mime, name);
        if (created == null) throw new IOException("Provider declined to create " + name);
        if (!parent.getAuthority().equals(created.getAuthority())) {
            throw new IOException("Document provider returned an unexpected authority");
        }
        return DocumentsContract.buildDocumentUriUsingTree(parent, DocumentsContract.getDocumentId(created));
    }
}
