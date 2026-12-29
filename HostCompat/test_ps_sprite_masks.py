"""Exercise PostScript Level 3 sprite masks through the host capture replay."""

import argparse
import base64
from dataclasses import dataclass
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile
from typing import Optional

from sprite_replay_fixtures import (
    EMBEDDED_ALPHA, MODE_32BPP, PAGE_END, PAGE_START, WIDE_MASK, plot, sprite, stencil,
)


@dataclass(frozen=True)
class Case:
    name: str
    operation: str
    image_size: tuple
    image_command: bytes
    image_data: bytes
    painted_pixels: Optional[tuple] = None


def cases():
    alpha = bytes((127, 128, 180, 255))
    black = b"".join(bytes((0, 0, 0, a)) for a in alpha)
    binary_mask = bytes((0b1010, 0, 0, 0))
    wide_mask = bytes((255, 255, 180, 128))
    embedded = sprite(MODE_32BPP | EMBEDDED_ALPHA, black)
    binary = sprite(MODE_32BPP, black, binary_mask)
    wide = sprite(MODE_32BPP | WIDE_MASK, black, alpha)
    combined_binary = sprite(MODE_32BPP | EMBEDDED_ALPHA, black, binary_mask)
    combined_wide = sprite(MODE_32BPP | EMBEDDED_ALPHA | WIDE_MASK, black, wide_mask)
    gray = b"8 /DeviceGray [0 1]"
    masked_gray = gray + b" true S3"
    samples = bytes(4)

    yield Case("embedded-alpha", plot(embedded), (4, 1), masked_gray,
               b"\x70" + samples, (False, True, True, True))
    yield Case("separate-binary-mask", plot(binary), (4, 1), masked_gray,
               b"\x50" + samples, (False, True, False, True))
    yield Case("separate-wide-mask", plot(wide), (4, 1), masked_gray,
               b"\x70" + samples, (False, True, True, True))
    yield Case("embedded-alpha-and-binary-mask", plot(combined_binary), (4, 1), masked_gray,
               b"\x50" + samples, (False, True, False, True))

    # The 180 x 180 sample passes two independent thresholds, but its
    # combined opacity rounds to 127 and must be transparent.
    yield Case("embedded-alpha-and-wide-mask", plot(combined_wide), (4, 1), masked_gray,
               b"\x50" + samples, (False, True, False, True))
    yield Case("opaque-plot", plot(combined_wide, use_mask=False), (4, 1), gray + b" false S3",
               samples, (True, True, True, True))
    yield Case("combined-stencil", stencil(combined_wide), (4, 1), b"S3M",
               b"\x50", (False, True, False, True))

    # A clipped two-row sprite with three bytes of padding in each mask row.
    # PostScript reads the bottom row first.
    image = b"".join(bytes((0, 0, 0, a)) for a in (0, 128, 180, 255, 0, 0, 180, 255, 255, 0))
    mask = bytes((0, 255, 128, 255, 0, 0, 0, 0, 0, 180, 127, 128, 0, 0, 0, 0))
    clipped = sprite(MODE_32BPP | EMBEDDED_ALPHA | WIDE_MASK, image, mask, width=5, height=2)
    operation = f"sprite_plotspritetransformed_matrix 56 2 8 1 1 0 4 2 65536 0 0 65536 0 0 {clipped}\n"
    yield Case("transformed-crop", operation, (3, 2), masked_gray,
               b"\x20\0\0\0\xa0\0\0\0")

    # This 4-bpp sprite exceeds both legacy chunk dimensions. Each row has
    # alternating indices 1/2 and alternating opaque/transparent mask samples.
    large = sprite(2, b"\x21" * (40 * 66), b"\x0f" * (40 * 66), width=79, height=66, bpp=4)
    indexed = b"4 [/Indexed /DeviceGray 15 <00112233445566778899aabbccddeeff >] [0 15] true S3"
    yield Case("large-masked-indexed-sprite", plot(large), (79, 66), indexed,
               (b"\xaa" * 10 + b"\x12" * 39 + b"\x10") * 66)


def decode_image(stream):
    encoded = base64.a85decode(stream, adobe=True)
    samples = bytearray()
    offset = 0
    while offset < len(encoded):
        control = encoded[offset]
        offset += 1
        if control == 128:
            assert offset == len(encoded), "unexpected data after RunLength end marker"
            return bytes(samples)
        if control < 128:
            end = offset + control + 1
            assert end <= len(encoded), "incomplete RunLength literal"
            samples.extend(encoded[offset:end])
            offset = end
        else:
            assert offset < len(encoded), "incomplete RunLength repeat"
            samples.extend(bytes((encoded[offset],)) * (257 - control))
            offset += 1
    raise AssertionError("missing RunLength end marker")


def check_postscript(postscript, case):
    assert b"%%LanguageLevel: 3\n" in postscript, f"{case.name}: expected a Level 3 job"
    _, marker, page = postscript.partition(b"%%EndProlog\n")
    assert marker, f"{case.name}: missing PostScript prolog"
    assert not re.search(rb"(?m)^\d+ \d+ (?:S1|S32|SN|SF)\b", page), (
        f"{case.name}: found a legacy sprite operator"
    )

    images = re.findall(
        rb"(?ms)^(\d+) (\d+) ((?:\d+ (?:\[/Indexed |/Device).*? S3|S3M))\n(.*?~>)",
        page,
    )
    assert len(images) == 1, f"{case.name}: expected one image, found {len(images)}"
    width, height, command, stream = images[0]
    assert (int(width), int(height)) == case.image_size, f"{case.name}: unexpected image size"
    assert b" ".join(command.split()) == case.image_command, f"{case.name}: {command!r}"
    samples = decode_image(stream)
    assert samples == case.image_data, (
        f"{case.name}: image bytes differ (prefix: {samples[:32].hex()})"
    )


def check_render(ghostscript, postscript_path, case):
    ppm_path = postscript_path.with_suffix(".ppm")
    subprocess.run([ghostscript, "-q", "-dBATCH", "-dNOPAUSE", "-sDEVICE=ppmraw", "-r72",
                    f"-sOutputFile={ppm_path}", str(postscript_path)], check=True)
    if case.painted_pixels is None:
        return

    with ppm_path.open("rb") as ppm:
        assert ppm.readline() == b"P6\n", f"{case.name}: expected RGB PPM"
        size = ppm.readline()
        while size.startswith(b"#"):
            size = ppm.readline()
        width, height = map(int, size.split())
        assert ppm.readline() == b"255\n", f"{case.name}: expected 8-bit samples"
        pixels = ppm.read()
    y = height - 116
    for x, painted in zip((116, 132, 148, 164), case.painted_pixels):
        offset = 3 * (y * width + x)
        expected = bytes(3) if painted else b"\xff" * 3
        assert pixels[offset:offset + 3] == expected, f"{case.name}: wrong pixel at x={x}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay", type=Path, help="path to the replay-ps binary")
    parser.add_argument("--ghostscript", default=shutil.which("gs"), help="path to the Ghostscript executable")
    args = parser.parse_args()
    if not args.ghostscript:
        print("Skipping rendering checks (Ghostscript is unavailable)")

    repository = Path(__file__).resolve().parent.parent
    replay = str(args.replay.resolve())
    environment = dict(os.environ)
    environment["PDriver$PSprologue2"] = "PDriverPS/PSFiles/Level3/PSprolog2"
    setup = "configure_setdriver 16 0 0 0 0 0\nmanagejob_allocate 1 - success\n" + PAGE_START
    failures = 0
    with tempfile.TemporaryDirectory(prefix="pdriverps-sprite-tests-") as temporary_directory:
        directory = Path(temporary_directory)
        for case in cases():
            trace_path = directory / f"{case.name}.cap"
            trace_path.write_text(setup + case.operation + PAGE_END, encoding="ascii")
            postscript = subprocess.run([replay, str(trace_path)], cwd=repository, env=environment,
                                        check=True, stdout=subprocess.PIPE).stdout
            try:
                check_postscript(postscript, case)
                if args.ghostscript:
                    postscript_path = trace_path.with_suffix(".ps")
                    postscript_path.write_bytes(postscript)
                    check_render(args.ghostscript, postscript_path, case)
            except AssertionError as error:
                failures += 1
                print(f"FAIL: {error}")
            else:
                print(f"{case.name}: passed")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
