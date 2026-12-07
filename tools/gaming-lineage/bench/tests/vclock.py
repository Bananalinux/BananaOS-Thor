"""A virtual clock for the protocol's tests and the sample report: stands in for the time module inside
benchlib.measure, so settle times, poll loops and deadlines cost no wall time."""
import time


class VirtualClock:
    """sleep() moves the clock on instead of waiting (with a tiny real pause, so the action thread runs), and
    time() reads it: a deadline is reached after the same number of polls as on a device, at once."""

    def __init__(self):
        self.now = time.time()

    def time(self):
        return self.now

    def sleep(self, s):
        self.now += max(0.0, s)
        time.sleep(0.0002)

    def __getattr__(self, name):
        return getattr(time, name)
