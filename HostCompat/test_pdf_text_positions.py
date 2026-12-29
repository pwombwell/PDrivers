"""Check CID glyph positions from short and long IntMetrics kerning tables."""

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree


FONT_FAMILY = "TestFontWithALongNameForPDFBufferingCheck"


def make_font(work, long_kerns):
    font_dir = work / FONT_FAMILY / 'Regular'
    font_dir.mkdir(parents=True, exist_ok=True)
    # Small RISC OS version 4 outline font with constant 600-unit advances.
    glyph = bytes((8, 0, 0, 50, 70, 1, 0, 0, 2, 50, 0, 2, 50, 70, 2, 0, 70, 0))
    codes = list(map(ord, 'AVé'))
    chunks = []
    for chunk in range(8):
        chars = [code % 32 for code in codes if code // 32 == chunk]
        offsets = [128 if i in chars else 0 for i in range(32)]
        chunks.append(struct.pack('<32I', *offsets) + glyph if chars else b'')
    offsets = [52]
    for chunk in chunks:
        offsets.append(offsets[-1] + len(chunk))
    (font_dir / 'Outlines0').write_bytes(struct.pack('<4sBBH4h9I', b'FONT', 0, 4, 100, 0, 0, 50, 70, *offsets) + b''.join(chunks))
    # All glyphs share one metrics entry. Kern pairs still use outline codes.
    char_map = bytes(max(codes) + 1)
    widths = struct.pack('<h', 600)
    heights = bytes(2) if long_kerns else b''
    code = struct.Struct('<H' if long_kerns else '<B')
    offsets = struct.Struct('<hh' if long_kerns else '<h')
    kerns = bytearray()
    # The table is grouped by left glyph, without any ordering requirement.
    for left, pairs in [('V', [('é', -30, 0)]),
                        ('é', [('V', -60, 0), ('A', -120, 0)]),
                        ('A', [('é', -100, 100)])]:
        kerns += code.pack(ord(left))
        for right, dx, dy in pairs:
            kerns += code.pack(ord(right))
            kerns += offsets.pack(dx, dy) if long_kerns else offsets.pack(dx)
        kerns += code.pack(0)
    kerns += code.pack(0)

    flags = 0x69 if long_kerns else 0x2d
    header = struct.pack('<40sIIBBBBH', b'Test.Regular\r', 16, 16, 1, 2, flags, 0, len(char_map))
    end = 20 + len(kerns)
    extra = struct.pack('<4H6h', 8, 20, end, end, 0, 0, 500, 700, 600, 0)
    (font_dir / 'IntMetric0').write_bytes(header + char_map + widths + heights + extra + kerns)


CAPTURE = r"""managejob_init
pagebox_setup 1 0
pagebox_nextbox_result 1 1 42 {{0 0} {357 300}} ffffff00 {100000 100000} {0 0} {357 300} {65536 0 0 65536}
pagebox_setmaxbox
font_stringstart
font_passstart 1
font_absfg 0
font_state 3 512 0 0 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 0 90000 1 'A\xc3\xa9V'
font_state 3 576 0 0 0 65536 -65536 0 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 60000 50000 1 'A\xc3\xa9V'
font_state 3 1536 0 40000 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 30000 40000 1 'A\xc3\xa9V'
font_losefont 3
font_state 3 0 0 0 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 0 27000 1 'A\xc3\xa9V'
font_losefont 3
font_state 3 0 0 0 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 3 0 15000 1 'A\xc3\xa9'
font_passend 1
font_stringend
pagebox_nextbox_result 1 0
managejob_finalise
"""

def check_positions(replay, work, long_kerns):
    make_font(work, long_kerns)
    capture = work / "test.cap"
    capture.write_text(CAPTURE.replace("Test.Regular", FONT_FAMILY + ".Regular"))
    pdf = work / "test.pdf"

    with pdf.open("wb") as output:
        subprocess.run(
            [replay, str(capture)], stdout=output, stderr=subprocess.PIPE, check=True,
            env=dict(os.environ, PDRIVERPDF_FONT_ROOT=str(work)),
        )
    # A 54-byte name takes the direct-write path with a 36-byte prefix buffered.
    descriptor = f"<< /Type /FontDescriptor /FontName /PDRU-{FONT_FAMILY}-Regular "
    assert descriptor.encode() in pdf.read_bytes(), "Malformed CID font descriptor"

    stream = subprocess.check_output(["mutool", "show", "-b", str(pdf), "pages/1/Contents"])
    assert b"] TJ" in stream, stream
    trace = subprocess.check_output(
        ["mutool", "draw", "-F", "trace", str(pdf), "1"], stderr=subprocess.DEVNULL,
    )
    glyphs = [
        (node.get("unicode"), float(node.get("x")), float(node.get("y")))
        for node in ElementTree.fromstring(trace).findall(".//g")
    ]
    rise = 1200 if long_kerns else 0
    expected = [
        ("A", 0, 90000), ("é", 6000, 90000 + rise), ("V", 12480, 90000 + rise),
        ("A", 60000, 50000), ("é", 60000 - rise, 56000), ("V", 60000 - rise, 62480),
        ("V", 0, 40000), ("é", 6840, 40000), ("A", 12600, 40000),
        ("A", 0, 27000), ("é", 7200, 27000), ("V", 14400, 27000),
        ("A", 0, 15000), ("é", 7200, 15000),
    ]
    assert len(glyphs) == len(expected), glyphs
    for actual, wanted in zip(glyphs, expected):
        char, x, y = actual
        expected_char, expected_x, expected_y = wanted
        assert char == expected_char, (actual, wanted)
        assert abs(x - expected_x) < 0.03 and abs(y - expected_y) < 0.03, (actual, wanted)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="pdriverpdf-text-") as directory:
        for long_kerns in (False, True):
            check_positions(sys.argv[1], Path(directory) / str(long_kerns), long_kerns)
    print("PDF text positions passed")
