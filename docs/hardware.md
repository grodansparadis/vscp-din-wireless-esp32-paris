# Hardware

## Most current information

You find the most current information about the module in its repository <https://github.com/grodansparadis/vscp-din-wireless-esp32-paris>.

> The Paris board for the ESP32-S3 is to be designed. Until it is ready the firmware runs on an ESP32-S3 (or ESP32) DevKit with a relay board and a 3.3 V CAN transceiver such as the SN65HVD230/232. The schematic of the [CAN4VSCP Paris](https://github.com/grodansparadis/can4vscp-paris) shows the relay drivers it will be based on.

## The board

The board is planned to have

- an ESP32-S3-WROOM-1 module (native USB for flashing and the log)
- a 3.3 V CAN transceiver with a bus protector and a 120 Ω terminator on a jumper
- a switching regulator for +9 to +28 V in, so the module can be powered over the CAN4VSCP bus
- a ULN2803 (or similar) driver for seven relays, with the relay supply and the driver outputs on a terminal block, as on the CAN4VSCP Paris
- a status LED, a power LED and an init button

## GPIO use

These are the defaults in the firmware (`idf.py menuconfig` → *VSCP Paris relay module* → *Board*). Every pin can be changed there.

| Use | ESP32-S3 (default) | ESP32 | ESP32-C3 |
| --- | ------------------ | ----- | -------- |
| Relay 0 (relay 1 on the board) | GPIO4 | GPIO25 | GPIO0 |
| Relay 1 (relay 2) | GPIO5 | GPIO26 | GPIO1 |
| Relay 2 (relay 3) | GPIO6 | GPIO27 | GPIO2 |
| Relay 3 (relay 4) | GPIO7 | GPIO32 | GPIO3 |
| Relay 4 (relay 5) | GPIO15 | GPIO33 | GPIO4 |
| Relay 5 (relay 6) | GPIO16 | GPIO4 | GPIO5 |
| Relay 6 (relay 7) | GPIO17 | GPIO13 | GPIO6 |
| Status LED (lit when high) | GPIO2 | GPIO2 | GPIO7 |
| Init button (low when pressed) | GPIO0 | GPIO0 | GPIO9 |
| CAN TX (transceiver D) | GPIO10 | GPIO21 | GPIO21 (UART0 TX) |
| CAN RX (transceiver R) | GPIO11 | GPIO22 | GPIO20 (UART0 RX) |
| USB D-/D+ (flashing, log) | GPIO19/20 | | GPIO18/19 |

The registers and events number the relays 0-6. The CAN4VSCP Paris board marks them 1-7.

### ESP32-S3

The pin choice keeps away from the strapping pins that matter (GPIO3, 45, 46), the USB pins (19, 20), UART0 (43, 44) and the pins the flash and PSRAM use (26-37). GPIO0 is the boot strapping pin: holding the init button while the module is reset starts the ROM download mode, as the BOOT button on the DevKits.

### ESP32

Only pins that can be outputs are used for relays (GPIO34-39 are input only). GPIO0 and GPIO2 are strapping pins; the init button on GPIO0 is the BOOT button on most DevKits.

### ESP32-C3

- CAN uses the UART0 pins, so the log is on the USB serial/JTAG port only (`sdkconfig.defaults.esp32c3`).
- GPIO2, GPIO8 and GPIO9 are strapping pins. Relay 2 is on GPIO2; the relay driver input must not pull it low at reset. The init button is GPIO9, the BOOT button on the C3 DevKits: holding it at reset starts the ROM download mode.

## Relay outputs

The relay outputs are **3.3 V logic**, straight on the ESP32 pins. They can not drive a relay coil directly. Use a driver: a ULN2803 as on the CAN4VSCP Paris, a transistor for each relay, or a ready made relay board.

- An output is **high when the relay is on** (menuconfig *Relay outputs are high when the relay is on*), as on the CAN4VSCP Paris. Clear the setting for relay boards that pull in on a low input (many opto-isolated boards).
- All relays are **off at start**: the outputs are set to the off level before they are driven. Relays with the pulse bit set start to pulse.
- Use relays and contacts rated for the load, and a flyback diode over each coil when the driver does not have one (the ULN2803 has).

## Connectors

### CAN and power

| Pin | Use |
| --- | --- |
| 1 | GND |
| 2 | CANL |
| 3 | CANH |
| 4 | +9 to +28 V DC |

See [Connecting to a CAN4VSCP bus](./connecting.md) for the bus cabling.

### USB

The ESP32-S3 and ESP32-C3 have a USB serial/JTAG port on the module. It is used to flash the firmware and to see the log.

### Terminator

Put a jumper on the terminator header to connect the 120 Ω terminator between CANH and CANL, when the module is at one end of the bus.

[filename](./bottom-copyright.md ':include')
