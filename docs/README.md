# Paris relay module for the ESP32

**Document version:** ${/var/document-version} - ${/var/creation-time}
[HISTORY](./history.md)

![Paris](./images/paris.png)

Paris is a relay module that controls up to seven relays.

- A relay is turned on and off by **register writes** and by other nodes' **events through the decision matrix** (activate, deactivate, toggle, pulse, status, disable).
- Each relay can send **On/Off and Start/Stop events** when it changes, so the rest of the system always knows its state.
- A relay can **pulse**: turn on and off with a set time, from one second up to about 18 hours.
- A **protection timer** turns a relay off when it has been on for a set time without being set on again, and can send an alarm. Use it to protect a pump or a heater when the event that should turn it off never comes.
- Each relay has its **own zone and subzone**, used in its events and checked by the decision matrix.

This is the ESP32 version of the [CAN4VSCP Paris relay module](https://github.com/grodansparadis/can4vscp-paris). It has the same registers, events and decision matrix as the CAN4VSCP Paris, so setups and tools made for it also work here (see [the differences](./differences.md)). The module talks VSCP over one of two transports:

| Transport | VSCP level | How |
| --------- | ---------- | --- |
| **CAN** | Level I | On a CAN4VSCP bus at 125 kbit/s, like all CAN4VSCP modules. The module gets its nickname by nickname discovery. |
| **Wi-Fi** | Level II | VSCP link protocol (TCP/IP), UDP, multicast and MQTT, all at the same time. |

You choose the transport in a register, with the init button, or when you build the firmware. See [Transports](./transports.md).

* [Repository for the module](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris)
  * This manual is available [here](https://grodansparadis.github.io/vscp-din-wireless-esp32-paris/)
  * Firmware source is in the [firmware](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/tree/main/firmware) folder
  * [MDF for the module](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/tree/main/mdf)

## The raw facts

| Parameter | Value |
| --------- | ----- |
| Hardware | ESP32-S3-WROOM-1. The firmware also runs on the ESP32, the ESP32-C3 and other ESP32 chips with a TWAI (CAN) controller |
| Firmware version | 1.2.0 |
| Supply voltage | +9 to +28 V DC |
| Relay outputs | Seven, 3.3 V logic outputs that drive the relays through a driver (high = relay on) |
| Relay functions | On/off, toggle, pulse trains (1 s to 18 h), protection timer (1 s to 18 h) with alarm |
| CAN | CAN4VSCP, 125 kbit/s, 29-bit identifiers, VSCP Level I |
| Wi-Fi | 2.4 GHz, VSCP Level II: link protocol (port 9598), UDP (port 33333), multicast (224.0.23.158:44444), MQTT |
| Decision matrix | Seven rows (Level I format) at register 72 |

## VSCP

![VSCP logo](./images/logo_100.png)

VSCP is a free and open automation protocol for IoT and m2m devices. Visit [the VSCP site](https://www.vscp.org) for more information.

**VSCP is free.** Placed in the **public domain**. Free to use. Free to change. Free to do whatever you want to do with it. VSCP is not owned by anyone. VSCP will stay free and gratis forever.

The specification for the VSCP protocol is [here](https://grodansparadis.github.io/vscp-doc-spec/#/).

VSCP documentation for various parts can be found [here](https://docs.vscp.org/).

If you use VSCP please consider contributing resources or time to the project ([https://github.com/sponsors/grodansparadis](https://github.com/sponsors/grodansparadis)).

## Buy a module

<img src="./images/grodan_logo.png" alt="Grodans Paradis AB" width="200"/>

Ready made modules can be bought from [Grodans Paradis AB](https://www.grodansparadis.com).

## Document license

This document is licensed under [Creative Commons BY 4.0](https://creativecommons.org/licenses/by/4.0/) and can be freely copied, redistributed, remixed, transformed, built upon as long as you give credits to the author.

[filename](./bottom-copyright.md ':include')
