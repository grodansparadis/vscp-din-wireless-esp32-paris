# Getting started

## You need

- The Paris board, or an ESP32-S3 (or ESP32) DevKit with a relay board, and a CAN transceiver (CAN) or not (Wi-Fi only).
- A +9 to +28 V DC power source. On a CAN4VSCP bus the module is powered over the bus.
- For CAN: at least one more CAN4VSCP node or a CAN interface on the bus, for example a [Frankfurt](https://github.com/grodansparadis/can4vscp-frankfurt-wifi) gateway or a USB CAN adapter. A single node can not talk by itself on a CAN bus.
- For Wi-Fi: a 2.4 GHz Wi-Fi network.
- A computer with [VSCP Works](https://github.com/grodansparadis/vscp-works-qt), the VSCP daemon or just `telnet`/`nc` (Wi-Fi).

## First start

1. [Build and flash the firmware](./firmware.md). Set the Wi-Fi network if you want to use Wi-Fi.
2. Power the module. The status LED shows what it does:

   | LED | CAN | Wi-Fi |
   | --- | --- | ----- |
   | Fast blink (100 ms) | Looking for a nickname | |
   | Slow blink (500 ms) | | Connecting to the Wi-Fi network |
   | On | Running | Connected |
   | Very fast blink (50 ms) | Init button held more than 10 s: release to change transport | same |

3. On **CAN** the module starts with nickname discovery the first time, as all CAN4VSCP modules. It keeps the nickname it gets.
4. On **Wi-Fi** the serial monitor shows the IP address, and the module answers on port 9598 (VSCP link protocol).

After the first start all seven relays are off and enabled, and send On and Off events when they are set. All zones are zero and the decision matrix is empty.

## Try it over Wi-Fi

```
$ telnet 192.168.1.50 9598
Welcome to the VSCP Paris relay module (ESP32)
...
+OK
user vscp
+OK - User name accepted, password please
pass secret
+OK - Ready to work.
```

Turn on relay 0 by writing 1 to its state register (register 2) on node 0x10, the default nickname on Wi-Fi:

```
send 0,0,11,0,,0,-,0x10,2,1
+OK - Success.
retr
```

The module answers with CLASS1.PROTOCOL, Read/Write response (0, 10) and sends CLASS1.INFORMATION, On (20, 3) with 0 (relay 0), the zone and the subzone in the data. Turn it off again with `send 0,0,11,0,,0,-,0x10,2,0`.

Now let the decision matrix do it. Set the zone of the module to 1 and the subzone to 2 (registers 0 and 1), and set row 1 of the decision matrix (registers 72-79) to turn on relay 0 for a CLASS1.CONTROL, TurnOn (30, 5) to zone 1, subzone 2:

```
send 0,0,11,0,,0,-,0x10,0,1
send 0,0,11,0,,0,-,0x10,1,2
send 0,0,11,0,,0,-,0x10,73,0x98
send 0,0,11,0,,0,-,0x10,74,0xff
send 0,0,11,0,,0,-,0x10,75,30
send 0,0,11,0,,0,-,0x10,76,0xff
send 0,0,11,0,,0,-,0x10,77,5
send 0,0,11,0,,0,-,0x10,78,1
send 0,0,11,0,,0,-,0x10,79,1
```

Row flags 0x98 = enabled (bit 7), check zone (bit 4) and subzone (bit 3). Action 1 is *activate*, and the parameter 1 is relay 0 (bit 0). Send the TurnOn:

```
send 0,30,5,0,,0,-,0,1,2
```

and relay 0 goes on. See [Decision matrix](./decisionmatrix.md) for all actions.

## Try it on CAN

Use VSCP Works with a CAN interface (or a Frankfurt gateway). *Scan* finds the module and loads the [MDF](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/tree/main/mdf), so registers can be read and set by name. The node is a normal CAN4VSCP Level I node and can be set up as a CAN4VSCP Paris.

## Change the transport

Hold the init button for more than ten seconds (the LED blinks very fast) and release it. The module saves the other transport and restarts. Or write 0 (CAN) or 1 (Wi-Fi) to register 66 and restart the module. See [Transports](./transports.md).

[filename](./bottom-copyright.md ':include')
