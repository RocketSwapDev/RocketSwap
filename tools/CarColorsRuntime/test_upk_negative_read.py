"""Regression tests for negative UPK read lengths (issue #186)."""
import importlib.util
import io
import sys
from pathlib import Path
import tempfile
import unittest
from types import SimpleNamespace


REPO = Path(__file__).resolve().parents[2]
EDITORS = [
    REPO / "tools" / "CarColorsRuntime" / "rl_upk_editor.py",
    REPO / "tools" / "custom-texture-runtime" / "Backend" / "rl_upk_editor.py",
]


def _load_module(path: Path, name: str):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    assert spec and spec.loader
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


class NegativeReadLengthTests(unittest.TestCase):
    def test_negative_read_lengths_raise_clear_rs_p05(self):
        for idx, editor_path in enumerate(EDITORS):
            with self.subTest(editor=str(editor_path)):
                mod = _load_module(editor_path, f"rl_upk_editor_{idx}")
                reader = mod.BinaryReader(io.BytesIO(b"\x00" * 16))
                with self.assertRaises(ValueError) as ctx:
                    reader.read_exact(-4)
                self.assertIn("[RS-P05]", str(ctx.exception))
                self.assertNotIn("read length must be non-negative", str(ctx.exception))

                bad_summary = SimpleNamespace(
                    total_header_size=64,
                    name_offset=128,
                    depends_offset=0,
                )
                bad_meta = SimpleNamespace(
                    garbage_size=0,
                    compressed_chunks_offset=0,
                )
                dummy_provider = SimpleNamespace(decryption_keys=[])
                with self.assertRaises(ValueError) as ctx2:
                    mod.decrypt_data(io.BytesIO(b"\x00" * 256), bad_summary, bad_meta, dummy_provider)
                self.assertIn("[RS-P05]", str(ctx2.exception))
                self.assertNotIn("read length must be non-negative", str(ctx2.exception))

                neg_offset_summary = SimpleNamespace(
                    total_header_size=64,
                    name_offset=-16,
                    depends_offset=0,
                )
                with self.assertRaises(ValueError) as ctx3:
                    mod.decrypt_data(io.BytesIO(b"\x00" * 256), neg_offset_summary, bad_meta, dummy_provider)
                self.assertIn("[RS-P05]", str(ctx3.exception))

    def test_injector_read_file_range_rejects_negative_size(self):
        inj_path = REPO / "tools" / "custom-texture-runtime" / "Backend" / "rocketswap_custom_texture_injector.py"
        mod = _load_module(inj_path, "rs_tex_injector_test")
        with tempfile.TemporaryDirectory() as tmp:
            sample = Path(tmp) / "sample.upk"
            sample.write_bytes(b"\x00" * 32)
            with self.assertRaises(ValueError) as ctx:
                mod.read_file_range(sample, 0, -8)
            self.assertIn("[RS-P05]", str(ctx.exception))
            self.assertNotIn("read length must be non-negative", str(ctx.exception))


if __name__ == "__main__":
    unittest.main()
