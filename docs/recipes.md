# Recipes

## Light in a room, on and off from a wall switch

A wall switch module sends CLASS1.CONTROL, TurnOn (30, 5) and TurnOff (30, 6) with zone 1, subzone 3 (the room) in bytes 1 and 2. Relay 2 runs the light.

| Register | Value | |
| -------- | ----- | - |
| 0 | 1 | Module zone |
| 55 | 3 | Relay 2 subzone (zone 0 = the module zone) |
| 72-79 | 0, 0x98, 0xFF, 30, 0xFF, 5, 0x01, 0x04 | Row 1: TurnOn to zone/subzone → activate relay 2 |
| 80-87 | 0, 0x98, 0xFF, 30, 0xFF, 6, 0x02, 0x04 | Row 2: TurnOff to zone/subzone → deactivate relay 2 |

The relay confirms each command with On or Off, so a panel or the switch module can show the real state.

## Pump with a protection timer

Relay 0 runs a pump that fills a tank. A level sensor sends TurnOff when the tank is full. If that event never comes, the pump must stop after 20 minutes anyway, and an alarm should be sent.

| Register | Value | |
| -------- | ----- | - |
| 34, 35 | 0x04, 0xB0 | Protection time 1200 s |
| 10 | 0x9E | Enabled, On/Off events, protection timer, alarm |

When the protection timer turns the pump off, the module sends Off and CLASS1.ALARM, Alarm occurred with index 0, and bit 0 of the alarm register (0x80) is set.

## Blinking warning light

Relay 6 should blink, one second on and one second off, while an alarm is active, and stop when it is acknowledged.

| Register | Value | |
| -------- | ----- | - |
| 30, 31 | 0, 1 | Pulse time 1 s |
| 72-79 | 0, 0x80, 0xFF, 1, 0xFF, 2, 0x03, 0x40 | Row 1: CLASS1.ALARM, Alarm occurred → pulse relay 6 |
| 80-87 | 0, 0x80, 0xFF, 1, 0xFF, 13, 0x02, 0x40 | Row 2: CLASS1.ALARM, Alarm reset (1, 13) → deactivate relay 6 |

Choose the events that suit your system; any event can start and stop the blinking.

## Timer controlled ventilation

Relay 3 should run a fan 15 minutes every half hour, always. Set the pulse time to 900 s (registers 24, 25 = 0x03, 0x84) and bit 0 of the control register (register 13 = 0x99). The relay starts pulsing at power on, off for 15 minutes, on for 15 minutes and so on.

## The story about an old fridge

* [The story about an old fridge](http://grodansparadis.com/wordpress/?p=1384), a CAN4VSCP Paris and Kelvin in use.

[filename](./bottom-copyright.md ':include')
