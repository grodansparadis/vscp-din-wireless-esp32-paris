# Differences from the CAN4VSCP Paris

The ESP32 module has the same register map, events, alarms and decision matrix (seven Level I rows at register 72) as the [CAN4VSCP Paris](https://github.com/grodansparadis/can4vscp-paris) (firmware 1.1.6, MDF `paris_010.xml`). On a CAN4VSCP bus it works as the CAN4VSCP Paris. These are the differences.

## New

| | |
| - | - |
| Wi-Fi | VSCP Level II over the link protocol, UDP, multicast and MQTT, as an alternative to CAN. See [Transports](./transports.md). |
| Register 66 | Transport (0 = CAN, 1 = Wi-Fi). Register 66 was not used on the CAN4VSCP Paris. |
| Init button held 10 s | Changes the transport and restarts. |
| Write 2 to a state register | Starts pulsing the relay, as the MDF of the CAN4VSCP Paris described but its firmware did not do. |
| Polarity | The relay outputs can be set to be active low in menuconfig, for relay boards that pull in on a low input. |
| MDF | `paris_esp32.xml` in the [mdf](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/tree/main/mdf) folder, with the new register and the descriptions and events corrected. |

## Fixed

These are things the CAN4VSCP Paris firmware 1.1.6, its manual or its MDF did not do as documented. The ESP32 firmware does it the documented way.

| CAN4VSCP Paris 1.1.6 | ESP32 |
| -------------------- | ----- |
| The protection timer also ran while the relay was off and started over by itself, so a relay that was off got "turned off" again with an alarm every protection time. | The timer runs while the relay is on. It starts when the relay is turned on and starts over each time it is set on again, as the manual says. |
| At start the pulse and protection timers were loaded from the wrong registers (another relay's, and the protection time of relay 5 and up). | Each relay uses its own 16-bit times. |
| A pulse train with pulse time 0 at a pulse edge reloaded the timer of relay 0. Writing the control register of relay 1 loaded the pulse time of relay 0. | Each relay uses its own pulse time. |
| Writing the control register of relay 6 without the pulse bit turned relay 3 off. | Only the relay of the register is affected. |
| Writing a control register without the pulse bit always turned the relay off, also when only an event bit was changed. | The relay is turned off only when the pulse bit is cleared while it pulses, or the enable bit is cleared. |
| The STATUS action always sent Off (and Stop) for a relay that was on, and nothing if the Off event bit was not set. | STATUS sends On or Off with the real state. |
| The TOGGLE action also toggled disabled relays, and did not start the protection timer. | Only enabled relays; the protection timer starts when the relay goes on. |
| DISABLE left a relay that was on, on, with no way to turn it off. | A disabled relay is turned off. |
| ACTIVATE and DEACTIVATE did not stop a pulse train, so the relay went on pulsing. | They stop the pulse train and set the relay as they say. Writing 0 or 1 to the state register also stops it, as the MDF says. |
| The zone and subzone of a relay were used as they were, also when zero. The manual and the MDF said zero means the module zone/subzone. | Zero means the module zone/subzone, in the events and in the decision matrix. With the default settings (all zero) this is the same. |
| The decision matrix zone/subzone checks did not accept 255 (all zones). | 255 in the event matches every zone or subzone, as in the VSCP specification. |
| The hardware CAN filter was calculated from the wrong registers. | No hardware filter: all events are checked against the decision matrix. |
| The alarm register bits were never set. | The bit of the relay is set when its protection timer turns it off (as the manual says). |
| The manual said the decision matrix has eight rows. | Seven rows, as the firmware and the MDF. |
| The manual and MDF listed TOGGLE (4) as reserved, and the MDF called bit 0 of the control register reserved. | TOGGLE and the pulse bit are documented. |
| The MDF had Start/Stop types swapped (24 = Start) and the alarm bits named relay 1-8. | Start = 25, Stop = 24. Alarm bit *n* = relay *n* (0-6). |

## Not the same

- **No events before the module has a nickname.** On CAN the module does not send events (and the relays do not report) until nickname discovery is done.
- **Events with too few data bytes** do not match a row that checks the zone or subzone. The CAN4VSCP Paris compared with whatever was left in its buffer.
- **Alarm events have priority 0** (highest), the other events priority 3.
- **Buffer size and pages used** standard registers read 0 (deprecated); the CAN4VSCP Paris read 8 and 1.
- **No VSCP bootloader.** The firmware is updated over USB or serial (`idf.py flash`). The bootloader algorithm register reads 0xFF.
- **GUID** is made from the Wi-Fi MAC address instead of being programmed.
- **Relay outputs are 3.3 V** logic on the ESP32 (5 V on the CAN4VSCP Paris). Use a driver for the relays. See [Hardware](./hardware.md).

[filename](./bottom-copyright.md ':include')
