import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image

import rocketswap_custom_texture_injector as runtime


class TextureCacheTests(unittest.TestCase):
    def test_replaced_image_with_same_size_and_timestamp(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "texture.png"

            def encode(color):
                Image.new("RGB", (4, 4), color).save(source, compress_level=0)
                os.utime(source, (1710000000, 1710000000))
                return runtime.encode_texture_mip(source, 4, 4, "PF_A8R8G8B8", root, None)

            self.assertEqual(encode("red"), bytes((0, 0, 255, 255)) * 16)
            size = source.stat().st_size
            blue = encode("blue")
            self.assertEqual(source.stat().st_size, size)
            self.assertEqual(blue, bytes((255, 0, 0, 255)) * 16)
            with patch.object(runtime, "encode_bgra_mip") as encoder:
                self.assertEqual(encode("blue"), blue)
                encoder.assert_not_called()
