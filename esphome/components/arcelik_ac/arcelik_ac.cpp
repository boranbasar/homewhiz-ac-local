#include "arcelik_ac.h"

#include <cmath>

#include "esphome/core/log.h"
#ifdef USE_WIFI
#include "esphome/components/wifi/wifi_component.h"
#endif

namespace esphome {
namespace arcelik_ac {

static const char *const TAG = "arcelik_ac";

static const uint32_t HELLO_INTERVAL_MS = 300;
static const uint32_t HELLO_GIVE_UP_MS = 15000;    // AC already running and not answering hello: carry on
static const uint32_t LINK_TIMEOUT_MS = 10000;     // AC heartbeat is every ~0.4 s
static const uint32_t ACK_TIMEOUT_MS = 700;
static const uint8_t MAX_RETRIES = 2;
static const uint32_t RX_INTER_BYTE_TIMEOUT_MS = 60;
static const size_t MAX_FRAME = 4 + 5 + 255 + 2;

// TLV field ids = first two bytes masked with 0xFFC0 (10-bit type, 2-bit length code, 4-bit nibble).
static const uint16_t F_POWER = 0x7DC0;     // nibble 0 off / 1 on
static const uint16_t F_MODE = 0x7E40;      // nibble = mode
static const uint16_t F_FAN = 0x7E80;       // nibble = fan speed 2..6, 8 = chaos swing
static const uint16_t F_ROOM_T = 0x7F40;    // 1 byte, degC x2
static const uint16_t F_TARGET_T = 0x7F80;  // 1 byte, degC x2
static const uint16_t F_SWING_V = 0xC840;   // C8 40 = off, C8 50 64 = vertical swing
static const uint16_t F_BOOST = 0xC8C0;     // nibble 0/1
static const uint16_t F_COIL_RAW = 0xCC40;  // 1 byte, unknown scale (changes every few s)
static const uint16_t F_ENERGY_HI = 0x8C80;  // 1 byte, counts up (sent every ~49 s with ACC0)
static const uint16_t F_ENERGY_LO = 0x8CC0;  // 1 byte, 0..99

// ---------------------------------------------------------------- helpers

uint16_t ArcelikAC::crc16_xmodem_(const uint8_t *data, size_t len) {
  uint16_t crc = 0;
  for (size_t i = 0; i < len; i++) {
    crc ^= (uint16_t) data[i] << 8;
    for (int b = 0; b < 8; b++)
      crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
  }
  return crc;
}

std::string ArcelikAC::hex_(const uint8_t *data, size_t len) {
  std::string s;
  char buf[4];
  for (size_t i = 0; i < len; i++) {
    snprintf(buf, sizeof(buf), i ? " %02X" : "%02X", data[i]);
    s += buf;
  }
  return s;
}

const char *ArcelikAC::mode_name_(climate::ClimateMode m) {
  switch (m) {
    case climate::CLIMATE_MODE_OFF: return "off";
    case climate::CLIMATE_MODE_COOL: return "cool";
    case climate::CLIMATE_MODE_HEAT: return "heat";
    case climate::CLIMATE_MODE_DRY: return "dry";
    case climate::CLIMATE_MODE_FAN_ONLY: return "fan_only";
    case climate::CLIMATE_MODE_AUTO:
    case climate::CLIMATE_MODE_HEAT_COOL: return "auto";
    default: return "?";
  }
}

static climate::ClimateMode ac_to_climate_mode(uint8_t m) {
  switch (m) {
    case AC_MODE_COOL: return climate::CLIMATE_MODE_COOL;
    case AC_MODE_DRY: return climate::CLIMATE_MODE_DRY;
    case AC_MODE_FAN: return climate::CLIMATE_MODE_FAN_ONLY;
    case AC_MODE_HEAT: return climate::CLIMATE_MODE_HEAT;
    case AC_MODE_AUTO: return climate::CLIMATE_MODE_AUTO;  // HomeWhiz exposed it as "auto" too
    default: return climate::CLIMATE_MODE_COOL;
  }
}

static uint8_t climate_to_ac_mode(climate::ClimateMode m) {
  switch (m) {
    case climate::CLIMATE_MODE_DRY: return AC_MODE_DRY;
    case climate::CLIMATE_MODE_FAN_ONLY: return AC_MODE_FAN;
    case climate::CLIMATE_MODE_HEAT: return AC_MODE_HEAT;
    case climate::CLIMATE_MODE_HEAT_COOL:
    case climate::CLIMATE_MODE_AUTO: return AC_MODE_AUTO;
    default: return AC_MODE_COOL;
  }
}

// Fan: 2 quiet, 3 low, 4 medium, 5 middle, 6 high, 8 diffuse (natural / chaos swing)
static climate::ClimateFanMode ac_to_climate_fan(uint8_t f) {
  switch (f) {
    case 2: return climate::CLIMATE_FAN_QUIET;
    case 3: return climate::CLIMATE_FAN_LOW;
    case 4: return climate::CLIMATE_FAN_MEDIUM;
    case 5: return climate::CLIMATE_FAN_MIDDLE;
    case 8: return climate::CLIMATE_FAN_DIFFUSE;
    default: return climate::CLIMATE_FAN_HIGH;
  }
}

static uint8_t climate_to_ac_fan(climate::ClimateFanMode f) {
  switch (f) {
    case climate::CLIMATE_FAN_QUIET: return 2;
    case climate::CLIMATE_FAN_LOW: return 3;
    case climate::CLIMATE_FAN_MEDIUM: return 4;
    case climate::CLIMATE_FAN_MIDDLE: return 5;
    case climate::CLIMATE_FAN_DIFFUSE: return 8;
    default: return 6;
  }
}

// ---------------------------------------------------------------- lifecycle

void ArcelikAC::setup() {
  this->mode = climate::CLIMATE_MODE_OFF;
  this->target_temperature = 24;
  this->fan_mode = climate::CLIMATE_FAN_HIGH;
  this->swing_mode = climate::CLIMATE_SWING_OFF;
  this->preset = climate::CLIMATE_PRESET_NONE;
  this->hello_started_ms_ = millis();
  this->set_link_state_(LinkState::HELLO);
}

void ArcelikAC::dump_config() {
  ESP_LOGCONFIG(TAG, "Arcelik/LG AC (HomeWhiz UART)");
  ESP_LOGCONFIG(TAG, "  Handshake: %s, Wi-Fi LED: %s", YESNO(this->handshake_enabled_),
                YESNO(this->wifi_led_enabled_));
  for (auto &fs : this->field_sensors_)
    ESP_LOGCONFIG(TAG, "  Field sensor %04X: %s", fs.id, fs.sensor->get_name().c_str());
}

climate::ClimateTraits ArcelikAC::traits() {
  auto t = climate::ClimateTraits();
  t.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE);
  t.set_supported_modes({climate::CLIMATE_MODE_OFF, climate::CLIMATE_MODE_COOL, climate::CLIMATE_MODE_HEAT,
                         climate::CLIMATE_MODE_DRY, climate::CLIMATE_MODE_FAN_ONLY, climate::CLIMATE_MODE_AUTO});
  t.set_supported_fan_modes({climate::CLIMATE_FAN_QUIET, climate::CLIMATE_FAN_LOW, climate::CLIMATE_FAN_MEDIUM,
                             climate::CLIMATE_FAN_MIDDLE, climate::CLIMATE_FAN_HIGH, climate::CLIMATE_FAN_DIFFUSE});
  t.set_supported_swing_modes({climate::CLIMATE_SWING_OFF, climate::CLIMATE_SWING_VERTICAL});
  t.set_supported_presets({climate::CLIMATE_PRESET_NONE, climate::CLIMATE_PRESET_BOOST});
  t.set_visual_min_temperature(18);
  t.set_visual_max_temperature(30);
  t.set_visual_target_temperature_step(1);
  t.set_visual_current_temperature_step(0.5);
  return t;
}

void ArcelikAC::loop() {
  this->read_uart_();
  const uint32_t now = millis();

  switch (this->link_state_) {
    case LinkState::HELLO:
      if (!this->handshake_enabled_) {
        if (this->last_valid_rx_ms_ != 0)
          this->set_link_state_(LinkState::RUNNING);
        break;
      }
      if (now - this->last_hello_ms_ >= HELLO_INTERVAL_MS) {
        this->last_hello_ms_ = now;
        this->send_frame_(0x01, CMD_SET, this->tx_seq_++, {0xAA, 0x43});
      }
      if (now - this->hello_started_ms_ > HELLO_GIVE_UP_MS && this->last_valid_rx_ms_ != 0 &&
          now - this->last_valid_rx_ms_ < 2000) {
        ESP_LOGW(TAG, "AC talks but did not answer hello; continuing with handshake anyway");
        this->start_handshake_();
      }
      break;
    case LinkState::HANDSHAKE:
      if (this->tx_queue_.empty() && !this->tx_waiting_ && now >= this->tx_next_allowed_ms_)
        this->set_link_state_(LinkState::RUNNING);
      break;
    case LinkState::RUNNING:
      break;
  }

  if (this->link_state_ != LinkState::HELLO && this->last_valid_rx_ms_ != 0 &&
      now - this->last_valid_rx_ms_ > LINK_TIMEOUT_MS) {
    ESP_LOGW(TAG, "No frames from AC for %u ms, restarting handshake", (unsigned) LINK_TIMEOUT_MS);
    this->emit_("link_lost", "no frames for 10 s", "local");
    this->tx_queue_.clear();
    this->tx_waiting_ = false;
    this->wifi_led_sent_ = -1;
    this->hello_started_ms_ = now;
    this->last_valid_rx_ms_ = 0;
    this->set_link_state_(LinkState::HELLO);
  }

  if (this->link_state_ == LinkState::RUNNING && now - this->last_wifi_check_ms_ > 2000) {
    this->last_wifi_check_ms_ = now;
    this->update_wifi_led_();
  }

  this->process_tx_();
}

void ArcelikAC::set_link_state_(LinkState s) {
  this->link_state_ = s;
  const char *name = s == LinkState::HELLO ? "hello" : s == LinkState::HANDSHAKE ? "handshake" : "running";
  ESP_LOGI(TAG, "Link state: %s", name);
  if (this->link_status_sensor_ != nullptr)
    this->link_status_sensor_->publish_state(name);
  if (s == LinkState::RUNNING)
    this->emit_("link_up", "handshake done", "local");
}

void ArcelikAC::start_handshake_() {
  this->set_link_state_(LinkState::HANDSHAKE);
  // Same order and spacing as the stock module after power-up (capture full2, t = 76..86 s).
  this->enqueue_({0x02, CMD_QUERY, {0x7D, 0x41}, false, 1000, "query 7D41", "handshake"});
  this->enqueue_({0x02, CMD_QUERY, {0x7D, 0x42}, false, 1000, "query 7D42", "handshake"});
  this->enqueue_({0x01, CMD_STATUS, {0xAA, 0xC0}, false, 1500, "wifi led off", "handshake"});
  this->enqueue_({0x02, CMD_QUERY, {0xE6, 0x00}, true, 2000, "query E600", "handshake"});
}

void ArcelikAC::update_wifi_led_() {
  if (!this->wifi_led_enabled_)
    return;
  bool connected = false;
#ifdef USE_WIFI
  connected = wifi::global_wifi_component != nullptr && wifi::global_wifi_component->is_connected();
#endif
  if ((int) connected == this->wifi_led_sent_)
    return;
  this->wifi_led_sent_ = connected;
  this->enqueue_({0x01, CMD_STATUS, {0xAA, (uint8_t) (connected ? 0xC1 : 0xC0)}, false, 300,
                  connected ? "wifi led on" : "wifi led off", "local"});
}

void ArcelikAC::emit_(const std::string &event, const std::string &detail, const std::string &source) {
  ESP_LOGD(TAG, "event %s: %s (%s)", event.c_str(), detail.c_str(), source.c_str());
  this->event_callback_.call(event, detail, source);
}

// ---------------------------------------------------------------- RX

void ArcelikAC::read_uart_() {
  const uint32_t now = millis();
  if (!this->rx_buf_.empty() && now - this->last_rx_byte_ms_ > RX_INTER_BYTE_TIMEOUT_MS)
    this->rx_buf_.clear();

  uint8_t c;
  while (this->available() && this->read_byte(&c)) {
    this->last_rx_byte_ms_ = now;
    this->rx_buf_.push_back(c);

    // keep the buffer aligned on the 04 00 00 00 preamble
    while (!this->rx_buf_.empty()) {
      const size_t n = this->rx_buf_.size();
      static const uint8_t PRE[4] = {0x04, 0x00, 0x00, 0x00};
      bool prefix_ok = true;
      for (size_t i = 0; i < n && i < 4; i++)
        if (this->rx_buf_[i] != PRE[i])
          prefix_ok = false;
      if (!prefix_ok) {
        this->rx_buf_.erase(this->rx_buf_.begin());
        continue;
      }
      if (n < 9)
        break;
      const size_t total = 9 + this->rx_buf_[8] + 2;
      if (n < total)
        break;
      const uint16_t want = crc16_xmodem_(this->rx_buf_.data(), total - 2);
      const uint16_t got = ((uint16_t) this->rx_buf_[total - 2] << 8) | this->rx_buf_[total - 1];
      if (want == got) {
        std::vector<uint8_t> frame(this->rx_buf_.begin(), this->rx_buf_.begin() + total);
        this->rx_buf_.erase(this->rx_buf_.begin(), this->rx_buf_.begin() + total);
        this->handle_frame_(frame);
      } else {
        ESP_LOGW(TAG, "CRC mismatch (%04X != %04X): %s", got, want, hex_(this->rx_buf_.data(), total).c_str());
        this->rx_buf_.erase(this->rx_buf_.begin());
      }
    }
    if (this->rx_buf_.size() > MAX_FRAME)
      this->rx_buf_.clear();
  }
}

void ArcelikAC::handle_frame_(const std::vector<uint8_t> &f) {
  const uint8_t addr = f[4], cls = f[5], cmd = f[6], seq = f[7], len = f[8];
  const uint8_t *payload = f.data() + 9;
  if (addr != ADDR_AC) {
    ESP_LOGV(TAG, "ignoring frame from %02X", addr);
    return;
  }
  this->last_valid_rx_ms_ = millis();

  if (cmd == CMD_ACK) {
    if (this->link_state_ == LinkState::HELLO && cls == 0x01) {
      ESP_LOGI(TAG, "AC answered hello");
      this->start_handshake_();
      return;
    }
    if (this->tx_waiting_ && seq == this->tx_waiting_seq_) {
      const TxItem &item = this->tx_queue_.front();
      if (item.source != "handshake")
        this->emit_("command_acked", item.label, item.source);
      this->tx_queue_.pop_front();
      this->tx_waiting_ = false;
    }
    return;
  }

  if (cmd == CMD_QUERY && len == 2 && payload[0] == 0xAA && payload[1] == 0x42) {
    // AC heartbeat ~every 0.4 s, no answer expected
    if (this->link_state_ == LinkState::HELLO && !this->handshake_enabled_)
      this->set_link_state_(LinkState::RUNNING);
    return;
  }

  if (this->last_frame_sensor_ != nullptr)
    this->last_frame_sensor_->publish_state(hex_(f.data() + 4, f.size() - 6));

  if (cmd == CMD_REPORT) {
    // The AC repeats each report (3x) until it is acknowledged.
    this->send_ack_(seq);
    if ((int) seq == this->last_report_seq_)
      return;
    this->last_report_seq_ = seq;
    ESP_LOGD(TAG, "report #%02X: %s", seq, hex_(payload, len).c_str());
    this->parse_fields_(payload, len, true);
    return;
  }

  if (cls == 0x02 && cmd == CMD_SET) {
    // 87 02 01: capability dump after query 7D41; keep it in the log for later decoding.
    ESP_LOGD(TAG, "capability dump seq %02X: %s", seq, hex_(payload, len).c_str());
    return;
  }

  // Anything else: per the stock firmware the AC can send INIT_CONNECT (remote pairing key combo),
  // ERROR and SDS (smart diagnosis) messages. Their bytes are not known yet: surface them.
  const std::string hex = hex_(f.data() + 4, f.size() - 6);
  ESP_LOGI(TAG, "AC message cls %02X cmd %02X seq %02X: %s", cls, cmd, seq, hex_(payload, len).c_str());
  if (this->ac_message_sensor_ != nullptr)
    this->ac_message_sensor_->publish_state(hex);
  this->emit_("ac_message", hex, "ac");
}

void ArcelikAC::parse_fields_(const uint8_t *p, size_t len, bool /*full_state*/) {
  const bool old_power = this->ac_power_;
  const uint8_t old_mode = this->ac_mode_, old_fan = this->ac_fan_;
  const float old_target = this->target_temperature;
  const auto old_swing = this->swing_mode;
  const bool old_boost = this->boost_;
  bool climate_dirty = false;
  this->energy_hi_ = this->energy_lo_ = -1;  // both halves must come in the same report

  size_t i = 0;
  while (i + 2 <= len) {
    const uint16_t w = ((uint16_t) p[i] << 8) | p[i + 1];
    const uint16_t id = w & 0xFFC0;
    const uint8_t lc = (w >> 4) & 0x03;
    const uint8_t nib = w & 0x0F;
    const size_t extra = lc == 3 ? 4 : lc;
    if (i + 2 + extra > len) {
      ESP_LOGW(TAG, "truncated field at %u: %s", (unsigned) i, hex_(p, len).c_str());
      break;
    }
    uint32_t val = nib;
    for (size_t k = 0; k < extra; k++)
      val = (val << 8) | p[i + 2 + k];

    for (auto &fs : this->field_sensors_) {
      if (fs.id == id)
        fs.sensor->publish_state(val);
    }
    if (id == F_ENERGY_HI && extra <= 1)
      this->energy_hi_ = val;
    if (id == F_ENERGY_LO && extra <= 1)
      this->energy_lo_ = val;

    switch (id) {
      case F_POWER:
        this->ac_power_ = nib != 0;
        climate_dirty = true;
        break;
      case F_MODE:
        this->ac_mode_ = nib;
        climate_dirty = true;
        break;
      case F_FAN:
        this->ac_fan_ = nib;
        this->fan_mode = ac_to_climate_fan(nib);
        climate_dirty = true;
        break;
      case F_ROOM_T:
        if (extra == 1) {
          this->current_temperature = p[i + 2] / 2.0f;
          if (this->indoor_temp_sensor_ != nullptr)
            this->indoor_temp_sensor_->publish_state(this->current_temperature);
          climate_dirty = true;
        }
        break;
      case F_TARGET_T:
        if (extra == 1) {
          this->target_temperature = p[i + 2] / 2.0f;
          climate_dirty = true;
        }
        break;
      case F_SWING_V:
        this->swing_mode = (lc > 0 || nib != 0) ? climate::CLIMATE_SWING_VERTICAL : climate::CLIMATE_SWING_OFF;
        climate_dirty = true;
        break;
      case F_BOOST:
        this->boost_ = nib != 0;
        this->preset = this->boost_ ? climate::CLIMATE_PRESET_BOOST : climate::CLIMATE_PRESET_NONE;
        climate_dirty = true;
        break;
      case F_COIL_RAW:
        if (extra == 1 && this->coil_raw_sensor_ != nullptr)
          this->coil_raw_sensor_->publish_state(p[i + 2]);
        break;
      default:
        ESP_LOGV(TAG, "field %04X len %u val %X", w, (unsigned) extra, (unsigned) val);
        break;
    }
    i += 2 + extra;
  }

  if (this->energy_counter_sensor_ != nullptr && this->energy_hi_ >= 0 && this->energy_lo_ >= 0) {
    this->energy_counter_sensor_->publish_state(this->energy_hi_ * 100 + this->energy_lo_);
  }

  if (!climate_dirty)
    return;

  if (this->ac_power_) {
    this->mode = ac_to_climate_mode(this->ac_mode_);
    this->last_on_mode_ = this->mode;
  } else {
    this->mode = climate::CLIMATE_MODE_OFF;
  }
  this->publish_state();

  // Log real state changes (not room temperature updates). Changes we did not command
  // come from the remote, the AC panel or the AC itself.
  std::string detail;
  char buf[64];
  if (old_power != this->ac_power_ || (this->ac_power_ && old_mode != this->ac_mode_)) {
    snprintf(buf, sizeof(buf), "mode %s; ", mode_name_(this->mode));
    detail += buf;
  }
  if (old_fan != this->ac_fan_) {
    snprintf(buf, sizeof(buf), "fan %u; ", this->ac_fan_);
    detail += buf;
  }
  if (!std::isnan(old_target) && old_target != this->target_temperature) {
    snprintf(buf, sizeof(buf), "target %.1f C; ", this->target_temperature);
    detail += buf;
  }
  if (old_swing != this->swing_mode)
    detail += this->swing_mode == climate::CLIMATE_SWING_VERTICAL ? "swing on; " : "swing off; ";
  if (old_boost != this->boost_)
    detail += this->boost_ ? "boost on; " : "boost off; ";
  if (!detail.empty()) {
    // within 3 s of our own SET: the AC confirming it; otherwise remote / panel / the AC itself
    const bool ours = this->last_command_ms_ != 0 && millis() - this->last_command_ms_ < 3000;
    this->emit_("state_changed", detail, ours ? "ac_confirm" : "ac");
  }
}

// ---------------------------------------------------------------- TX

void ArcelikAC::send_frame_(uint8_t cls, uint8_t cmd, uint8_t seq, const std::vector<uint8_t> &payload) {
  std::vector<uint8_t> f = {0x04, 0x00, 0x00, 0x00, ADDR_MODULE, cls, cmd, seq, (uint8_t) payload.size()};
  f.insert(f.end(), payload.begin(), payload.end());
  const uint16_t crc = crc16_xmodem_(f.data(), f.size());
  f.push_back(crc >> 8);
  f.push_back(crc & 0xFF);
  this->write_array(f);
  this->flush();
  ESP_LOGV(TAG, "TX %s", hex_(f.data(), f.size()).c_str());
}

void ArcelikAC::send_ack_(uint8_t seq) { this->send_frame_(0x01, CMD_ACK, seq, {}); }

void ArcelikAC::enqueue_(TxItem item) { this->tx_queue_.push_back(std::move(item)); }

void ArcelikAC::process_tx_() {
  const uint32_t now = millis();
  if (this->tx_queue_.empty())
    return;

  if (this->tx_waiting_) {
    if (now - this->tx_sent_ms_ < ACK_TIMEOUT_MS)
      return;
    TxItem &item = this->tx_queue_.front();
    if (this->tx_retries_ < MAX_RETRIES) {
      this->tx_retries_++;
      ESP_LOGW(TAG, "no ACK for '%s', retry %u", item.label.c_str(), this->tx_retries_);
      this->send_frame_(item.cls, item.cmd, this->tx_waiting_seq_, item.payload);
      this->tx_sent_ms_ = now;
      return;
    }
    ESP_LOGE(TAG, "command '%s' not acknowledged by AC", item.label.c_str());
    this->emit_("command_failed", item.label, item.source);
    this->tx_queue_.pop_front();
    this->tx_waiting_ = false;
    return;
  }

  if (now < this->tx_next_allowed_ms_)
    return;
  if (this->link_state_ == LinkState::HELLO)
    return;

  TxItem &item = this->tx_queue_.front();
  const uint8_t seq = this->tx_seq_++;
  this->send_frame_(item.cls, item.cmd, seq, item.payload);
  ESP_LOGD(TAG, "sent '%s' seq %02X: %s", item.label.c_str(), seq, hex_(item.payload.data(), item.payload.size()).c_str());
  if (item.source != "handshake")
    this->emit_("command_sent", item.label, item.source);
  if (item.cmd == CMD_SET)
    this->last_command_ms_ = now;
  this->tx_next_allowed_ms_ = now + item.gap_ms;
  if (item.expect_ack) {
    this->tx_waiting_ = true;
    this->tx_waiting_seq_ = seq;
    this->tx_retries_ = 0;
    this->tx_sent_ms_ = now;
  } else {
    this->tx_queue_.pop_front();
  }
}

void ArcelikAC::queue_mode_fan_temp_(const std::string &source) {
  climate::ClimateMode m = this->mode == climate::CLIMATE_MODE_OFF ? this->last_on_mode_ : this->mode;
  const uint8_t mode_n = climate_to_ac_mode(m);
  const uint8_t fan_n = climate_to_ac_fan(this->fan_mode.value_or(climate::CLIMATE_FAN_HIGH));
  float t = std::isnan(this->target_temperature) ? 24.0f : this->target_temperature;
  t = clamp(std::round(t), 18.0f, 30.0f);
  const uint8_t tt = (uint8_t) (t * 2);
  char label[64];
  snprintf(label, sizeof(label), "set %s fan %u %.0f C", mode_name_(m), fan_n, t);
  this->enqueue_({0x02, CMD_SET, {0x7E, (uint8_t) (0x40 | mode_n), 0x7E, (uint8_t) (0x80 | fan_n), 0x7F, 0x90, tt},
                  true, 400, label, source});
}

void ArcelikAC::control(const climate::ClimateCall &call) {
  bool send_main = false;

  if (call.get_target_temperature().has_value()) {
    this->target_temperature = *call.get_target_temperature();
    send_main = true;
  }
  if (call.get_fan_mode().has_value()) {
    this->fan_mode = *call.get_fan_mode();
    send_main = true;
  }
  if (call.get_mode().has_value()) {
    const auto m = *call.get_mode();
    if (m == climate::CLIMATE_MODE_OFF) {
      this->mode = m;
      this->enqueue_({0x02, CMD_SET, {0x7D, 0xC0}, true, 400, "power off", "ha"});
      send_main = false;
    } else {
      this->mode = m;
      this->last_on_mode_ = m;
      send_main = true;
    }
  } else if (send_main && this->mode == climate::CLIMATE_MODE_OFF) {
    // Only temperature/fan changed while off: remember it, do not switch the AC on.
    send_main = false;
  }
  if (send_main)
    this->queue_mode_fan_temp_("ha");

  if (call.get_swing_mode().has_value()) {
    this->swing_mode = *call.get_swing_mode();
    if (this->swing_mode == climate::CLIMATE_SWING_VERTICAL)
      this->enqueue_({0x02, CMD_SET, {0xC8, 0x50, 0x64}, true, 400, "swing vertical", "ha"});
    else
      this->enqueue_({0x02, CMD_SET, {0xC8, 0x40}, true, 400, "swing off", "ha"});
  }

  if (call.get_preset().has_value()) {
    const bool boost = *call.get_preset() == climate::CLIMATE_PRESET_BOOST;
    this->preset = *call.get_preset();
    this->enqueue_({0x02, CMD_SET, {0xC8, (uint8_t) (boost ? 0xC1 : 0xC0)}, true, 600,
                    boost ? "boost on" : "boost off", "ha"});
    // After boost off the AC fell back to cool 18 C on its own (capture full3): restore our state.
    if (!boost && this->mode != climate::CLIMATE_MODE_OFF)
      this->queue_mode_fan_temp_("ha");
  }

  this->publish_state();  // optimistic; the next AC report confirms or corrects it
}

void ArcelikAC::send_raw_set(const std::vector<uint8_t> &payload) {
  this->enqueue_({0x02, CMD_SET, payload, true, 400, "raw " + hex_(payload.data(), payload.size()), "ha"});
}

}  // namespace arcelik_ac
}  // namespace esphome
