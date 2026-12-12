# GeekTerminal

**A programmable, dual-band Wi-Fi diagnostics terminal built on ESP32-C5, designed for Linux and AI agent integration.**

![Platform](https://img.shields.io/badge/Platform-ESP32--C5-blue)
![Framework](https://img.shields.io/badge/Framework-Arduino-green)
![UI](https://img.shields.io/badge/UI-LVGL-orange)
![Protocol](https://img.shields.io/badge/Protocol-JSON--RPC%202.0-blue)
![Status](https://img.shields.io/badge/Status-Phase%201%20Validation-yellow)

## Overview

GeekTerminal is an embedded wireless network analysis and diagnostics platform based on the LilyGO T-Display-C5. It combines a standalone handheld interface with a programmable USB interface, allowing Linux computers and future AI agents to access real-world network measurements.

The project explores the intersection of embedded systems, wireless networking, hardware abstraction, asynchronous device communication, and AI tool integration.

Unlike a conventional handheld Wi-Fi scanner, GeekTerminal is designed to become a reusable hardware peripheral for robotics, IoT, edge computing, and engineering diagnostics.

## Features

| Module | Description |
|---|---|
| Wi-Fi Scanner | Discover 2.4 GHz and 5 GHz BSSs, including hidden SSIDs. |
| BSS Details | Inspect SSID, BSSID, channel, RSSI and authentication mode. |
| Channel Analyser | Compare observed BSS counts and strongest signals across channels. |
| RSSI Tracker | Monitor signal strength of a selected BSSID over time. |
| Frame Monitor | Observe aggregate 802.11 frame statistics in authorised environments. |
| Network Diagnostics | Test Wi-Fi connectivity, IP configuration, ICMP, DNS and TCP connectivity. |
| USB JSON-RPC | Invoke supported device functions from external software. |
| Linux Host Client | Python CLI for structured requests, asynchronous polling and result retrieval. |

## Hardware

| Component | Specification |
|---|---|
| Development board | LilyGO T-Display-C5 |
| MCU | Espressif ESP32-C5, RISC-V, 240 MHz |
| Flash | 16 MB |
| PSRAM | 8 MB |
| Wireless | Dual-band 2.4/5 GHz Wi-Fi 6 |
| Display | ST7789, 170 × 320 pixels, landscape UI |
| Input | Two physical buttons: BTN0 and BOOT |
| Host interface | USB Serial/JTAG |

Touch input is currently disabled. All implemented menus are accessible using physical buttons. The ESP32-C5 has a single Wi-Fi radio; dual-band support does not mean simultaneous monitoring of both bands.

## Architecture

```mermaid
flowchart TD
    Host[Linux PC / Future Jetson Host] <-->|USB Serial / NDJSON / JSON-RPC| RPC[RPC Dispatcher]
    UI[LVGL UI / Physical Buttons] --> Services[Device Services]
    RPC --> Services
    Services --> Scan[Wi-Fi Scanner]
    Services --> Channel[Channel Analyser]
    Services --> RSSI[RSSI Tracker]
    Services --> Frame[Frame Monitor]
    Services --> Diag[Network Diagnostics]
    Scan --> Radio[ESP32-C5 Wi-Fi Driver]
    RSSI --> Radio
    Frame --> Radio
    Diag --> Radio
    Scan --> Channel
```

The firmware uses asynchronous Wi-Fi scans, a cooperative main loop, and a FreeRTOS worker for network diagnostics. LVGL updates are performed on the main application thread. Frame monitoring uses counters updated from the Wi-Fi receive callback. Radio-busy checks prevent conflicting operations from running concurrently.

The current RPC implementation reuses existing application and UI functions. A future refactor will separate device services from presentation logic more completely.

## Project Structure

```text
GeekTerminal/
├── board/                         # Custom PlatformIO board definitions
├── include/                       # Board configuration
├── lib/                           # Display, LVGL and board support libraries
├── examples/
│   ├── factory/                   # Adapted upstream factory example
│   └── geek_terminal/
│       ├── main.cpp               # Application and navigation
│       ├── display_hw.h           # LCD and LVGL hardware setup
│       ├── button_input.h         # Button debouncing and press detection
│       ├── channel_analyser.h     # Channel statistics
│       ├── rssi_tracker.h         # RSSI history and statistics
│       ├── rssi_tracker_ui.h      # RSSI visualisation
│       ├── frame_monitor.h        # Aggregate frame counters
│       ├── frame_monitor_ui.h     # Frame monitor interface
│       ├── network_diagnostics.h  # Network test engine
│       ├── network_diagnostics_ui.h
│       ├── usb_rpc.h              # JSON-RPC dispatcher
│       ├── secrets.example.h      # Configuration template
│       └── secrets.h              # Local configuration, not committed
├── host/
│   ├── geek_rpc.py                # Python RPC client and CLI
│   └── requirements.txt
├── platformio.ini
└── README.md
```

## Getting Started

### Prerequisites

- LilyGO T-Display-C5 and a USB data cable
- Linux PC (Ubuntu 24.04 is the development environment)
- Git, Python 3 and Python venv support
- VS Code with PlatformIO, or PlatformIO Core available in your shell

```bash
sudo apt install git python3 python3-venv
sudo usermod -aG dialout "$USER"
```

Log out and back in after changing group membership. Verify the device and toolchain:

```bash
pio --version
pio device list
ls -l /dev/ttyACM*
```

### Clone the repository

```bash
git clone https://github.com/N-B-Studio/GeekTerminal.git
cd GeekTerminal
```

### Configure network diagnostics

```bash
cp -n examples/geek_terminal/secrets.example.h \
      examples/geek_terminal/secrets.h
```

Edit `examples/geek_terminal/secrets.h`:

```cpp
#pragma once
#define DIAG_WIFI_SSID "YOUR_WIFI_SSID"
#define DIAG_WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#define DIAG_DNS_HOST "example.com"
#define DIAG_TCP_HOST "example.com"
#define DIAG_TCP_PORT 443
```

Use a network and test endpoint you are authorised to access. Never commit real credentials. Verify that the local configuration is ignored:

```bash
git check-ignore -v examples/geek_terminal/secrets.h
```

The scanner, channel analyser and RSSI tracker do not require Wi-Fi credentials.

### Build and flash

```bash
pio run -e geek_terminal
pio run -e geek_terminal -t upload --upload-port /dev/ttyACM0
```

Replace the serial device path if necessary. The firmware uses ArduinoJson 7 for JSON processing. If the dependency is missing from the project configuration, install it with:

```bash
pio pkg install -e geek_terminal --library 'bblanchon/ArduinoJson@^7.4.0'
```

### Serial monitor

```bash
pio device monitor --port /dev/ttyACM0 --baud 115200 --eol LF --echo
```

Close the monitor before running the Python host client. Only one application should own the serial port at a time.

## Standalone Operation

The main menu provides six entries. BTN0 generally advances the selection; BOOT selects or executes an action. Hold BTN0 to return to the main menu. Follow the on-screen prompts for page-specific actions. Avoid holding BOOT during reset unless entering the bootloader intentionally.

### Wi-Fi Scanner and BSS Details

Discover nearby BSSs and inspect their advertised network information. Results are sorted by RSSI, with pagination and individual BSS details.

- SSID: advertised network name; may be empty for hidden networks.
- BSSID: MAC address identifying a basic service set, not necessarily a unique physical router.
- Channel: operating channel of the discovered BSS.
- RSSI: received signal strength in dBm.
- Authentication: advertised security mode.

A single physical AP can advertise multiple BSSs. A count of 29 BSSs does not imply 29 physical routers.

### Channel Analyser

Aggregates scan results by channel and band to help assess channel occupancy by observed BSS count and signal strength. It provides a heuristic 2.4 GHz channel preference.

This is not a spectrum analyser or a direct measurement of airtime utilisation, noise floor, interference power or throughput. Channel width and non-Wi-Fi interference can affect actual performance.

### RSSI Tracker

Tracks the signal strength of a selected BSSID through repeated measurements. Displays historical samples and minimum, maximum and average RSSI. Missing observations are treated separately from valid measurements.

Useful for coverage surveys, antenna placement and authorised robotics connectivity experiments. RSSI is not a reliable direct distance measurement.

### Frame Monitor

Uses ESP-IDF promiscuous reception to collect aggregate frame statistics on a selected channel.

- Survey mode: beacon counts.
- Lab mode: management, control, data and observed data retry counts.

BTN0 changes channel, BOOT starts or stops monitoring, and holding BOOT changes mode. Changing channel or mode stops the current monitoring session. Lab mode is intended for controlled, explicitly authorised environments only.

The firmware does not persist packet payloads or implement packet injection. Observed frames per second are not throughput, and observed retry ratio is not end-to-end packet loss. Reception capabilities depend on the radio and SDK.

### Network Diagnostics

Runs a sequence of tests using the configured Wi-Fi network:

| Test | Purpose |
|---|---|
| Wi-Fi / DHCP | Associate with the AP and obtain an IP address. |
| IP configuration | Report IP, gateway, subnet, DNS and RSSI. |
| Gateway ping | Test local gateway reachability. |
| Internet ping | Test reachability of 1.1.1.1 independently of DNS. |
| DNS lookup | Resolve the configured hostname. |
| TCP connect | Test connection to the configured host and port. |

Press BOOT to run the tests and BTN0 to switch between results and IP configuration. The device disconnects from Wi-Fi after testing to release the radio for other modules.

A failed ping can indicate ICMP filtering rather than a disconnected network. A successful TCP connection does not prove TLS or application-layer health. Four ping probes provide only a coarse loss estimate.

## USB JSON-RPC Interface

USB JSON-RPC turns the device into a programmable hardware peripheral. The host sends newline-delimited JSON requests and receives structured responses. No Wi-Fi connection or HTTP server is required for the USB control channel.

```json
{"jsonrpc":"2.0","id":1,"method":"system.info","params":{}}
```

Example response (illustrative values):

```json
{"jsonrpc":"2.0","id":1,"result":{"device":"GeekTerminal","version":"0.8.0","chip":"ESP32-C5","cpu_mhz":240,"free_heap":85504,"free_psram":8053660,"uptime_ms":80451}}
```

Each request has an ID used to match its response. Long-running operations return an acknowledgement, allowing the host to poll status and retrieve results later.

### API Reference

| Method | Parameters | Description |
|---|---|---|
| `system.info` | None | Firmware, chip, heap, PSRAM and uptime. |
| `system.status` | None | Radio and task state. |
| `system.get_capabilities` | None | Supported RPC methods and protocol metadata. |
| `wifi.scan` | None | Start asynchronous dual-band scan. |
| `wifi.results` | `offset`, `limit` | Retrieve completed scan results; limit 1–50, default 20. |
| `wifi.channels` | None | Retrieve channel statistics from scan results. |
| `rssi.start` | `bssid` | Track a BSSID from the completed scan. |
| `rssi.status` | None | Retrieve tracker state, statistics and history. |
| `rssi.stop` | None | Stop RSSI tracking. |
| `diagnostics.run` | None | Start configured network tests. |
| `diagnostics.result` | None | Retrieve completed diagnostic results. |

Frame Monitor is deliberately not exposed for remote activation in this version. Wi-Fi credentials are configured locally, not through RPC.

### Error Codes

| Code | Meaning |
|---:|---|
| -32700 | JSON parse error |
| -32600 | Invalid request |
| -32601 | Method not found |
| -32602 | Invalid parameters |
| -32001 | Radio busy |
| -32002 | Results unavailable or not ready |
| -32003 | BSSID not present in scan results |

The current implementation supports a subset of JSON-RPC 2.0: individual requests with integer or string IDs and object parameters. Batch requests and notifications are not supported. Requests are limited to 2048 bytes before the newline delimiter.

## Linux Host Client

### Installation

```bash
python3 -m venv host/.venv
host/.venv/bin/pip install -r host/requirements.txt
```

### Usage

```bash
# Device information
host/.venv/bin/python host/geek_rpc.py system.info

# Discover capabilities
host/.venv/bin/python host/geek_rpc.py system.get_capabilities

# Device status
host/.venv/bin/python host/geek_rpc.py system.status

# Scan and automatically retrieve all result pages
host/.venv/bin/python host/geek_rpc.py scan

# Channel analysis
host/.venv/bin/python host/geek_rpc.py wifi.channels

# Run network diagnostics (currently under RPC stability validation)
host/.venv/bin/python host/geek_rpc.py diagnostics
```

Use `--port /dev/ttyACM1` if the device enumerates on a different port.

### RSSI Tracking

Run a scan first, then replace the placeholder below with the BSSID of your own AP from the results:

```bash
host/.venv/bin/python host/geek_rpc.py rssi.start \
    --params '{"bssid":"YOUR_AP_BSSID"}'
sleep 15
host/.venv/bin/python host/geek_rpc.py rssi.status
host/.venv/bin/python host/geek_rpc.py rssi.stop
```

### Python Integration

```python
from geek_rpc import GeekTerminal

terminal = GeekTerminal('/dev/ttyACM0')
try:
    print(terminal.call('system.info'))
    print(terminal.scan())
    print(terminal.call('wifi.channels'))
finally:
    terminal.close()
```

Run this example from the `host` directory or add that directory to your Python import path.

## Engineering Validation

Observed during Phase 1 development:

| Metric | Observed result |
|---|---|
| Firmware version | 0.8.0 |
| CPU frequency | 240 MHz |
| Free internal heap during system.info | 85,504 bytes |
| Free PSRAM | 8,053,660 bytes |
| BSSs discovered in one scan | 29 |
| 2.4 GHz BSSs | 14 |
| 5 GHz BSSs | 15 |
| RPC methods advertised | 11 |

These are individual development measurements, not performance guarantees or controlled benchmarks. Full scan pagination and Unicode SSID transmission have been demonstrated through the Linux client.

## Troubleshooting

| Symptom | Action |
|---|---|
| Serial permission denied | Check dialout membership and log in again. |
| Serial port busy | Close PlatformIO monitor and other serial clients. |
| JSON parse error | Send one complete JSON object followed by LF; retry using the Python client. |
| Radio busy | Stop tracking or monitoring and wait for pending scans/tests. |
| BSSID not found | Run a fresh scan and use an actual BSSID from the results. |
| Wi-Fi connection failure | Verify local credentials and AP availability. |
| USB I/O error during diagnostics | Check kernel USB logs, device enumeration and uptime. |

For the currently observed diagnostics RPC failure:

```bash
# Terminal 1
sudo dmesg -wT

# Terminal 2
host/.venv/bin/python host/geek_rpc.py diagnostics
```

After an error, check `ls -l /dev/ttyACM*` and query `system.info` again. Compare uptime before and after the failure to investigate a possible MCU reset. The root cause has not yet been established.

## Known Limitations

- One Wi-Fi radio; scanning, tracking, monitoring and connectivity tests compete for radio access.
- Touch input is disabled; Wi-Fi credentials require local configuration and reflashing.
- RPC responses and human-readable logs share a serial channel. Concurrent logging can potentially corrupt response framing.
- No RPC authentication or multi-client arbitration. Treat the physical USB connection as a trusted interface.
- Some RPC operations change the physical display page because they reuse UI functions.
- Network Diagnostics over RPC has exhibited a USB I/O error and requires further investigation.
- Diagnostic worker cancellation and an independent ping watchdog are not implemented.
- The development toolchain required compatibility fixes to upstream LCD, GPIO, sleep and LVGL assembly code. Reproducible clean builds should be verified against pinned dependency versions.

## Responsible Use

GeekTerminal is intended for network engineering, education and authorised diagnostics. Use active tests only on networks and endpoints you are permitted to access. Respect applicable laws, privacy obligations, radio regulations and network operator terms. Use full frame monitoring only in controlled, explicitly authorised environments. Public Wi-Fi access does not automatically authorise interception of other users' communications. The project does not implement credential capture, deauthentication, packet injection or unauthorised access.

## Roadmap

### Phase 1 — Embedded Wi-Fi Diagnostics

| Milestone | Status |
|---|---|
| M0 — Factory firmware and toolchain | Completed |
| M1 — Dual-band Wi-Fi scanner | Completed |
| M2 — Navigation and BSS details | Completed |
| M3 — Channel analyser | Completed |
| M4 — RSSI tracker | Completed |
| M5 — 802.11 frame monitor | Completed |
| M6 — Network diagnostics | Standalone implementation completed |
| M7 — USB JSON-RPC and Linux client | Implemented; final integration validation pending |

### Phase 2 — Linux and Jetson Integration (Planned)

```mermaid
flowchart TD
    Agent[AI Agent / Codex / Pi Mono] --> MCP[MCP Server]
    MCP --> Runtime[Linux Tool Runtime / Device Registry]
    Runtime --> Tools[Linux Network and Robotics Tools]
    Runtime <-->|USB JSON-RPC| C5[GeekTerminal ESP32-C5]
    C5 --> Display[Display / Buttons / Wi-Fi Measurements]
```

The planned dual-processor architecture uses the ESP32-C5 as a compact hardware interface and the NVIDIA Jetson Orin Nano Super as the Linux compute platform.

Planned work includes a TypeScript RPC client, device capability discovery, bidirectional device/host interaction, controlled Linux tool execution, MCP integration, AI-assisted network fault diagnosis and local model inference. These features are not implemented in Phase 1.

A longer-term application is integration with RoboTraceAI, correlating wireless measurements with ROS 2 telemetry, message gaps and device logs to support evidence-based robotics fault diagnosis.

## Acknowledgements

GeekTerminal builds on the [LilyGO T-Display-C5](https://github.com/Xinyuan-LilyGO/T-Display-C5) board support and factory example, [Arduino-ESP32](https://github.com/espressif/arduino-esp32), [ESP-IDF](https://github.com/espressif/esp-idf), [LVGL](https://github.com/lvgl/lvgl), [ArduinoJson](https://github.com/bblanchon/ArduinoJson), PlatformIO and pySerial.

## License

Refer to the repository's license files and the individual upstream dependency licenses. This README does not assign a new license to upstream code or establish a project-wide license that has not been verified.

---

Developed by [N-B-Studio](https://github.com/N-B-Studio).
