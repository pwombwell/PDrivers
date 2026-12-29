"""Build synthetic sprite captures for host replay tests."""

import struct


# RISC OS 5 mode word for 32bpp, with X and Y eigen factors of 1.
MODE_32BPP = (15 << 27) | (6 << 20) | (1 << 6) | (1 << 4) | 1
EMBEDDED_ALPHA = 1 << 15
WIDE_MASK = 1 << 31

# Use a page rectangle at (100, 100) points with an identity transform.
PAGE_START = """managejob_init
pagebox_setup 1 0
pagebox_nextbox_result 1 1 42 {{0 0} {357 113}} ffffff00 {100000 100000} {0 0} {357 113} {65536 0 0 65536}
pagebox_setmaxbox
pagebox_cleartobg
"""
PAGE_END = "pagebox_nextbox_result 1 0\nmanagejob_finalise\n"


def sprite(mode, image, mask=b"", *, width=4, height=1, bpp=32, left_bit=0):
    """Encode a word-aligned RISC OS sprite as a replay payload."""
    last_bit = left_bit + width * bpp - 1
    words_per_row = (last_bit >> 5) + 1
    assert len(image) == words_per_row * 4 * height
    header_size = struct.calcsize("<I12s7I")
    image_end = header_size + len(image)
    header = struct.pack(
        "<I12s7I", image_end + len(mask), b"sprite", words_per_row - 1,
        height - 1, left_bit, last_bit & 31, header_size,
        image_end if mask else header_size, mode,
    )
    return "'" + "".join(f"\\x{byte:02x}" for byte in header + image + mask) + "'"


def plot(payload, *, use_mask=True):
    action = 8 if use_mask else 0
    return f"sprite_put 52 20 20 {action} 40 40 1 1 {payload}\n"


def stencil(payload):
    return f"colour_setrealrgb 0\nsprite_mask 50 20 20 40 40 1 1 {payload}\n"
