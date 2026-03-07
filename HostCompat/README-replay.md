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
