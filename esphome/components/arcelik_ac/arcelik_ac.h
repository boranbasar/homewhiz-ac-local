#pragma once
// Arcelik / LG RAC indoor unit <-> Wi-Fi module UART (HomeWhiz "Kablosuz Baglanti Kiti").
// 9600 8N1. Frame: 04 00 00 00 | ADDR | CLASS | CMD | SEQ | LEN | PAYLOAD | CRC16-XMODEM (BE).
// ADDR 0x65 = module (us), 0x87 = indoor unit. Payload = LG-style TLV fields.

#include <deque>
#include <string>
#include <vector>

#include "esphome/components/climate/climate.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/uart/uart.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

namespace esphome {
namespace arcelik_ac {

static const uint8_t ADDR_MODULE = 0x65;
static const uint8_t ADDR_AC = 0x87;
static const uint8_t CMD_SET = 0x01;
static const uint8_t CMD_QUERY = 0x02;  // also AC heartbeat
static const uint8_t CMD_STATUS = 0x03;  // module status (Wi-Fi LED)
static const uint8_t CMD_REPORT = 0x04;
static const uint8_t CMD_ACK = 0x10;

// AC-side mode nibble (field 7E 4m)
static const uint8_t AC_MODE_COOL = 0;
static const uint8_t AC_MODE_DRY = 1;
static const uint8_t AC_MODE_FAN = 2;
static const uint8_t AC_MODE_HEAT = 4;
static const uint8_t AC_MODE_AUTO = 6;

enum class LinkState : uint8_t { HELLO, HANDSHAKE, RUNNING };

struct TxItem {
  uint8_t cls;
  uint8_t cmd;
  std::vector<uint8_t> payload;
  bool expect_ack;     // wait for 87 02 10 SEQ
  uint32_t gap_ms;     // pause after sending (or after ack)
  std::string label;   // for logs / events
  std::string source;  // ha | local | handshake
};

class ArcelikAC : public climate::Climate, public uart::UARTDevice, public Component {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void set_handshake_enabled(bool v) { this->handshake_enabled_ = v; }
  void set_wifi_led_enabled(bool v) { this->wifi_led_enabled_ = v; }
  void set_indoor_temperature_sensor(sensor::Sensor *s) { this->indoor_temp_sensor_ = s; }
  void set_coil_raw_sensor(sensor::Sensor *s) { this->coil_raw_sensor_ = s; }
  void set_last_frame_text_sensor(text_sensor::TextSensor *s) { this->last_frame_sensor_ = s; }
  void set_link_status_text_sensor(text_sensor::TextSensor *s) { this->link_status_sensor_ = s; }
  /// Last AC frame that is not a report / ACK / heartbeat / capability dump
  /// (pairing key combo = LG INIT_CONNECT, AC error messages, ...).
  void set_ac_message_text_sensor(text_sensor::TextSensor *s) { this->ac_message_sensor_ = s; }
  /// Energy counter from fields 8C80 (high) and 8CC0 (low, 0..99): high * 100 + low (unit unverified).
  void set_energy_counter_sensor(sensor::Sensor *s) { this->energy_counter_sensor_ = s; }
  /// Publish the raw value of any TLV field (id = first two bytes & 0xFFC0), e.g. ACC0 = power in W.
  void add_field_sensor(uint16_t field_id, sensor::Sensor *s) { this->field_sensors_.push_back({field_id, s}); }

  /// event, detail, source. Events: command_sent, command_acked, command_failed,
  /// state_changed, link_up, link_lost, ac_message (detail = frame hex from ADDR on).
  void add_on_event_callback(std::function<void(std::string, std::string, std::string)> &&cb) {
    this->event_callback_.add(std::move(cb));
  }

  /// Send an arbitrary TLV payload as a SET command (for experiments from a lambda).
  void send_raw_set(const std::vector<uint8_t> &payload);

 protected:
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;

  // RX
  void read_uart_();
  void handle_frame_(const std::vector<uint8_t> &f);
  void parse_fields_(const uint8_t *p, size_t len, bool full_state);
  // TX
  void send_frame_(uint8_t cls, uint8_t cmd, uint8_t seq, const std::vector<uint8_t> &payload);
  void send_ack_(uint8_t seq);
  void enqueue_(TxItem item);
  void process_tx_();
  void queue_mode_fan_temp_(const std::string &source);
  // link
  void set_link_state_(LinkState s);
  void start_handshake_();
  void update_wifi_led_();
  void emit_(const std::string &event, const std::string &detail, const std::string &source);

  static uint16_t crc16_xmodem_(const uint8_t *data, size_t len);
  static std::string hex_(const uint8_t *data, size_t len);
  static const char *mode_name_(climate::ClimateMode m);

  bool handshake_enabled_{true};
  bool wifi_led_enabled_{true};

  sensor::Sensor *indoor_temp_sensor_{nullptr};
  sensor::Sensor *coil_raw_sensor_{nullptr};
  text_sensor::TextSensor *last_frame_sensor_{nullptr};
  text_sensor::TextSensor *link_status_sensor_{nullptr};
  text_sensor::TextSensor *ac_message_sensor_{nullptr};
  sensor::Sensor *energy_counter_sensor_{nullptr};
  struct FieldSensor {
    uint16_t id;
    sensor::Sensor *sensor;
  };
  std::vector<FieldSensor> field_sensors_;
  int energy_hi_{-1};
  int energy_lo_{-1};

  CallbackManager<void(std::string, std::string, std::string)> event_callback_;

  std::vector<uint8_t> rx_buf_;
  uint32_t last_rx_byte_ms_{0};
  uint32_t last_valid_rx_ms_{0};
  int last_report_seq_{-1};

  LinkState link_state_{LinkState::HELLO};
  uint32_t last_hello_ms_{0};
  uint32_t hello_started_ms_{0};

  uint8_t tx_seq_{0};
  std::deque<TxItem> tx_queue_;
  bool tx_waiting_{false};
  uint8_t tx_waiting_seq_{0};
  uint8_t tx_retries_{0};
  uint32_t tx_sent_ms_{0};
  uint32_t tx_next_allowed_ms_{0};
  uint32_t last_command_ms_{0};  // last SET we sent (to tell confirmations from remote changes)

  int wifi_led_sent_{-1};  // -1 unknown, 0 off, 1 on
  uint32_t last_wifi_check_ms_{0};

  // last known AC state (from reports)
  bool ac_power_{false};
  uint8_t ac_mode_{AC_MODE_COOL};
  uint8_t ac_fan_{6};
  bool boost_{false};
  climate::ClimateMode last_on_mode_{climate::CLIMATE_MODE_COOL};
};

class EventTrigger : public Trigger<std::string, std::string, std::string> {
 public:
  explicit EventTrigger(ArcelikAC *parent) {
    parent->add_on_event_callback(
        [this](std::string event, std::string detail, std::string source) { this->trigger(event, detail, source); });
  }
};

}  // namespace arcelik_ac
}  // namespace esphome
