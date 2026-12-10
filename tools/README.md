# Read-only BLE diagnostics

Install the optional dependency in a virtual environment:

```text
python -m pip install -r tools/requirements-ble.txt
python tools/ble_inspect.py
python tools/ble_inspect.py --address B0:B2:1C:A8:58:6E --timeout 15
```

Without an address, the tool scans and requires exactly one MuzzleMotion
device. It lists service characteristics and reads status, catalog, and usage
as JSON. It validates payload types and reports per-characteristic failures
without sending settings or control writes. On Windows it requests a fresh
service list. It disconnects after reading; nothing is paired as an audio sink.

Exit status: **0** all reads valid, **1** one or more characteristic reads
failed, **2** discovery/connection/argument failure. JSON results go to stdout;
connection failures go to stderr. `--timeout` bounds discovery, connection,
and each individual read; it is not a whole-command time limit.

`renderMs` excludes display output. `loopActivePct` measures main-loop active
wall time, not total dual-core CPU load. Compare sustained on-device readings
after flashing; host rendering benchmarks cannot establish physical FPS.

Payload validation tests need only Python's standard library:

```text
python test/ble_inspect_test.py
```
