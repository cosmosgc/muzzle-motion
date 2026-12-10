"""Read-only MuzzleMotion BLE diagnostics. Never writes control characteristics."""
import argparse
import asyncio
import json
import sys

SERVICE = "89f1a4b0-32c7-4c1c-9b3e-1d6f70670000"
READS = {
    "status": SERVICE[:-1] + "2",
    "catalog": SERVICE[:-1] + "3",
    "usage": SERVICE[:-1] + "4",
}


def decode(name, data):
    """Validate received bytes, not just matching UUIDs."""
    value = json.loads(bytes(data).decode("utf-8"))
    if not isinstance(value, dict):
        raise ValueError("Expected a JSON object")
    if name == "catalog":
        if value.get("version") != 1:
            raise ValueError("Unsupported catalog version")
        for key in ("moods", "overlays", "mouthStyles"):
            options = value.get(key)
            if not isinstance(options, list) or not options or any(
                not isinstance(item, str) or not item for item in options
            ):
                raise ValueError("Invalid catalog " + key)
    elif name == "usage":
        for key in ("uptimeMs", "freeHeap", "minFreeHeap", "heapSize",
                    "largestAlloc", "firmwareBytes", "flashBytes"):
            if type(value.get(key)) is not int or value[key] < 0:
                raise ValueError("Invalid usage " + key)
        if not 0 <= value["freeHeap"] <= value["heapSize"]:
            raise ValueError("Free heap exceeds total")
        for key in ("fps", "renderMs", "loopActivePct"):
            number = value.get(key)
            if type(number) not in (int, float) or not 0 <= number < float("inf"):
                raise ValueError("Invalid usage " + key)
        if value["loopActivePct"] > 100:
            raise ValueError("Loop activity exceeds 100%")
        if not isinstance(value.get("resetReason"), str):
            raise ValueError("Missing reset reason")
    elif name == "status" and type(value.get("ok")) is not bool:
        raise ValueError("Invalid status acknowledgement")
    return value


async def inspect(args):
    from bleak import BleakClient, BleakScanner

    if args.address:
        device = args.address
    else:
        found = await BleakScanner.discover(timeout=args.timeout, return_adv=True)
        matches = [device for device, adv in found.values()
                   if SERVICE in adv.service_uuids or adv.local_name == "MuzzleMotion"]
        if len(matches) != 1:
            raise RuntimeError(
                f"Found {len(matches)} MuzzleMotion devices; supply --address. "
                + ", ".join(device.address for device in matches)
            )
        device = matches[0]
    report = {"address": getattr(device, "address", device), "readOnly": True,
              "characteristics": [], "values": {}, "errors": {}}
    async with BleakClient(device, timeout=args.timeout,
                           winrt={"use_cached_services": False}) as client:
        service = client.services.get_service(SERVICE)
        if service is None:
            raise RuntimeError("MuzzleMotion service missing")
        report["characteristics"] = [
            {"uuid": c.uuid, "properties": c.properties}
            for c in service.characteristics
        ]
        for name, uuid in READS.items():
            try:
                raw = await asyncio.wait_for(client.read_gatt_char(uuid), args.timeout)
                report["values"][name] = {"bytes": len(raw), "json": decode(name, raw)}
            except Exception as error:
                report["errors"][name] = str(error)
    print(json.dumps(report, indent=2, allow_nan=False))
    return 1 if report["errors"] else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--address", help="Device BLE address; otherwise scan for one device")
    parser.add_argument("--timeout", type=float, default=15, help="Scan/read timeout seconds")
    args = parser.parse_args()
    if not 0 < args.timeout <= 120:
        parser.error("--timeout must be between 0 and 120 seconds")
    try:
        return asyncio.run(inspect(args))
    except Exception as error:
        print(json.dumps({"error": str(error)}), file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
