import unittest
from unittest.mock import patch

import virtual_clarinet as sim


class SimulatorTest(unittest.TestCase):
    def test_schedule_survives_sequence_wrap(self):
        class Clock:
            now = 0

            def monotonic(self):
                return self.now

            def sleep(self, seconds):
                self.now += seconds

        clock = Clock()
        # Skip the expensive first 65535 packets, keeping their deadlines.
        encode = sim.encode_telemetry_frame
        tail = []

        def capture(seq, *args):
            if len(tail) >= 3:
                self.fail("scheduler wrapped with the wire sequence")
            if clock.now >= 65535:
                tail.append(sim.decode_telemetry_frame(encode(seq, *args))[0])
            return b""

        with patch.object(sim, "time", clock), patch.object(sim, "encode_telemetry_frame", capture):
            sim.stream_loop(lambda frame: None, 1, 65538)
        self.assertEqual(tail, [65535, 0, 1])

    def test_embedded_delimiter(self):
        with self.assertRaises(ValueError):
            sim.cobs_decode(b"\x03A\x00")


if __name__ == "__main__":
    unittest.main()
