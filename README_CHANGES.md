# Changes in vscp-din-wireless-esp32-paris

Every change that goes into a release is listed here, newest release first.
Add each change under **Unreleased** when it is made. When a release is
tagged, rename **Unreleased** to the version and date, and start a new
**Unreleased** section above it.

## Unreleased

- Added a GitHub Actions build (firmware and host test) and its badge in the README.
- ESP32 firmware for the Paris relay module, with selectable CAN (CAN4VSCP,
  Level I) or Wi-Fi (Level II: link protocol, UDP, multicast, MQTT) transport.
  Same register map, events and decision matrix as the CAN4VSCP Paris 1.1.6;
  new transport register (66). Targets the ESP32-S3, with GPIO defaults also
  for the ESP32 and ESP32-C3.
- Fixes from the PIC firmware: protection timer runs only while a relay is on,
  pulse/protection timer register offsets, STATUS/TOGGLE/DISABLE actions,
  ACTIVATE/DEACTIVATE end a pulse train, relay zone 0 = module zone, 255 =
  all zones in the decision matrix, alarm register bits.
- MDF `mdf/paris_esp32.xml` and a docsify user manual in `docs`.
- Host test of the relay, register and decision matrix code
  (`firmware/test/host`, CMake/CTest, runs on a PC).
- Initial commit (875feb1)

No release has been tagged yet.
