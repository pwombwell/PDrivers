# Device Replay (Host)

Build the host replay binary:

```sh
make -f Makefile.macos replay-capture
```

Run it on a capture trace file:

```sh
./build/macos/host/device-replay-capture /path/to/capture.trace
```

Trace format is line-oriented:

- `operation`
- `operation arg0 arg1 ...`
- blank lines and `#` comments are ignored.

The replayer auto-initialises a backend on first non-`configure_init` operation.

## PostScript Level 3 Sprite Tests

```sh
make -f Makefile.macos ps-sprite-tests
```

The tests check for one image per sprite plot and decode the RunLength/ASCII85
payload to verify the stencil bits, including the threshold after combining
embedded alpha with a separate mask. If `gs` is available on PATH, they also
render the generated PostScript and check the painted pixels. To use a specific
Ghostscript executable, pass
`PS_SPRITE_TEST_FLAGS='--ghostscript "/path/to/gs"'`.
