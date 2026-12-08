/*
  paris.c - VSCP Paris relay module for the ESP32: the node

  The VSCP firmware (vscp-firmware, vscp-firmware-level2.c) runs in one task,
  the VSCP core task. It runs as a Level I node when the transport is CAN
  (nickname discovery, CAN4VSCP frames) and as a Level II node when the
  transport is Wi-Fi. It handles the VSCP protocol (register read/write, ...)
  and this file does the Paris work:

   - seven relays, set by register writes (2-8) and the decision matrix
   - On/Off and Start/Stop events when a relay is set (control bits 3-6)
   - pulse trains: the relay changes every pulse time seconds (18-31)
   - protection timers: a relay that is on is turned off after the
     protection time (34-47), with an alarm if enabled
   - a zone and subzone for each relay (50-63), used in the events and
     checked by the decision matrix

  The decision matrix (registers 72-127, seven Level I rows) is run here and
  not by the vscp-firmware code, because on the Paris the zone and subzone
  checks are done for each relay with its own zone/subzone.

  Events from the transports come in through a queue (vscp_core_post) and
  events from the node are given to the active transport(s).

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2012-2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#include <stdint.h>
#include <string.h>
#include <sys/time.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <nvs.h>
#include <sdkconfig.h>

#include "vscp-compiler.h"
#include "vscp-projdefs.h"

#include <vscp-class.h>
#include <vscp-crc.h>
#include <vscp-firmware-helper.h>
#include <vscp-firmware-level2.h>
#include <vscp-type.h>
#include <vscp.h>

#include "paris.h"

static const char *TAG = "paris";

#define CORE_QUEUE_SIZE    32
#define CORE_TASK_STACK    8192
#define CORE_TASK_PRIORITY 5
#define CORE_LOOP_MS       5 // Longest wait for an event; also the button poll interval

#define NVS_NAMESPACE "paris"
#define NVS_KEY_REGS  "regs"
#define REGS_VERSION  1

#define NICKNAME_FREE 0xffff // No nickname (Level I nickname discovery)

#ifdef CONFIG_PARIS_RELAY_ACTIVE_HIGH
#define RELAY_LEVEL(on) ((on) ? 1 : 0)
#else
#define RELAY_LEVEL(on) ((on) ? 0 : 1)
#endif

// Saved registers. Page 0 is kept as it is read and written (16-bit values
// MSB first). The state registers (2-9) are not used here; they are read
// from the relays.
typedef struct {
  uint8_t version; // REGS_VERSION
  uint8_t reg[REG_COUNT];
  uint8_t user_id[5];
  uint16_t nickname;
} paris_regs_t;

static paris_regs_t s_regs;

// A relay. Only used by the core task.
typedef struct {
  uint8_t on;             // 1 = on
  uint8_t pulse_active;   // Pulse train running
  uint16_t pulse_timer;   // Seconds to the next pulse edge
  uint16_t protect_timer; // Seconds until the protection turns it off (0 = not running)
} relay_t;

static relay_t s_relay[PARIS_RELAYS];
static const int s_gpio[PARIS_RELAYS] = { CONFIG_PARIS_RELAY0_GPIO, CONFIG_PARIS_RELAY1_GPIO,
                                          CONFIG_PARIS_RELAY2_GPIO, CONFIG_PARIS_RELAY3_GPIO,
                                          CONFIG_PARIS_RELAY4_GPIO, CONFIG_PARIS_RELAY5_GPIO,
                                          CONFIG_PARIS_RELAY6_GPIO };

static int s_transport;
static QueueHandle_t s_queue;
static vscp_frmw2_firmware_context_t s_fw;

static int s_save_pending;   // Registers changed and not saved yet
static uint32_t s_save_time; // Time of the last change
static volatile int s_restart_requested;
static volatile uint32_t s_ip_addr; // IPv4 address, network byte order (set by the Wi-Fi code)

// ****************************************************************************
//                                  Helpers
// ****************************************************************************

static uint32_t
millis(void)
{
  return (uint32_t) (esp_timer_get_time() / 1000);
}

static uint16_t
get_u16(const uint8_t *p)
{
  return (uint16_t) ((p[0] << 8) | p[1]);
}

uint64_t
vscp_core_timestamp_ns(void)
{
  struct timeval tv;
  gettimeofday(&tv, NULL);
  if (tv.tv_sec > 1600000000) { // The time is set (SNTP)
    return (uint64_t) tv.tv_sec * 1000000000ull + (uint64_t) tv.tv_usec * 1000ull;
  }
  return (uint64_t) esp_timer_get_time() * 1000ull;
}

const uint8_t *
vscp_core_guid(void)
{
  return s_fw.guid;
}

void
vscp_core_set_ip(uint32_t addr)
{
  s_ip_addr = addr; // Copied to the firmware context by the core task
}

void
vscp_core_request_restart(void)
{
  s_restart_requested = 1;
}

int
vscp_core_post(vscp_event_t *pev)
{
  if (NULL == pev) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  if ((NULL == s_queue) || (pdTRUE != xQueueSend(s_queue, &pev, 0))) {
    return VSCP_ERROR_FIFO_FULL; // The caller still owns the event
  }
  return VSCP_ERROR_SUCCESS;
}

// * * * Register shortcuts * * *

static uint8_t
relay_ctrl(int i)
{
  return s_regs.reg[REG_RELAY0_CONTROL + i];
}

static int
relay_enabled(int i)
{
  return (relay_ctrl(i) & RELAY_CTRL_ENABLED) ? 1 : 0;
}

static uint16_t
pulse_time(int i)
{
  return get_u16(&s_regs.reg[REG_RELAY0_PULSE_TIME + 2 * i]);
}

static uint16_t
protect_time(int i)
{
  return get_u16(&s_regs.reg[REG_RELAY0_PROTECT_TIME + 2 * i]);
}

// Zone of a relay: its own, or the module zone when that is zero
static uint8_t
relay_zone(int i)
{
  uint8_t z = s_regs.reg[REG_RELAY0_ZONE + 2 * i];
  return z ? z : s_regs.reg[REG_ZONE];
}

// Subzone of a relay: its own, or the module subzone when that is zero
static uint8_t
relay_subzone(int i)
{
  uint8_t z = s_regs.reg[REG_RELAY0_ZONE + 2 * i + 1];
  return z ? z : s_regs.reg[REG_SUBZONE];
}

// ****************************************************************************
//                              Saved registers
// ****************************************************************************

static void
regs_defaults(void)
{
  uint16_t nickname = s_regs.nickname;
  uint8_t transport = s_regs.reg[REG_TRANSPORT];
  int keep          = (REGS_VERSION == s_regs.version); // Restore defaults keeps nickname and transport

  // As on the CAN4VSCP Paris: all zones zero, all relays enabled with On and
  // Off events, no pulse or protection time, decision matrix empty
  memset(&s_regs, 0, sizeof(s_regs));
  s_regs.version = REGS_VERSION;
  for (int i = 0; i < PARIS_RELAYS; i++) {
    s_regs.reg[REG_RELAY0_CONTROL + i] = DEFAULT_RELAY_CTRL;
  }

  if (keep) {
    s_regs.nickname            = nickname;
    s_regs.reg[REG_TRANSPORT] = transport;
  }
  else {
    s_regs.nickname = NICKNAME_FREE;
#ifdef CONFIG_PARIS_TRANSPORT_DEFAULT_WIFI
    s_regs.reg[REG_TRANSPORT] = PARIS_TRANSPORT_WIFI;
#else
    s_regs.reg[REG_TRANSPORT] = PARIS_TRANSPORT_CAN;
#endif
  }
}

static void
regs_load(void)
{
  nvs_handle_t h;
  size_t size = sizeof(s_regs);
  if ((ESP_OK == nvs_open(NVS_NAMESPACE, NVS_READONLY, &h))) {
    esp_err_t rv = nvs_get_blob(h, NVS_KEY_REGS, &s_regs, &size);
    nvs_close(h);
    if ((ESP_OK == rv) && (sizeof(s_regs) == size) && (REGS_VERSION == s_regs.version)) {
      return;
    }
  }
  ESP_LOGI(TAG, "No saved registers, using the defaults");
  memset(&s_regs, 0, sizeof(s_regs));
  regs_defaults();
}

static void
regs_save(void)
{
  nvs_handle_t h;
  s_save_pending = 0;
  if (ESP_OK != nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h)) {
    ESP_LOGE(TAG, "Failed to open NVS");
    return;
  }
  if ((ESP_OK != nvs_set_blob(h, NVS_KEY_REGS, &s_regs, sizeof(s_regs))) || (ESP_OK != nvs_commit(h))) {
    ESP_LOGE(TAG, "Failed to save the registers");
  }
  nvs_close(h);
}

// Saved a little later, so a burst of register writes is one save
static void
regs_changed(void)
{
  s_save_pending = 1;
  s_save_time    = millis();
}

// Copy the saved values the firmware keeps in its context
static void
regs_to_context(void)
{
  s_fw.zone    = s_regs.reg[REG_ZONE];
  s_fw.subzone = s_regs.reg[REG_SUBZONE];
  memcpy(s_fw.userId, s_regs.user_id, sizeof(s_fw.userId));
  s_fw.nickname = s_regs.nickname;
  if ((PARIS_TRANSPORT_WIFI == s_transport) && (NICKNAME_FREE == s_fw.nickname)) {
    // Level II has no nickname discovery; CLASS1.PROTOCOL register access uses this one
    s_fw.nickname = CONFIG_PARIS_WIFI_NICKNAME;
  }
}

// ****************************************************************************
//                                  Events
// ****************************************************************************

static int
send_event(uint16_t vscp_class, uint16_t vscp_type, uint8_t priority, const uint8_t *pdata, uint8_t size)
{
  vscp_event_t ev;
  memset(&ev, 0, sizeof(ev));

  // Not before the node has a nickname (Level I)
  if (FRMW2_STATE_ACTIVE != s_fw.state) {
    return VSCP_ERROR_NOT_SUPPORTED;
  }

  if (VSCP_ERROR_SUCCESS != vscp_frmw2_setup_event(&s_fw, &ev, size)) { // Header, GUID, time, data buffer
    return VSCP_ERROR_MEMORY;
  }
  ev.head       = (ev.head & ~VSCP_HEADER_PRIORITY_MASK) | (priority & VSCP_HEADER_PRIORITY_MASK);
  ev.vscp_class = vscp_class;
  ev.vscp_type  = vscp_type;
  if (size) {
    memcpy(ev.pdata, pdata, size);
  }
  int rv = s_fw.ops->send_event(&s_fw, &ev);
  free(ev.pdata);
  return rv;
}

// Event about a relay: index = relay, zone, subzone of the relay
static void
send_relay_event(int i, uint16_t vscp_class, uint8_t vscp_type)
{
  uint8_t data[3];
  data[0] = (uint8_t) i;
  data[1] = relay_zone(i);
  data[2] = relay_subzone(i);
  send_event(vscp_class,
             vscp_type,
             (VSCP_CLASS1_ALARM == vscp_class) ? VSCP_PRIORITY_HIGH : VSCP_PRIORITY_NORMAL,
             data,
             sizeof(data));
}

// On and Start (relay on) or Off and Stop (relay off), as enabled in the
// control register
static void
send_state_events(int i)
{
  uint8_t ctrl = relay_ctrl(i);
  if (s_relay[i].on) {
    if (ctrl & RELAY_CTRL_ONEVENT) {
      send_relay_event(i, VSCP_CLASS1_INFORMATION, VSCP_TYPE_INFORMATION_ON);
    }
    if (ctrl & RELAY_CTRL_STARTEVENT) {
      send_relay_event(i, VSCP_CLASS1_INFORMATION, VSCP_TYPE_INFORMATION_START);
    }
  }
  else {
    if (ctrl & RELAY_CTRL_OFFEVENT) {
      send_relay_event(i, VSCP_CLASS1_INFORMATION, VSCP_TYPE_INFORMATION_OFF);
    }
    if (ctrl & RELAY_CTRL_STOPEVENT) {
      send_relay_event(i, VSCP_CLASS1_INFORMATION, VSCP_TYPE_INFORMATION_STOP);
    }
  }
}

// ****************************************************************************
//                                   Relays
// ****************************************************************************

// Start the protection timer if it is enabled for the relay
static void
protect_reload(int i)
{
  s_relay[i].protect_timer = (relay_ctrl(i) & RELAY_CTRL_PROTECTION) ? protect_time(i) : 0;
}

/*
  Set a relay. Setting it on (again) restarts the protection timer.

  @param i Relay 0-6
  @param on 1 = on
  @param always Send the events also when the state does not change. As on the
                CAN4VSCP Paris, a register write or decision matrix action
                always confirms the state with events.
*/
static void
relay_set(int i, int on, int always)
{
  on          = on ? 1 : 0;
  int changed = (s_relay[i].on != on);

  s_relay[i].on = (uint8_t) on;
  gpio_set_level(s_gpio[i], RELAY_LEVEL(on));

  if (on) {
    protect_reload(i);
  }
  else {
    s_relay[i].protect_timer = 0;
  }

  if (changed || always) {
    send_state_events(i);
  }
}

// Start a pulse train: the relay starts off and changes every pulse time seconds
static void
pulse_start(int i)
{
  relay_set(i, 0, 0);
  s_relay[i].pulse_active = 1;
  s_relay[i].pulse_timer  = pulse_time(i);
}

// Stop a pulse train; the relay is left off
static void
pulse_stop(int i)
{
  s_relay[i].pulse_active = 0;
  s_relay[i].pulse_timer  = 0;
  relay_set(i, 0, 0);
}

// All relays off. Relays with the pulse bit set start pulsing, as on the
// CAN4VSCP Paris.
static void
relays_init(void)
{
  for (int i = 0; i < PARIS_RELAYS; i++) {
    memset(&s_relay[i], 0, sizeof(s_relay[i]));
    gpio_set_level(s_gpio[i], RELAY_LEVEL(0)); // Off before it is driven
    gpio_config_t io_conf = {
      .pin_bit_mask = 1ULL << s_gpio[i],
      .mode         = GPIO_MODE_INPUT_OUTPUT,
      .pull_up_en   = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(s_gpio[i], RELAY_LEVEL(0));

    if (relay_enabled(i) && (relay_ctrl(i) & RELAY_CTRL_PULSE)) {
      pulse_start(i);
    }
  }
}

// The control register of a relay was written
static void
relay_ctrl_changed(int i, uint8_t old)
{
  uint8_t val = relay_ctrl(i);

  // Disabled: off, so it can not be left on with no way to turn it off
  if (!(val & RELAY_CTRL_ENABLED)) {
    if (old & RELAY_CTRL_ENABLED) {
      pulse_stop(i);
    }
    return;
  }

  // Pulse bit: start the pulse train when it is set, stop it when it is cleared
  if ((val & RELAY_CTRL_PULSE) && !s_relay[i].pulse_active) {
    pulse_start(i);
  }
  else if (!(val & RELAY_CTRL_PULSE) && (old & RELAY_CTRL_PULSE) && s_relay[i].pulse_active) {
    pulse_stop(i);
  }

  // Protection timer: stop it, or start it for a relay that is on
  if (!(val & RELAY_CTRL_PROTECTION)) {
    s_relay[i].protect_timer = 0;
  }
  else if (s_relay[i].on && !(old & RELAY_CTRL_PROTECTION)) {
    protect_reload(i);
  }
}

// ****************************************************************************
//                              One second work
// ****************************************************************************

static void
one_second_work(void)
{
  for (int i = 0; i < PARIS_RELAYS; i++) {

    if (!relay_enabled(i)) {
      continue;
    }
    uint8_t ctrl = relay_ctrl(i);

    // * * * Protection timer: turn the relay off if it is not set on again in time * * *
    if (s_relay[i].on && (ctrl & RELAY_CTRL_PROTECTION) && s_relay[i].protect_timer) {
      if (0 == --s_relay[i].protect_timer) {
        ESP_LOGW(TAG, "Protection time for relay %d: relay off", i);
        s_relay[i].pulse_active = 0;
        relay_set(i, 0, 0);
        s_fw.alarm_status |= (uint8_t) (1u << i); // Alarm register bit = relay
        if (ctrl & RELAY_CTRL_ALARM) {
          send_relay_event(i, VSCP_CLASS1_ALARM, VSCP_TYPE_ALARM_ALARM);
        }
      }
    }

    // * * * Pulse train * * *
    if (s_relay[i].pulse_active) {
      uint16_t t = pulse_time(i);
      if (0 == t) {
        s_relay[i].pulse_timer = 0; // No pulse time (yet): the relay stays as it is
      }
      else if (0 == s_relay[i].pulse_timer) {
        s_relay[i].pulse_timer = t; // The pulse time was set after the start
      }
      else if (0 == --s_relay[i].pulse_timer) {
        relay_set(i, !s_relay[i].on, 0);
        s_relay[i].pulse_timer = t;
      }
    }
  }
}

// ****************************************************************************
//                              Decision matrix
// ****************************************************************************

/*
  Zone/subzone check of a decision matrix row, for one relay. The event must
  have the zone (data byte 1) and subzone (data byte 2) of the relay, or 255
  (all zones).
*/
static int
relay_zone_match(int i, uint8_t flags, const uint8_t *pdata, uint16_t size)
{
  if (flags & VSCP_LEVEL1_DM_FLAG_CHECK_ZONE) {
    if ((size < 2) || ((255 != pdata[1]) && (pdata[1] != relay_zone(i)))) {
      return 0;
    }
  }
  if (flags & VSCP_LEVEL1_DM_FLAG_CHECK_SUBZONE) {
    if ((size < 3) || ((255 != pdata[2]) && (pdata[2] != relay_subzone(i)))) {
      return 0;
    }
  }
  return 1;
}

// Do an action for the relays in the bit array 'relays'
static void
dm_action(uint8_t action, uint8_t relays, uint8_t flags, const uint8_t *pdata, uint16_t size)
{
  if (PARIS_ACTION_NOOP == action) {
    return;
  }

  for (int i = 0; i < PARIS_RELAYS; i++) {

    if (!(relays & (1u << i)) || !relay_zone_match(i, flags, pdata, size)) {
      continue;
    }

    if (PARIS_ACTION_DISABLE == action) {
      if (relay_enabled(i)) {
        ESP_LOGI(TAG, "Decision matrix: relay %d disabled", i);
        s_regs.reg[REG_RELAY0_CONTROL + i] &= (uint8_t) ~RELAY_CTRL_ENABLED;
        pulse_stop(i);
        regs_changed();
      }
      continue;
    }

    // The other actions are for enabled relays
    if (!relay_enabled(i)) {
      continue;
    }

    ESP_LOGI(TAG, "Decision matrix action %d relay %d", action, i);

    switch (action) {
      case PARIS_ACTION_ON:
        s_relay[i].pulse_active = 0;
        relay_set(i, 1, 1);
        break;
      case PARIS_ACTION_OFF:
        s_relay[i].pulse_active = 0;
        relay_set(i, 0, 1);
        break;
      case PARIS_ACTION_PULSE:
        pulse_start(i);
        break;
      case PARIS_ACTION_TOGGLE:
        s_relay[i].pulse_active = 0;
        relay_set(i, !s_relay[i].on, 1);
        break;
      case PARIS_ACTION_STATUS:
        send_relay_event(i,
                         VSCP_CLASS1_INFORMATION,
                         s_relay[i].on ? VSCP_TYPE_INFORMATION_ON : VSCP_TYPE_INFORMATION_OFF);
        break;
      default:
        break; // Unknown actions do nothing
    }
  }
}

/*
  Run an event through the decision matrix (seven Level I rows at register
  72). Level II events in CLASS2.LEVEL1 (512-1023, 16 bytes of GUID first in
  the data) are taken as the Level I event they carry.
*/
static void
dm_feed(const vscp_event_t *pev)
{
  if ((NULL == pev) || (FRMW2_STATE_ACTIVE != s_fw.state)) {
    return;
  }

  uint16_t vscp_class  = pev->vscp_class;
  const uint8_t *pdata = pev->pdata;
  uint16_t size        = pev->sizeData;

  if ((vscp_class >= VSCP_CLASS2_LEVEL1_PROTOCOL) && (vscp_class < VSCP_CLASS2_PROTOCOL)) {
    if ((size < 16) || (NULL == pdata)) {
      return;
    }
    vscp_class -= VSCP_CLASS2_LEVEL1_PROTOCOL;
    pdata += 16;
    size -= 16;
  }
  else if (vscp_class >= VSCP_CLASS2_LEVEL1_PROTOCOL) {
    return; // Level II classes can not be matched by Level I rows
  }

  // Protocol events are not for the decision matrix
  if (VSCP_CLASS1_PROTOCOL == vscp_class) {
    return;
  }
  if ((size > 0) && (NULL == pdata)) {
    return;
  }

  for (int row = 0; row < PARIS_DM_ROWS; row++) {
    const uint8_t *p = &s_regs.reg[REG_DM + row * PARIS_DM_ROW_SIZE];
    uint8_t flags    = p[VSCP_LEVEL1_DM_POS_FLAGS];

    if (!(flags & VSCP_LEVEL1_DM_FLAG_ENABLED)) {
      continue;
    }
    // Originating address: the nickname of the sender (GUID LSB)
    if ((flags & VSCP_LEVEL1_DM_FLAG_CHECK_OADDR) && (pev->GUID[15] != p[VSCP_LEVEL1_DM_POS_OADDR])) {
      continue;
    }

    uint16_t class_mask =
      (uint16_t) (p[VSCP_LEVEL1_DM_POS_CLASSMASK] | ((flags & VSCP_LEVEL1_DM_FLAG_CLASS_MASK) ? 0x100 : 0));
    uint16_t class_filter =
      (uint16_t) (p[VSCP_LEVEL1_DM_POS_CLASSFILTER] | ((flags & VSCP_LEVEL1_DM_FLAG_CLASS_FILTER) ? 0x100 : 0));
    uint8_t type_mask   = p[VSCP_LEVEL1_DM_POS_TYPEMASK];
    uint8_t type_filter = p[VSCP_LEVEL1_DM_POS_TYPEFILTER];

    if (((class_filter ^ vscp_class) & class_mask) || ((type_filter ^ (pev->vscp_type & 0xff)) & type_mask)) {
      continue;
    }

    dm_action(p[VSCP_LEVEL1_DM_POS_ACTION], p[VSCP_LEVEL1_DM_POS_ACTIONPARAM], flags, pdata, size);
  }
}

// ****************************************************************************
//                         Status LED and init button
// ****************************************************************************

static void
led_set(int on)
{
#if CONFIG_PARIS_STATUS_LED_GPIO >= 0
#ifdef CONFIG_PARIS_STATUS_LED_ACTIVE_HIGH
  gpio_set_level(CONFIG_PARIS_STATUS_LED_GPIO, on ? 1 : 0);
#else
  gpio_set_level(CONFIG_PARIS_STATUS_LED_GPIO, on ? 0 : 1);
#endif
#else
  (void) on;
#endif
}

static void
led_work(int button_long)
{
  uint32_t now = millis();
  uint32_t period;

  if (button_long) {
    period = 50; // The button has been held long enough to change transport
  }
  else if (PARIS_TRANSPORT_CAN == s_transport) {
    if (FRMW2_STATE_ACTIVE == s_fw.state) {
      led_set(1);
      return;
    }
    if (FRMW2_STATE_ERROR == s_fw.state) {
      led_set(0);
      return;
    }
    period = 100; // Nickname discovery
  }
  else {
    if (s_ip_addr) {
      led_set(1);
      return;
    }
    period = 500; // Connecting to Wi-Fi
  }
  led_set((now / period) & 1);
}

// Restart with the other transport
static void
toggle_transport(void)
{
  s_regs.reg[REG_TRANSPORT] =
    (PARIS_TRANSPORT_CAN == s_regs.reg[REG_TRANSPORT]) ? PARIS_TRANSPORT_WIFI : PARIS_TRANSPORT_CAN;
  ESP_LOGW(TAG, "Transport changed to %s", (PARIS_TRANSPORT_CAN == s_regs.reg[REG_TRANSPORT]) ? "CAN" : "Wi-Fi");
  regs_changed();
  vscp_core_request_restart();
}

// Polled and debounced. Pressed = low.
static int
button_work(void)
{
  static int stable = 0, last = 0, count = 0;
  static uint32_t pressed_at = 0;

  int pressed = (0 == gpio_get_level(CONFIG_PARIS_INIT_BUTTON_GPIO));
  if (pressed != last) {
    last  = pressed;
    count = 0;
  }
  else if ((pressed != stable) && (++count >= 3)) {
    stable = pressed;
    if (pressed) {
      pressed_at = millis();
    }
    else {
      uint32_t held = millis() - pressed_at;
      if (held >= PARIS_BUTTON_TRANSPORT_MS) {
        toggle_transport();
      }
      else if (held >= PARIS_BUTTON_NICKNAME_MS) {
        if (PARIS_TRANSPORT_CAN == s_transport) {
          // As on the CAN4VSCP modules: drop the nickname and find a new one
          ESP_LOGI(TAG, "Init button: new nickname discovery");
          s_fw.nickname = NICKNAME_FREE;
          vscp_frmw2_init(&s_fw);
        }
        else {
          ESP_LOGI(TAG, "Init button: no nickname discovery on Wi-Fi");
        }
      }
    }
  }
  return stable && ((millis() - pressed_at) >= PARIS_BUTTON_TRANSPORT_MS);
}

// ****************************************************************************
//                         Level II firmware callbacks
// ****************************************************************************

static uint32_t
cb_get_milliseconds(vscp_frmw2_firmware_context_t *pctx)
{
  return millis();
}

static uint64_t
cb_get_timestamp(vscp_frmw2_firmware_context_t *pctx)
{
  return (uint64_t) esp_timer_get_time(); // Microseconds (used for short delays)
}

// An event from the node: give it to the transport(s) (they copy it)
static int
cb_send_event(vscp_frmw2_firmware_context_t *pctx, vscp_event_t *pev)
{
  if (NULL == pev) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  if (PARIS_TRANSPORT_CAN == s_transport) {
    return can_transport_send_event(pev);
  }
  link_server_send_event(pev);
  udp_transport_send_event(pev);
  mqtt_transport_send_event(pev);
  return VSCP_ERROR_SUCCESS;
}

// Not used: the decision matrix is run by dm_feed (pDm is NULL in the context)
static int
cb_dm_action(vscp_frmw2_firmware_context_t *pctx, const vscp_event_t *pev, uint8_t action, const uint8_t *pparam)
{
  return VSCP_ERROR_SUCCESS;
}

static int
cb_segment_ctrl_heartbeat(vscp_frmw2_firmware_context_t *pctx, uint16_t segcrc, uint32_t time)
{
  return VSCP_ERROR_SUCCESS; // Not used on this node
}

static int
cb_report_events_of_interest(vscp_frmw2_firmware_context_t *pctx)
{
  return VSCP_ERROR_SUCCESS; // Interested in all events
}

static int
cb_set_event_time(vscp_frmw2_firmware_context_t *pctx, vscp_event_t *pev)
{
  if (NULL == pev) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  pev->head |= VSCP_HEADER16_FRAME_VERSION_UNIX_NS;
  pev->timestamp_ns = vscp_core_timestamp_ns();
  return VSCP_ERROR_SUCCESS;
}

static int
cb_get_ip_addr(vscp_frmw2_firmware_context_t *pctx, uint8_t *ip, uint8_t size)
{
  if ((NULL == ip) || (size < 4)) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  memset(ip, 0, size);
  uint32_t addr = s_ip_addr;
  memcpy(ip, &addr, 4); // Network byte order
  return addr ? VSCP_ERROR_SUCCESS : VSCP_ERROR_ERROR;
}

// Level II clients can also use a flat address: page * 256 + register
static void
reg_address(uint16_t *ppage, uint32_t *preg)
{
  if (*preg > 0xff) {
    *ppage = (uint16_t) (*preg >> 8);
    *preg &= 0xff;
  }
}

static int
cb_read_reg(vscp_frmw2_firmware_context_t *pctx, uint16_t page, uint32_t reg, uint8_t *pval)
{
  if (NULL == pval) {
    return VSCP_ERROR_INVALID_POINTER;
  }
  reg_address(&page, &reg);
  *pval = 0;

  if ((0 != page) || (reg >= REG_COUNT)) {
    return VSCP_ERROR_INDEX_OOB;
  }

  if ((reg >= REG_RELAY0_STATE) && (reg < REG_RELAY0_STATE + PARIS_RELAYS)) {
    *pval = s_relay[reg - REG_RELAY0_STATE].on;
  }
  else if ((REG_RELAY7_STATE == reg) || ((reg >= REG_EXT_END) && (reg < REG_DM))) {
    *pval = 0; // Reserved
  }
  else {
    *pval = s_regs.reg[reg];
  }
  return VSCP_ERROR_SUCCESS;
}

static int
cb_write_reg(vscp_frmw2_firmware_context_t *pctx, uint16_t page, uint32_t reg, uint8_t val)
{
  reg_address(&page, &reg);

  if ((0 != page) || (reg >= REG_COUNT)) {
    return VSCP_ERROR_INDEX_OOB;
  }

  if (REG_ZONE == reg) {
    s_regs.reg[reg] = pctx->zone = val;
  }
  else if (REG_SUBZONE == reg) {
    s_regs.reg[reg] = pctx->subzone = val;
  }
  else if ((reg >= REG_RELAY0_STATE) && (reg < REG_RELAY0_STATE + PARIS_RELAYS)) {
    // Relay state: 0 = off, 1 = on, 2 = start pulsing. Only for enabled relays.
    int i = reg - REG_RELAY0_STATE;
    if (!relay_enabled(i)) {
      return VSCP_ERROR_PARAMETER;
    }
    if (RELAY_STATE_PULSE == val) {
      pulse_start(i);
    }
    else if (val <= RELAY_STATE_ON) {
      s_relay[i].pulse_active = 0; // A write ends a pulse train
      relay_set(i, val, 1);
    }
    else {
      return VSCP_ERROR_PARAMETER;
    }
    return VSCP_ERROR_SUCCESS; // Not saved
  }
  else if ((REG_RELAY7_STATE == reg) || ((reg >= REG_EXT_END) && (reg < REG_DM))) {
    return VSCP_ERROR_PARAMETER; // Reserved, read only
  }
  else if ((reg >= REG_RELAY0_CONTROL) && (reg < REG_RELAY0_CONTROL + PARIS_RELAYS)) {
    uint8_t old     = s_regs.reg[reg];
    s_regs.reg[reg] = val;
    relay_ctrl_changed(reg - REG_RELAY0_CONTROL, old);
  }
  else if ((reg >= REG_RELAY0_PULSE_TIME) && (reg < REG_RELAY0_PULSE_TIME + 2 * PARIS_RELAYS)) {
    s_regs.reg[reg] = val;
    // New pulse time: do not wait out a longer old one
    int i = (reg - REG_RELAY0_PULSE_TIME) / 2;
    if (s_relay[i].pulse_active && (s_relay[i].pulse_timer > pulse_time(i))) {
      s_relay[i].pulse_timer = pulse_time(i);
    }
  }
  else if ((reg >= REG_RELAY0_PROTECT_TIME) && (reg < REG_RELAY0_PROTECT_TIME + 2 * PARIS_RELAYS)) {
    s_regs.reg[reg] = val;
    // New protection time: restart the timer of a relay that is on
    int i = (reg - REG_RELAY0_PROTECT_TIME) / 2;
    if (s_relay[i].on) {
      protect_reload(i);
    }
  }
  else if (REG_TRANSPORT == reg) {
    if (val > PARIS_TRANSPORT_WIFI) {
      return VSCP_ERROR_PARAMETER;
    }
    s_regs.reg[reg] = val; // Used after the next restart
  }
  else {
    // Relay zones/subzones, decision matrix and the reserved registers for a
    // relay 7 (17, 32-33, 48-49, 64-65), which are kept as on the CAN4VSCP Paris
    s_regs.reg[reg] = val;
  }
  regs_changed();
  return VSCP_ERROR_SUCCESS;
}

// The firmware keeps the user id and nickname in its context; save them
static int
cb_stdreg_change(vscp_frmw2_firmware_context_t *pctx, uint32_t stdreg)
{
  if (VSCP_STD_REGISTER_USER_ID == stdreg) {
    memcpy(s_regs.user_id, pctx->userId, sizeof(s_regs.user_id));
    regs_changed();
  }
  else if ((VSCP_STD_REGISTER_NICKNAME_ID_LSB == stdreg) || (VSCP_STD_REGISTER_NICKNAME_ID_MSB == stdreg)) {
    s_regs.nickname = pctx->nickname;
    regs_changed();
  }
  return VSCP_ERROR_SUCCESS;
}

static int
cb_restore_defaults(vscp_frmw2_firmware_context_t *pctx)
{
  ESP_LOGI(TAG, "Restoring the defaults");
  regs_defaults(); // Keeps nickname and transport
  pctx->zone    = s_regs.reg[REG_ZONE];
  pctx->subzone = s_regs.reg[REG_SUBZONE];
  memcpy(pctx->userId, s_regs.user_id, sizeof(pctx->userId));
  for (int i = 0; i < PARIS_RELAYS; i++) {
    pulse_stop(i); // Off, with events for relays that were on
  }
  relays_init();
  regs_changed();
  return VSCP_ERROR_SUCCESS;
}

static void
cb_enter_bootloader(vscp_frmw2_firmware_context_t *pctx)
{
  // No VSCP bootloader. Firmware is updated over USB/serial (idf.py flash).
}

static void
cb_reset(vscp_frmw2_firmware_context_t *pctx)
{
  vscp_core_request_restart();
}

static void
cb_feed_watchdog(vscp_frmw2_firmware_context_t *pctx)
{
  vTaskDelay(1); // Long waits in the firmware (drop nickname delay) must not starve the idle task
}

static const vscp_frmw2_ops_t s_fw_ops = {
  .get_milliseconds          = cb_get_milliseconds,
  .get_timestamp             = cb_get_timestamp,
  .send_event                = cb_send_event,
  .dm_action                 = cb_dm_action,
  .segment_ctrl_heartbeat    = cb_segment_ctrl_heartbeat,
  .report_events_of_interest = cb_report_events_of_interest,
  .set_event_time            = cb_set_event_time,
  .get_ip_addr               = cb_get_ip_addr,
  .read_reg                  = cb_read_reg,
  .write_reg                 = cb_write_reg,
  .stdreg_change             = cb_stdreg_change,
  .restore_defaults          = cb_restore_defaults,
  .enter_bootloader          = cb_enter_bootloader,
  .reset                     = cb_reset,
  .feed_watchdog             = cb_feed_watchdog,
};

// ****************************************************************************
//                                 Core task
// ****************************************************************************

static void
core_task(void *arg)
{
  uint32_t ip          = 0;
  uint32_t last_second = millis();

  for (;;) {
    // IP address for the capabilities event: IPv4 in the first four bytes,
    // MSB first, the rest zero (as the VSCP daemon does)
    if (ip != s_ip_addr) {
      ip = s_ip_addr;
      memset(s_fw.ipaddr, 0, sizeof(s_fw.ipaddr));
      memcpy(s_fw.ipaddr, (const void *) &ip, 4); // Network byte order is MSB first
    }

    vscp_event_t *pev = NULL;
    if (pdTRUE == xQueueReceive(s_queue, &pev, pdMS_TO_TICKS(CORE_LOOP_MS))) {
      // Protocol events (register read/write, ...) and nickname discovery
      vscp_frmw2_work(&s_fw, pev);
      // The Paris decision matrix
      dm_feed(pev);
      vscp_fwhlp_deleteEvent(&pev);
    }
    else {
      vscp_frmw2_work(&s_fw, NULL); // Nickname discovery timing, heartbeat and capabilities
    }

    // The firmware can change the nickname without telling (drop nickname)
    if ((PARIS_TRANSPORT_CAN == s_transport) && (s_fw.nickname != s_regs.nickname)) {
      s_regs.nickname = s_fw.nickname;
      regs_changed();
    }
    // On Wi-Fi a dropped nickname is never found again: take the saved or
    // configured one back, so CLASS1.PROTOCOL register access keeps working
    if ((PARIS_TRANSPORT_WIFI == s_transport) && (NICKNAME_FREE == s_fw.nickname)) {
      regs_to_context();
    }

    led_work(button_work());

    if ((millis() - last_second) >= 1000) {
      last_second += 1000;
      one_second_work();
    }

    // * * * Save changed registers * * *
    if (s_save_pending && ((millis() - s_save_time) >= PARIS_SAVE_DELAY_MS)) {
      regs_save();
    }

    if (s_restart_requested) {
      if (s_save_pending) {
        regs_save();
      }
      ESP_LOGI(TAG, "Restarting");
      vTaskDelay(pdMS_TO_TICKS(200)); // Let replies go out
      esp_restart();
    }
  }
}

int
vscp_core_init(void)
{
  regs_load();
  s_transport = (PARIS_TRANSPORT_WIFI == s_regs.reg[REG_TRANSPORT]) ? PARIS_TRANSPORT_WIFI : PARIS_TRANSPORT_CAN;
  return s_transport;
}

void
vscp_core_start(const uint8_t *guid)
{
  // Status LED
#if CONFIG_PARIS_STATUS_LED_GPIO >= 0
  gpio_reset_pin(CONFIG_PARIS_STATUS_LED_GPIO);
  gpio_set_direction(CONFIG_PARIS_STATUS_LED_GPIO, GPIO_MODE_OUTPUT);
  led_set(0);
#endif

  // Init button (pressed = low)
  gpio_reset_pin(CONFIG_PARIS_INIT_BUTTON_GPIO);
  gpio_set_direction(CONFIG_PARIS_INIT_BUTTON_GPIO, GPIO_MODE_INPUT);
  gpio_set_pull_mode(CONFIG_PARIS_INIT_BUTTON_GPIO, GPIO_PULLUP_ONLY);

  // VSCP firmware: Level I on CAN, Level II on Wi-Fi
  memset(&s_fw, 0, sizeof(s_fw));
  s_fw.level                  = (PARIS_TRANSPORT_CAN == s_transport) ? VSCP_LEVEL1 : VSCP_LEVEL2;
  s_fw.state                  = FRMW2_STATE_NONE;
  s_fw.probe_timeout          = VSCP_FRMW2_UNASSIGNED;
  s_fw.probe_timeout_count    = VSCP_FRMW2_UNASSIGNED;
  s_fw.bEnableErrorReporting  = 1;
  s_fw.bInterestedInAllEvents = 1;
  s_fw.bDmLevel1Rows          = 1; // Level I (8 byte) decision matrix rows, as in the MDF
  s_fw.interval_heartbeat     = 60000;
  s_fw.interval_caps          = 60000;
  // The decision matrix is run by dm_feed (zone checks per relay). The
  // firmware only reports where it is (GET_MATRIX_INFO): 7 rows at register 72.
  s_fw.pDm                        = NULL;
  s_fw.nDmRows                    = PARIS_DM_ROWS;
  s_fw.sizeDmRow                  = PARIS_DM_ROW_SIZE;
  s_fw.regOffsetDm                = REG_DM;
  s_fw.pageDm                     = 0;
  s_fw.high_end_srv_port          = 9598;
  s_fw.vscp_major_version         = 1;
  s_fw.vscp_minor_version         = 6;
  s_fw.manufacturerId             = 0;
  s_fw.manufacturerSubId          = 0;
  s_fw.firmware_major_version     = THIS_FIRMWARE_MAJOR_VERSION;
  s_fw.firmware_minor_version     = THIS_FIRMWARE_MINOR_VERSION;
  s_fw.firmware_sub_minor_version = THIS_FIRMWARE_RELEASE_VERSION;
  s_fw.bootloader_algorithm       = VSCP_BOOTLOADER_NONE15; // No bootloader (0xff)
  s_fw.standard_device_family     = 0;
  s_fw.standard_device_type       = 0;
  s_fw.firmware_device_code       = 0;
  memcpy(s_fw.guid, guid, 16);
  // Up to 32 characters, zero filled (not terminated when it is 32 long)
  size_t url_len = strlen(CONFIG_PARIS_MDF_URL);
  memcpy(s_fw.mdfurl, CONFIG_PARIS_MDF_URL, (url_len < sizeof(s_fw.mdfurl)) ? url_len : sizeof(s_fw.mdfurl));
  strncpy((char *) s_fw.deviceName, THIS_FIRMWARE_DEVICE_NAME, sizeof(s_fw.deviceName) - 1);
  s_fw.ops = &s_fw_ops;
  regs_to_context();

  // Relays (after the firmware context: pulse_start may try to send events)
  relays_init();

  crcInit(); // Frame CRCs (UDP/multicast)

  s_queue = xQueueCreate(CORE_QUEUE_SIZE, sizeof(vscp_event_t *));
  if (VSCP_ERROR_SUCCESS != vscp_frmw2_init(&s_fw)) {
    ESP_LOGE(TAG, "Failed to start the VSCP firmware");
  }
  ESP_LOGI(TAG,
           "VSCP %s node, nickname 0x%04x",
           (PARIS_TRANSPORT_CAN == s_transport) ? "Level I (CAN)" : "Level II (Wi-Fi)",
           s_fw.nickname);
  xTaskCreate(core_task, "vscp-core", CORE_TASK_STACK, NULL, CORE_TASK_PRIORITY, NULL);
}
