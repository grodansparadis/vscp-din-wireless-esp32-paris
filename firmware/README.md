# Paris relay module firmware (ESP32)

ESP-IDF 6.0+ project for the VSCP Paris relay module on the ESP32-S3 (and the ESP32, ESP32-C3 and other ESP32 chips with a TWAI controller).

| File | |
| ---- | - |
| `main/main.c` | Start: settings, transport (CAN or Wi-Fi), GUID |
| `main/paris.c`, `paris.h` | The node: seven relays (on/off, pulse trains, protection timers), registers, decision matrix with zone/subzone checks for each relay. Runs the vscp-firmware Level II code as a Level I node on CAN and a Level II node on Wi-Fi |
| `main/can_transport.c` | CAN4VSCP over the TWAI controller (125 kbit/s, 29-bit ids) |
| `main/link_server.c`, `udp_transport.c`, `mqtt_transport.c` | Wi-Fi transports: VSCP link protocol, UDP/multicast and MQTT |
| `main/Kconfig.projbuild` | Settings (`idf.py menuconfig` → VSCP Paris relay module), with GPIO defaults for each target |
| `sdkconfig.defaults.esp32c3` | ESP32-C3 only: log on USB, as UART0 is used for CAN |
| `test/host` | Host test of `paris.c` (runs on a PC, see below) |

```bash
cp sdkconfig.defaults.local.example sdkconfig.defaults.local   # Wi-Fi settings, not committed
idf.py set-target esp32s3
idf.py build flash monitor
```

## Host test

`test/host` builds `main/paris.c` for the PC, with the real vscp-firmware Level II code and the ESP-IDF calls stubbed, and checks registers, relays, pulse and protection timers, alarms, events and the decision matrix. It needs CMake and gcc or clang, not ESP-IDF (run it in a shell where ESP-IDF is not activated).

```bash
cd test/host
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
```

See the [user manual](../docs/firmware.md) for the settings and the [register map](../docs/registers.md).
