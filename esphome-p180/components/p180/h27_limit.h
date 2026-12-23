#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace esphome::p180 {
// Sin persistencia. El selector propone y solo el botón autoriza una operación.
class H27Limit {
 public:
  bool active() const { return phase_ != IDLE; }
  enum Action { NONE, READ, WRITE };
  std::string status() const { return message_; }
  float selected() const { return phase_ != IDLE ? target_ / 10.f : known_ ? actual_ / 10.f : NAN; }
  void stage(float value, uint32_t now) {
    if (busy()) return;
    if (!known_ || now - sampled_ > 75000) return finish("Espere una lectura reciente de H27");
    if (!std::isfinite(value) || value < 60 || value > 100 || value != std::round(value))
      return finish("Valor no válido. Elija un entero entre 60 y 100");
    target_ = static_cast<uint16_t>(value * 10);
    if (target_ == actual_) return finish("Sin cambios. Ya coincide con H27");
    baseline_ = actual_;
    phase_ = ARMED;
    since_ = now;
    std::snprintf(message_, sizeof(message_), "Confirmar %u %% en 60 s. Actual %u %%", unsigned(target_/10), unsigned(actual_/10));
  }
  void confirm(uint32_t now) {
    if (phase_ != ARMED) return;
    if (now - since_ >= 60000) return finish("Confirmación caducada. Sin envío");
    phase_ = REQUEST;
    since_ = now;
    say("Comprobando H27 antes del envío");
  }
  void lost() {
    known_ = false;
    if (phase_ != IDLE) finish(sent() ? "Resultado desconocido tras perder BLE. Revise H27" : "Cancelado por pérdida de datos. Sin envío");
  }
  void receive(uint16_t raw, uint32_t now) {
    if (raw < 600 || raw > 1000 || raw % 10) {
      known_ = false;
      return finish("Lectura H27 no válida. Revise el límite");
    }
    known_ = true;
    actual_ = raw;
    sampled_ = now;
    if (phase_ == VERIFY) {
      if (now - since_ >= 4000) return finish("Lectura tardía. Compruebe H27");
      phase_ = IDLE;
      encoded_ = false;
      if (raw == target_)
        std::snprintf(message_, sizeof(message_), "Verificado por lectura de H27 al %u %%", unsigned(raw/10));
      else
        std::snprintf(message_, sizeof(message_), "No verificado. Solicitado %u %%, leído %u %%", unsigned(target_/10), unsigned(raw/10));
    } else if (phase_ != IDLE && phase_ != SETTLE) {
      if (raw != baseline_) return finish("H27 ha cambiado. Cancelado sin envío");
      if (phase_ == PRECHECK) {
        if (now - since_ >= 4000) return finish("Lectura previa tardía. Sin envío");
        phase_ = READY;
      }
    }
  }
  Action next(uint32_t now, bool free) {
    const auto age = now - since_;
    if (phase_ == ARMED && age >= 60000) finish("Confirmación caducada. Sin envío");
    if (busy() && age >= 4000) {
      if (sent()) known_ = false;
      finish(sent() ? "Sin verificación. Compruebe H27 antes de repetir" : "Tiempo agotado. Sin envío");
    }
    if (!free) return NONE;
    if (phase_ == REQUEST) { phase_ = PRECHECK; since_ = now; return READ; }
    if (phase_ == READY && known_ && baseline_ == actual_) {
      phase_ = SETTLE;
      since_ = now;
      say("Esperando verificación de H27");
      return WRITE;
    }
    if (phase_ == SETTLE && age >= 1500) { phase_ = VERIFY; since_ = now; return READ; }
    return NONE;
  }
  // Trama V1 de la app. Dirección de registro de un byte y cantidad fija de una palabra.
  bool encode(uint8_t (&buf)[9], uint16_t (*crc)(const uint8_t *, uint16_t)) {
    if (phase_ != SETTLE || encoded_ || target_ < 600 || target_ > 1000 || target_ % 10) return false;
    encoded_ = true;
    buf[0]=0x11; buf[1]=0x06; buf[2]=27; buf[3]=0; buf[4]=1;
    buf[5]=uint8_t(target_ >> 8); buf[6]=uint8_t(target_);
    const auto sum = crc(buf, 7);
    buf[7]=uint8_t(sum >> 8); buf[8]=uint8_t(sum);
    return true;
  }
  void failed() { known_ = false; finish("Error de envío. Revise H27. Sin reintento"); }
 private:
  enum Phase { IDLE, ARMED, REQUEST, PRECHECK, READY, SETTLE, VERIFY };
  Phase phase_{IDLE};
  uint32_t since_{}, sampled_{};
  uint16_t actual_{}, target_{}, baseline_{};
  bool known_{}, encoded_{};
  char message_[120]{"Seleccione un límite y confirme en 60 s"};
  bool busy() const { return phase_ != IDLE && phase_ != ARMED; }
  bool sent() const { return phase_ == SETTLE || phase_ == VERIFY; }
  void say(const char *s) { std::snprintf(message_, sizeof(message_), "%s", s); }
  void finish(const char *s) { phase_ = IDLE; encoded_ = false; say(s); }
};
}  // namespace esphome::p180
