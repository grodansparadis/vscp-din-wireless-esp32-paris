# FAQ - Frequently Asked Questions

**The LED keeps blinking fast on CAN.**
The module is looking for a nickname and gets no answer. Check that there is at least one more node on the bus, that the bus is terminated at both ends, and CANH/CANL.

**The LED blinks slowly.**
The transport is Wi-Fi and the module can not connect. Check the SSID and password in the firmware. To go back to CAN, hold the init button for more than ten seconds.

**Writing to a state register gives an error, or the value does not change.**
Bit 7 (enable) of the control register of the relay is not set. Only enabled relays can be set. A decision matrix DISABLE action clears the bit.

**The relay does not click, but the state register says it is on.**
The outputs are 3.3 V logic and need a relay driver. Check the driver, its supply and the polarity setting in menuconfig (*Relay outputs are high when the relay is on*).

**A relay turns off by itself.**
The protection timer is enabled (bit 2 of the control register) and the relay was not set on again within the protection time. Read the alarm register (0x80) to see which relay.

**My decision matrix row does nothing.**
Check that bit 7 of the flags is set, the class and type masks and filters, and the relays in the parameter (bit 0 = relay 0). With the zone/subzone flags set, the event must have the zone and subzone of the relay (or 255) in bytes 1 and 2; a relay with zone or subzone 0 uses the module zone or subzone.

**Can I use the MDF of the CAN4VSCP Paris?**
Yes, the registers are the same. The ESP32 MDF adds register 66 and has the descriptions and events corrected.

**Can I use both CAN and Wi-Fi at the same time?**
No, one transport at a time. To bridge a CAN4VSCP bus to Wi-Fi use a gateway such as the [Frankfurt Wi-Fi](https://github.com/grodansparadis/can4vscp-frankfurt-wifi).

**How do I update the firmware?**
Over USB or serial with `idf.py flash`. See [Building and flashing](./firmware.md).

[filename](./bottom-copyright.md ':include')
