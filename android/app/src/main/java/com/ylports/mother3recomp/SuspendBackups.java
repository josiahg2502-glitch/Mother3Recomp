package com.ylports.mother3recomp;

import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Arrays;
import java.util.Date;
import java.util.Locale;

/**
 * Keeps copies of the last suspend states. Players often go days without an
 * in-game save, so the suspend state holds their progress, yet it is the most
 * fragile file: only the engine build and ROM bytes that wrote it can load it,
 * an imported battery save stops the game from resuming it,
 * and the next suspend overwrites it. Before a game starts, the current state
 * (and its RetroAchievements sidecar) is copied to
 * files/suspend-backups/<stem>.<state time>.state; the newest {@link #KEEP}
 * are kept. {@link #restore} puts one back for the next PLAY.
 */
final class SuspendBackups {
    private static final String TAG = "Mother3Suspend";
    private static final int KEEP = 8;

    private SuspendBackups() {}

    private static final long DAY_MS = 24L * 60 * 60 * 1000;
    static final int NO_SAVE = -1;

    private static String stem(String romFile) {
        return AppFiles.stem(romFile);
    }

    static void keep(File filesDir, String romFile) throws IOException {
        archive(filesDir, romFile);
        prune(new File(filesDir, "suspend-backups"), stem(romFile));
    }

    private static void archive(File filesDir, String romFile) throws IOException {
        String stem = stem(romFile);
        File state = new File(filesDir, "roms/" + stem + ".suspend.state");
        if (!state.isFile() || state.length() == 0) return;
        File root = new File(filesDir, "suspend-backups");
        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss-SSS", Locale.US)
            .format(new Date(state.lastModified()));
        File copy = new File(root, stem + "." + stamp + ".state");
        if (copy.exists()) return;  // this state is backed up already
        if (!root.isDirectory() && !root.mkdirs()) throw new IOException("Cannot create " + root);
        File sidecar = new File(state.getPath() + ".ra");
        File dest = new File(copy.getPath() + ".ra");
        if (sidecar.isFile()) AppFiles.copyAtomically(sidecar, dest);
        else Files.deleteIfExists(dest.toPath());
        // Publish the state last. A partial copy cannot appear in the restore list.
        AppFiles.copyAtomically(state, copy);
    }

    /** The backups of this ROM's suspend state, newest first. */
    static File[] list(File filesDir, String romFile) {
        String stem = stem(romFile);
        File[] all = new File(filesDir, "suspend-backups").listFiles(
            (d, name) -> name.startsWith(stem + ".") && name.endsWith(".state"));
        if (all == null) return new File[0];
        Arrays.sort(all, (a, b) -> b.getName().compareTo(a.getName()));
        return all;
    }

    /**
     * Makes {@code backup} the state the next PLAY resumes. The current state
     * is backed up first, so a restore can itself be undone. Not while the
     * game runs: it would overwrite the files when it suspends.
     */
    static void restore(File filesDir, String romFile, File backup) throws IOException {
        // The selected backup may be the oldest of eight. Prune after the restore.
        if (!backup.isFile() || backup.length() == 0) throw new IOException("Missing suspend backup");
        archive(filesDir, romFile);
        String stem = stem(romFile);
        File state = new File(filesDir, "roms/" + stem + ".suspend.state");
        File sidecar = new File(state.getPath() + ".ra");
        File backupSidecar = new File(backup.getPath() + ".ra");
        // A failed restore must never start a state with another session's sidecar.
        Files.deleteIfExists(new File(filesDir, "roms/" + stem + ".suspend.pending").toPath());
        AppFiles.copyAtomically(backup, state);
        // RetroAchievements progress must match the state it belongs to.
        if (backupSidecar.isFile()) AppFiles.copyAtomically(backupSidecar, sidecar);
        else Files.deleteIfExists(sidecar.toPath());
        // The engine resumes the state only while this marker exists and
        // names the battery save as it is now.
        writeMarker(filesDir, stem, "0");
        prune(new File(filesDir, "suspend-backups"), stem);
    }

    /**
     * Engines from mstan e353848 on resume a suspend state only when its
     * marker ("frame", then the battery save's SHA-1) still matches the
     * battery save, so a newer .sav is never rolled back.
     * Markers written before that hold only the frame and would be refused,
     * discarding the player's progress on the first launch of the update.
     * Before a game starts, such a marker is completed with the battery save
     * as it is now: what the older engines trusted when they resumed it.
     */
    static void upgradeMarker(File filesDir, String romFile) {
        String stem = stem(romFile);
        File marker = new File(filesDir, "roms/" + stem + ".suspend.pending");
        if (!marker.isFile()) return;
        try {
            String[] fields = new String(AppFiles.readAll(marker), StandardCharsets.US_ASCII)
                .trim().split("\\s+");
            if (fields.length != 1 || fields[0].isEmpty()) return;  // already fingerprinted
            writeMarker(filesDir, stem, fields[0]);
        } catch (IOException e) {
            Log.w(TAG, "cannot upgrade " + marker.getName(), e);
        }
    }

    /** The engine's suspend marker: the frame, then the battery save's SHA-1 ("missing" without one). */
    private static void writeMarker(File filesDir, String stem, String frame) throws IOException {
        File save = new File(filesDir, "roms/" + stem + ".sav");
        String battery = "missing";
        if (save.isFile()) {
            battery = AppFiles.sha1(save);
            if (battery == null) throw new IOException("cannot read " + save);
        }
        File marker = new File(filesDir, "roms/" + stem + ".suspend.pending");
        AppFiles.writeAtomically(marker,
            (frame + "\n" + battery + "\n").getBytes(StandardCharsets.US_ASCII));
    }

    /**
     * Whole days by which the in-game save trails the suspend state the next
     * PLAY resumes, {@link #NO_SAVE} when there is no in-game save at all, or
     * 0 when there is nothing to warn about. Progress made since the in-game
     * save lives only in that fragile state.
     */
    static int saveLagDays(File filesDir, String romFile) {
        String stem = stem(romFile);
        File state = new File(filesDir, "roms/" + stem + ".suspend.state");
        File marker = new File(filesDir, "roms/" + stem + ".suspend.pending");
        File save = new File(filesDir, "roms/" + stem + ".sav");
        if (!state.isFile() || !marker.isFile()) return 0;
        if (!save.isFile()) return NO_SAVE;
        long lag = state.lastModified() - save.lastModified();
        return lag >= DAY_MS ? (int)(lag / DAY_MS) : 0;
    }

    private static void prune(File root, String stem) {
        String[] names = root.list((d, name) -> name.startsWith(stem + ".") && name.endsWith(".state"));
        if (names == null || names.length <= KEEP) return;
        Arrays.sort(names);  // yyyyMMdd-HHmmss sorts by time
        for (int i = 0; i < names.length - KEEP; ++i) {
            new File(root, names[i]).delete();
            new File(root, names[i] + ".ra").delete();
        }
    }
}
