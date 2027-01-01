package com.ylports.mother3recomp;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Paths;

/**
 * Host JVM regression test. Run from android/ with Android's android.jar on
 * the class path. Compile this file, AppFiles.java and SuspendBackups.java
 * into build/checks, then run com.ylports.mother3recomp.BackupCheck with -ea.
 * Only synthetic files inside build/ are used.
 */
public final class BackupCheck {
    public static void main(String[] args) throws IOException {
        if (!BackupCheck.class.desiredAssertionStatus()) throw new IllegalStateException("Use -ea");
        File home = Files.createTempDirectory(Paths.get("build"), "backup-test").toFile();
        String rom = "test.gba";
        File state = new File(home, "roms/test.suspend.state");
        File sidecar = new File(state + ".ra");
        File save = new File(home, "roms/test.sav");
        File marker = new File(home, "roms/test.suspend.pending");
        AppFiles.writeAtomically(save, new byte[]{31});
        AppFiles.writeAtomically(marker, "12\n".getBytes());
        SuspendBackups.upgradeMarker(home, rom);
        assert new String(AppFiles.readAll(marker)).equals("12\n" + AppFiles.sha1(save) + "\n");

        for (int i = 0; i < 8; i++) {
            AppFiles.writeAtomically(state, new byte[]{(byte)i});
            AppFiles.writeAtomically(sidecar, new byte[]{(byte)(i + 50)});
            if (!state.setLastModified(1700000000000L + i * 1000)) throw new IOException("timestamp");
            SuspendBackups.keep(home, rom);
        }
        File[] backups = SuspendBackups.list(home, rom);
        assert backups.length == 8;
        AppFiles.writeAtomically(state, new byte[]{99});
        AppFiles.writeAtomically(sidecar, new byte[]{100});
        SuspendBackups.restore(home, rom, backups[7]);
        assert AppFiles.readAll(state)[0] == 0;
        assert AppFiles.readAll(sidecar)[0] == 50;
        assert new String(AppFiles.readAll(marker)).equals("0\n" + AppFiles.sha1(save) + "\n");
        File[] after = SuspendBackups.list(home, rom);
        assert after.length == 8;
        assert AppFiles.readAll(after[0])[0] == 99;

        Files.delete(Paths.get(backups[1] + ".ra"));
        SuspendBackups.restore(home, rom, backups[1]);
        assert !sidecar.exists();

        File broken = Files.createTempDirectory(Paths.get("build"), "bad-backup-test").toFile();
        AppFiles.writeAtomically(new File(broken, "roms/test.suspend.state"), new byte[]{10});
        AppFiles.writeAtomically(new File(broken, "suspend-backups"), new byte[]{19});
        try {
            SuspendBackups.keep(broken, rom);
            throw new AssertionError("Failed backup was ignored");
        } catch (IOException expected) {
            System.out.println("PASS marker upgrade, retention, oldest restore, undo, sidecars, failed backup");
        }
    }
}
