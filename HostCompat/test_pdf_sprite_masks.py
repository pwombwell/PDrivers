"""Exercise PDriverPDF sprite masks through the host capture replay."""

import argparse
from dataclasses import dataclass
from pathlib import Path
import re
import shutil
import struct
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
    soft_mask: Optional[bytes] = None
    mask_size: tuple = (4, 1)
    binary_mask: Optional[bytes] = None
    stencil: bool = False
    image_data: Optional[bytes] = None
    rgb_samples: Optional[tuple] = None


def red_over_blue(opacities):
    return tuple((alpha, 0, 255 - alpha) for alpha in opacities)


def black_over_blue(opacities):
    return tuple((0, 0, 255 - alpha) for alpha in opacities)


def cases():
    alpha_ramp = bytes((0, 64, 128, 255))
    red = b"".join(bytes((255, 0, 0, alpha)) for alpha in alpha_ramp)
    binary_mask = bytes((0b1010, 0, 0, 0))  # RISC OS stores the first pixel in bit 0.
    embedded = sprite(MODE_32BPP | EMBEDDED_ALPHA, red)
    binary = sprite(MODE_32BPP, red, binary_mask)
    wide = sprite(MODE_32BPP | WIDE_MASK, red, alpha_ramp)
    combined_binary = sprite(MODE_32BPP | EMBEDDED_ALPHA, red, binary_mask)
    combined_wide = sprite(MODE_32BPP | EMBEDDED_ALPHA | WIDE_MASK, red,
                           bytes((128, 192, 64, 200)))

    yield Case("embedded-alpha", plot(embedded), soft_mask=alpha_ramp,
               rgb_samples=red_over_blue(alpha_ramp))
    yield Case("opaque-plot", plot(combined_wide, use_mask=False),
               rgb_samples=red_over_blue((255, 255, 255, 255)))
    yield Case("separate-binary-mask", plot(binary), binary_mask=b"\x50",
               rgb_samples=red_over_blue((0, 255, 0, 255)))
    yield Case("separate-wide-mask", plot(wide), soft_mask=alpha_ramp,
               rgb_samples=red_over_blue(alpha_ramp))

    # The binary mask suppresses an otherwise visible sample. The wide mask
    # scales alpha, including two partially opaque samples at the same pixel.
    combined_binary_alpha = bytes((0, 64, 0, 255))
    combined_wide_alpha = bytes((0, 48, 32, 200))
    yield Case("embedded-alpha-and-binary-mask", plot(combined_binary),
               soft_mask=combined_binary_alpha, rgb_samples=red_over_blue(combined_binary_alpha))
    yield Case("embedded-alpha-and-wide-mask", plot(combined_wide),
               soft_mask=combined_wide_alpha, rgb_samples=red_over_blue(combined_wide_alpha))

    yield Case("binary-stencil", stencil(binary), binary_mask=b"\x50", stencil=True,
               rgb_samples=black_over_blue((0, 255, 0, 255)))
    yield Case("wide-stencil", stencil(wide), soft_mask=alpha_ramp,
               rgb_samples=black_over_blue(alpha_ramp))

    # Crop columns [1, 4) of a two-row sprite. Each five-byte mask row has
    # three padding bytes. PDF replay emits the selected rows bottom first.
    image = b"".join(bytes((255, 0, 0, alpha))
                     for alpha in (255, 90, 128, 33, 50, 255, 100, 0, 230, 70))
    mask = bytes((255, 128, 128, 200, 0, 0, 0, 0, 255, 128, 255, 100, 0, 0, 0, 0))
    cropped = sprite(MODE_32BPP | EMBEDDED_ALPHA | WIDE_MASK, image, mask, width=5, height=2)
    transform = f"1 1 0 4 2 65536 0 0 65536 0 0 {cropped}\n"
    yield Case("transformed-crop", f"sprite_plotspritetransformed_matrix 56 2 8 {transform}",
               soft_mask=bytes((50, 0, 90, 45, 64, 26)), mask_size=(3, 2))
    yield Case("transformed-opaque-plot", f"sprite_plotspritetransformed_matrix 56 2 0 {transform}")

    # Numbered modes use the same left padding and pixel depth for image and mask.
    old = sprite(1, struct.pack("<I", 0xe4 << 2), struct.pack("<I", 0xfc << 2),
                 bpp=2, left_bit=2)
    yield Case("old-style-mask-with-left-padding", plot(old),
               binary_mask=b"\x70", image_data=b"\x1b")


def check_pdf(pdf, case):
    # Read the replay writer's image streams by their declared lengths. The
    # content stream identifies the painted images, independent of object order.
    images = {}
    for match in re.finditer(rb"(?m)^(\d+) 0 obj\n(<< /Type /XObject /Subtype /Image[^\n]*>>)\nstream\n", pdf):
        attributes = match[2]
        length = int(re.search(rb"/Length (\d+)\b", attributes)[1])
        start, end = match.end(), match.end() + length
        assert pdf.startswith(b"\nendstream\n", end), f"{case.name}: image stream length"
        images[match[1]] = attributes, pdf[start:end]

    painted = re.findall(rb"(?m)^/Im(\d+) Do$", pdf)
    assert len(painted) == 2, f"{case.name}: expected a background and a sprite"
    attributes, image_data = images[painted[-1]]
    soft_mask = re.search(rb" /SMask (\d+) 0 R", attributes)
    binary_mask = re.search(rb" /Mask (\d+) 0 R", attributes)
    assert bool(soft_mask) == (case.soft_mask is not None), f"{case.name}: unexpected /SMask"
    assert bool(binary_mask) == (case.binary_mask is not None and not case.stencil), (
        f"{case.name}: unexpected /Mask"
    )

    if soft_mask:
        mask_attributes, samples = images[soft_mask[1]]
        width, height = case.mask_size
        assert f"/Width {width} /Height {height} ".encode() in mask_attributes, case.name
        assert b"/ColorSpace /DeviceGray /BitsPerComponent 8" in mask_attributes, case.name
        assert samples == case.soft_mask, f"{case.name}: alpha {list(samples)} != {list(case.soft_mask)}"

    if case.binary_mask is not None:
        mask_attributes, samples = (attributes, image_data) if case.stencil else images[binary_mask[1]]
        assert b"/ImageMask true /Decode [1 0]" in mask_attributes, f"{case.name}: stencil polarity"
        assert samples == case.binary_mask, f"{case.name}: packed mask {samples.hex()}"

    if case.image_data is not None:
        assert image_data == case.image_data, f"{case.name}: packed image {image_data.hex()}"


def check_render(renderer, pdf_path, case):
    ppm_path = pdf_path.with_suffix(".ppm")
    if renderer == "pdftoppm":
        command = [renderer, "-r", "72", "-singlefile", str(pdf_path), str(pdf_path.with_suffix(""))]
    else:
        command = [renderer, "draw", "-q", "-F", "ppm", "-r", "72", "-o", str(ppm_path), str(pdf_path)]
    subprocess.run(command, check=True)

    if case.rgb_samples is None:
        return

    magic, size, maximum, pixels = ppm_path.read_bytes().split(b"\n", 3)
    assert magic == b"P6" and maximum == b"255", f"{case.name}: expected 8-bit RGB PPM"
    width, height = map(int, size.split())
    # At 72 dpi, the sprites start 8 points above/right of the page rectangle
    # origin. Each of their source pixels is 16 points wide and high.
    y = height - 116
    for x, expected in zip((116, 132, 148, 164), case.rgb_samples):
        offset = 3 * (y * width + x)
        actual = tuple(pixels[offset:offset + 3])
        assert len(actual) == 3 and all(abs(a - b) <= 2 for a, b in zip(actual, expected)), (
            f"{case.name} ({renderer}) at x={x}: RGB {actual} != {expected}"
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("replay", type=Path, help="path to the replay-pdf binary")
    parser.add_argument("--require-renderer", action="store_true",
                        help="fail if neither pdftoppm nor mutool is on PATH")
    args = parser.parse_args()
    renderers = [tool for tool in ("pdftoppm", "mutool") if shutil.which(tool)]
    if not renderers:
        if args.require_renderer:
            parser.error("pixel tests need pdftoppm or mutool on PATH")
        print("Skipping pixel checks (pdftoppm and mutool are unavailable)")

    replay = str(args.replay.resolve())
    background = plot(sprite(MODE_32BPP, bytes((0, 0, 255, 0)) * 4), use_mask=False)
    failures = 0
    with tempfile.TemporaryDirectory(prefix="pdriverpdf-sprite-tests-") as temporary_directory:
        directory = Path(temporary_directory)
        for case in cases():
            trace_path = directory / f"{case.name}.cap"
            pdf_path = directory / f"{case.name}.pdf"
            trace_path.write_text(PAGE_START + background + case.operation + PAGE_END, encoding="ascii")
            pdf = subprocess.run([replay, str(trace_path)], check=True, stdout=subprocess.PIPE).stdout
            try:
                check_pdf(pdf, case)
                if renderers:
                    pdf_path.write_bytes(pdf)
                    for renderer in renderers:
                        check_render(renderer, pdf_path, case)
            except AssertionError as error:
                failures += 1
                print(f"FAIL: {error}")
            else:
                print(f"{case.name}: passed")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
