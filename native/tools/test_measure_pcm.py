import math
import tempfile
import unittest
import wave
from pathlib import Path
from measure_pcm import read_pcm, null_test, tone_test


def fixture(rate, channels, width, harmonic=0):
    scale = 1 << (width*8-1)
    raw = bytearray()
    for i in range(rate//10):
        x = .5*math.sin(2*math.pi*1000*i/rate) + harmonic*math.sin(2*math.pi*2000*i/rate)
        for ch in range(channels):
            raw.extend(round(x*scale*(1 if ch == 0 else -.5)).to_bytes(width, 'little', signed=True))
    return (rate, channels, width), bytes(raw)


class PcmAuditTests(unittest.TestCase):
    def test_identity_and_known_harmonic(self):
        for rate in (44100, 48000, 88200, 96000, 176400, 192000):
            for width in (2, 3, 4):
                a = fixture(rate, 2, width)
                b = fixture(rate, 2, width, .0005)
                self.assertTrue(null_test(a, a)['byte_identical'])
                self.assertFalse(null_test(a, b)['byte_identical'])
                for ch in tone_test(b, 1000)['channels']:
                    self.assertAlmostEqual(ch['thd_plus_n_db'], -60, delta=.1)

    def test_mismatch_and_noncoherent(self):
        a = fixture(48000, 1, 3)
        with self.assertRaises(ValueError):
            null_test(a, fixture(44100, 1, 3))
        with self.assertRaises(ValueError):
            tone_test(a, 1001)

    def test_wave_io(self):
        fmt, raw = fixture(48000, 1, 3)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'test.wav'
            with wave.open(str(path), 'wb') as f:
                f.setparams((1, 3, 48000, len(raw)//3, 'NONE', 'not compressed'))
                f.writeframes(raw)
            self.assertEqual(read_pcm(path), (fmt, raw))
            path.write_bytes(path.read_bytes()[:-1])
            with self.assertRaises(ValueError):
                read_pcm(path)


if __name__ == '__main__':
    unittest.main()
