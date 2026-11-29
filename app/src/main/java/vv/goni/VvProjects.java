package vv.goni;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.util.Log;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

/**
 * F5.4 — lista de projetos do Gestor (estilo Godot) + criação da estrutura.
 *
 * A LISTA vive em projects.json dentro de getExternalFilesDir (app-private,
 * SEM permissões): a lista em si não depende do handshake nem de All Files
 * Access — é Java puro a ler/escrever um ficheiro pequeno.
 *
 * CADA projeto aponta para a PRÓPRIA pasta escolhida no SAF
 * (ACTION_OPEN_DOCUMENT_TREE + takePersistableUriPermission): pastas
 * diferentes, projetos que nunca se misturam. O URI persistido continua
 * válido entre arranques (permissão persistente).
 *
 * A estrutura do projeto (scenes/, meshes/, textures/) é criada AQUI na
 * escolha (o que já existir é respeitado); o project.goni é escrito pelo
 * native no primeiro open (Project::openOrCreate — fonte única do formato).
 */
public final class VvProjects {
    private static final String TAG = "GONI";

    // extras do Intent que abre o editor COM um projeto (consumidos pela
    // VvActivity e reencaminhados ao native por nativeOpenProject)
    public static final String EXTRA_PROJECT_URI = "goni.project.uri";
    public static final String EXTRA_PROJECT_NAME = "goni.project.name";
    static final String EXTRA_PROJECT_STARTER = "goni.project.starter";

    /** Initial scene for a new project, ignored when opening an existing manifest. */
    public enum StarterModel {
        EMPTY(0), BASIC(1), PLATFORM(2);

        final int id;  // ProjectStarter.h — don't use ordinal()

        StarterModel(int id) {
            this.id = id;
        }
    }

    /**
     * entrada da lista: nome + URI da pasta SAF + data de criação +
     * data da ÚLTIMA EDIÇÃO (0.7.6 — a lista mostra nome + data da última
     * edição; editedAt atualiza a cada abertura do projeto, ausente no
     * projects.json antigo → cai no createdAt).
     */
    public static final class Entry {
        // 0.9.0: name deixa de ser final (o RENOMEAR escreve-o; a data de
        // criação continua imutável). 0.9.0-fix CI: o URI também deixa de
        // ser final — a RECUPERAÇÃO do projeto em falta RE-APONTA a entrada
        // para a pasta re-escolhida (é exatamente isso que "recuperar"
        // significa; a identidade do projeto é a LINHA na lista, não o uri).
        public String name;
        public String uri;
        public final long createdAt;
        public long editedAt;

        public Entry(String name, String uri, long createdAt) {
            this.name = name;
            this.uri = uri;
            this.createdAt = createdAt;
            this.editedAt = createdAt;
        }

        JSONObject toJson() throws Exception {
            JSONObject o = new JSONObject();
            o.put("name", name);
            o.put("uri", uri);
            o.put("createdAt", createdAt);
            o.put("editedAt", editedAt > 0L ? editedAt : createdAt);
            return o;
        }

        static Entry fromJson(JSONObject o) {
            Entry e = new Entry(o.optString("name", "projeto"),
                                o.optString("uri", ""),
                                o.optLong("createdAt", 0L));
            e.editedAt = o.optLong("editedAt", e.createdAt);
            return e;
        }
    }

    private VvProjects() {
    }

    static File file(Context c) {
        File dir = c.getExternalFilesDir(null);
        return new File(dir != null ? dir : c.getFilesDir(), "projects.json");
    }

    /** carrega a lista (defensivo: ficheiro ausente/corrompido → lista vazia) */
    public static List<Entry> load(Context c) {
        List<Entry> out = new ArrayList<>();
        try {
            File f = file(c);
            if (!f.isFile()) {
                return out;
            }
            byte[] buf = new byte[(int) Math.max(1, f.length())];
            FileInputStream in = new FileInputStream(f);
            int n = in.read(buf);
            in.close();
            if (n <= 0) {
                return out;
            }
            JSONArray arr = new JSONArray(new String(buf, 0, n, "UTF-8"));
            for (int i = 0; i < arr.length(); i++) {
                Entry e = Entry.fromJson(arr.getJSONObject(i));
                if (e.uri != null && !e.uri.isEmpty()) {
                    out.add(e);
                }
            }
        } catch (Exception e) {
            Log.e(TAG, "projects.json ilegível — lista vazia", e);
        }
        return out;
    }

    public static void save(Context c, List<Entry> list) {
        try {
            JSONArray arr = new JSONArray();
            for (Entry e : list) {
                arr.put(e.toJson());
            }
            FileOutputStream os = new FileOutputStream(file(c));
            os.write(arr.toString().getBytes("UTF-8"));
            os.close();
        } catch (Exception e) {
            Log.e(TAG, "projects.json não gravou", e);
        }
    }

    /** índice do projeto com este URI (duplicados não entram na lista) */
    public static int indexOfUri(List<Entry> list, String uri) {
        for (int i = 0; i < list.size(); i++) {
            if (uri != null && uri.equals(list.get(i).uri)) {
                return i;
            }
        }
        return -1;
    }

    /** cria scenes/ meshes/ textures/ na pasta escolhida (respeita os que já existem) */
    public static boolean createStructure(Context c, Uri treeUri) {
        try {
            Uri root = ProjectDocuments.rootDocument(treeUri);
            String[] dirs = {"scenes", "meshes", "textures"};
            for (String dir : dirs) {
                ensureChildDir(c, root, dir);
            }
            return true;
        } catch (Exception e) {
            Log.e(TAG, "projetos: createStructure FALHOU (" + treeUri + ")", e);
            return false;
        }
    }

    private static Uri ensureChildDir(Context c, Uri parent, String name) throws IOException {
        ProjectDocuments.Child child = ProjectDocuments.find(c.getContentResolver(), parent, name);
        if (child != null) {
            if (!child.isDirectory()) throw new IOException("Not a directory: " + name);
            return child.uri;
        }
        return ProjectDocuments.create(c.getContentResolver(), parent,
                DocumentsContract.Document.MIME_TYPE_DIR, name);
    }

    /** nome da pasta escolhida (best-effort — preenche o diálogo) */
    public static String folderDisplayName(Context c, Uri treeUri) {
        Cursor cur = null;
        try {
            Uri doc = ProjectDocuments.rootDocument(treeUri);
            cur = c.getContentResolver().query(doc,
                    new String[]{DocumentsContract.Document.COLUMN_DISPLAY_NAME},
                    null, null, null);
            if (cur != null && cur.moveToFirst()) {
                String n = cur.getString(0);
                if (n != null && !n.isEmpty()) {
                    return n;
                }
            }
        } catch (Exception ignored) {
        } finally {
            if (cur != null) {
                cur.close();
            }
        }
        return "projeto";
    }

    /**
     * abre o editor COM este projeto (extras → nativeOpenProject no boot).
     * 0.7.6: marca a data da ÚLTIMA EDIÇÃO (a lista mostra nome + data —
     * editar/abrir refresca a linha sem tocar na pasta do projeto).
     */
    public static void launchEditor(Activity a, Entry e) {
        launchEditor(a, e, StarterModel.EMPTY);
    }

    /** Use on Create; the engine applies the model only when creating the project. */
    public static void launchEditor(Activity a, Entry e, StarterModel starter) {
        List<Entry> ps = load(a);
        int i = indexOfUri(ps, e.uri);
        if (i >= 0) {
            ps.get(i).editedAt = System.currentTimeMillis();
            save(a, ps);
        }
        Intent it = new Intent(a, VvActivity.class);
        it.putExtra(EXTRA_PROJECT_URI, e.uri);
        it.putExtra(EXTRA_PROJECT_NAME, e.name);
        it.putExtra(EXTRA_PROJECT_STARTER, starter != null ? starter.id : StarterModel.EMPTY.id);
        Log.i(ProjectStorageDiagnostics.TAG, "manager-launch project="
                + ProjectStorageDiagnostics.value(e.uri));
        a.startActivity(it);
    }

    // ---- 0.9.0 (spec F/L): RENOMEAR · DUPLICAR · THUMBNAIL · EM FALTA ----

    /**
     * 0.6.7 — APAGA o projeto de verdade: a PASTA escolhida no SAF é
     * removida via File API (DocumentsContract.deleteDocument no URI de
     * documento da raiz — a mesma File API de escrita que criou a
     * estrutura) e a entrada sai da lista (projects.json).
     *
     * CHAMADO SÓ APÓS o diálogo de confirmação explícito do
     * ProjectManagerActivity ("Apagar projeto X? Não pode ser desfeito") —
     * este método NÃO pergunta nada.
     *
     * Devolve true se a pasta foi apagada (a entrada sai da lista mesmo se
     * a pasta já não existir — sem pasta não há projeto). A permissão
     * persistente do URI é libertada no ProjectManagerActivity.
     */
    public static boolean deleteProject(Context c, Entry e) {
        // 1) apagar a PASTA (DocumentContract = File API do SAF; o URI de
        //    árvore vira o URI de documento da raiz — o mesmo salto do
        //    createStructure)
        boolean folderGone = false;
        try {
            Uri root = ProjectDocuments.rootDocument(Uri.parse(e.uri));
            folderGone = DocumentsContract.deleteDocument(
                    c.getContentResolver(), root);
        } catch (Exception ex) {
            // providers podem recusar pastas raiz partilhadas — o log diz
            // a causa; a entrada da lista é removida à mesma (pasta que a
            // app não consegue apagar não devia continuar listada como
            // projeto utilizável)
            Log.e(TAG, "projetos: apagar a pasta de '" + e.name + "' falhou", ex);
        }
        // 2) remover da LISTA (a pasta sumir = o projeto sumiu)
        List<Entry> ps = load(c);
        int i = indexOfUri(ps, e.uri);
        if (i >= 0) {
            ps.remove(i);
            save(c, ps);
        }
        return folderGone;
    }

    /** nome do ficheiro de miniatura dentro da pasta do projeto (o engine
     *  escreve-o a CADA GUARDAR — captura da viewport; o Java lê e faz cache) */
    public static final String THUMB_FILE = "thumb.png";

    /** Resolve thumb.png by display name; provider IDs are not filenames. */
    public static Uri thumbUri(Context c, Uri treeUri) {
        try {
            ProjectDocuments.Child child = ProjectDocuments.find(c.getContentResolver(),
                    ProjectDocuments.rootDocument(treeUri), THUMB_FILE);
            return child != null && !child.isDirectory() ? child.uri : null;
        } catch (Exception e) {
            return null;
        }
    }

    /** o documento raiz da árvore do projeto AINDA existe? (spec F:
     *  "projeto em falta" — pasta apagada fora da app → card de estado) */
    public static boolean projectFolderExists(Context c, Uri treeUri) {
        try {
            Uri root = ProjectDocuments.rootDocument(treeUri);
            return queryExists(c, root);
        } catch (Exception e) {
            return false;
        }
    }

    private static boolean queryExists(Context c, Uri docUri) {
        Cursor cur = null;
        try {
            cur = c.getContentResolver().query(docUri, null, null, null, null);
            return cur != null && cur.getCount() > 0;
        } catch (Exception e) {
            return false;   // SecurityException/FileNotFoundException → em falta
        } finally {
            if (cur != null) {
                cur.close();
            }
        }
    }

    /**
     * RENOMEAR (spec L: menu ⋮ do card): muda o nome na LISTA e renomeia a
     * PASTA no armazenamento (best-effort — providers podem recusar; se a
     * pasta não renomear, só o nome da lista muda e o log diz porquê).
     */
    public static void renameProject(Context c, Entry e, String newName) {
        if (newName == null || newName.trim().isEmpty()) {
            return;
        }
        List<Entry> ps = load(c);
        int i = indexOfUri(ps, e.uri);
        if (i < 0) {
            return;
        }
        // renomear a PASTA (best-effort)
        try {
            Uri root = ProjectDocuments.rootDocument(Uri.parse(e.uri));
            DocumentsContract.renameDocument(c.getContentResolver(), root,
                    newName);
        } catch (Exception ex) {
            Log.e(TAG, "projetos: renomear a pasta de '" + e.name + "' falhou "
                    + "(só o nome da lista muda)", ex);
        }
        ps.get(i).name = newName.trim();
        save(c, ps);
    }

    /**
     * DUPLICAR (spec L): copia TODO o conteúdo da pasta do projeto para uma
     * sub-pasta-irmã "<nome> copia" escolhida pelo picker SAF (O utilizador
     * escolhe o destino — a app NÃO cria pastas à revelia; o método devolve
     * o URI da nova árvore ou null se cancelado/falhou). A cópia é byte-a-
     * byte pela File API do SAF (DocumentsContract + streams).
     */
    public interface CopyProgress {
        void onProgress(int done, int total);
    }

    /** Copy into a new folder and return its provider-issued URI under the granted tree. */
    public static Uri copyTreeInto(Context c, Uri srcTree, Uri dstTree,
                                  String folderName, CopyProgress prog) {
        try {
            Uri srcRoot = ProjectDocuments.rootDocument(srcTree);
            Uri dstRoot = ProjectDocuments.rootDocument(dstTree);
            int[] total = {0};
            // Snapshot before creating the destination: the chosen parent can
            // be inside the source tree, and the new folder must not be copied into itself.
            List<CopyNode> source = snapshot(c, srcRoot, total);
            Uri dst = ProjectDocuments.create(c.getContentResolver(), dstRoot,
                    DocumentsContract.Document.MIME_TYPE_DIR, folderName);
            copyChildren(c, source, dst, new int[]{0}, total[0], prog);
            return dst;
        } catch (Exception e) {
            Log.e(TAG, "projetos: duplicar falhou", e);
            return null;
        }
    }

    private static final class CopyNode {
        final ProjectDocuments.Child document;
        final List<CopyNode> children;

        CopyNode(ProjectDocuments.Child document, List<CopyNode> children) {
            this.document = document;
            this.children = children;
        }
    }

    private static List<CopyNode> snapshot(Context c, Uri source, int[] total) throws IOException {
        List<CopyNode> out = new ArrayList<>();
        for (ProjectDocuments.Child child : ProjectDocuments.list(c.getContentResolver(), source)) {
            List<CopyNode> children = child.isDirectory() ? snapshot(c, child.uri, total) : null;
            if (children == null) total[0]++;
            out.add(new CopyNode(child, children));
        }
        return out;
    }

    private static void copyChildren(Context c, List<CopyNode> source, Uri destination,
                                     int[] done, int total, CopyProgress prog) throws IOException {
        for (CopyNode node : source) {
            Uri dst = ProjectDocuments.create(c.getContentResolver(), destination,
                    node.document.mime, node.document.name);
            if (node.children != null) {
                copyChildren(c, node.children, dst, done, total, prog);
            } else {
                copyFile(c, node.document.uri, dst);
                done[0]++;
                if (prog != null) prog.onProgress(done[0], total);
            }
        }
    }

    private static void copyFile(Context c, Uri src, Uri dst) throws IOException {
        try (java.io.InputStream in = c.getContentResolver().openInputStream(src);
             java.io.OutputStream out = c.getContentResolver().openOutputStream(dst, "w")) {
            if (in == null || out == null) throw new IOException("stream nulo ao copiar");
            byte[] buf = new byte[64 * 1024];
            int n;
            while ((n = in.read(buf)) != -1) out.write(buf, 0, n);
        }
    }

    /** adiciona a entrada duplicada à lista (mesma pasta de destino) */
    public static Entry addEntry(Context c, String name, Uri treeUri) {
        List<Entry> ps = load(c);
        int dup = indexOfUri(ps, treeUri.toString());
        if (dup >= 0) {
            return ps.get(dup);   // já existe (duplicou p/ a mesma pasta)
        }
        Entry e = new Entry(name, treeUri.toString(),
                System.currentTimeMillis());
        ps.add(e);
        save(c, ps);
        return e;
    }

}
