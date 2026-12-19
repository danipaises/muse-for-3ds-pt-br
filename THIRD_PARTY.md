# Third-party code

| Component | Location | Upstream | License |
|---|---|---|---|
| mbedTLS 3.6.8 | `third_party/mbedtls` | github.com/Mbed-TLS/mbedtls (tag `mbedtls-3.6.8`) | Apache-2.0 |
| cJSON | `third_party/cjson` | github.com/DaveGamble/cJSON | MIT |
| QRCode | `third_party/qrcode` | github.com/ricmoo/QRCode | MIT |
| noise_core (Noise XX + transport + ServiceCodec + MbedtlsCryptoBackend) | `third_party/noise_core` | `muse-esp32-unchained/esp32/components/noise_core` (Copyright Meta Platforms, Apache-2.0) | Apache-2.0 |
| DigiCert Global Root G2 / GTS Root R4 certs | `include/ca_certs.h` | copied from `muse-gadget-psp/link/certs` (public root certs) | public |
| stb_image 2.34 (JPEG decode only) | `third_party/stb/stb_image.h` | github.com/nothings/stb (master) | public domain / MIT |

Project-local overrides:

- noise_core includes the Gadget service enum value 6 for the VM API.
- `include/muse_mbedtls_config.h` — mbedTLS config for the 3DS: hardware entropy
  via `sslcGenerateRandomData`, wall clock + ms clock via `osGetTime()`, no
  filesystem, no net/timing helpers, no persistent PSA store.
- `source/sys_platform.c` — implements `mbedtls_hardware_poll`, `platform_time`,
  `mbedtls_ms_time`.
- `third_party/cjson/test.c` was removed (duplicate `main`).
- `PsaCryptoBackend.*` from noise_core was not vendored (ESP32 PSA specific).

Wire-protocol behaviour follows the public references:

- `facebookincubator/muse-gadget-sdk` (Linux Python client: `musegadget/noise/*`,
  and `musegadget/muse_api.py` for `POST https://api.muse.ai/vm/wake`)
- `dan1t0/muse-esp32-unchained` (web-session auth chain + chat session, and the
  web client's `POST /api/hatch/vm/wake` wake request)
- `muse-gadget-psp` (handheld no-BLE precedent)

## Speech

[Mattias Gustavsson’s speech.h](https://github.com/mattiasgustavsson/libs/blob/main/speech.h)
is vendored in third_party/speech (upstream Git blob da925bf0ea54e29a0195309785760d87633fd596,
trailing whitespace removed). See the embedded public domain dedication and
license notices, including credit to SoLoud and rsynth. The application supplies
its own bounded allocator in source/speech.c.

## Companion QR decoder

The offline LAN page uses [jsQR 1.4.0](https://github.com/cozmo/jsQR)
under [Apache-2.0](third_party/jsqr/LICENSE). The browser bundle is from
npm package jsqr@1.4.0, with trailing whitespace removed. It runs locally.
The Python helper uses separately installed cryptography, optional OpenCV
and, for Bluetooth pairing only, the Linux Muse Gadget SDK.

## minimp3

The bundled `third_party/minimp3/minimp3.h` decodes MP3 responses locally.
It comes from [minimp3 at 1e6bba1](https://github.com/lieff/minimp3/tree/1e6bba12c4e0a9dbe6f6df3f2b63948afd408a13)
under CC0 1.0. The upstream header and license are included unchanged.
