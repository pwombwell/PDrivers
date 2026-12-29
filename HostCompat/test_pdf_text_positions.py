"""Replay measured Font Manager advances and check the emitted CID glyph positions."""

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree


FONT_FAMILY = "TestFontWithALongNameForPDFBufferingCheck"


def make_font(work):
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
    (font_dir / 'IntMetric0').write_bytes(
        struct.pack('<40sIIBBBBH4H6h', b'Test.Regular\r', 16, 16, 0, 2, 0x2f, 0, 0,
                    8, 20, 20, 20, 0, 0, 500, 700, 600, 0))


CAPTURE = r"""managejob_init
pagebox_setup 1 0
pagebox_nextbox_result 1 1 42 {{0 0} {357 300}} ffffff00 {100000 100000} {0 0} {357 300} {65536 0 0 65536}
pagebox_setmaxbox
font_stringstart
font_passstart 1
font_absfg 0
font_scan_advance 3 512 13200 0 'A\xc3\xa9'
font_scan_advance 3 0 7200 0 '\xc3\xa9'
font_scan_advance 3 512 13680 0 '\xc3\xa9V'
font_scan_advance 3 0 7200 0 'V'
font_scan_advance 3 512 14000 0 'V\xc3\xa9'
font_scan_advance 3 512 13000 0 '\xc3\xa9A'
font_scan_advance 3 0 7200 0 'A'
font_state 3 512 0 0 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 0 90000 1 'A\xc3\xa9V'
font_state 3 576 0 0 0 65536 -65536 0 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 60000 50000 1 'A\xc3\xa9V'
font_state 3 1536 0 40000 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 30000 40000 1 'A\xc3\xa9V'
font_losefont 3
font_scan_advance 3 0 8500 1300 'A'
font_scan_advance 3 0 7000 0 '\xc3\xa9'
font_state 3 0 0 0 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 4 0 27000 1 'A\xc3\xa9V'
font_scan_advance 3 0 10000 0 'A'
font_losefont 3
font_state 3 0 0 0 65536 0 0 65536 0 0 192 192 'Test.Regular\x5cEUTF8'
font_paintchunk 3 0 15000 1 'A\xc3\xa9'
font_passend 1
font_stringend
pagebox_nextbox_result 1 0
managejob_finalise
"""

def check_positions(replay, work):
    make_font(work)
    capture = work / "test.cap"
    capture.write_text(CAPTURE.replace("Test.Regular", FONT_FAMILY + ".Regular"))
    pdf = work / "test.pdf"

    with pdf.open("wb") as output:
        result = subprocess.run(
            [replay, str(capture)], stdout=output, stderr=subprocess.PIPE, check=True,
            env=dict(os.environ, PDRIVERPDF_FONT_ROOT=str(work), PDRIVER_REPLAY_DEBUG="1"),
        )
    # The horizontal and rotated runs use the same cached measurements.
    # The reversed run measures new pairs and the reused handle scans again.
    assert result.stderr.count(b"Replay glyph scan") == 10, result.stderr.decode()

    # A 54-byte name takes the direct-write path with a 36-byte prefix buffered.
    descriptor = f"<< /Type /FontDescriptor /FontName /PDRU-{FONT_FAMILY}-Regular "
    assert descriptor.encode() in pdf.read_bytes(), "Malformed CID font descriptor"

    stream = subprocess.check_output(["mutool", "show", "-b", str(pdf), "pages/1/Contents"])
    assert stream.count(b"] TJ") == 6, stream
    trace = subprocess.check_output(
        ["mutool", "draw", "-F", "trace", str(pdf), "1"], stderr=subprocess.DEVNULL,
    )
    glyphs = [
        (node.get("unicode"), float(node.get("x")), float(node.get("y")))
        for node in ElementTree.fromstring(trace).findall(".//g")
    ]
    expected = [
        ("A", 0, 90000), ("é", 6000, 90000), ("V", 12480, 90000),
        ("A", 60000, 50000), ("é", 60000, 56000), ("V", 60000, 62480),
        ("V", 0, 40000), ("é", 6800, 40000), ("A", 12600, 40000),
        ("A", 0, 27000), ("é", 8500, 28300), ("V", 15500, 28300),
        ("A", 0, 15000), ("é", 10000, 15000),
    ]
    assert len(glyphs) == len(expected), glyphs
    for actual, wanted in zip(glyphs, expected):
        char, x, y = actual
        expected_char, expected_x, expected_y = wanted
        assert char == expected_char, (actual, wanted)
        assert abs(x - expected_x) < 0.03 and abs(y - expected_y) < 0.03, (actual, wanted)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="pdriverpdf-text-") as directory:
        check_positions(sys.argv[1], Path(directory))
    print("PDF text positions passed")
