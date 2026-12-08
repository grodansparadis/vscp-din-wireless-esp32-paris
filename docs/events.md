# Events

## Events sent by the module

All events about a relay have the same three data bytes:

| Byte | Content |
| ---- | ------- |
| 0 | Index: the relay, 0-6 |
| 1 | Zone of the relay (register 50, 52 ...), or the module zone (register 0) when it is zero |
| 2 | Subzone of the relay (register 51, 53 ...), or the module subzone (register 1) when it is zero |

| Event | When | Priority |
| ----- | ---- | -------- |
| [CLASS1.INFORMATION (20), Type=3, On](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type3) | A relay is set on, if bit 3 of its control register is set. | 3 |
| [CLASS1.INFORMATION (20), Type=4, Off](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type4) | A relay is set off, if bit 4 of its control register is set. | 3 |
| [CLASS1.INFORMATION (20), Type=25, Start](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type25) | A relay is set on, if bit 5 of its control register is set. Sent after On. | 3 |
| [CLASS1.INFORMATION (20), Type=24, Stop](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.information?id=type24) | A relay is set off, if bit 6 of its control register is set. Sent after Off. | 3 |
| [CLASS1.ALARM (1), Type=2, Alarm occurred](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.alarm?id=type2) | The protection timer turned a relay off, if bit 1 of its control register is set. | 0 |

On, Off, Start and Stop are sent each time a relay is set by a register write or a decision matrix action, also when the relay already was in that state. When the relay changes by itself (pulse, protection timer) they are sent when the state changes. The *status* action sends On or Off with the state of the relay, whatever the control bits. See [Relays](./relays.md).

On Wi-Fi the events have the GUID of the module and, with SNTP, the time. On CAN they are CAN4VSCP frames from the nickname of the module.

The module also sends the standard VSCP protocol events: replies to register reads and writes, the new node online event at nickname discovery, and a heartbeat every minute ([Transports](./transports.md)).

## Events the module acts on

- **CLASS1.PROTOCOL** (0): register read/write, page read/write, *who is there*, decision matrix info, set/drop nickname, GUID reset sequence, reset device. On Wi-Fi also **CLASS2.PROTOCOL** (1024) register read/write.
- **Any other event** that matches a row of the [decision matrix](./decisionmatrix.md), for example [CLASS1.CONTROL, TurnOn (30, 5)](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.control?id=type5) and TurnOff (30, 6).

[filename](./bottom-copyright.md ':include')
