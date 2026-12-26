# 🚀 OZEX NEXUS

<p align="center">
  <strong>An Interactive Digital Companion</strong>
</p>

<p align="center">
  <i>More than a device. A digital personality.</i>
</p>

<p align="center">
  <img src="IMG_3654.jpeg" width="700" alt="OZEX NEXUS Main Interface">
</p>

---

## 🌌 Overview

**OZEX NEXUS** is an ESP32-based interactive digital companion designed to combine expressive animations, standalone functionality, wireless connectivity, and computer integration in one compact system.

Built around the ESP32-S3 platform, OZEX NEXUS aims to create a unique interactive experience through its animated personality, responsive interface, and modular architecture.

The project combines embedded firmware with a Python-based PC bridge to create an expandable interactive ecosystem.

## 📸 Project Gallery

### OZEX NEXUS — Main Interface

The main interface introduces OZEX's animated personality, expressive eyes, connection status, and interactive control buttons.

<p align="center">
  <img src="IMG_3654.jpeg" width="650" alt="OZEX NEXUS Main Interface">
</p>

### OZEX NEXUS — Additional Interface

<p align="center">
  <img src="IMG_3655.jpeg" width="650" alt="OZEX NEXUS Additional View">
</p>

---

## ✨ Features

### 🤖 OZEX FACE
- Animated eyes.
- Expressive facial animations.
- Visual effects.
- Interactive digital personality.

### 🖥️ Standalone Operation
- Independent device operation.
- Dedicated touchscreen interface.
- Local device functionality.

### 🔗 PC Connectivity
- Python-based PC bridge.
- Computer-to-device communication.
- Expandable integration architecture.

### 📡 Wireless Connectivity
- Wi-Fi connectivity.
- Bluetooth Low Energy (BLE).
- Wireless communication capabilities.

### 🎮 Interactive Interface

The interface includes dedicated sections:

- **WiFi:** Wireless connectivity controls.
- **Chat:** Interactive communication interface.
- **Space:** Dedicated interface section.
- **More:** Additional device functionality.

---

## 🔧 Hardware Specifications

| Component | Specification |
|---|---|
| Main Controller | ESP32-S3 |
| Board | ESP32-4848S040C-I |
| Display | 480 × 480 |
| Flash | 16MB |
| PSRAM | 8MB |
| Wireless | Wi-Fi |
| Bluetooth | BLE |

---

## 🏗️ Project Architecture

OZEX NEXUS consists of two primary software components.

### 1. Device Firmware

The firmware handles:

- ESP32 hardware functionality.
- Display management.
- Animated expressions.
- User interface.
- Device-side communication.

### 2. PC Bridge

The Python bridge provides a communication layer between the ESP32 device and a computer.

It is designed to support future PC integration and additional functionality.

---

## 📁 Project Structure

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
├── IMG_3654.jpeg
├── IMG_3655.jpeg
│
├── .gitignore
└── README.md
```

---

## 🚀 Getting Started

### Requirements

- ESP32-S3 development board.
- Compatible 480×480 display.
- Arduino IDE.
- Python 3.
- USB connection for firmware installation.

### Firmware Setup

1. Clone or download this repository.
2. Open the firmware project.
3. Configure the required hardware settings.
4. Configure your private credentials using the provided example.
5. Select the correct ESP32-S3 board.
6. Compile and upload the firmware.

### PC Bridge Setup

Navigate to the `pc-bridge` directory.

Install the required Python dependencies according to the project's implementation.

Run the bridge server:

```bash
python bridge_server.py
```

---

## 🔐 Security

Security is an important part of OZEX NEXUS.

- Never publish Wi-Fi passwords.
- Never commit API keys or private credentials.
- Keep private configuration files out of version control.
- Use `secrets.h.example` as a configuration template.

---

## 🔮 Future Vision

OZEX NEXUS is designed with expandability in mind.

Future development may include:

- More expressive animations.
- Advanced voice interaction.
- Expanded Bluetooth functionality.
- Additional PC integration.
- New interactive applications.
- More modular hardware and software capabilities.

---

## 📊 Project Status

**Status:** Active Development

OZEX NEXUS is an evolving project. Features and architecture may change as development continues.

---

## 👨‍💻 Developer

**ZEROX**

GitHub: https://github.com/codebyzeroo-svg

Project: [OZEX NEXUS](https://github.com/codebyzeroo-svg/ozex-nexus)

---

## 📜 License

To be determined.

---

<p align="center">
  <strong>OZEX NEXUS</strong>
  <br>
  Built with creativity by ZEROX.
  <br><br>
  <i>Give technology a personality.</i>
</p>
