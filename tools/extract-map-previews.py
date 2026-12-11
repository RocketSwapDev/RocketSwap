"""Export each arena's menu preview (<map>_MapImage_SF.upk) as a small JPEG.

Read-only: packages are decrypted into a temporary folder, the game is never
changed. Output goes to assets/map-previews/<map lowercase>.jpg.

    python tools/extract-map-previews.py "<RL>/TAGame/CookedPCConsole"
"""
import argparse, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent / 'CarColorsRuntime'))
import importlib.util
import rl_upk_editor as editor

_spec = importlib.util.spec_from_file_location('thumbs', Path(__file__).resolve().parent / 'extract-game-thumbnails.py')
thumbs = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(thumbs)

WIDTH = 320  # preview cards are ~160px wide at 100%, so 2x for HiDPI


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('cooked', type=Path)
    parser.add_argument('--keys', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    out = root / 'assets/map-previews'
    out.mkdir(parents=True, exist_ok=True)
    ok = fail = 0
    for path in sorted(args.cooked.glob('*_MapImage_SF.upk')):
        name = path.name[:-len('_MapImage_SF.upk')].lower()
        try:
            with tempfile.TemporaryDirectory() as folder:
                _, package, *_ = editor.resolve_input_package(path, Path(folder), args.keys or root / 'assets/tools/swapper')
                best = None
                for item in package.exports:
                    if package.export_class_name(item) != 'Texture2D':
                        continue
                    try:
                        image = thumbs.texture_image(package, item)
                    except Exception:
                        continue
                    if best is None or image.width * image.height > best.width * best.height:
                        best = image
                if best is None:
                    raise ValueError('no decodable Texture2D')
                h = round(best.height * WIDTH / best.width)
                best.convert('RGB').resize((WIDTH, h), thumbs.Image.LANCZOS).save(out / f'{name}.jpg', quality=82, optimize=True)
                ok += 1
        except Exception as exc:
            print(f'{path.name}: {exc}')
            fail += 1
    print(f'exported {ok}, failed {fail}')


if __name__ == '__main__':
    main()
