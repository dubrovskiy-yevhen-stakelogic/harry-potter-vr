package io.github.hpvr.quest;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.util.Log;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicInteger;

/** Copies the player's game files and prepares the levels and sounds. Survives closing the window; resumes after a restart. */
final class SetupJob {
    private static final String TAG = "HPVR.Setup";
    private static final long GIB = 1L << 30;
    private static SetupJob current;

    static synchronized SetupJob current() { return current; }
    static synchronized SetupJob start(Context context, GameFiles files, Uri tree) {
        if (current == null || current.finished) {
            current = new SetupJob(context.getApplicationContext(), files, tree);
            new Thread(current::run, "HPVR-Setup").start();
        }
        return current;
    }

    volatile boolean finished, needsFolder;
    volatile String error = "", status = "Checking the game files";
    volatile int percent;
    private final Context context;
    private final GameFiles files;
    private final Uri tree;
    private final AtomicInteger completed = new AtomicInteger();
    private long preparationStarted;
    private int preparationSteps;

    private SetupJob(Context context, GameFiles files, Uri tree) { this.context = context; this.files = files; this.tree = tree; }

    private static final class Problem extends IOException {
        final boolean folder;
        Problem(String message, boolean folder) { super(message); this.folder = folder; }
    }

    private void run() {
        try {
            File old = files.setAside();
            if (old != null) Log.i(TAG, "old_data=" + old);
            if (tree != null) copy(find(tree));
            else if (old != null) copy(find(old));
            Set<String> done = files.done();
            List<String> missing = files.missing();
            if (!missing.isEmpty()) throw new Problem(missingText(missing), true);
            if (tree == null && !files.filesReady()) throw new Problem("The copy was interrupted. Choose the game folder again.", true);
            if (!done.contains("files")) files.mark("files");
            prepare(done);
            files.finish();
            percent = 100;
            status = "Everything is ready";
            Log.i(TAG, "status=READY");
        } catch (Throwable failure) {
            Log.e(TAG, "status=FAILED", failure);
            needsFolder = failure instanceof Problem && ((Problem) failure).folder;
            error = failure.getMessage() == null ? failure.toString() : failure.getMessage();
        } finally { finished = true; }
    }

    private static String missingText(List<String> missing) {
        StringBuilder text = new StringBuilder("This folder is not the complete game. Missing: ");
        for (int i = 0; i < missing.size() && i < 4; i++) text.append(i == 0 ? "" : ", ").append(missing.get(i));
        if (missing.size() > 4) text.append(" and ").append(missing.size() - 4).append(" more");
        return text.append('.').toString();
    }

    // ---- copy ----

    private static final class Entry {
        final String id, name; final boolean folder; final long size;
        Entry(String id, String name, boolean folder, long size) { this.id = id; this.name = name; this.folder = folder; this.size = size; }
    }

    private List<Entry> list(Uri tree, String id) throws IOException {
        List<Entry> entries = new ArrayList<>();
        String[] columns = {DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE};
        try (Cursor row = context.getContentResolver().query(
                DocumentsContract.buildChildDocumentsUriUsingTree(tree, id), columns, null, null, null)) {
            if (row == null) throw new Problem("Cannot read this folder.", true);
            while (row.moveToNext()) entries.add(new Entry(row.getString(0), row.getString(1),
                DocumentsContract.Document.MIME_TYPE_DIR.equals(row.getString(2)), row.isNull(3) ? -1 : row.getLong(3)));
        } catch (SecurityException | IllegalArgumentException denied) { throw new Problem("Cannot read this folder.", true); }
        return entries;
    }

    /** The picked folder itself, or the game folder up to three levels below it. */
    private Map<String, String> locate(Uri tree, String id, int depth) throws IOException {
        List<Entry> children = list(tree, id);
        Map<String, String> found = new LinkedHashMap<>();
        for (String[] row : GameFiles.FOLDERS)
            for (Entry child : children) if (child.folder && row[0].equalsIgnoreCase(child.name)) found.put(row[0], child.id);
        if (found.size() == GameFiles.FOLDERS.length) return found;
        if (depth > 0) for (Entry child : children) if (child.folder) {
            Map<String, String> below = locate(tree, child.id, depth - 1);
            if (below != null) return below;
        }
        return null;
    }

    private Map<String, Entry> find(File old) {
        Map<String, Entry> wanted = new LinkedHashMap<>();
        for (String[] row : GameFiles.FOLDERS) {
            File[] rows = new File(old, row[0]).listFiles();
            if (rows != null) for (File file : rows) if (file.isFile() && GameFiles.wanted(row[0], file.getName()))
                wanted.put(row[0] + "/" + file.getName(), new Entry(file.getPath(), file.getName(), false, file.length()));
        }
        return wanted;
    }

    private Map<String, Entry> find(Uri tree) throws IOException {
        status = "Looking for the game in this folder";
        Map<String, String> folders = locate(tree, DocumentsContract.getTreeDocumentId(tree), 3);
        if (folders == null) throw new Problem("No game found here. Choose the folder that contains Maps, Music, Sounds, system and Textures.", true);
        Map<String, Entry> wanted = new LinkedHashMap<>();
        for (Map.Entry<String, String> folder : folders.entrySet())
            for (Entry file : list(tree, folder.getValue()))
                if (!file.folder && file.name.indexOf('/') < 0 && GameFiles.wanted(folder.getKey(), file.name))
                    wanted.put(folder.getKey() + "/" + file.name, file);
        return wanted;
    }

    private void copy(Map<String, Entry> wanted) throws IOException {
        long total = 0;
        for (Entry file : wanted.values()) total += Math.max(0, file.size);
        List<String> missing = new ArrayList<>();
        for (String name : GameFiles.required()) {
            boolean present = false;
            for (String have : wanted.keySet()) if (have.equalsIgnoreCase(name)) { present = true; break; }
            if (!present) missing.add(name);
        }
        if (!missing.isEmpty()) throw new Problem(missingText(missing), true);
        space(total + 3 * GIB);
        files.restart();
        ContentResolver resolver = context.getContentResolver();
        byte[] block = new byte[1 << 20];
        long copied = 0;
        for (Map.Entry<String, Entry> item : wanted.entrySet()) {
            File target = new File(files.root, item.getKey()), part = new File(files.work, "copy.part");
            File parent = target.getParentFile();
            if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("Cannot create " + parent.getName() + ".");
            long count = 0;
            try (InputStream in = tree == null ? new FileInputStream(item.getValue().id)
                     : resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, item.getValue().id));
                 FileOutputStream out = new FileOutputStream(part)) {
                if (in == null) throw new IOException("Cannot open " + item.getKey() + ".");
                for (int n; (n = in.read(block)) != -1;) {
                    out.write(block, 0, n);
                    count += n; copied += n;
                    percent = (int) (total <= 0 ? 0 : Math.min(9, copied * 10 / total));
                    status = "Copying the game: " + (copied >> 20) + " of " + (total >> 20) + " MB";
                }
                out.getFD().sync();
            }
            if (item.getValue().size >= 0 && count != item.getValue().size) throw new IOException("Not copied completely: " + item.getKey() + ".");
            Files.move(part.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        }
        Log.i(TAG, "copied=" + wanted.size() + " bytes=" + copied);
    }

    private void space(long needed) throws IOException {
        File place = files.root.getParentFile();
        long free = place.getUsableSpace();
        if (free < needed) throw new IOException(String.format(java.util.Locale.ROOT,
            "Not enough free space: %.1f GB needed, %.1f GB free.", needed / (double) GIB, free / (double) GIB));
    }

    // ---- levels and sounds ----

    private void prepare(Set<String> done) throws Exception {
        ConcurrentLinkedQueue<String> scenes = new ConcurrentLinkedQueue<>(), sounds = new ConcurrentLinkedQueue<>(), again = new ConcurrentLinkedQueue<>();
        for (int i = 0; i < GameFiles.LEVELS.length; i++) {
            if (!done.contains("scene " + i)) scenes.add("scene " + i);
            if (!done.contains("audio " + i)) sounds.add("audio " + i);
        }
        int left = scenes.size() + sounds.size(), all = GameFiles.LEVELS.length * 2;
        completed.set(all - left);
        preparationSteps = left;
        preparationStarted = System.nanoTime();
        space(Math.max(GIB / 2, 3 * GIB * left / all));
        progress();
        List<Thread> lanes = new ArrayList<>();
        lanes.add(lane(scenes, again));
        lanes.add(lane(scenes, again));
        lanes.add(lane(sounds, again));
        for (Thread lane : lanes) lane.join();
        // A step that ran out of memory beside the others gets a second try alone.
        for (String step; (step = again.poll()) != null;) step(step);
    }

    private Thread lane(ConcurrentLinkedQueue<String> steps, ConcurrentLinkedQueue<String> again) {
        Thread thread = new Thread(() -> {
            for (String step; (step = steps.poll()) != null;) {
                try { step(step); }
                catch (Exception failure) { Log.w(TAG, "retry=" + step, failure); again.add(step); }
            }
        }, "HPVR-Setup-Lane");
        thread.start();
        return thread;
    }

    private void step(String step) throws Exception {
        String level = step.substring(6);
        if (step.startsWith("scene")) {
            File output = new File(files.work, "map-" + level + ".hpvc");
            File scenes = new File(files.root, "Cache/Scenes");
            Files.deleteIfExists(output.toPath());
            Files.createDirectories(scenes.toPath());  // both level lanes may get here at once
            tool(step, "libhpvr_prepare_scene.so", files.root.getPath(), "--output", files.work.getPath(), "--map", level);
            Files.move(output.toPath(), new File(scenes, output.getName()).toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } else {
            tool(step, "libhpvr_prepare_audio.so", files.root.getPath(), new File(files.root, "Cache/Audio").getPath(), level);
        }
        files.mark(step);
        completed.incrementAndGet();
        progress();
    }

    private void tool(String step, String name, String... arguments) throws Exception {
        List<String> command = new ArrayList<>();
        command.add(new File(context.getApplicationInfo().nativeLibraryDir, name).getPath());
        for (String argument : arguments) command.add(argument);
        long began = System.nanoTime();
        Process process = new ProcessBuilder(command).redirectErrorStream(true).start();
        process.getOutputStream().close();
        String last = "", reason = "";
        try (BufferedReader out = new BufferedReader(new InputStreamReader(process.getInputStream()))) {
            for (String line; (line = out.readLine()) != null;) {
                if (line.startsWith("ERROR=")) reason = line.substring(6);
                int at = line.indexOf("=FAILED reason=");
                if (at > 0) reason = line.substring(at + 15);
                if (!line.isEmpty()) last = line;
            }
        }
        int code = process.waitFor();
        Log.i(TAG, "step=" + step + " exit=" + code + " ms=" + (System.nanoTime() - began) / 1000000 + (code == 0 ? "" : " last=" + last));
        if (code != 0) throw new IOException("Level " + step.substring(6) + " could not be prepared" + (reason.isEmpty() ? " (code " + code + ")" : ": " + reason) + ".");
    }

    private synchronized void progress() {
        int all = GameFiles.LEVELS.length * 2, ready = completed.get(), here = ready - (all - preparationSteps);
        percent = 10 + ready * 89 / all;
        String left = "";
        if (here >= 6) {
            long seconds = (System.nanoTime() - preparationStarted) / 1000000000L * (all - ready) / here;
            left = seconds >= 90 ? ", about " + (seconds + 30) / 60 + " min left" : ", about 1 min left";
        }
        status = "Preparing the levels and sounds: " + ready * 100 / all + "%" + left;
    }
}
