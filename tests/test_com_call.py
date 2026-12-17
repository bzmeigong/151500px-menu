import threading
import time
import unittest
from concurrent.futures import InvalidStateError

from backend.com_call import ComCall, in_apartment


class ApartmentTests(unittest.TestCase):
    def test_stuck_read_does_not_queue_more_reads_or_block_write_apartment(self):
        caller = threading.get_ident()
        entered, release = threading.Event(), threading.Event()

        def read(owner):
            self.assertEqual(owner, threading.get_ident())
            self.assertNotEqual(owner, caller)
            self.assertTrue(in_apartment())
            entered.set()
            return release.wait(3)

        read_call = ComCall('view', threading.get_ident)
        future = read_call.submit(read)
        try:
            self.assertTrue(entered.wait(1))
            with self.assertRaises(TimeoutError):
                future.result(.01)
            with self.assertRaises(RuntimeError):
                ComCall('view', lambda: self.fail('duplicate attach'))
            write_call = ComCall('native', threading.get_ident)
            self.assertTrue(write_call.submit(lambda owner: owner == threading.get_ident()).result(1))
            with self.assertRaises(InvalidStateError):
                write_call.submit(lambda app: self.fail('duplicate write'))
        finally:
            release.set()
        self.assertTrue(future.result(1))
        self.assertFalse(in_apartment())

    def test_late_attach_never_invokes_a_script_and_releases_slot(self):
        release = threading.Event()
        with self.assertRaises(TimeoutError):
            ComCall('view', lambda: release.wait(2), timeout=.02)
        release.set()
        deadline = time.monotonic()+1
        while True:
            try:
                current = ComCall('view', lambda: 3)
                break
            except RuntimeError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(.005)
        self.assertEqual(current.submit(lambda x: x).result(1), 3)
