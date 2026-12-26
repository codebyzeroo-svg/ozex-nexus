# OZEX NEXUS

<p align="center">
  <strong>An Interactive Digital Companion</strong>
</p>

OZEX NEXUS is an ESP32-based interactive device designed to combine expressive animations, standalone functionality, and computer connectivity in one compact system.

Built around the ESP32-S3 platform, OZEX NEXUS aims to create a unique interactive experience through its animated personality and modular architecture.

## Features

- **OZEX FACE:** Animated eyes, expressions, and visual effects.
- **Standalone Mode:** Operates independently.
- **PC Connectivity:** Connects to a computer through a dedicated Python bridge.
- **Bluetooth:** Wireless connectivity.
- **Modular Architecture:** Designed for expandable functionality.
- **Interactive Display:** 480×480 touchscreen interface.

## Hardware

- ESP32-S3
- ESP32-4848S040C-I
- 480×480 Display
- 16MB Flash
- 8MB PSRAM
- Wi-Fi
- Bluetooth Low Energy (BLE)

## Project Structure

```text
ozex-nexus/
│
├── firmware/
│   └── ozex_nexus/
│       ├── ozex_nexus.ino
│       └── secrets.h.example
│
├── pc-bridge/
│   └── bridge_server.py
│
├── .gitignore
└── README.md
```

## Architecture

OZEX NEXUS consists of two main components:

**1. Device Firmware**

Handles the ESP32 hardware, display, animations, and device-side functionality.

**2. PC Bridge**

A Python-based companion component designed to connect the device with a computer.

## Vision

The goal of OZEX NEXUS is to build an expandable personal digital companion with its own visual identity, personality, and independent operation.

## Project Status

Active Development.

## Security

- Never publish personal credentials or API keys.
- Keep private configuration files out of version control.
- Use `secrets.h.example` as a configuration template.

## Developer

ZEROX

## License

To be determined.