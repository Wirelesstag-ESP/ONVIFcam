# WT32-ETH01 Porting Notes

Date: 2026-09-10. First software port plus round 2 targeted corrections; no hardware was connected or tested.
Worktree: `D:\Microsoft VS Code Projects\ESP32_ONVIF\ESP32CAM-ONVIF`.
Branch: `feature/wt32-eth01-port`. Baseline: `d38ebb6`.
No commit, push, branch switch, reset, or dependency upgrade was performed.

## Hardware

- WT32-ETH01 V1.4, classic ESP32
- LAN8720A Ethernet PHY
- No PSRAM
- 4MB Flash
- Official PlatformIO `board = wt32-eth01`; no custom board JSON

## Camera

- ATK-MC2640 / 正点原子 compatible blue OV2640 module, not an ESP32-CAM board
- 3.3V external supply; module provides the sensor's internal supply voltages
- 24MHz onboard oscillator; ESP32 does not drive XCLK
- 8-bit DVP, JPEG output
- Hardware properties above are supplied by the project owner, not measured

## GPIO Mapping

| Camera signal | ESP32 GPIO / connection | Driver macro |
| --- | --- | --- |
| SCL / SIOC | 17, external ~4.7k ohm pull-up to 3.3V | SIOC_GPIO_NUM |
| SDA / SIOD | 5, external ~4.7k ohm pull-up to 3.3V | SIOD_GPIO_NUM |
| D0 | 39 | Y2_GPIO_NUM |
| D1 | 36 | Y3_GPIO_NUM |
| D2 | 15 | Y4_GPIO_NUM |
| D3 | 14 | Y5_GPIO_NUM |
| D4 | 12 | Y6_GPIO_NUM |
| D5 | 35 | Y7_GPIO_NUM |
| D6 | 4 | Y8_GPIO_NUM |
| D7 | 2 | Y9_GPIO_NUM |
| PCLK | 33 | PCLK_GPIO_NUM |
| HREF | 32 | HREF_GPIO_NUM |
| VSYNC | 3 (UART0 RX detached in runtime) | VSYNC_GPIO_NUM |
| RST / RESET | Candidate: 10k ohm to 3.3V + 10uF to GND; MUST VERIFY; no MCU connection | RESET_GPIO_NUM = -1 |
| PWDN | 10k ohm pull-down to GND; no MCU connection | PWDN_GPIO_NUM = -1 |
| XCLK | Module's onboard oscillator; no MCU connection | XCLK_GPIO_NUM = -1 |
| FLASH | Unconnected | FLASH_LED_PIN = -1 |

GPIO35/36/39 are input-only, used only for camera data input. No pull-up/down
was added to GPIO2/12/15. The audited camera driver configures DVP data pins
as inputs with `GPIO_FLOATING` after boot; it cannot fix reset-time strapping.

Ethernet-reserved GPIOs are 0, 13, 16, 18, 19, 21, 22, 23, 25, 26, 27.
None is assigned to this camera map. Round 2 swaps only SCL and VSYNC:
SCL=GPIO17, SDA=GPIO5, VSYNC=GPIO3. All other camera and RMII pins are unchanged.

### Confirmed GPIO5 / GPIO17 LED loads

The project owner confirmed the official WT32-ETH01 V1.4 schematic:
GPIO5 is RXD2 indicator LED3; GPIO17 is TXD2 indicator LED4. Each circuit is
`3.3V -> LED -> 1k ohm -> GPIO`, so a low GPIO turns the LED on. This is confirmed
hardware information, not an unknown wiring assumption.

SDA on GPIO5 and SCL on GPIO17 are intentional: use the relatively slow SCCB
control bus on these LED-loaded pins instead of high-speed DVP data/clock/sync.
Keep the planned external ~4.7k ohm pull-ups on BOTH SCCB lines. The LED/resistor
branches do not replace those pull-ups. SCCB low/high levels, rise times, sink
current and waveforms with the onboard loads are HARDWARE TEST REQUIRED.

### RESET/PWDN: HARDWARE DESIGN / MUST VERIFY

The module's onboard 24MHz oscillator can run from power-on. Do not assume
OV2640 data outputs are safe during ESP32 strapping sampling.

Software keeps RESET_GPIO_NUM=-1 and PWDN_GPIO_NUM=-1; no extra ESP32 GPIO is
allocated. PWDN remains connected to GND through 10k ohm.

Candidate BOM for delayed RESET release: RESET -> 10k ohm -> 3.3V and
RESET -> 10uF -> GND. R*C is nominally 0.1 seconds, an approximately 100ms time
constant, NOT a measured reset-release time or a guarantee of safe strapping.
Actual release depends on input thresholds, supply ramp, component tolerances
and capacitor discharge. The intended hardware behavior is to hold the camera
in reset until ESP32 strapping sampling completes. No software RC workaround
or alternative hardware design is implemented.

MUST VERIFY: cold starts, rapid power-off/on, GPIO2, GPIO12, GPIO15, and OV2640
Sensor ID. Also check resets with power continuously applied: a charged RC
capacitor does not by itself guarantee a new camera reset delay.

### UART: HARDWARE TEST / OPERATION NOTE

GPIO3 is now camera VSYNC and UART0 RX. TX-only runtime logging on GPIO1 is
retained; firmware does not read UART RX commands in the WT32 environment.
USB-UART TX still connects to GPIO3 for flashing.

烧录完成后，运行摄像头前应断开 USB-UART TX 到 WT32 GPIO3 的连接，以免外部 UART TX 驱动 VSYNC 线路。

This physical disconnection cannot be solved by disabling the UART RX driver.

## Ethernet

The installed official variant supplies these definitions:

| Definition | Value |
| --- | --- |
| ETH_PHY_TYPE | ETH_PHY_LAN8720 |
| ETH_PHY_ADDR | 1 |
| ETH_PHY_MDC | 23 |
| ETH_PHY_MDIO | 18 |
| ETH_PHY_POWER | 16 (onboard oscillator enable) |
| ETH_CLK_MODE | ETH_CLOCK_GPIO0_IN (external 50MHz REF CLK on GPIO0) |

`networkBegin()` calls `ETH.begin()` with the variant defaults, without
duplicating pin constants. The local Arduino 2.0.17 signature is:

```cpp
bool begin(uint8_t phy_addr, int power, int mdc, int mdio,
           eth_phy_type_t type, eth_clock_mode_t clk_mode,
           bool use_mac_from_efuse = false);
```

All arguments have defaults in the local header. Its IDF 4.x implementation
passes `power` to `phy_config.reset_gpio_num`; on WT32 the variant routes this
to the oscillator enable. Oscillator startup timing still needs measurement.

The default is Ethernet with DHCP. See Ethernet-first startup below. Existing `STATIC_IP_ENABLED` settings are
also passed to ETH when enabled. Connection means ETH initialization succeeded,
link is up, and local IPv4 is nonzero. Ethernet link/DHCP recovery is left to
the installed stack; the Wi-Fi disconnect reboot timer is not run in ETH mode.
An ETH initialization failure is logged; automatic driver reconstruction after
such a failure is outside this first port.

HTTP/MJPEG and RTSP use generic TCP listeners. NTP starts after an IP becomes
available. ONVIF also requires a ready camera; an IP obtained after boot is
supported, including when the cable is connected later. A detected link recovery or IP change rejoins multicast in the ONVIF task,
avoiding concurrent UDP reads and rebinds from the network management task.

`NETWORK_USE_ETHERNET` defaults to 1 on WT32 and 0 otherwise. A future WT32
Wi-Fi-only build can override it to 0. This alternative is retained in source
but was not separately built or hardware-tested; no dynamic dual-interface
switching is implemented. Original `wifi_manager.cpp/.h` remains intact.

## Local Environment and Driver Audit

| Component | Installed version |
| --- | --- |
| PlatformIO Core | 6.2.0 |
| Espressif32 platform | 6.11.0 |
| framework-arduinoespressif32 | 3.20017.241212+sha.dcc1105b |
| Arduino-ESP32 | 2.0.17, confirmed in esp_arduino_version.h |
| ESP-IDF SDK | v4.4.7, 38eeba213a, per tools/sdk/versions.txt |
| esp32-camera | master f0bb429, per tools/sdk/versions.txt |
| Xtensa compiler | 8.4.0+2021r2-patch5 |
| Micro-RTSP | Registry geeksville/Micro-RTSP @ 0.1.6 |
| ArduinoJson | 6.21.6 |
| ESP32Servo | 1.2.1 |
| NimBLE-Arduino | 1.4.3 |
| PubSubClient | 2.8.0 |

Dependency versions match the existing esp32cam environment. The existing
Registry Micro-RTSP dependency from d38ebb6 is preserved. No platform/framework
or library specification was upgraded; no Micro-RTSP source was edited.

The framework installation contains camera headers and a precompiled archive,
not the full camera C implementation. Sources for its exact recorded revision
were downloaded to a temporary audit directory, not installed into the SDK.
Relevant local files under `C:\Users\xiwai\.platformio`:

- `platforms/espressif32/boards/wt32-eth01.json`
- `packages/framework-arduinoespressif32/package.json`
- `packages/framework-arduinoespressif32/cores/esp32/esp_arduino_version.h`
- `packages/framework-arduinoespressif32/tools/sdk/versions.txt`
- `packages/framework-arduinoespressif32/variants/wt32-eth01/pins_arduino.h`
- `packages/framework-arduinoespressif32/libraries/Ethernet/src/ETH.h` and `ETH.cpp`
- `packages/framework-arduinoespressif32/libraries/WiFi/src/WiFiClient.cpp`,
  `WiFiServer.cpp`, and `WiFiUdp.cpp`
- `packages/framework-arduinoespressif32/tools/sdk/esp32/include/esp32-camera/driver/include/esp_camera.h`
- `packages/framework-arduinoespressif32/tools/sdk/esp32/lib/libesp32-camera.a`

The camera archive SHA256 is
`F2F3CC5A5825DF5B1F6DD9B4CD1827F9CC211193C6FC7E351A092845D2753985`.

### External XCLK conclusion

**Supported by the audited revision and local binary; no XCLK BLOCKER found.**

1. [driver/esp_camera.c at f0bb429](https://github.com/espressif/esp32-camera/blob/f0bb429/driver/esp_camera.c):
   `camera_probe()` enables output only when `config->pin_xclk >= 0`.
   In the downloaded raw source this is lines 161-164.
2. The local archive's `esp_camera_init` disassembly independently confirms
   loading the field at offset 8 and branching with `bltz` before calling
   `camera_enable_out_clock` (offsets 0x4b-0x5d in that object).
3. [target/esp32/ll_cam.c](https://github.com/espressif/esp32-camera/blob/f0bb429/target/esp32/ll_cam.c):
   classic ESP32 `ll_cam_set_pin()` configures DVP inputs without configuring XCLK.
4. [target/xclk.c](https://github.com/espressif/esp32-camera/blob/f0bb429/target/xclk.c):
   output deinitialization skips an unused LEDC channel.
5. `camera_probe()` still copies `xclk_freq_hz` to `sensor.xclk_freq_hz`
   (downloaded source line 218). [driver/cam_hal.c](https://github.com/espressif/esp32-camera/blob/f0bb429/driver/cam_hal.c)
   passes it to `ll_cam_set_sample_mode()` (line 364), even with XCLK disabled.
6. The classic ESP32 JPEG branch uses a fixed sample mode; the audited
   [OV2640 code](https://github.com/espressif/esp32-camera/blob/f0bb429/sensors/ov2640.c)
   does not automatically retune JPEG clock dividers from this frequency.
   `24000000` therefore records the real external source and preserves correct
   driver metadata; it does not establish timing compatibility by itself.

No runtime `sensor->set_xclk()` call is introduced. The external oscillator
cannot be changed by ESP32 LEDC settings. Sensor clock/PCLK timing, JPEG capture,
and long-term operation at 24MHz remain HARDWARE TEST REQUIRED.

### Network API conclusion

Local `WiFiClient` uses AF_INET/SOCK_STREAM and `lwip_connect`; `WiFiServer`
uses a socket/bind/listen path. Local `WiFiUDP::beginMulticast(group, port)`
binds INADDR_ANY and joins IP_ADD_MEMBERSHIP with an INADDR_ANY interface.
These APIs do not require `WiFi.status() == WL_CONNECTED` to operate on Ethernet.
Classes WiFiClient, WiFiServer, WiFiUDP, HTTPClient, and WiFiClientSecure are
retained, along with Micro-RTSP and its socket glue.

ONVIF discovery still uses `239.255.255.250:3702`. API success only confirms
socket/group setup, not packet transmission or reception on RJ45.
**ONVIF multicast over Ethernet requires hardware validation.**

## Ethernet-first Startup (Round 2)

WT32: Serial TX/basic system -> networkBegin -> bounded IP/status handling
(up to 3 seconds) -> camera_init -> basic Web and network tasks.
DHCP can finish asynchronously after that wait; lack of a cable is not an
indefinite startup wait. The existing network_manager implementation is unchanged.

If camera_init returns false, WT32 logs an explicit error and continues without
fatalError or a permanent failure loop. The basic Web server, network management,
status/heap logging and NTP remain available independently of camera readiness.
Normal ESP32-CAM retains its original camera-first/fatal-on-init-failure behavior.

camera_is_ready() requires successful initialization and an available sensor.
RTSP start/loop, ONVIF start/loop/rejoin, MJPEG and recording entry points check
readiness. Camera failure skips RTSP and MJPEG task creation, the port 81 listener,
motion/auto-flash initialization and capture loops. The ONVIF/Web task still
serves port 80 but does not allocate/start camera-dependent ONVIF services.

GET /api/status reports camera_ready=false and onvif_enabled=false while keeping
heap/network status available. /api/wifi/status and /api/network/ping still work.
Camera configuration, system/sensor info, presets, settings export/import,
profile save/load, recording control, /snapshot and /stream return HTTP 503 JSON
with camera_ready=false and a camera-unavailable error instead of dereferencing
a missing sensor. Rewire and reboot to retry camera initialization; no automatic
camera retry/state-machine redesign is included.

This verifies application control flow, not physical Ethernet operation in the
presence of electrical faults. HARDWARE TEST REQUIRED: boot with missing camera,
failed SCCB, no Ethernet cable, and DHCP delayed beyond the initial wait.

## WT32 First-stage Feature Defaults (Round 2 Audit)

| Feature | WT32 default | Existing control / note |
| --- | --- | --- |
| Ethernet | Enabled | NETWORK_USE_ETHERNET=1, DHCP default |
| Camera | Enabled | Attempt initialization; QVGA/JPEG/1 DRAM buffer |
| Basic Web/status/diagnostics | Enabled | Remains available on returned camera init failure |
| RTSP / MJPEG | Enabled when camera ready | No stream tasks/listener on failed camera |
| ONVIF | Enabled when camera ready and network ready | DEFAULT_ONVIF_ENABLED=true |
| SD / recording | Disabled | HAS_SD_CARD=0; continuous recording default false |
| WebDAV | Disabled | webDavEnabled=false; SD capability still blocks storage access |
| Bluetooth / BLE | Disabled | BLUETOOTH_ENABLED is not defined; btEnabled=false |
| MQTT | Disabled | MQTT_ENABLED=false |
| Telegram | Disabled | telegramEnabled=false |
| Google Drive | Disabled | googleDriveEnabled=false |
| Motion detection | Disabled | ENABLE_MOTION_DETECTION=false |
| Servo | Disabled | PTZ_ENABLED=false; pins=-1 |
| Flash / auto flash | Disabled | FLASH_LED_ENABLED=false; pin=-1 |
| Status LED | Disabled | STATUS_LED_ENABLED=false; pin=-1 |
| Audio | Disabled | AUDIO_SOURCE_NONE for WT32; Bluetooth feature not compiled |

All listed non-core functions were already disabled by the first-round/default
configuration; no duplicate flags or new feature framework was introduced.
config.h/config.cpp defaults and ESP32-CAM defaults are unchanged in round 2.
Sources remain present. Several integrations (MQTT, Telegram, Google Drive,
WebDAV, audio) are runtime preferences rather than hard compile-time exclusion:
saved settings or Web actions may enable them. This round does not redesign
those controls or promise zero linked code for disabled features. For initial
bring-up, keep their settings off. SD remains blocked by its hardware capability.

## Memory Constraints

No PSRAM. Initial WT32 capture configuration:

- QVGA (320x240)
- PIXFORMAT_JPEG, quality 12
- fb_count = 1
- CAMERA_FB_IN_DRAM
- CAMERA_GRAB_WHEN_EMPTY
- camera_config_t is zero-initialized so unused fields are deterministic

Other boards retain their existing resolution, quality, and buffer-count
selection. SCons envdump confirms WT32 has BOARD_WT32_ETH01 and has neither
BOARD_HAS_PSRAM nor the PSRAM cache workaround in the effective compiler flags.

Build size output is static allocation, not runtime free heap. Camera DMA,
FreeRTOS stacks, ONVIF SOAP buffers, TCP and TLS allocations still consume RAM.
Start hardware tests with a single stream; HTTP and RTSP share one framebuffer.
Existing runtime camera resolution controls remain; first bring-up should keep
QVGA. Higher resolutions/quality and simultaneous services are not validated.

## Disabled Features

- SD: HAS_SD_CARD=0 for WT32. The recorder initializer contains no SD_MMC.begin
  path in this build; it logs the skip and leaves mount state false. No SD queue
  or writer task is created. Serial `ls` cannot mount SD, manual recording cannot
  become active, and WebDAV reports SD unavailable when requested.
- Flash LED / auto flash: disabled; pin -1 guarded before any GPIO operation.
- Status LED: disabled; pin -1 guarded before any GPIO operation.
- Servo: PTZ remains disabled; both pins are -1, attach/write paths are guarded.
- UART0 receive console on WT32: disabled because GPIO3 is camera VSYNC. Local
  HardwareSerial.end() detaches UART pins, then begin(115200, SERIAL_8N1, -1, 1)
  enables TX-only logging on GPIO1. Disconnect adapter TX from GPIO3 after flashing.
- Wi-Fi scan/connect APIs in Ethernet mode: existing JSON shapes retained;
  scan returns an empty networks array plus an unsupported message. Connect
  returns success=false and does not save credentials or start Wi-Fi.

### Restoring SD later

The capability entry is HAS_SD_CARD in config.h, optionally overridden by a
build definition. Other boards default to 1. After redesigning the wiring to
eliminate SD/camera/RMII overlaps, supply a validated SD bus implementation/pin
configuration and enable this capability, then test sd_recorder_init() and the
serial/WebDAV/recording paths. Do not simply set the flag to 1 with V1.0 wiring:
the existing classic ESP32 SD_MMC pins conflict with active camera/Ethernet pins.
Recording preferences alone cannot bypass HAS_SD_CARD=0.

## Completed

- Official wt32_eth01 environment and automatic per-environment board macros.
- Updated WT32 camera GPIO mapping (SCL17 / SDA5 / VSYNC3), external-clock support audit.
- Conservative no-PSRAM camera setup and optional GPIO protection.
- networkBegin/Loop/IsConnected/LocalIP/MacAddress/RSSI/InterfaceName plus RSSI
  availability flag. Ethernet RSSI=0 is an unavailable sentinel, never a dBm reading.
- Main, RTSP, ONVIF, Web, MQTT, serial status, and optional Bluetooth presence
  checks use the generic network interface for IP/MAC/connection state.
- Full source search: direct WiFi state remains only inside Wi-Fi/network
  managers; TCP/UDP/TLS class names are intentionally preserved.
- Telegram/Google Drive reviewed: existing HTTP/TLS clients need no rewrite;
  no direct WiFi.status gate found. WebDAV reviewed and its SD capability checked.
- Ethernet DHCP-delayed ONVIF/NTP start and detected reconnect multicast rejoin.
- Web shows active IP/MAC/interface and N/A for unavailable RSSI. RSSI history
  skips unavailable samples instead of fabricating Wi-Fi signal data. API numeric
  RSSI keys remain with additive rssi_available/interface fields.
- Embedded gzip UI regenerated using the repository's utils/build_web.py.
- SD initialization disabled at both discovered mount entry points.

## Validation

**COMPILE VERIFIED** (hardware behavior is not implied):

| Stage | Command | Result |
| --- | --- | --- |
| 2: PlatformIO + board | pio run -e wt32_eth01 | SUCCESS |
| 3: Camera + optional GPIO | pio run -e wt32_eth01 | SUCCESS |
| 4: Network manager | pio run -e wt32_eth01 | SUCCESS |
| 5: Service/UI integration | pio run -e wt32_eth01 | SUCCESS |
| 6: SD capability | pio run -e wt32_eth01 | SUCCESS |
| 7: Original environment regression | pio run -e esp32cam | SUCCESS |

Stage 6 WT32: static RAM 67,120 / 327,680 bytes; application 1,254,833 /
3,145,728 bytes. Stage 7 ESP32-CAM: static RAM 67,652 / 327,680 bytes;
application 1,304,917 / 3,145,728 bytes.

Source JavaScript and extracted embedded JavaScript pass node --check. The gzip
array decompresses and matches its declared byte count. The WT32 ELF symbol
audit finds no SDMMCFS::begin, while recorder stubs remain present.

Additional host checks pass: exact requested WT32 GPIO map, no duplicate pins
or Ethernet overlaps, byte-equivalent remaining board branches (ignoring line
endings), and mocked Web Ethernet/Wi-Fi status, unsupported scan and N/A RSSI
rendering. These host checks do not exercise the ESP32 or live network.

Both environments use huge_app.csv (3MB application, one application slot).
HTTP/TLS/OTA source compilation is retained, but normal firmware OTA requires
an alternate app slot that this partition layout does not provide. Partition
redesign and OTA execution are outside this port; flashing must be validated
over UART first. Original esp32cam partition settings are unchanged.

## Known Risks

- GPIO2/12/15 strapping: an independently clocked camera can drive data during
  ESP32 reset; cold-start and download-mode stability must be tested.
- GPIO3 shares UART RX with camera VSYNC; external adapter TX can drive VSYNC
  even though firmware RX is detached. Disconnect that wire before camera operation.
- GPIO5 / GPIO17 have confirmed LED3/LED4 + 1k ohm branches to 3.3V. Keep the
  external SCCB pull-ups and measure control-bus levels/waveforms under this load.
- RESET RC release is a candidate hardware design, not a proven strapping fix;
  test cold starts, rapid power cycles and reset with power continuously applied.
- No PSRAM: heap fragmentation, DMA allocation and simultaneous TLS/streaming
  may exhaust memory despite a successful link and low static RAM usage.
- External 24MHz XCLK: source support does not prove sensor divisor/PCLK timing.
- Ethernet multicast and ONVIF UDP: IGMP, default interface routing, firewall,
  link reconnect, DHCP renewal and client compatibility require packet captures.
- RTSP stability: one-session streaming, transport choice, client disconnects,
  reconnects and concurrent MJPEG framebuffer contention remain untested.
- High-speed DVP breadboard wiring: long jumper wires/poor grounding may corrupt
  pixels, frame synchronization or JPEG data. Use short connections and solid ground.
- WT32 starts Ethernet before camera probing. Returned camera init failures
  leave diagnostics running; driver-internal hangs, brownouts and hardware faults
  are not covered by a readiness flag and still require hardware diagnosis.

## Hardware Tests Required

All items below are **HARDWARE TEST REQUIRED**, not completed tests.

1. ETH01 flashing: verify 3.3V logic, power supply and download-mode wiring.
2. Ethernet DHCP with camera disconnected/miswired: verify camera_ready=false,
   continued IP logging, HTTP /api/status and network diagnostics. Check GPIO16
   enable and GPIO0 50MHz reference clock, then router lease/IP/MAC.
3. Ethernet ping and link speed; unplug/replug and boot without a cable.
4. Repeated cold starts and reset cycles with the camera powered.
5. GPIO2/12/15 startup stability, including flash/download boot mode.
6. OV2640 SCCB Sensor ID over SCL GPIO17 / SDA GPIO5; measure SCCB waveforms
   with LED loads and external pull-ups. Disconnect adapter TX from VSYNC GPIO3.
7. OV2640 initialization with external oscillator, candidate RC RESET release
   and PWDN 10k ohm pull-down; verify reset timing and output behavior.
8. JPEG framebuffer acquisition/return: QVGA dimensions, size, valid JPEG markers,
   decode test, free heap/minimum heap and largest allocatable block.
9. HTTP configuration, correct Ethernet IP/MAC/N/A RSSI, MJPEG with one client.
10. RTSP with one client; test TCP/UDP transport and disconnect/reconnect.
11. ONVIF WS-Discovery multicast over Ethernet, verified by packet capture.
12. ONVIF Device Manager discovery, service URLs, SOAP responses and RTSP opening.
13. Long-running operation including link loss, DHCP changes and repeated clients.
14. No-PSRAM memory stability; incrementally test concurrent services, MQTT,
    Telegram/Google Drive TLS requests and OTA only after suitable partition work.

Suggested order is power/boot and Ethernet diagnostics without a working camera,
then RESET/strapping cold-start tests and SCCB,
camera/JPEG, HTTP/MJPEG, RTSP, ONVIF, and finally soak/concurrency testing.
Do not enable SD or optional peripherals during initial bring-up.
