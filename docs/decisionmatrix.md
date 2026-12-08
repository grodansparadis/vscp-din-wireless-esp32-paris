# Decision matrix

The decision matrix lets other nodes' events control the relays. The full description of the decision matrix is [in the specification](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_decision_matrix).

The Paris has a Level I decision matrix with **seven rows** at registers 72-127 (row 1 at 72-79, row 2 at 80-87 ... row 7 at 120-127). Each row is eight bytes:

| Byte | Name | Description |
| ---- | ---- | ----------- |
| 0 | Oaddr | Originating address: the nickname of the node that may trigger the row, if bit 6 of the flags is set. On Wi-Fi the last byte of the sender GUID. |
| 1 | Flags | See below. |
| 2 | Class mask | Low eight bits of the class mask. Bit 8 is bit 1 of the flags. |
| 3 | Class filter | Low eight bits of the class filter. Bit 8 is bit 0 of the flags. |
| 4 | Type mask | |
| 5 | Type filter | |
| 6 | Action | What to do, see the table below. |
| 7 | Action parameter | The relays the action is for, as a bit array: bit 0 = relay 0 ... bit 6 = relay 6. |

## Flags

| Bit | Description |
| --- | ----------- |
| 7 | Enable the row. Clear it while you edit a row. |
| 6 | Check the originating address. |
| 5 | Hardcoded. Not used. |
| 4 | Check the zone, see below. |
| 3 | Check the subzone, see below. |
| 2 | Reserved. |
| 1 | Bit 8 of the class mask. |
| 0 | Bit 8 of the class filter. |

## Masks and filters

An event matches a row when, for each bit where the mask is one, the event has the same value as the filter:

| Mask bit | Filter bit | Event bit | Result |
| -------- | ---------- | --------- | ------ |
| 0 | x | x | Accept |
| 1 | 0 | 0 | Accept |
| 1 | 0 | 1 | Reject |
| 1 | 1 | 0 | Reject |
| 1 | 1 | 1 | Accept |

- To match one class, set all class mask bits to one (255, and bit 1 of the flags) and put the class in the filter.
- To match all classes, set the class mask to 0. The same goes for the type.

## Zone and subzone, for each relay

On the Paris the zone and subzone checks are done for **each relay** in the action parameter, with the zone and subzone of that relay (registers 50-63, or the module zone/subzone where they are zero):

- With bit 4 set, the action is done for a relay only if byte 1 of the event is the zone of the relay, or 255.
- With bit 3 set, the action is done for a relay only if byte 2 of the event is the subzone of the relay, or 255.

So one row can serve all seven relays: give each relay its own subzone, set the parameter to 0x7F (all relays), set bit 3, and a TurnOn to a subzone turns on only the relay with that subzone. An event with fewer data bytes than the check needs does not match.

## Actions

| Code | Action | Description |
| ---- | ------ | ----------- |
| 0 (0x00) | NOOP | Do nothing. |
| 1 (0x01) | ACTIVATE | Turn the relays on. Ends a pulse train. Sends On/Start (as enabled) and restarts the protection timer, also for a relay that already is on. |
| 2 (0x02) | DEACTIVATE | Turn the relays off. Ends a pulse train. Sends Off/Stop (as enabled), also for a relay that already is off. |
| 3 (0x03) | PULSE | Start pulsing the relays: off at once, then changing every pulse time seconds (registers 18-31). |
| 4 (0x04) | TOGGLE | Toggle the relays. Ends a pulse train. |
| 5-9 | | Reserved. |
| 10 (0x0A) | STATUS | Send On or Off with the state of each relay. |
| 11-15 | | Reserved. |
| 16 (0x10) | DISABLE | Disable the relays: clear bit 7 of the control register (saved). A disabled relay is turned off. Enable it again by writing its control register. |

All actions except DISABLE are done only for enabled relays (control register bit 7). Bit 7 of the action parameter is ignored (there is no relay 7).

Protocol events (CLASS1.PROTOCOL) never trigger a row. All rows are checked for each event, so several rows can act on the same event.

## Examples

### Turn on relay 0 and 1 for any event from node 0x23

| Byte | Value | |
| ---- | ----- | - |
| Oaddr | 0x23 | |
| Flags | 0xC0 | Enabled, check originating address |
| Class mask, filter | 0, 0 | All classes |
| Type mask, filter | 0, 0 | All types |
| Action | 0x01 | ACTIVATE |
| Parameter | 0x03 | Relay 0 and 1 |

### TurnOn and TurnOff by subzone for all relays

Set the zone of the module (register 0) to 1, and the subzone of relay 0-6 (registers 51, 53 ... 63) to 10-16. Then:

| Row | Flags | Class mask/filter | Type mask/filter | Action | Parameter |
| --- | ----- | ----------------- | ---------------- | ------ | --------- |
| 1 | 0x98 | 0xFF / 30 | 0xFF / 5 (TurnOn) | 0x01 ACTIVATE | 0x7F |
| 2 | 0x98 | 0xFF / 30 | 0xFF / 6 (TurnOff) | 0x02 DEACTIVATE | 0x7F |

A [CLASS1.CONTROL, TurnOn](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.control?id=type5) with data `0, 1, 12` turns on relay 2. With data `0, 1, 255` it turns on all seven.

### Status on request

A row with CLASS1.CONTROL, Sync (30, 26) or any event you choose, action 0x0A and parameter 0x7F makes the module report the state of all relays.

[filename](./bottom-copyright.md ':include')
