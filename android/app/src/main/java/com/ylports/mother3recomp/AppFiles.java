package com.ylports.mother3recomp;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/** File helpers shared by the setup screen and suspend backups. */
public final class AppFiles {
    private AppFiles() {}

    /** The ROM file name without its extension: the prefix of its .sav and suspend files. */
    public static String stem(String romFile) {
        return romFile.contains(".") ? romFile.substring(0, romFile.lastIndexOf('.')) : romFile;
    }

    public static byte[] readAll(File file) throws IOException {
        return readAll(new FileInputStream(file), Long.MAX_VALUE);
    }

    /** Reads and closes {@code input}; throws once more than {@code limit} bytes arrive. */
    public static byte[] readAll(InputStream input, long limit) throws IOException {
        try (InputStream in = input) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[64 << 10];
            long total = 0;
            for (int n; (n = in.read(buffer)) >= 0; ) {
                total += n;
                if (total > limit) throw new IOException("More data than expected (over " + limit + " bytes)");
                out.write(buffer, 0, n);
            }
            return out.toByteArray();
        }
    }

    /** Writes through a synced temporary file and a rename, so readers never see half a file. */
    public static void writeAtomically(File target, byte[] data) throws IOException {
        File parent = target.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
            throw new IOException("Cannot create " + parent);
        }
        File temp = new File(target.getPath() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(temp)) {
            out.write(data);
            out.getFD().sync();
        }
        Files.move(temp.toPath(), target.toPath(),
            StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
    }

    /** {@link #writeAtomically} for a copy, streamed so a large suspend state is never held whole. */
    public static void copyAtomically(File from, File to) throws IOException {
        File temp = new File(to.getPath() + ".tmp");
        try (InputStream in = new FileInputStream(from);
             FileOutputStream out = new FileOutputStream(temp)) {
            byte[] buffer = new byte[64 << 10];
            for (int n; (n = in.read(buffer)) >= 0; ) out.write(buffer, 0, n);
            out.getFD().sync();
        }
        Files.move(temp.toPath(), to.toPath(),
            StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
    }

    public static byte[] digest(String algorithm, byte[] data) {
        try {
            return MessageDigest.getInstance(algorithm).digest(data);
        } catch (NoSuchAlgorithmException impossible) {
            throw new IllegalStateException(impossible);
        }
    }

    /** Lowercase hex. */
    public static String hex(byte[] bytes) {
        char[] out = new char[bytes.length * 2];
        final char[] digits = "0123456789abcdef".toCharArray();
        for (int i = 0; i < bytes.length; ++i) {
            out[2 * i] = digits[(bytes[i] >> 4) & 0xF];
            out[2 * i + 1] = digits[bytes[i] & 0xF];
        }
        return new String(out);
    }

    /** SHA-1 of a whole file, streamed; null when it cannot be read. */
    public static String sha1(File file) {
        try (InputStream in = new FileInputStream(file)) {
            MessageDigest sha1 = MessageDigest.getInstance("SHA-1");
            byte[] buffer = new byte[1 << 20];
            for (int n; (n = in.read(buffer)) >= 0; ) sha1.update(buffer, 0, n);
            return hex(sha1.digest());
        } catch (IOException | NoSuchAlgorithmException error) {
            return null;
        }
    }
}
