"""Native pixel loops with identical color math and a portable fallback."""
from pathlib import Path
import ctypes,functools
import rocketswap_custom_texture_injector as tex

@functools.lru_cache(maxsize=1)
def library():
    try:
        lib=ctypes.CDLL(str(Path(__file__).resolve().with_name("RocketSwap.FastTint.dll")))
        lib.TintBgra.argtypes=[ctypes.c_void_p,ctypes.c_size_t,ctypes.c_int,ctypes.c_int,ctypes.c_int]
        return lib
    except OSError:return None

def tint(raw,fmt,color):
    lib=library()
    # Blocks may need their selectors remapped, which the DLL does not do.
    if lib is None or fmt!="PF_A8R8G8B8":return tex.tint_texture_mip(raw,fmt,color)
    if len(raw)%4:raise ValueError("Invalid sky texture format or size.")
    output=bytearray(raw);buffer=(ctypes.c_uint8*len(output)).from_buffer(output)
    lib.TintBgra(buffer,len(output),*tex.parse_hex_color_bytes(color)[:3])
    return bytes(output)
