// Host test of paris.c: register map, relay behaviour, events, decision matrix.
#include "paris.c"

#include <stdio.h>
#include <stdlib.h>

// ---------------------------------------------------------------- stubs
static int g_level[64];
static int64_t g_now_us = 1000000;
int gpio_set_level(int p, int l) { g_level[p] = l; return 0; }
int gpio_get_level(int p) { return (p == CONFIG_PARIS_INIT_BUTTON_GPIO) ? 1 : g_level[p]; }
int gpio_config(const gpio_config_t *c) { return 0; }
int gpio_reset_pin(int p) { return 0; }
int gpio_set_direction(int p, int m) { return 0; }
int gpio_set_pull_mode(int p, int m) { return 0; }
int64_t esp_timer_get_time(void) { return g_now_us; }
void esp_restart(void) {}
QueueHandle_t xQueueCreate(int n, int sz) { return (void *) 1; }
BaseType_t xQueueSend(QueueHandle_t q, const void *p, TickType_t t) { return pdFALSE; }
BaseType_t xQueueReceive(QueueHandle_t q, void *p, TickType_t t) { return pdFALSE; }
int xTaskCreate(void (*f)(void *), const char *n, int s, void *a, int p, void *h) { return 1; }
void vTaskDelay(TickType_t t) {}
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h) { return 1; }
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *v, size_t *len) { return 1; }
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t len) { return 0; }
esp_err_t nvs_commit(nvs_handle_t h) { return 0; }
void nvs_close(nvs_handle_t h) {}

typedef struct { uint16_t cls, type; uint8_t n; uint8_t d[8]; } rec_t;
static rec_t g_ev[64];
static int g_nev;
void link_server_send_event(const vscp_event_t *pev)
{
  rec_t *r = &g_ev[g_nev++ % 64];
  r->cls = pev->vscp_class; r->type = pev->vscp_type; r->n = (uint8_t) pev->sizeData;
  memcpy(r->d, pev->pdata, pev->sizeData > 8 ? 8 : pev->sizeData);
}
void udp_transport_send_event(const vscp_event_t *pev) {}
void mqtt_transport_send_event(const vscp_event_t *pev) {}
int can_transport_send_event(const vscp_event_t *pev) { link_server_send_event(pev); return 0; }

// ---------------------------------------------------------------- helpers
static int g_fail, g_pass;
#define CHECK(c, ...) do { if (c) g_pass++; else { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void clear(void) { g_nev = 0; }
static int count(uint16_t cls, uint16_t type) { int n = 0; for (int i = 0; i < g_nev; i++) if (g_ev[i].cls == cls && g_ev[i].type == type) n++; return n; }
static const rec_t *find(uint16_t cls, uint16_t type) { for (int i = 0; i < g_nev; i++) if (g_ev[i].cls == cls && g_ev[i].type == type) return &g_ev[i]; return NULL; }
static uint8_t rd(uint32_t reg) { uint8_t v = 0xaa; cb_read_reg(&s_fw, 0, reg, &v); return v; }
static int wr(uint32_t reg, uint8_t v) { return cb_write_reg(&s_fw, 0, reg, v); }
static int relay_gpio(int i) { return g_level[s_gpio[i]]; }
static void seconds(int n) { for (int i = 0; i < n; i++) { g_now_us += 1000000; one_second_work(); } }

// Event from another node, nickname 'oaddr'
static void feed(uint16_t cls, uint8_t type, uint8_t oaddr, int n, const uint8_t *d)
{
  vscp_event_t ev; memset(&ev, 0, sizeof(ev));
  uint8_t buf[64]; if (n) memcpy(buf, d, n);
  ev.vscp_class = cls; ev.vscp_type = type; ev.sizeData = (uint16_t) n; ev.pdata = n ? buf : NULL;
  ev.GUID[15] = oaddr;
  dm_feed(&ev);
}

static void dm_row(int row, uint8_t oaddr, uint8_t flags, uint8_t cmask, uint8_t cfilt, uint8_t tmask, uint8_t tfilt, uint8_t action, uint8_t param)
{
  uint8_t r[8] = { oaddr, flags, cmask, cfilt, tmask, tfilt, action, param };
  for (int i = 0; i < 8; i++) wr(REG_DM + 8 * row + i, r[i]);
}

int main(void)
{
  uint8_t guid[16] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe, 1, 2, 3, 4, 5, 6, 0, 0 };
  CHECK(PARIS_TRANSPORT_WIFI == vscp_core_init(), "transport");
  vscp_core_start(guid);
  CHECK(FRMW2_STATE_ACTIVE == s_fw.state, "state %d", s_fw.state);

  printf("* Defaults and register map\n");
  for (int i = 0; i < 7; i++) CHECK(0x98 == rd(10 + i), "ctrl %d = %02x", i, rd(10 + i));
  CHECK(0 == rd(17), "reg 17");
  for (int r = 2; r <= 9; r++) CHECK(0 == rd(r), "state reg %d", r);
  CHECK(1 == rd(66), "transport reg");
  CHECK(VSCP_ERROR_INDEX_OOB == cb_read_reg(&s_fw, 1, 0, (uint8_t[1]){0}), "page 1 OOB");
  CHECK(VSCP_ERROR_PARAMETER == wr(9, 1), "reg 9 read only");
  CHECK(VSCP_ERROR_PARAMETER == wr(67, 1) && 0 == rd(67), "reg 67 reserved");
  CHECK(VSCP_ERROR_PARAMETER == wr(66, 2), "transport range");
  CHECK(VSCP_ERROR_SUCCESS == wr(32, 0x12) && 0x12 == rd(32), "reserved relay 7 pulse reg stored");
  CHECK(VSCP_ERROR_SUCCESS == wr(127, 0x55) && 0x55 == rd(127), "last DM reg");
  wr(127, 0);
  CHECK(7 == s_fw.nDmRows && 72 == s_fw.regOffsetDm && NULL == s_fw.pDm, "DM info");

  printf("* State register writes\n");
  clear();
  CHECK(VSCP_ERROR_SUCCESS == wr(2, 1), "write on");
  CHECK(1 == rd(2) && 1 == relay_gpio(0), "relay 0 on");
  CHECK(1 == count(20, 3) && 0 == count(20, 25), "On event only (default ctrl), n=%d", g_nev);
  const rec_t *e = find(20, 3);
  CHECK(e && 3 == e->n && 0 == e->d[0] && 0 == e->d[1] && 0 == e->d[2], "On data");
  clear(); wr(2, 1);
  CHECK(1 == count(20, 3), "On confirmed again on a repeated write");
  clear(); wr(2, 0);
  CHECK(0 == rd(2) && 0 == relay_gpio(0) && 1 == count(20, 4), "off + Off event");
  CHECK(VSCP_ERROR_PARAMETER == wr(2, 3), "value 3 refused");

  printf("* Start/Stop events and zone fallback\n");
  wr(0, 5); wr(1, 6);              // Module zone 5, subzone 6
  wr(50 + 2 * 1 + 1, 7);           // Relay 1 subzone 7, zone 0 -> module zone
  wr(11, 0x80 | 0x08 | 0x10 | 0x20 | 0x40);
  clear(); wr(3, 1);
  e = find(20, 3);
  CHECK(e && 1 == e->d[0] && 5 == e->d[1] && 7 == e->d[2], "zone fallback %d %d %d", e ? e->d[0] : -1, e ? e->d[1] : -1, e ? e->d[2] : -1);
  CHECK(1 == count(20, 25), "Start event");
  clear(); wr(3, 0);
  CHECK(1 == count(20, 4) && 1 == count(20, 24), "Off + Stop");

  printf("* Disabled relay\n");
  wr(14, 0x18);                     // Relay 4 disabled
  CHECK(VSCP_ERROR_PARAMETER == wr(6, 1) && 0 == rd(6), "disabled relay can not be set");
  wr(14, 0x98);

  printf("* Protection timer\n");
  wr(13, 0x80 | 0x04 | 0x02 | 0x18); // Relay 3: protection + alarm
  wr(34 + 6, 0); wr(34 + 7, 3);      // 3 s
  s_fw.alarm_status = 0;
  wr(5, 1);
  seconds(2);
  CHECK(1 == rd(5), "still on after 2 s");
  wr(5, 1);                          // Set again: restarts the timer
  seconds(2);
  CHECK(1 == rd(5), "still on, timer restarted");
  clear(); seconds(1);
  CHECK(0 == rd(5) && 0 == relay_gpio(3), "off after protection time");
  CHECK(1 == count(1, 2) && 1 == count(20, 4), "alarm + Off");
  e = find(1, 2);
  CHECK(e && 3 == e->d[0], "alarm index");
  CHECK(0x08 == s_fw.alarm_status, "alarm bit 3: %02x", s_fw.alarm_status);
  clear(); seconds(5);
  CHECK(0 == g_nev, "no alarm while off");

  printf("* Pulse train\n");
  wr(18 + 8, 0); wr(18 + 9, 2);      // Relay 4: 2 s
  clear(); wr(6, 2);                 // Start pulsing
  CHECK(0 == rd(6) && s_relay[4].pulse_active, "pulse starts off");
  seconds(1); CHECK(0 == rd(6), "off after 1 s");
  seconds(1); CHECK(1 == rd(6), "on after 2 s");
  seconds(2); CHECK(0 == rd(6), "off after 4 s");
  CHECK(1 == count(20, 3) && 1 == count(20, 4), "On + Off from pulses");
  wr(6, 1);
  CHECK(!s_relay[4].pulse_active && 1 == rd(6), "a write ends the pulse train");
  seconds(4); CHECK(1 == rd(6), "stays on");
  wr(6, 0);
  wr(14, 0x98 | 0x01);               // Pulse bit
  CHECK(s_relay[4].pulse_active, "pulse bit starts it");
  seconds(2); CHECK(1 == rd(6), "pulsing");
  clear(); wr(14, 0x98);
  CHECK(!s_relay[4].pulse_active && 0 == rd(6) && 1 == count(20, 4), "clearing the pulse bit stops it, off");
  wr(10, 0x98 | 0x08); // Change event bits only: no effect on state
  wr(2, 1); wr(10, 0x98); CHECK(1 == rd(2), "control write without pulse change keeps the state");
  wr(2, 0);

  printf("* Decision matrix\n");
  // Row 0: CLASS1.CONTROL TurnOn, check zone + subzone, ON relays 1 and 2
  dm_row(0, 0, 0x80 | 0x10 | 0x08, 0xff, 30, 0xff, 5, PARIS_ACTION_ON, 0x06);
  wr(50 + 4, 9);                     // Relay 2 zone 9
  clear(); feed(30, 5, 0x22, 3, (uint8_t[]){ 0, 5, 7 });
  CHECK(1 == rd(3) && 0 == rd(4), "zone 5/7 -> only relay 1");
  wr(3, 0);
  feed(30, 5, 0x22, 3, (uint8_t[]){ 0, 255, 255 });
  CHECK(1 == rd(3) && 1 == rd(4), "255/255 -> both");
  wr(3, 0); wr(4, 0);
  feed(30, 5, 0x22, 1, (uint8_t[]){ 0 });
  CHECK(0 == rd(3) && 0 == rd(4), "no zone bytes -> no match");
  feed(30, 6, 0x22, 3, (uint8_t[]){ 0, 255, 255 });
  CHECK(0 == rd(3), "other type -> no match");
  feed(VSCP_CLASS1_PROTOCOL, 5, 0x22, 3, (uint8_t[]){ 0, 255, 255 });
  CHECK(0 == rd(3), "protocol class ignored");

  // Origin check
  dm_row(0, 0x33, 0x80 | 0x40, 0xff, 30, 0xff, 5, PARIS_ACTION_ON, 0x01);
  feed(30, 5, 0x22, 0, NULL);
  CHECK(0 == rd(2), "wrong origin");
  feed(30, 5, 0x33, 0, NULL);
  CHECK(1 == rd(2), "right origin");

  // Class bit 9 (class 512+ via flags) - class mask/filter with bit 8
  dm_row(0, 0, 0x80 | 0x02 | 0x01, 0x00, 0x00, 0x00, 0x00, PARIS_ACTION_OFF, 0x01);
  feed(20, 3, 1, 0, NULL);
  CHECK(1 == rd(2), "class bit 8 filter: class 20 no match");

  // OFF / TOGGLE / PULSE / STATUS / DISABLE, any event
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_OFF, 0x01);
  feed(20, 3, 1, 0, NULL); CHECK(0 == rd(2), "OFF");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_TOGGLE, 0x01);
  feed(20, 3, 1, 0, NULL); CHECK(1 == rd(2), "TOGGLE on");
  feed(20, 3, 1, 0, NULL); CHECK(0 == rd(2), "TOGGLE off");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_PULSE, 0x01);
  feed(20, 3, 1, 0, NULL); CHECK(s_relay[0].pulse_active, "PULSE");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_ON, 0x01);
  feed(20, 3, 1, 0, NULL); CHECK(!s_relay[0].pulse_active && 1 == rd(2), "ON ends pulse");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_STATUS, 0x03);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(1 == count(20, 3) && 1 == count(20, 4) && 2 == g_nev, "STATUS: On for 0, Off for 1 (n=%d)", g_nev);
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_DISABLE, 0x01);
  clear(); feed(20, 3, 1, 0, NULL);
  CHECK(0 == (rd(10) & 0x80) && 0 == rd(2) && 1 == count(20, 4), "DISABLE: bit cleared, off");
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_TOGGLE, 0x01);
  feed(20, 3, 1, 0, NULL); CHECK(0 == rd(2), "disabled relay not toggled");
  wr(10, 0x98);
  dm_row(0, 0, 0x80, 0, 0, 0, 0, PARIS_ACTION_ON, 0x80);
  clear(); feed(20, 3, 1, 0, NULL); CHECK(0 == g_nev, "bit 7 (no relay 7) ignored");

  // Row 6 (last) works, row disabled does not
  dm_row(0, 0, 0x00, 0, 0, 0, 0, PARIS_ACTION_ON, 0x7f);
  dm_row(6, 0, 0x80, 0xff, 30, 0xff, 5, PARIS_ACTION_ON, 0x40);
  feed(30, 5, 1, 0, NULL);
  CHECK(1 == rd(8) && 0 == rd(2), "row 6 runs, disabled row 0 does not");
  wr(8, 0);

  // CLASS2.LEVEL1: 16 byte GUID, then the Level I data
  uint8_t l2[19] = { 0 }; l2[16] = 0; l2[17] = 255; l2[18] = 255;
  feed(512 + 30, 5, 1, 19, l2);
  CHECK(1 == rd(8), "CLASS2.LEVEL1 TurnOn");
  wr(8, 0);
  feed(1040, 5, 1, 0, NULL);
  CHECK(0 == rd(8), "Level II class ignored");

  printf("* Register write through CLASS1.PROTOCOL (library path)\n");
  {
    vscp_event_t *pev = vscp_fwhlp_newEvent();
    pev->vscp_class = VSCP_CLASS1_PROTOCOL; pev->vscp_type = VSCP_TYPE_PROTOCOL_WRITE_REGISTER;
    pev->sizeData = 3; pev->pdata = malloc(3); pev->pdata[0] = 0x10; pev->pdata[1] = 7; pev->pdata[2] = 1;
    clear();
    vscp_frmw2_work(&s_fw, pev); dm_feed(pev);
    vscp_fwhlp_deleteEvent(&pev);
    CHECK(1 == rd(7) && 1 == relay_gpio(5), "relay 5 on via protocol write");
    CHECK(1 == count(20, 3) && 1 == count(0, 10), "On + RW response (n=%d)", g_nev);
  }

  printf("* Restore defaults\n");
  cb_restore_defaults(&s_fw);
  CHECK(0 == rd(7) && 0 == relay_gpio(5) && 0x98 == rd(15) && 0 == rd(0) && 0 == rd(73 + 48) && 1 == rd(66), "defaults");

  printf("\n%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
