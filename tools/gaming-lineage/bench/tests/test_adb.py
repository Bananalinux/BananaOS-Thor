"""The real Adb class (not FakeAdb) against a scripted adb: rebooting, waiting for boot, errors and timeouts."""
import os
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from benchlib import adb as adbmod  # noqa: E402
from benchlib.adb import Adb, AdbError  # noqa: E402
from tests.vclock import VirtualClock  # noqa: E402

OLD = "0b9a6c3e-1111-4c2d-9a35-0123456789ab"
NEW = "7f00d2aa-2222-4c2d-9a35-0123456789ab"


class Device:
    """A scripted device behind subprocess.run: `states` is the list it walks through, one step per adb call
    after `adb reboot`; each state is (boot_id or None for offline, boot_completed)."""

    def __init__(self, states, before=(OLD, "1")):
        self.state = before
        self.states = list(states)
        self.calls = []
        self.rebooted = False

    def __call__(self, cmd, stdout=None, stderr=None, timeout=None):
        args = cmd[1:]
        if args[:2] == ["-s", "S"]:
            args = args[2:]
        self.calls.append(" ".join(args))
        if self.rebooted and self.states:
            self.state = self.states.pop(0)
        boot_id, done = self.state
        if args == ["reboot"]:
            self.rebooted = True
            return self._out("")
        if args == ["wait-for-device"]:
            if boot_id is None:
                raise subprocess.TimeoutExpired(cmd, timeout)
            return self._out("")
        if boot_id is None:
            return self._out("error: no devices/emulators found\n", 1)
        if args == ["shell", "cat /proc/sys/kernel/random/boot_id"]:
            return self._out(boot_id + "\n")
        if args == ["shell", "getprop sys.boot_completed"]:
            return self._out(done + "\n")
        return self._out("", 1)

    @staticmethod
    def _out(text, rc=0):
        return subprocess.CompletedProcess([], rc, stdout=text.encode())


class Reboot(unittest.TestCase):
    def setUp(self):
        self._run, self._time = adbmod.subprocess.run, adbmod.time
        adbmod.time = VirtualClock()

    def tearDown(self):
        adbmod.subprocess.run, adbmod.time = self._run, self._time

    def adb(self, dev):
        adbmod.subprocess.run = dev
        return Adb(serial="S", adb="adb")

    def test_waits_for_the_new_boot_not_the_old_one(self):
        # the old boot still answers boot_completed=1 after adb reboot returns, then the device goes away,
        # comes back booting, then completes
        dev = Device([(OLD, "1"), (OLD, "1"), (OLD, "1"), (None, ""), (None, ""), (NEW, "0"), (NEW, "0"),
                      (NEW, "1")])
        self.assertTrue(self.adb(dev).reboot(timeout=300))
        self.assertEqual(dev.state, (NEW, "1"))
        self.assertFalse(dev.states)

    def test_unreadable_boot_id_falls_back_to_boot_completed(self):
        dev = Device([("", "1")], before=("not-a-boot-id", "1"))
        self.assertTrue(self.adb(dev).reboot(timeout=60))

    def test_never_comes_back_is_an_error_not_a_hang(self):
        dev = Device([(None, "")] * 10000)
        with self.assertRaises(AdbError):
            self.adb(dev).reboot(timeout=120)

    def test_boot_id_rejects_error_text(self):
        a = self.adb(Device([], before=(None, "")))
        self.assertEqual(a.boot_id(), "")

    def test_lost_device_raises_but_a_failing_command_does_not(self):
        def run_with(rc, text):
            def run(cmd, stdout=None, stderr=None, timeout=None):
                return subprocess.CompletedProcess(cmd, rc, stdout=text.encode())
            adbmod.subprocess.run = run
            return Adb(serial="S", adb="adb")
        for text in ("error: no devices/emulators found\n", "adb: device 'S' not found\n", "error: device offline\n",
                     "error: closed\n", "adb: device unauthorized.\nThis adb server's $ADB_VENDOR_KEYS is not set\n"):
            with self.subTest(text=text), self.assertRaises(AdbError):
                run_with(1, text).shell("dumpsys meminfo")
        # the device command's own failure (grep found nothing, am's "Error: ...") is output, not an adb error
        self.assertEqual(run_with(1, "").shell("dumpsys meminfo | grep nothing"), "")
        self.assertIn("Error: Activity", run_with(1, "Error: Activity not started\n").shell("am start x/.Y"))
        with self.assertRaises(AdbError):
            run_with(1, "error: device offline\n").shell_rc("getprop ro.x")
        self.assertEqual(run_with(1, "").shell_rc("pm path x"), (1, ""))
        # status 0 never raises, whatever the text
        self.assertIn("error: closed", run_with(0, "error: closed\n").shell("cat /sdcard/log.txt"))

    def test_shell_rc_timeout_is_an_error_not_a_status(self):
        def run(cmd, stdout=None, stderr=None, timeout=None):
            raise subprocess.TimeoutExpired(cmd, timeout)
        adbmod.subprocess.run = run
        with self.assertRaises(AdbError):
            Adb(adb="adb").shell_rc("pm path com.example", timeout=5)

    def test_devices_lists_only_ready_ones(self):
        def run(cmd, stdout=None, stderr=None, timeout=None):
            return subprocess.CompletedProcess(cmd, 0, stdout=b"List of devices attached\r\nAAA\tdevice\r\n"
                                                              b"BBB\tunauthorized\r\nCCC\toffline\r\n\r\n")
        adbmod.subprocess.run = run
        self.assertEqual(Adb(adb="adb").devices(), ["AAA"])

    def test_devices_times_out(self):
        def run(cmd, stdout=None, stderr=None, timeout=None):
            raise subprocess.TimeoutExpired(cmd, timeout)
        adbmod.subprocess.run = run
        with self.assertRaises(AdbError):
            Adb(adb="adb").devices()


if __name__ == "__main__":
    unittest.main()
