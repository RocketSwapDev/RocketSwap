import random
import tempfile
import unittest
from pathlib import Path

from PIL import Image

import rocketswap_custom_texture_injector as runtime
from rl_upk_editor import decompress_chunk_payload


class BallMipTests(unittest.TestCase):
    def test_detailed_ball_fits_128px_cache_slot(self):
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            source = work / "ball.png"
            # Smooth gradients across many DXT1 blocks reproduce the overflow in #200.
            pixels = random.Random(0).randbytes(16 * 16 * 3)
            image = Image.frombytes("RGB", (16, 16), pixels)
            image.resize((128, 128), Image.Resampling.BILINEAR).save(source)
            slot_size = 3903
            raw_size = 8192
            original = runtime.encode_texture_mip(source, 128, 128, "PF_DXT1", work, None)
            self.assertGreater(len(runtime.build_tfc_payload(original)), slot_size)

            payload = runtime.fit_ball_mip_payload(
                source, 128, 128, "PF_DXT1", raw_size, slot_size, work, None
            )
            self.assertLessEqual(len(payload), slot_size)
            raw = decompress_chunk_payload(payload, raw_size)
            self.assertEqual(len(raw), raw_size)
            self.assertGreater(len(set(raw[i:i + 8] for i in range(0, raw_size, 8))), 1)


if __name__ == "__main__":
    unittest.main()
