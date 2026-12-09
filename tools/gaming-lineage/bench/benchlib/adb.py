"""The only place that runs adb. Everything else gets an Adb (or a FakeAdb in the tests)."""

import os
import re
import shlex
import subprocess
import time


class AdbError(RuntimeError):
    pass


# adb's own errors (not the device command's): the device is gone, so whatever the command printed is not data
_ADB_LOST = re.compile(r"^(?:error|adb): (?:no devices/emulators found|device '.*' not found|device offline|"
                       r"device unauthorized|device still authorizing|closed|more than one device)", re.M)
_BOOT_ID = re.compile(r"^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$")


class Adb:
    def __init__(self, serial=None, adb=None, log=None):
        self.serial = serial or os.environ.get("ANDROID_SERIAL") or None
        self.adb = adb or os.environ.get("ADB", "adb")
        self.log = log  # callable(str) or None

    def _base(self):
        return [self.adb] + (["-s", self.serial] if self.serial else [])

    def _note(self, s):
        if self.log:
            self.log(s)

    def run(self, args, timeout=120, check=False):
        cmd = self._base() + list(args)
        self._note("$ " + " ".join(shlex.quote(c) for c in cmd))
        try:
            p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        except subprocess.TimeoutExpired:
            raise AdbError("timed out after %ss: %s" % (timeout, " ".join(cmd)))
        out = p.stdout.decode("utf-8", "replace")
        if p.returncode != 0:
            lost = _ADB_LOST.search(out[:500])
            if lost:
                # without this a USB hiccup in a multi-hour run is parsed as empty dumps, run after run
                raise AdbError("%s (%s)" % (lost.group(0), " ".join(cmd)))
            if check:
                raise AdbError("exit %d: %s\n%s" % (p.returncode, " ".join(cmd), out[-2000:]))
        return out

    def shell(self, command, timeout=120):
        """Run one shell command line on the device (adb's shell protocol passes it to /system/bin/sh -c)."""
        return self.run(["shell", command], timeout=timeout)

    def shell_rc(self, command, timeout=120):
        """(exit status, output). Relies on adb's shell protocol v2 (Android 7+) returning the device status.
        Raises AdbError when adb times out or reports the device lost: there is no status to judge then."""
        cmd = self._base() + ["shell", command]
        self._note("$ " + " ".join(shlex.quote(c) for c in cmd))
        try:
            p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        except subprocess.TimeoutExpired:
            # not a status: as (124, "timeout") a check expecting "not:contains:..." would pass on a hung device
            raise AdbError("timed out after %ss: %s" % (timeout, " ".join(cmd)))
        out = p.stdout.decode("utf-8", "replace")
        lost = _ADB_LOST.search(out[:500]) if p.returncode != 0 else None
        if lost:   # adb's error, not the command's status: a parity check must not read it as "fails on ours"
            raise AdbError("%s (%s)" % (lost.group(0), " ".join(cmd)))
        return p.returncode, out

    def popen_shell(self, command, stdout):
        cmd = self._base() + ["shell", command]
        self._note("$ (bg) " + " ".join(shlex.quote(c) for c in cmd))
        return subprocess.Popen(cmd, stdout=stdout, stderr=subprocess.STDOUT)

    def getprop(self, name):
        return self.shell("getprop " + shlex.quote(name)).strip()

    def boot_id(self):
        """This boot's id (/proc/sys/kernel/random/boot_id, new on every boot), or "" when it can't be read (no
        device, an error message instead of the id)."""
        try:
            out = self.shell("cat /proc/sys/kernel/random/boot_id", timeout=30).strip()
        except AdbError:
            return ""
        return out if _BOOT_ID.match(out) else ""

    def wait_boot(self, timeout=300, not_boot_id=None):
        """Wait until the device is up with sys.boot_completed=1 and, given not_boot_id, on a boot other than
        that one. adb errors and timeouts while it is down are waited out, not raised, until `timeout`."""
        end = time.time() + timeout
        while time.time() < end:
            try:
                self.run(["wait-for-device"], timeout=max(1, int(end - time.time())))
                if not_boot_id and self.boot_id() in ("", not_boot_id):
                    pass  # still the old boot (adb reboot returns before the device goes down), or not up yet
                elif self.getprop("sys.boot_completed") == "1":
                    return True
            except AdbError:
                pass
            time.sleep(2)
        raise AdbError("boot did not complete in %ss" % timeout)

    def reboot(self, timeout=300):
        """Reboot and wait for the NEW boot to complete. Without the boot id check, the old boot can still answer
        sys.boot_completed=1 for a few seconds after `adb reboot` returns, and a measurement would start on a
        device that is about to go down."""
        before = self.boot_id()
        self.run(["reboot"], timeout=60)
        time.sleep(5)
        return self.wait_boot(timeout, not_boot_id=before or None)

    def pull(self, remote, local):
        return self.run(["pull", remote, local], timeout=300)

    def devices(self):
        try:
            out = subprocess.run([self.adb, "devices"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 timeout=60).stdout
        except subprocess.TimeoutExpired:
            raise AdbError("timed out after 60s: %s devices (is the adb server stuck? adb kill-server)" % self.adb)
        return [l.split()[0] for l in out.decode().splitlines()[1:] if re.search(r"\tdevice$", l)]


class FakeAdb:
    """Replays canned outputs: rules are (regex on the shell command, output or callable(cmd) -> output).
    Every command is recorded in .calls, so tests can check what the harness sent."""

    def __init__(self, rules=None, props=None):
        self.rules = list(rules or [])
        self.props = dict(props or {})
        self.calls = []
        self.serial = "fake"

    def add(self, pattern, output):
        self.rules.insert(0, (pattern, output))

    def shell(self, command, timeout=120):
        self.calls.append(command)
        for pat, out in self.rules:
            if re.search(pat, command):
                return out(command) if callable(out) else out
        return ""

    def shell_rc(self, command, timeout=120):
        out = self.shell(command, timeout)
        return (1 if out.startswith("FAIL") else 0), out

    def run(self, args, timeout=120, check=False):
        self.calls.append("adb " + " ".join(args))
        return ""

    def popen_shell(self, command, stdout):
        self.calls.append("(bg) " + command)
        out = self.shell(command)
        if hasattr(stdout, "write"):
            stdout.write(out.encode() if "b" in getattr(stdout, "mode", "wb") else out)
            stdout.flush()
        return _DoneProc()

    def getprop(self, name):
        self.calls.append("getprop " + name)
        return self.props.get(name, "")

    def wait_boot(self, timeout=300):
        return True

    def reboot(self, timeout=300):
        self.calls.append("reboot")
        return True

    def pull(self, remote, local):
        self.calls.append("pull %s %s" % (remote, local))
        return ""


class _DoneProc:
    returncode = 0

    def poll(self):
        return 0

    def wait(self, timeout=None):
        return 0

    def terminate(self):
        pass

    def kill(self):
        pass
