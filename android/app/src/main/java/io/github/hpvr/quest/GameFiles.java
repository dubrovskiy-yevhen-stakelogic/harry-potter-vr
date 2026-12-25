package io.github.hpvr.quest;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.TreeSet;

/** What the game needs in its own HP folder, and how far the setup on the headset got. */
final class GameFiles {
    /** One package per level, in level order. */
    static final String[] LEVELS = {
        "Lev_Tut1", "Lev_Tut1b", "Lev_Tut2", "Lev_Tut3", "Lev_Tut3b", "Lev2_HogFront", "Lev2_Inc_A", "Lev2_Inc_B",
        "Lev2_HogFront_2", "Lev2_RemChase", "Lev2_HogFront_3", "Lev2_Fire2", "Lev2_fire1", "Lev2_Quid1", "Lev3_Intro",
        "Lev3_Lumos", "Lev3_PreDungeon", "Lev3_Dungeon", "Lev3_DungeonB", "Lev3_PreTroll", "Lev3_Troll", "Lev3_Quid2",
        "Lev4_Sneak", "Lev4_Sneak2", "Lev5_fluffy", "Lev5_Snare", "Lev5_FlyKeys", "Lev5_Chess", "Lev5_Final", "Snapes_Office"};
    private static final String[] OTHERS = {
        "system/HPBase.u", "system/HarryPotter.u", "system/HPMenu.u", "system/HPParticle.u", "system/HProps.u",
        "system/HPSounds.u", "system/Hub2.u", "system/hpmenu.int", "system/hpdialog.int", "system/pickup.int", "system/hpcredits.int",
        "Textures/MenuArt.utx", "Textures/StoryBookTest.utx", "Textures/HP_FX.utx",
        "Sounds/AllDialog.uax", "Sounds/Magic_sfx.uax", "Sounds/Ambient.uax", "Sounds/Menu_sfx.uax", "Sounds/Hub1_sfx.uax",
        "Music/JS_HP_Title_Screen_v2.umx", "Music/JS_StoryBook_v2_mx.umx",
        "Music/JS_Opening_Castle_Fly_Through_mx.umx", "Music/happy_hogwarts_mxlp1.umx"};
    /** The game folders and the only file type taken from each. */
    static final String[][] FOLDERS = {
        {"system", ".u", ".int"}, {"Maps", ".unr"}, {"Textures", ".utx"}, {"Sounds", ".uax"}, {"Music", ".umx"}};

    final File root;     // the game reads this folder
    final File work;     // unfinished files of the setup, never read by the game
    private final File state;

    GameFiles(File external) throws IOException {
        File base = external.getCanonicalFile();
        root = new File(base, "HP");
        work = new File(base, "Setup");
        state = new File(work, "state.txt");
    }

    static List<String> required() {
        List<String> all = new ArrayList<>();
        for (String level : LEVELS) all.add("Maps/" + level + ".unr");
        for (String other : OTHERS) all.add(other);
        return all;
    }

    static boolean wanted(String folder, String name) {
        String lower = name.toLowerCase(Locale.ROOT);
        for (String[] row : FOLDERS) {
            if (!row[0].equalsIgnoreCase(folder)) continue;
            for (int i = 1; i < row.length; i++) if (lower.endsWith(row[i])) return true;
        }
        return false;
    }

    List<String> missing() {
        List<String> gone = new ArrayList<>();
        for (String name : required()) if (new File(root, name).length() <= 0) gone.add(name);
        return gone;
    }

    /** Data of the PC installer is complete and never touched. Data of an older version lacks levels and is prepared again. */
    boolean needsSetup() {
        if (state.isFile() || !missing().isEmpty()) return true;
        for (int i = 0; i < LEVELS.length; i++) if (new File(root, "Cache/Scenes/map-" + i + ".hpvc").length() <= 0) return true;
        String[] clips = new File(root, "Cache/Audio").list();
        return clips == null || clips.length == 0;
    }

    /** Finished steps of an interrupted setup. */
    Set<String> done() {
        Set<String> steps = new TreeSet<>();
        if (!state.isFile()) return steps;
        try (BufferedReader in = new BufferedReader(new InputStreamReader(new FileInputStream(state), StandardCharsets.UTF_8))) {
            for (String line; (line = in.readLine()) != null;) if (!line.isEmpty()) steps.add(line);
        } catch (IOException unreadable) { steps.clear(); }
        return steps;
    }

    synchronized void mark(String step) throws IOException {
        if (!work.isDirectory() && !work.mkdirs()) throw new IOException("Cannot create the setup folder.");
        try (FileOutputStream out = new FileOutputStream(state, true)) {
            out.write((step + "\n").getBytes(StandardCharsets.UTF_8));
            out.getFD().sync();
        }
    }

    /**
     * Folders made over a cable or by the PC installer belong to another user. Some systems then do not let the app write there.
     * Such data is moved aside, never deleted. Returns the old game folder, or null when the app can already write here.
     */
    File setAside() throws IOException {
        File base = root.getParentFile();
        boolean ours = !base.exists() || base.canWrite();
        for (String name : new String[]{"", "system", "Maps", "Textures", "Sounds", "Music", "Cache", "Cache/Scenes", "Cache/Audio"}) {
            File folder = new File(root, name);
            if (folder.exists() && !folder.canWrite()) ours = false;
        }
        if (ours) return null;
        File from = base.canWrite() ? root : base, to = null;
        for (int i = 1; to == null || to.exists(); i++) to = new File(from.getParentFile(), from.getName() + "-old" + (i == 1 ? "" : i));
        if (!from.renameTo(to)) throw new IOException("The app cannot write to its game folder. Delete the folder Android/data/io.github.hpvr.quest/files on the headset and start again.");
        return from.equals(root) ? to : new File(to, root.getName());
    }

    /** A new copy starts; nothing prepared from older files counts any more. */
    void restart() throws IOException {
        if (!state.delete() && state.exists()) throw new IOException("Cannot restart the setup.");
        mark("copying");
    }

    /** The files are all there: copied by this app, or put into HP by the player. */
    boolean filesReady() {
        Set<String> steps = done();
        return missing().isEmpty() && (!steps.contains("copying") || steps.contains("files"));
    }

    /** From here on the game may start. */
    void finish() throws IOException {
        File[] rest = work.listFiles();
        if (rest != null) for (File file : rest) if (!file.equals(state)) file.delete();
        if (!state.delete() && state.exists()) throw new IOException("Cannot finish the setup.");
        work.delete();
    }
}
