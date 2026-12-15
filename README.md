# vscp-din-wireless-esp32-paris

[![Build](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/actions/workflows/build.yml/badge.svg)](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/actions/workflows/build.yml)

Version 2 of the Paris relay module: the [CAN4VSCP Paris](https://github.com/grodansparadis/can4vscp-paris) on an ESP32-S3, with CAN **or** Wi-Fi.

Paris controls up to seven relays. A relay is set by registers and by other nodes' events through the decision matrix, sends On/Off and Start/Stop events, can pulse with a set time and is turned off by a protection timer (with an alarm) if it is not set on again in time. Each relay has its own zone and subzone. It has the same registers, events and decision matrix as the CAN4VSCP Paris.

The transport is selectable (register, init button or menuconfig):

- **CAN** - a VSCP Level I node on a CAN4VSCP bus (125 kbit/s, nickname discovery)
- **Wi-Fi** - a VSCP Level II node: VSCP link protocol (TCP/IP), UDP, multicast and MQTT

## Documentation

* [User manual](https://grodansparadis.github.io/vscp-din-wireless-esp32-paris/) (the `docs` folder, made with [docsify](https://docsify.js.org))

## Project files

| Folder | |
| ------ | - |
| `firmware` | ESP-IDF (6.0 or later) firmware. See [Building and flashing](docs/firmware.md) |
| `mdf` | Module Description File, `paris_esp32.xml` |
| `docs` | User manual (docsify) |

## Quick start

```bash
cd firmware
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # Wi-Fi: set SSID and password
idf.py set-target esp32s3
idf.py build flash monitor
```

To view the manual locally: `npx docsify-cli serve docs`.

Part of the [VSCP Project](https://www.vscp.org).

Copyright 2012-2026 (C) Åke Hedman, [Grodans Paradis AB](https://www.grodansparadis.com).
Licensed under the MIT License. See the LICENSE file.

## Manual as PDF

The whole manual is available as a PDF:
[vscp-din-wireless-esp32-paris.pdf](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/releases/download/docs-latest/vscp-din-wireless-esp32-paris.pdf) (latest, made from the docs on main).
Every release includes the PDF manual of its own version, made by the
**PDF manual** workflow; see [docs/tools/README.md](docs/tools/README.md).
