# Registers

All VSCP modules have a set of 8-bit registers. Registers 128-255 are the standard registers; their content is the same for all VSCP modules (GUID, MDF URL, nickname, alarm status, ...). See the [VSCP specification](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_register_abstraction_model).

The lower 128 registers are for the module. The Paris has one page (page 0). The register map is the same as on the [CAN4VSCP Paris](https://github.com/grodansparadis/can4vscp-paris); register 66 is new.

16-bit values are stored with the most significant byte first. Registers marked *saved* are kept in flash and used after a restart.

## Overview

| Register | Description | Saved |
| -------- | ----------- | ----- |
| 0 | Module zone | yes |
| 1 | Module subzone | yes |
| 2-8 | Relay 0-6 state | no |
| 9 | Reserved, reads 0 | |
| 10-16 | Relay 0-6 control | yes |
| 17 | Reserved | yes |
| 18-31 | Relay 0-6 pulse time (16-bit, seconds) | yes |
| 32-33 | Reserved | yes |
| 34-47 | Relay 0-6 protection time (16-bit, seconds) | yes |
| 48-49 | Reserved | yes |
| 50-63 | Relay 0-6 zone and subzone | yes |
| 64-65 | Reserved | yes |
| 66 | Transport (ESP32) | yes |
| 67-71 | Reserved, read 0 | |
| 72-127 | Decision matrix, 7 rows | yes |

The reserved registers 17, 32-33, 48-49 and 64-65 were meant for an eighth relay. They can be written and read back, as on the CAN4VSCP Paris, but are not used.

## Zone (0-1)

| Register | Description | Default |
| -------- | ----------- | ------- |
| 0 | Zone of the module. Used for relays that have zone 0. | 0 |
| 1 | Subzone of the module. Used for relays that have subzone 0. | 0 |

## Relay state (2-8)

| Register | Description |
| -------- | ----------- |
| 2 | Relay 0 state |
| 3 | Relay 1 state |
| 4 | Relay 2 state |
| 5 | Relay 3 state |
| 6 | Relay 4 state |
| 7 | Relay 5 state |
| 8 | Relay 6 state |
| 9 | Reserved, reads 0 |

| Value | Read | Write |
| ----- | ---- | ----- |
| 0 | The relay is off | Turn the relay off (ends a pulse train) |
| 1 | The relay is on | Turn the relay on (ends a pulse train) |
| 2 | | Start pulsing the relay |

Only enabled relays (control bit 7) can be written; for a disabled relay the write is refused and the value read back is unchanged. While a relay pulses the state read is the actual state of the relay.

## Relay control (10-16)

| Register | Description | Default |
| -------- | ----------- | ------- |
| 10 | Relay 0 control | 0x98 |
| 11 | Relay 1 control | 0x98 |
| 12 | Relay 2 control | 0x98 |
| 13 | Relay 3 control | 0x98 |
| 14 | Relay 4 control | 0x98 |
| 15 | Relay 5 control | 0x98 |
| 16 | Relay 6 control | 0x98 |
| 17 | Reserved | 0 |

| Bit | Description |
| --- | ----------- |
| 0 | Pulse. Set: the relay starts to pulse (from off). Cleared: the pulse train stops and the relay is off. |
| 1 | Send an alarm when the protection timer turns the relay off. |
| 2 | Protection timer enabled. |
| 3 | Send On (CLASS1.INFORMATION, 3) when the relay goes on. |
| 4 | Send Off (CLASS1.INFORMATION, 4) when the relay goes off. |
| 5 | Send Start (CLASS1.INFORMATION, 25) when the relay goes on. |
| 6 | Send Stop (CLASS1.INFORMATION, 24) when the relay goes off. |
| 7 | Relay enabled. Register writes, decision matrix actions and pulses are ignored when it is zero. Clearing it turns the relay off. |

See [Relays](./relays.md).

## Pulse time (18-31)

| Register | Description |
| -------- | ----------- |
| 18 / 19 | Relay 0 pulse time MSB / LSB |
| 20 / 21 | Relay 1 pulse time MSB / LSB |
| 22 / 23 | Relay 2 pulse time MSB / LSB |
| 24 / 25 | Relay 3 pulse time MSB / LSB |
| 26 / 27 | Relay 4 pulse time MSB / LSB |
| 28 / 29 | Relay 5 pulse time MSB / LSB |
| 30 / 31 | Relay 6 pulse time MSB / LSB |
| 32 / 33 | Reserved |

The time in seconds between the changes of a pulsing relay, 1-65535 (about 18 hours). Default 0: a pulsing relay stays off.

## Protection time (34-47)

| Register | Description |
| -------- | ----------- |
| 34 / 35 | Relay 0 protection time MSB / LSB |
| 36 / 37 | Relay 1 protection time MSB / LSB |
| 38 / 39 | Relay 2 protection time MSB / LSB |
| 40 / 41 | Relay 3 protection time MSB / LSB |
| 42 / 43 | Relay 4 protection time MSB / LSB |
| 44 / 45 | Relay 5 protection time MSB / LSB |
| 46 / 47 | Relay 6 protection time MSB / LSB |
| 48 / 49 | Reserved |

When the protection timer is enabled (control bit 2), a relay that has been on this many seconds without being set on again is turned off. 1-65535 seconds. Default 0: no protection. A new time written while the relay is on starts the timer over with the new time.

## Relay zone and subzone (50-63)

| Register | Description |
| -------- | ----------- |
| 50 / 51 | Relay 0 zone / subzone |
| 52 / 53 | Relay 1 zone / subzone |
| 54 / 55 | Relay 2 zone / subzone |
| 56 / 57 | Relay 3 zone / subzone |
| 58 / 59 | Relay 4 zone / subzone |
| 60 / 61 | Relay 5 zone / subzone |
| 62 / 63 | Relay 6 zone / subzone |
| 64 / 65 | Reserved |

The zone and subzone of each relay, sent in its events and checked by the decision matrix. Zero (default) means the module zone or subzone (register 0 or 1).

## Transport (66, ESP32)

| Value | Transport |
| ----- | --------- |
| 0 | CAN (CAN4VSCP, Level I) |
| 1 | Wi-Fi (Level II: link protocol, UDP, multicast, MQTT) |

Used after the next restart. See [Transports](./transports.md).

## Decision matrix (72-127)

Seven rows of eight bytes: row 1 at 72-79, row 2 at 80-87 ... row 7 at 120-127. See [Decision matrix](./decisionmatrix.md).

## Standard registers

The standard registers are as in the [VSCP specification](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_register_abstraction_model). Some notes:

- **Alarm status (0x80)**: one bit for each relay, set when its protection timer turned it off. Cleared when read. See [Alarms](./alarms.md).
- **Firmware version (0x94-0x96)**: 1.2.0.
- **Bootloader algorithm (0x97)**: 0xFF, no VSCP bootloader.
- **Buffer size (0x98)** and **pages used (0x99)**: 0. These registers are deprecated in the VSCP specification (the CAN4VSCP Paris read 8 and 1).
- **GUID (0xD0-0xDF)**: made from the Wi-Fi MAC address.
- **MDF URL (0xE0-0xFF)**: `eurosource.se/paris_esp32.xml` (can be changed in menuconfig).

[filename](./bottom-copyright.md ':include')
