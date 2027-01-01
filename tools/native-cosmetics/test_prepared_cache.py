from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import prepared_cache
from prepared_cache import PreparedCache


class CacheTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name); self.built = self.root/'built'; self.built.mkdir()
        self.output = self.root/'out'; self.output.mkdir()
        self.identity = patch('prepared_cache.implementation', return_value='verified-builder')
        self.identity.start(); self.addCleanup(self.identity.stop)
        self.cache = PreparedCache(self.root/'cache', {'game':'version-a', 'pixels':'image-a'})
        for name in ('a.upk', 'b.upk'): (self.built/name).write_bytes(name.encode()*31)

    def test_cache_roundtrip(self):
        self.assertFalse(self.cache.load(self.output, ['a.upk', 'b.upk']))
        self.cache.save(self.built, ['a.upk', 'b.upk'])
        self.assertTrue(self.cache.load(self.output, ['a.upk', 'b.upk']))
        self.assertEqual((self.output/'a.upk').read_bytes(), (self.built/'a.upk').read_bytes())

    def test_corruption_never_reaches_staging(self):
        self.cache.save(self.built, ['a.upk', 'b.upk'])
        (self.cache.path/'b.upk').write_bytes(b'truncated')
        self.assertFalse(self.cache.load(self.output, ['a.upk', 'b.upk']))
        self.assertEqual(list(self.output.iterdir()), [])

    def test_game_picture_and_builder_changes_invalidate(self):
        self.cache.save(self.built, ['a.upk', 'b.upk'])
        for inputs in ({'game':'version-b','pixels':'image-a'}, {'game':'version-a','pixels':'image-b'}):
            self.assertFalse(PreparedCache(self.root/'cache', inputs).load(self.output, ['a.upk','b.upk']))
        with patch('prepared_cache.implementation', return_value='new-builder'):
            self.assertFalse(PreparedCache(self.root/'cache', {'game':'version-a','pixels':'image-a'}).load(self.output, ['a.upk','b.upk']))

    def test_incomplete_publication_and_wrong_file_list_rebuild(self):
        self.cache.save(self.built, ['a.upk','b.upk'])
        self.assertFalse(self.cache.load(self.output, ['a.upk']))
        (self.cache.path/'manifest.json').unlink()
        self.assertFalse(self.cache.load(self.output, ['a.upk','b.upk']))


class IdentityTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.tools = Path(self.temp.name); (self.tools/'native-cosmetics').mkdir(); (self.tools/'CarColorsRuntime').mkdir()
        self.builder = self.tools/'native-cosmetics/native_avatar.py'; self.builder.write_bytes(b'a = 1\nb = 2\n')
        (self.tools/'CarColorsRuntime/rl_upk_editor.py').write_bytes(b'x = 1\n')
        self.before = prepared_cache.source_identity(self.tools)

    def test_builder_change_gives_a_new_identity(self):
        self.builder.write_bytes(b'a = 1\nb = 3\n')
        self.assertNotEqual(self.before, prepared_cache.source_identity(self.tools))

    def test_other_changes_keep_what_was_prepared(self):
        self.builder.write_bytes(b'a = 1\r\nb = 2\r\n')
        for name in ('engine_style.py', 'test_native_avatar.py', 'benchmark_wheel_camber.py'):
            (self.tools/'native-cosmetics'/name).write_bytes(b'new = 1\n')
        self.assertEqual(self.before, prepared_cache.source_identity(self.tools))

    def frozen(self, text=None):
        helper = self.tools/'helper.exe'; helper.write_bytes(b'program')
        if text is not None: (self.tools/prepared_cache.IDENTITY_FILE).write_text(text, 'ascii')
        with patch('prepared_cache._IMPL_HASH', None), patch('prepared_cache.__file__', str(self.tools/'prepared_cache.py')), \
                patch.object(prepared_cache.sys, 'frozen', True, create=True), patch.object(prepared_cache.sys, 'executable', str(helper)):
            return prepared_cache.implementation()

    def test_packaged_helper_uses_its_source_identity(self):
        self.assertEqual(self.frozen('ab'*32), 'ab'*32)

    def test_packaged_helper_without_one_uses_the_program_itself(self):
        program = prepared_cache.hashlib.sha256(b'program').hexdigest()
        self.assertEqual(self.frozen(), program); self.assertEqual(self.frozen('damaged'), program)


if __name__ == '__main__': unittest.main()
