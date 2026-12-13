import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dds_encode as dd  # noqa: E402

np = dd.np


def gradient(width, height, alpha=255):
    y, x = np.mgrid[0:height, 0:width]
    rgba = np.stack([x * 255 // max(1, width - 1), y * 255 // max(1, height - 1), (x + y) * 255 // max(1, width + height - 2),
                     np.full_like(x, alpha)], axis=2).astype(np.uint8)
    return rgba


def psnr(a, b):
    error = ((a.astype(np.float64) - b.astype(np.float64)) ** 2).mean()
    return 99.0 if error == 0 else 10 * np.log10(255.0 * 255.0 / error)


@unittest.skipIf(np is None, "numpy is not installed")
class EncodeTests(unittest.TestCase):
    def test_header_and_sizes(self):
        data = dd.encode_dds(gradient(64, 32).tobytes(), 64, 32)
        self.assertEqual(data[:4], b"DDS ")
        self.assertEqual(struct.unpack_from("<I", data, 4)[0], 124)
        self.assertEqual(struct.unpack_from("<II", data, 12), (32, 64))
        self.assertEqual(data[84:88], b"DXT1")
        levels = struct.unpack_from("<I", data, 28)[0]
        self.assertEqual(levels, 7)
        total, w, h = dd.HEADER_SIZE, 64, 32
        for _ in range(levels):
            total += dd.level_size(w, h, b"DXT1")
            w, h = max(1, w // 2), max(1, h // 2)
        self.assertEqual(len(data), total)

    def test_alpha_makes_dxt5(self):
        self.assertEqual(dd.encode_dds(gradient(8, 8, 200).tobytes(), 8, 8)[84:88], b"DXT5")
        self.assertEqual(dd.encode_dds(gradient(8, 8, 255).tobytes(), 8, 8)[84:88], b"DXT1")
        self.assertEqual(dd.encode_dds(gradient(8, 8, 255).tobytes(), 8, 8, alpha=True)[84:88], b"DXT5")

    def test_gradient_round_trip(self):
        for alpha in (False, True):
            picture = gradient(64, 64)
            data = dd.encode_dds(picture.tobytes(), 64, 64, levels=False, alpha=alpha)
            back = dd.decode_level(data[dd.HEADER_SIZE:], 64, 64, b"DXT5" if alpha else b"DXT1")
            self.assertGreater(psnr(picture, back), 32.0)

    def test_flat_colors_and_alpha(self):
        picture = np.zeros((8, 8, 4), dtype=np.uint8)
        picture[:, :, 0], picture[:, :, 1], picture[:, :, 2], picture[:, :, 3] = 200, 100, 50, 77
        data = dd.encode_dds(picture.tobytes(), 8, 8, levels=False)
        back = dd.decode_level(data[dd.HEADER_SIZE:], 8, 8, b"DXT5")
        self.assertLess(int(abs(back.astype(int) - picture.astype(int)).max()), 8)

    def test_sides_that_are_not_a_multiple_of_four(self):
        picture = gradient(5, 3)
        data = dd.encode_dds(picture.tobytes(), 5, 3)
        self.assertEqual(struct.unpack_from("<I", data, 28)[0], 3)
        back = dd.decode_level(data[dd.HEADER_SIZE:dd.HEADER_SIZE + 2 * 8], 5, 3, b"DXT1")
        self.assertEqual(back.shape, (3, 5, 4))

    def test_one_point(self):
        data = dd.encode_dds(bytes([10, 20, 30, 255]), 1, 1)
        self.assertEqual(len(data), dd.HEADER_SIZE + 8)

    def test_wrong_input_is_refused(self):
        with self.assertRaises(dd.DdsError):
            dd.encode_dds(bytes(10), 2, 2)
        with self.assertRaises(dd.DdsError):
            dd.encode_dds(bytes(4 * 4097), 4097, 1)


if __name__ == "__main__":
    unittest.main()
