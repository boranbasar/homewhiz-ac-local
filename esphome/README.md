# ESPHome component `arcelik_ac`

Climate platform for Arcelik / Beko / LG RAC indoor units, running on the HomeWhiz Wi-Fi module itself
(or any ESP32 wired to the AC's module connector). Full guide: [docs/06-esphome.md](../docs/06-esphome.md).

| File | What |
|---|---|
| `components/arcelik_ac/` | the external component |
| `arcelik-ac-common.yaml` | shared device config (board, Wi-Fi, API, OTA, UART, climate, sensors) |
| `arcelik-ac.yaml` | one AC; copy per unit |
| `secrets.yaml.example` | secrets template |
| `test/` | host-platform test with a simulated AC |

## Configuration

```yaml
uart:
  id: ac_uart
  tx_pin: GPIO17
  rx_pin: GPIO16
  baud_rate: 9600

climate:
  - platform: arcelik_ac
    id: ac
    name: Air Conditioner
    uart_id: ac_uart
    # all optional:
    indoor_temperature: {name: Indoor Unit Temperature}
    coil_raw: {name: Coil Sensor Raw}
    last_frame: {name: Last AC Frame}
    link_status: {name: AC Link}
    ac_message: {name: AC Message}
    energy_counter: {name: Energy Counter Raw}
    field_sensors:            # raw value of any TLV field
      - field: 0xACC0
        name: Power
        unit_of_measurement: W
        device_class: power
        state_class: measurement
    handshake: true           # replay the stock boot handshake (default true)
    wifi_led: true            # drive the Wi-Fi icon on the AC display (default true)
    on_event:
      - logger.log:
          format: "%s | %s | %s"
          args: [event.c_str(), detail.c_str(), source.c_str()]
```

Events (`event`, `detail`, `source`): `command_sent`, `command_acked`, `command_failed`, `state_changed`,
`link_up`, `link_lost`, `ac_message`. `source` is `ha`, `ac` (remote / panel) or `handshake`.

From a lambda: `id(ac).send_raw_set({0xC8, 0x50, 0x64});` sends any TLV payload as a SET command.

## Climate mapping

| Home Assistant | AC |
|---|---|
| off / cool / heat / dry / fan_only / auto | `7D C0` / mode 0 / 4 / 1 / 2 / 6 |
| fan quiet / low / medium / middle / high / diffuse | speed 2 / 3 / 4 / 5 / 6 / 8 (natural) |
| swing off / vertical | `C8 40` / `C8 50 64` |
| preset boost | `C8 C1` |
| target 18-30 °C, 1 °C steps | `7F 90` (°C x 2) |
