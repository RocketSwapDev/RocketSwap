import struct
import unittest

import rocketswap_custom_texture_injector as runtime


class DxtTintTests(unittest.TestCase):
    def test_four_color_reversal_preserves_interpolation(self):
        # Red sorts above green in RGB565 but is darker when tinted.
        block = struct.pack("<HHI", 0xf800, 0x07e0, 0xe4e4e4e4)
        result = runtime.tint_texture_mip(block, "PF_DXT1", "#ffffff")
        first, second, indices = struct.unpack("<HHI", result)
        self.assertGreater(first, second)
        self.assertEqual(indices, 0xb1b1b1b1)

    def test_three_color_reversal_keeps_transparency_and_midpoint(self):
        block = struct.pack("<HHI", 0x07e0, 0xf800, 0xe4e4e4e4)
        result = runtime.tint_texture_mip(block, "PF_DXT1", "#ffffff")
        first, second, indices = struct.unpack("<HHI", result)
        self.assertLess(first, second)
        self.assertEqual(indices, 0xe1e1e1e1)

    def test_saturated_white_stays_opaque(self):
        block = struct.pack("<HHI", 0xffff, 0xfffe, 0xffffffff)
        result = runtime.tint_texture_mip(block, "PF_DXT1", "#ffffff")
        first, second, _ = struct.unpack("<HHI", result)
        self.assertGreater(first, second)

    def test_dxt5_preserves_alpha_and_allows_either_endpoint_order(self):
        alpha = bytes(range(8))
        block = alpha + struct.pack("<HHI", 0xf800, 0x07e0, 0xe4e4e4e4)
        result = runtime.tint_texture_mip(block, "PF_DXT5", "#ffffff")
        self.assertEqual(result[:8], alpha)
        first, second, indices = struct.unpack_from("<HHI", result, 8)
        self.assertLess(first, second)
        self.assertEqual(indices, 0xe4e4e4e4)
