"""Content-verified preparation cache; recovery always uses original backups.

An entry is published only after the normal builder has verified its output.
Missing, truncated or corrupt entries are a cache miss, never an installation.
"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import uuid

_IMPL_HASH: str | None = None


def digest(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


# Written into the packaged helper by its .spec file.
IDENTITY_FILE = 'implementation.txt'
# These never make a file that is cached here: UE3 Style has its own cache.
NOT_BUILDERS = ('engine_style.py',)


def source_identity(tools):
    """Hash of every module that can change a prepared file."""
    value = hashlib.sha256()
    for folder in ('native-cosmetics', 'CarColorsRuntime', 'live-preset-ui', 'menu-ticker-runtime', 'custom-texture-runtime/Backend'):
        for path in sorted((Path(tools) / folder).glob('*.py')):
            if path.name in NOT_BUILDERS or path.name.startswith(('test_', 'benchmark_')):
                continue
            # A checkout with other line endings is the same code.
            value.update((folder + '/' + path.name).encode() + b'\0')
            value.update(hashlib.sha256(path.read_bytes().replace(b'\r\n', b'\n')).digest())
    return value.hexdigest()


def implementation():
    global _IMPL_HASH
    if _IMPL_HASH is not None:
        return _IMPL_HASH
    # The packaged helper carries the hash of its own source, so a RocketSwap update
    # that doesn't change a builder keeps what was prepared before it. Include
    # external ABCs explicitly at the call site.
    root = Path(__file__).resolve().parent
    if getattr(sys, 'frozen', False):
        try:
            text = (root / IDENTITY_FILE).read_text('ascii').strip()
        except (OSError, ValueError):
            text = ''
        _IMPL_HASH = text if len(text) == 64 else digest(sys.executable)
    else:
        _IMPL_HASH = source_identity(root.parent)
    return _IMPL_HASH


class PreparedCache:
    def __init__(self, root, inputs, *, implementation_id=None):
        # An explicit identity is for versioned, output-stable patchers only.
        # Their callers must bump it whenever their output algorithm changes.
        identity = dict(schema=1, implementation=implementation() if implementation_id is None else implementation_id, inputs=inputs)
        self.key = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
        self.path = Path(root) / self.key

    def load_hashes(self, output, names):
        """Stage a verified entry into output (hardlink when same volume) and return {name: sha256} or None."""
        try:
            manifest = json.loads((self.path / 'manifest.json').read_text(encoding='utf-8'))
            files = manifest['files']
            if manifest['key'] != self.key or set(files) != set(names):
                return None
            if any(Path(name).name != name for name in names):
                return None
            for name in names:
                if digest(self.path / name) != files[name]:
                    return None
            for name in names:
                src = self.path / name
                target = Path(output) / name
                try:
                    if target.exists():
                        target.unlink()
                    os.link(src, target)
                except OSError:
                    shutil.copyfile(src, target)
                    if digest(target) != files[name]:
                        return None
            return dict(files)
        except (OSError, ValueError, KeyError, TypeError):
            return None

    def load(self, output, names):
        """Copy a fully verified entry into the existing private staging area."""
        return self.load_hashes(output, names) is not None

    def save(self, output, names):
        """Caching is optional; a disk/cache failure must not break launch."""
        try:
            self.path.mkdir(parents=True, exist_ok=True)
            files = {}
            for name in names:
                if Path(name).name != name:
                    return
                source = Path(output) / name
                expected = digest(source)
                stage = self.path / (name + '.' + uuid.uuid4().hex + '.tmp')
                try:
                    shutil.copyfile(source, stage)
                    if digest(stage) != expected:
                        return
                    stage.replace(self.path / name)
                finally:
                    stage.unlink(missing_ok=True)
                files[name] = expected
            manifest = self.path / ('manifest.' + uuid.uuid4().hex + '.tmp')
            try:
                manifest.write_text(json.dumps(dict(key=self.key, files=files)), encoding='utf-8')
                manifest.replace(self.path / 'manifest.json')
            finally:
                manifest.unlink(missing_ok=True)
        except OSError:
            pass
