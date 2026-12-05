"""ESPHome climate platform for Arcelik / LG RAC indoor units (HomeWhiz Wi-Fi module UART).

Protocol notes: see docs/04-protocol.md (9600 8N1, 04 00 00 00 frames, CRC-16/XMODEM).
"""

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import climate, sensor, text_sensor, uart
from esphome.const import (
    CONF_TRIGGER_ID,
    DEVICE_CLASS_TEMPERATURE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_CELSIUS,
)

CODEOWNERS = []
DEPENDENCIES = ["uart"]
AUTO_LOAD = ["sensor", "text_sensor"]

arcelik_ac_ns = cg.esphome_ns.namespace("arcelik_ac")
ArcelikAC = arcelik_ac_ns.class_(
    "ArcelikAC", climate.Climate, uart.UARTDevice, cg.Component
)
EventTrigger = arcelik_ac_ns.class_(
    "EventTrigger",
    automation.Trigger.template(cg.std_string, cg.std_string, cg.std_string),
)

CONF_INDOOR_TEMPERATURE = "indoor_temperature"
CONF_COIL_RAW = "coil_raw"
CONF_LAST_FRAME = "last_frame"
CONF_LINK_STATUS = "link_status"
CONF_HANDSHAKE = "handshake"
CONF_WIFI_LED = "wifi_led"
CONF_ON_EVENT = "on_event"
CONF_AC_MESSAGE = "ac_message"
CONF_ENERGY_COUNTER = "energy_counter"
CONF_FIELD_SENSORS = "field_sensors"
CONF_FIELD = "field"

CONFIG_SCHEMA = (
    climate.climate_schema(ArcelikAC)
    .extend(
        {
            cv.Optional(CONF_INDOOR_TEMPERATURE): sensor.sensor_schema(
                unit_of_measurement=UNIT_CELSIUS,
                accuracy_decimals=1,
                device_class=DEVICE_CLASS_TEMPERATURE,
                state_class=STATE_CLASS_MEASUREMENT,
            ),
            cv.Optional(CONF_COIL_RAW): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_MEASUREMENT,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_LAST_FRAME): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_LINK_STATUS): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_AC_MESSAGE): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_ENERGY_COUNTER): sensor.sensor_schema(
                accuracy_decimals=0,
                state_class=STATE_CLASS_TOTAL_INCREASING,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            # Raw value of any TLV field, e.g. field: 0xACC0 = power in W.
            cv.Optional(CONF_FIELD_SENSORS, default=[]): cv.ensure_list(
                sensor.sensor_schema(accuracy_decimals=0).extend(
                    {cv.Required(CONF_FIELD): cv.hex_uint16_t}
                )
            ),
            # Replay the stock module's boot handshake (hello, queries, Wi-Fi LED).
            cv.Optional(CONF_HANDSHAKE, default=True): cv.boolean,
            # Drive the Wi-Fi icon on the AC display from our Wi-Fi state.
            cv.Optional(CONF_WIFI_LED, default=True): cv.boolean,
            cv.Optional(CONF_ON_EVENT): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(EventTrigger)}
            ),
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "arcelik_ac",
    baud_rate=9600,
    require_tx=True,
    require_rx=True,
    data_bits=8,
    parity="NONE",
    stop_bits=1,
)


async def to_code(config):
    var = await climate.new_climate(config)
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)

    cg.add(var.set_handshake_enabled(config[CONF_HANDSHAKE]))
    cg.add(var.set_wifi_led_enabled(config[CONF_WIFI_LED]))

    if CONF_INDOOR_TEMPERATURE in config:
        s = await sensor.new_sensor(config[CONF_INDOOR_TEMPERATURE])
        cg.add(var.set_indoor_temperature_sensor(s))
    if CONF_COIL_RAW in config:
        s = await sensor.new_sensor(config[CONF_COIL_RAW])
        cg.add(var.set_coil_raw_sensor(s))
    if CONF_LAST_FRAME in config:
        s = await text_sensor.new_text_sensor(config[CONF_LAST_FRAME])
        cg.add(var.set_last_frame_text_sensor(s))
    if CONF_LINK_STATUS in config:
        s = await text_sensor.new_text_sensor(config[CONF_LINK_STATUS])
        cg.add(var.set_link_status_text_sensor(s))

    if CONF_AC_MESSAGE in config:
        s = await text_sensor.new_text_sensor(config[CONF_AC_MESSAGE])
        cg.add(var.set_ac_message_text_sensor(s))
    if CONF_ENERGY_COUNTER in config:
        s = await sensor.new_sensor(config[CONF_ENERGY_COUNTER])
        cg.add(var.set_energy_counter_sensor(s))
    for conf in config[CONF_FIELD_SENSORS]:
        s = await sensor.new_sensor(conf)
        cg.add(var.add_field_sensor(conf[CONF_FIELD] & 0xFFC0, s))

    for conf in config.get(CONF_ON_EVENT, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger,
            [
                (cg.std_string, "event"),
                (cg.std_string, "detail"),
                (cg.std_string, "source"),
            ],
            conf,
        )
