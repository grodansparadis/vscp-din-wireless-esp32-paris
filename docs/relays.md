# Relays

You set up the module by writing to its [registers](./registers.md). Do it by hand, or with [VSCP Works](https://grodansparadis.github.io/vscp-works-qt/#/), which reads the [MDF](https://github.com/grodansparadis/vscp-din-wireless-esp32-paris/tree/main/mdf) and shows every register and bit by name.

The relays are numbered 0-6 in the registers, the events and the decision matrix. The board marks them 1-7.

## Zone and subzone

Plan the zones first. Think of a zone as a house or a floor and a subzone as a room or a place. It is not an address, it is a way to group things that belong together.

- The module has a zone and a subzone (registers 0 and 1).
- Each relay has its own zone and subzone (registers 50-63). Zero means the module zone or subzone is used.

The zone and subzone of a relay are sent in its events, and the decision matrix can check them, so a TurnOn to *kitchen, ceiling* turns on only the relay that has that zone and subzone. Use 255 in an event to mean all zones or all subzones.

## Control register

Each relay has a control register (registers 10-16). Its bits decide what the relay does:

| Bit | Name | Description |
| --- | ---- | ----------- |
| 0 | Pulse | The relay pulses: it changes state every *pulse time* seconds. Setting the bit starts the pulse train, clearing it stops it. |
| 1 | Protection alarm | Send an alarm when the protection timer turns the relay off. |
| 2 | Protection timer | Enable the protection timer. |
| 3 | On event | Send [CLASS1.INFORMATION, On](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type3) when the relay goes on. |
| 4 | Off event | Send [CLASS1.INFORMATION, Off](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type4) when the relay goes off. |
| 5 | Start event | Send [CLASS1.INFORMATION, Start](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type25) when the relay goes on. |
| 6 | Stop event | Send [CLASS1.INFORMATION, Stop](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type24) when the relay goes off. |
| 7 | Enable | The relay can only be set when this bit is set. Register writes, actions and pulses are ignored for a disabled relay. Clearing the bit turns the relay off. |

The default is 0x98: enabled, with On and Off events.

## Set a relay with a register write

The state registers (2-8) hold the state of each relay: 0 = off, 1 = on. Write 0 or 1 to turn the relay off or on. Write 2 to start pulsing it.

The state is not saved: all relays are off after a restart (relays with the pulse bit set start to pulse).

## Set a relay with the decision matrix

Normally the [decision matrix](./decisionmatrix.md) is the better way. A row looks for an event, for example a TurnOn sent to a zone and subzone, and does an action for the relays in its parameter: activate, deactivate, toggle, pulse, send status or disable.

## Events when a relay is set

When a relay is set on by a register write or the decision matrix, it sends On and Start (if bits 3 and 5 are set). When it is set off, it sends Off and Stop (if bits 4 and 6 are set). This is done every time, also if the relay already was in that state, so the event confirms the command, as on the CAN4VSCP Paris.

When the relay changes by itself (a pulse edge, the protection timer, a pulse train that starts or stops, a disable) the events are sent only when the state changes.

See [Events](./events.md).

## Pulsing a relay

A relay can turn on and off by itself with a set time. Set the pulse time in seconds in registers 18-31, two registers (MSB first) for each relay. The time can be 1 to 65535 seconds (about 18 hours).

Example: relay 0 on for five minutes, off for five minutes and so on. Five minutes is 300 seconds = 0x012C, so write 0x01 to register 18 and 0x2C to register 19.

Then start the pulse train in one of these ways:

- Set bit 0 of the control register. The relay pulses also after a restart.
- Write 2 to the state register.
- The decision matrix action *pulse* (3).

A pulse train starts with the relay off, and the first change (to on) comes after one pulse time. It stops, with the relay off, when bit 0 is cleared or the relay is disabled. Writing 0 or 1 to the state register, and the activate, deactivate and toggle actions, stop it and set the relay as they say. A new pulse time is used from the next change (at once, when it is shorter than the time left).

With pulse time 0 a pulsing relay stays off.

## Protection timer

The protection timer protects a system against a missing event. Say a relay runs a pump that fills a tank, and a level sensor on the tank should turn it off. If the sensor or its cable breaks, that event never comes. With the protection timer on, the pump is turned off anyway after the protection time, and an alarm can tell the rest of the system.

Set the protection time in seconds in registers 34-47, two registers (MSB first) for each relay, 1 to 65535 seconds. Then set bit 2 of the control register, and bit 1 if an alarm should be sent.

- The timer starts when the relay is turned on.
- Each time the relay is set on again, also when it already is on, the timer starts over from the protection time. So a controller that keeps the relay on must set it on again before the time is out.
- When the relay is turned off the timer stops.
- When the time is out the relay is turned off (Off/Stop events as enabled), a pulse train is stopped, the bit of the relay is set in the alarm register, and with bit 1 set an alarm event is sent. See [Alarms](./alarms.md).

A pulsing relay starts the timer over at each change to on.

[filename](./bottom-copyright.md ':include')
