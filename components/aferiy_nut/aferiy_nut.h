#pragma once
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "server.h"

namespace esphome::aferiy_nut {
class Nut : public Component, public Server {
 public:
  void watch(unsigned i, sensor::Sensor *sensor) {
    sensor->add_on_raw_state_callback([this, i](float value) {
      values_[i] = value;
      received_ |= 1U << i;
    });
  }
  void flag(unsigned i, binary_sensor::BinarySensor *sensor) { flags_[i] = sensor; }
  void low_battery(bool enabled) { telemetry.enable_lb = enabled; }
  void loop() override {
    uint32_t now = millis();
    telemetry.fresh(now);
    // P180 publica el bloque de registros y al final los indicadores de conexión y red.
    if (!flags_[0]->has_state() || !flags_[0]->state || !flags_[1]->has_state() || !flags_[2]->has_state()) {
      telemetry.invalidate();
    } else if (received_ == 0xff) {
      telemetry.update({values_[0], values_[1], values_[2], values_[3], values_[4], values_[5],
                        values_[6], values_[7], flags_[1]->state, flags_[2]->state}, now);
    }
    received_ = 0;
    if (listener() < 0 && (!attempted_ || now - attempt_ >= 5000)) {
      attempted_ = true;
      attempt_ = now;
      if (start()) this->status_clear_warning();
      else this->status_set_warning();
    }
    tick(now);
  }
  void on_shutdown() override {
    stop();
  }
 private:
  float values_[8]{};
  binary_sensor::BinarySensor *flags_[3]{};
  uint8_t received_{};
  bool attempted_{};
  uint32_t attempt_{};
};
}  // namespace esphome::aferiy_nut
