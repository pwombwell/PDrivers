# PDriverPDF Replay Notes

These notes are for debugging captured PDriverPDF jobs on macOS without
rediscovering the replay setup each time.

## Capture And Output Paths

The current RPCEmu test capture is usually:

```sh
/Users/piers/RPCEmu/5.28/hostfs/capture-today.cap
```

The PDF produced inside RPCEmu is usually:

```sh
/Users/piers/RPCEmu/5.28/hostfs/Printout2.pdf
```

The test PDriverPDF module copied into hostfs is usually:

```sh
/Users/piers/RPCEmu/5.28/hostfs/PDriverPDF,ffa
```

The macOS helper build writes the linked module here:

```sh
build/macos/modules/PDriverPDF
```

RPCEmu's RISC OS font directory is:

```sh
/Users/piers/RPCEmu/5.28/hostfs/!Boot/Resources/!Fonts
```

Use that directory as `PDRIVERPDF_FONT_ROOT` when replaying font-generation
bugs on the host. Without it, the replay may fall back to Courier and will not
exercise Acorn font embedding.

Set `PDRIVERPDF_ENCODING_FILE` to force a specific font encoding file. This
overrides the replay shim's normal `PDRIVERPDF_FONT_ROOT/Encodings/<encoding>`
lookup.

## Build

```sh
make -f Makefile.macos replay-pdf
make -f Makefile.macos pdf-objs
make -f Makefile.macos pdf
```

`replay-pdf` builds the host replay binary:

```sh
build/macos/host/replay-pdf
```

`pdf-objs` verifies the RISC OS/Norcroft PDriverPDF objects compile.
`pdf` links the RISC OS module at `build/macos/modules/PDriverPDF`.

If the module file is copied over a module already loaded in RISC OS, reload
the resident module before trusting a newly generated `Printout2.pdf`. A PDF
that still contains old text bytes after a source fix is often just from the
old module still being resident.

## Sprite Mask Regression Tests

```sh
make -f Makefile.macos pdf-sprite-tests
```

The tests generate sprite captures and check the replayed PDF image objects,
including the exact soft-mask bytes when embedded alpha is combined with a
separate one-bit or eight-bit mask. They also render PDFs and check the blended
pixels with `pdftoppm` (Poppler) and `mutool` (MuPDF) when installed. The PDF
object checks run with Python 3 alone. Add
`PDF_SPRITE_TEST_FLAGS=--require-renderer` to require at least one renderer.

## Run Replay

`replay-pdf` writes the generated PDF to stdout and progress/errors to stderr,
so redirect stdout to a file:

```sh
PDRIVERPDF_FONT_ROOT=/Users/piers/RPCEmu/5.28/hostfs/!Boot/Resources/!Fonts \
  build/macos/host/replay-pdf \
  /Users/piers/RPCEmu/5.28/hostfs/capture-today.cap \
  > /private/tmp/pdriverpdf-replay.pdf \
  2> /private/tmp/pdriverpdf-replay.log
```

Check the replay log:

```sh
tail -20 /private/tmp/pdriverpdf-replay.log
```

## Useful Checks

List fonts:

```sh
/opt/homebrew/bin/pdffonts /private/tmp/pdriverpdf-replay.pdf
```

Render with MuPDF:

```sh
/opt/homebrew/bin/mutool draw \
  -o /private/tmp/pdriverpdf-replay.png \
  -r 96 \
  /private/tmp/pdriverpdf-replay.pdf
```

Extract text:

```sh
pdftotext /private/tmp/pdriverpdf-replay.pdf -
```

Inspect page contents:

```sh
/opt/homebrew/bin/mutool show /private/tmp/pdriverpdf-replay.pdf 5
```

Dump a raw content stream for byte-level checks:

```sh
/opt/homebrew/bin/mutool show -b /private/tmp/pdriverpdf-replay.pdf 5 \
  > /private/tmp/pdriverpdf-stream.bin
xxd -g1 -c32 /private/tmp/pdriverpdf-stream.bin | less
```

For compact CID text output, the PDF strings should contain two-byte CID units,
for example:

```pdf
(\000\003)
```

If the stream contains original Font Manager source character bytes, for
example a high byte such as `88 03` displayed by `mutool show` as `(.\003)`,
the page is addressing the wrong glyph IDs. MuPDF will typically warn with
large invalid glyph numbers, and `pdftotext` will extract nothing.

## Caveats

Host replay is useful for PDF text/font debugging, especially embedded Acorn
font and ToUnicode issues. It is not always authoritative for vector or sprite
fidelity, because some host shims are approximations of RISC OS behaviour.
When replay output differs from the real RISC OS PDF, compare the PDF text
streams, font dictionaries, and ToUnicode maps first.
