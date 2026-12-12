import argparse
import json
import time

import serial


class GeekTerminal:
    def __init__(self, port="/dev/ttyACM0"):
        self.serial = serial.Serial(
            port,
            115200,
            timeout=0.2,
            write_timeout=2
        )

        self.request_id = 0

        time.sleep(2)
        self.serial.reset_input_buffer()

    def close(self):
        self.serial.close()

    def call(self, method, params=None, timeout=10):
        self.request_id += 1

        request_id = self.request_id

        request = {
            "jsonrpc": "2.0",
            "id": request_id,
            "method": method,
            "params": params or {}
        }

        payload = json.dumps(request) + "\n"

        self.serial.write(payload.encode())

        deadline = time.monotonic() + timeout
        buffer = bytearray()

        while time.monotonic() < deadline:
            chunk = self.serial.read_until(b"\n")

            if not chunk:
                continue

            buffer.extend(chunk)

            if not buffer.endswith(b"\n"):
                if len(buffer) > 65536:
                    buffer.clear()
                continue

            line = buffer.decode(
                errors="replace"
            ).strip()

            buffer.clear()

            if not line.startswith("{"):
                continue

            try:
                response = json.loads(line)
            except json.JSONDecodeError:
                continue

            if response.get("id") != request_id:
                continue

            if "error" in response:
                raise RuntimeError(response["error"])

            return response["result"]

        raise TimeoutError(method)

    def wait_idle(self, timeout=60):
        deadline = time.monotonic() + timeout

        while time.monotonic() < deadline:
            status = self.call("system.status")

            if not status["radio_busy"]:
                return status

            time.sleep(0.5)

        raise TimeoutError("Radio busy")

    def scan(self):
        self.call("wifi.scan")

        self.wait_idle()

        items = []
        offset = 0

        while True:
            page = self.call(
                "wifi.results",
                {"offset": offset, "limit": 20}
            )

            items.extend(page["items"])
            offset += page["returned"]

            if offset >= page["total"]:
                break

            if page["returned"] == 0:
                raise RuntimeError(
                    "Incomplete scan pagination"
                )

        return {
            "total": page["total"],
            "band24": page["band24"],
            "band5": page["band5"],
            "items": items
        }

    def diagnostics(self):
        result = self.call("diagnostics.run")

        if not result["accepted"]:
            raise RuntimeError(
                "Diagnostics did not start"
            )

        self.wait_idle(timeout=90)

        return self.call("diagnostics.result")


def main():
    parser = argparse.ArgumentParser()

    parser.add_argument(
        "method",
        nargs="?",
        default="system.info"
    )

    parser.add_argument(
        "--port",
        default="/dev/ttyACM0"
    )

    parser.add_argument(
        "--params",
        default="{}"
    )

    args = parser.parse_args()

    device = GeekTerminal(args.port)

    try:
        if args.method == "scan":
            result = device.scan()

        elif args.method == "diagnostics":
            result = device.diagnostics()

        else:
            result = device.call(
                args.method,
                json.loads(args.params)
            )

        print(json.dumps(
            result,
            indent=2,
            ensure_ascii=False
        ))

    finally:
        device.close()


if __name__ == "__main__":
    main()
