# Alarms

The alarm status standard register (0x80) has one bit for each relay. A bit is set when the protection timer of the relay turns it off, and the register is cleared when it is read.

| Bit | Description |
| --- | ----------- |
| 0 | Protection timer turned relay 0 off. |
| 1 | Protection timer turned relay 1 off. |
| 2 | Protection timer turned relay 2 off. |
| 3 | Protection timer turned relay 3 off. |
| 4 | Protection timer turned relay 4 off. |
| 5 | Protection timer turned relay 5 off. |
| 6 | Protection timer turned relay 6 off. |
| 7 | Reserved. |

## Alarm events

When bit 1 of the control register of the relay is set, the module also sends [CLASS1.ALARM, Alarm occurred (1, 2)](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.alarm?id=type2) with the relay in byte 0 and its zone and subzone in bytes 1 and 2 (see [Events](./events.md)). The alarm register bit is set in any case.

See [Relays](./relays.md) for how the protection timer works.

[filename](./bottom-copyright.md ':include')
