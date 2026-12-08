/*
  paris.h - VSCP Paris relay module for the ESP32

  Seven relay outputs. A relay is set by register writes and by other
  nodes' events through the decision matrix, can pulse (on/off with a set
  time) and can be turned off by a protection timer. Register map, events
  and decision matrix are the same as on the CAN4VSCP Paris relay module
  (https://github.com/grodansparadis/can4vscp-paris), so the same tools and
  setups work.

  The node talks VSCP over one of two transports, selected in register 66,
  with the init button or in menuconfig:

    CAN   - Level I node on a CAN4VSCP bus (125 kbit/s, nickname discovery)
    Wi-Fi - Level II node: VSCP link protocol, UDP, multicast and MQTT

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2012-2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#ifndef _PARIS_H_
#define _PARIS_H_

#include <stdint.h>

#include <vscp.h>
#include <vscp-firmware-helper.h>

#define PARIS_RELAYS 7 // Relay 0-6 (relay 1-7 in the manual)

// ---------------------------------------------------------------------------
//                           Registers (page 0)
// ---------------------------------------------------------------------------
// Same as on the CAN4VSCP Paris. 16-bit values are MSB first.
// [P] = saved in flash.

#define REG_ZONE                0  // Module zone [P]
#define REG_SUBZONE             1  // Module subzone [P]
#define REG_RELAY0_STATE        2  // Relay 0-6 state (2-8): 0 = off, 1 = on, write 2 = pulse. Not saved
#define REG_RELAY7_STATE        9  // Reserved (no relay 7), reads 0
#define REG_RELAY0_CONTROL      10 // Relay 0-6 control (10-16) [P]
#define REG_RELAY7_CONTROL      17 // Reserved [P]
#define REG_RELAY0_PULSE_TIME   18 // Relay 0-6 pulse time, seconds (18-31). 32-33 reserved [P]
#define REG_RELAY0_PROTECT_TIME 34 // Relay 0-6 protection time, seconds (34-47). 48-49 reserved [P]
#define REG_RELAY0_ZONE         50 // Relay 0-6 zone, subzone (50-63). 64-65 reserved [P]
#define REG_RELAY_ZONE_END      66 // First register after the relay zones
// ESP32 extensions (66-71 are not used on the CAN4VSCP Paris)
#define REG_TRANSPORT           66 // 0 = CAN, 1 = Wi-Fi. Used after a restart [P]
#define REG_EXT_END             67 // 67-71 reserved, read 0
#define REG_DM                  72 // Decision matrix (72-127) [P]
#define REG_COUNT               128

// Decision matrix (Level I rows: oaddr, flags, class mask, class filter,
// type mask, type filter, action, action parameter)
#define PARIS_DM_ROWS     7
#define PARIS_DM_ROW_SIZE 8

// Relay control register bits (10-16)
#define RELAY_CTRL_PULSE      0x01 // Pulse the relay (pulse time in 18-31)
#define RELAY_CTRL_ALARM      0x02 // Send an alarm when the protection timer turns the relay off
#define RELAY_CTRL_PROTECTION 0x04 // Protection timer enabled
#define RELAY_CTRL_ONEVENT    0x08 // Send On when the relay goes on
#define RELAY_CTRL_OFFEVENT   0x10 // Send Off when the relay goes off
#define RELAY_CTRL_STARTEVENT 0x20 // Send Start when the relay goes on
#define RELAY_CTRL_STOPEVENT  0x40 // Send Stop when the relay goes off
#define RELAY_CTRL_ENABLED    0x80 // Relay enabled

// Relay state register values (2-8)
#define RELAY_STATE_OFF   0
#define RELAY_STATE_ON    1
#define RELAY_STATE_PULSE 2 // Write only: start pulsing

// Transports (register 66)
#define PARIS_TRANSPORT_CAN  0
#define PARIS_TRANSPORT_WIFI 1

// Defaults (as on the CAN4VSCP Paris)
#define DEFAULT_RELAY_CTRL (RELAY_CTRL_ONEVENT | RELAY_CTRL_OFFEVENT | RELAY_CTRL_ENABLED)

// Decision matrix actions. The parameter is a bit array: bit 0 = relay 0 ...
#define PARIS_ACTION_NOOP    0  // No operation
#define PARIS_ACTION_ON      1  // Relays on
#define PARIS_ACTION_OFF     2  // Relays off
#define PARIS_ACTION_PULSE   3  // Start pulsing the relays
#define PARIS_ACTION_TOGGLE  4  // Toggle the relays
#define PARIS_ACTION_STATUS  10 // Send On/Off for the relays
#define PARIS_ACTION_DISABLE 16 // Disable the relays (control bit 7 cleared)

// Init button
#define PARIS_BUTTON_NICKNAME_MS  2500  // Hold this long: new nickname (CAN)
#define PARIS_BUTTON_TRANSPORT_MS 10000 // Hold this long: change transport and restart

// Registers are saved this long after the last change
#define PARIS_SAVE_DELAY_MS 1000u

// ---------------------------------------------------------------------------
//                                VSCP core
// ---------------------------------------------------------------------------

/*!
  Load the saved registers. Must be called first.
  @return The transport to use (PARIS_TRANSPORT_CAN or PARIS_TRANSPORT_WIFI)
*/
int
vscp_core_init(void);

/*!
  Start the VSCP node: set up the relays, LED and button and start the task
  that runs the VSCP firmware. All VSCP work (protocol, decision matrix,
  register access, relays) is done in that task; the transports give it the
  events they receive with vscp_core_post().

  @param guid GUID of the node
*/
void
vscp_core_start(const uint8_t *guid);

/*!
  Give an event received by a transport to the node.

  @param pev Event (allocated with vscp_fwhlp_newEvent). On success the node
             owns it and deletes it; on an error the caller still owns it.
  @return VSCP_ERROR_SUCCESS or VSCP_ERROR_FIFO_FULL
*/
int
vscp_core_post(vscp_event_t *pev);

/*!
  @return The GUID of the node (16 bytes)
*/
const uint8_t *
vscp_core_guid(void);

/*!
  Set the IPv4 address of the node (Wi-Fi). Zero when there is no address.

  @param addr IPv4 address in network byte order (esp_ip4_addr_t.addr)
*/
void
vscp_core_set_ip(uint32_t addr);

/*!
  Save pending register changes and restart the node (from the core task).
*/
void
vscp_core_request_restart(void);

/*!
  @return The time as a VSCP timestamp: nanoseconds since 1970 when the time
          is set (SNTP), else nanoseconds since the start.
*/
uint64_t
vscp_core_timestamp_ns(void);

// ---------------------------------------------------------------------------
//                     Transports (events from the node)
// ---------------------------------------------------------------------------

// Wi-Fi. Each one copies the event if it wants it; the caller keeps ownership.
void
link_server_send_event(const vscp_event_t *pev);
void
udp_transport_send_event(const vscp_event_t *pev);
void
mqtt_transport_send_event(const vscp_event_t *pev);

void
link_server_start(void);
void
udp_transport_start(void);
void
mqtt_transport_start(void);

// CAN (CAN4VSCP, Level I)

/*!
  Start the TWAI (CAN) controller at 125 kbit/s and the receive task.
  Received VSCP frames are given to the node with vscp_core_post().
  @return 0 on success
*/
int
can_transport_start(void);

/*!
  Send a Level I event as a CAN4VSCP frame.
  @param pev Event (class < 512, at most 8 data bytes). The nickname is taken
             from GUID[15].
  @return VSCP_ERROR_SUCCESS, VSCP_ERROR_PARAMETER for an event that can not
          be sent on CAN or VSCP_ERROR_TIMEOUT when the send queue is full.
*/
int
can_transport_send_event(const vscp_event_t *pev);

#endif // _PARIS_H_
