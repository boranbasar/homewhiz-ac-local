# 5. What the stock firmware revealed

The stock image was read from one module's flash backup and analysed offline (strings and structure only).
No stock firmware is included in this repository.

## Image

- ESP-IDF v4.0-dev, project name `homewhiz-ac`, app version v0.0.18 (built June 2019), reports SW version 0.0.21.
- Runs from `ota_0`; `ota_1` was empty.
- The `storage` SPIFFS partition holds a single file, `/cert.sec`: the module's cloud device certificate.
- NVS (namespace `nuvia`) holds the Wi-Fi credentials, cloud ids, `accPower` (accumulated power),
  `opTime` (operating time) and `mercekEnablePerm`.
- Leftover strings from an Espressif ESP-AT factory test image remain at the end of `ota_0`.
- The serial console prints the boot banner with the MAC and SW version at 115200 baud on TXD0.

## The AC link

- The module is mostly a **pass-through**. There is no field-id-to-meaning table in the image: field meanings
  live in the HomeWhiz cloud. That is why the remaining fields have to be decoded from captures.
- The init sequence names in the log strings match the order observed on the wire:
  `LG Live Check` (hello `AA 43`, waits for ACK) -> `LG_Com_functionsRequest` (`7D 41`, the AC answers with its
  capability dump) -> `LG_Com_settingsRequest` (`7D 42`, the AC answers with a full state report) -> a
  `listenAC` task.
- Message types the AC can send that the stock firmware handles specially:
  - `LG_TLV_TYPE_INIT_CONNECT_1` ("CONNECT 1/2 received"): makes the stock module enter **onboarding**
    (access point / pairing mode). This is what the remote's pairing combination (Turbo/Jet + Silent together) sends.
  - `LG_TLV_TYPE_ERROR`: AC error report, forwarded to the cloud.
  - `SDS`: an LG Smart Diagnosis data blob.
- Energy: the firmware logs `Power feed: %u` and keeps an accumulated power value (in hectowatt units) and the
  total operating time in NVS. This confirmed that field `ACC0` is the AC's own power reading.

The ESPHome component exposes frames it does not decode through an `AC Message` text sensor and an
`ac_message` event, so INIT_CONNECT, ERROR and SDS frames can be captured on a running system.
