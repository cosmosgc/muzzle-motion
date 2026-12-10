import importlib.util
import json
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    "ble_inspect", Path(__file__).resolve().parents[1] / "tools" / "ble_inspect.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)


class BlePayloadTests(unittest.TestCase):
    def test_catalog(self):
        value = {"version": 1, "moods": ["happy"], "overlays": ["none"],
                 "mouthStyles": ["Visor"]}
        self.assertEqual(tool.decode("catalog", json.dumps(value).encode()), value)
        value["overlays"] = ["none", ""]
        with self.assertRaises(ValueError):
            tool.decode("catalog", json.dumps(value).encode())

    def test_pointer_bytes_truncation_and_non_objects(self):
        for raw in (b"*", b'{"version":1', b'[]', b'"*"', b"\xff"):
            with self.assertRaises((ValueError, UnicodeError)):
                tool.decode("catalog", raw)

    def test_usage(self):
        value = dict(uptimeMs=50, freeHeap=100, minFreeHeap=90, heapSize=200,
                     largestAlloc=80, firmwareBytes=1200000, flashBytes=4194304,
                     fps=24, renderMs=23.3, loopActivePct=97.1, resetReason="power-on")
        self.assertEqual(tool.decode("usage", json.dumps(value).encode()), value)
        for key, bad in (("freeHeap", 201), ("fps", float("nan")),
                         ("uptimeMs", True), ("loopActivePct", 101)):
            with self.assertRaises(ValueError):
                tool.decode("usage", json.dumps(dict(value, **{key: bad})).encode())

    def test_status(self):
        self.assertTrue(tool.decode("status", b'{"ok":true}')["ok"])
        with self.assertRaises(ValueError):
            tool.decode("status", b'{"ok":"true"}')


if __name__ == "__main__":
    unittest.main()
