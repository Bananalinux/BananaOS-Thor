package android.system;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.attribute.PosixFilePermission;
import java.util.EnumSet;
import java.util.Set;

public final class Os {
    private Os() {}
    public static void chmod(String path, int mode) throws ErrnoException {
        Set<PosixFilePermission> s = EnumSet.noneOf(PosixFilePermission.class);
        PosixFilePermission[] all = {PosixFilePermission.OTHERS_EXECUTE, PosixFilePermission.OTHERS_WRITE, PosixFilePermission.OTHERS_READ,
            PosixFilePermission.GROUP_EXECUTE, PosixFilePermission.GROUP_WRITE, PosixFilePermission.GROUP_READ,
            PosixFilePermission.OWNER_EXECUTE, PosixFilePermission.OWNER_WRITE, PosixFilePermission.OWNER_READ};
        for (int i = 0; i < 9; i++) if ((mode & (1 << i)) != 0) s.add(all[i]);
        try { Files.setPosixFilePermissions(Path.of(path), s); } catch (Exception e) { throw new ErrnoException("chmod", 1); }
    }
    public static void symlink(String oldPath, String newPath) throws ErrnoException {
        try { Files.createSymbolicLink(Path.of(newPath), Path.of(oldPath)); } catch (Exception e) { throw new ErrnoException("symlink", 17); }
    }
    public static String getenv(String name) { return System.getenv(name); }
    public static int getpid() { return (int) ProcessHandle.current().pid(); }
}
