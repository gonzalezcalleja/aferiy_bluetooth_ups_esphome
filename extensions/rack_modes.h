#pragma once
#include <cstdint>
#include <cstdio>
#include <string>

namespace esphome::p180 {
// P180 V1. La app escribe R75 entero. Nunca aceptar palabras desde HA.
class RackModes {
 public:
  enum Action { NONE, POLL, SEND };
  bool active() const { return phase_ != IDLE; }
  bool busy() const { return active() && phase_ != ARMED; }
  std::string status() const { return msg_; }
  std::string selection(bool eco) const {
    return active() && eco == eco_ ? (enable_ ? "Activar" : "Desactivar") : "Sin cambios";
  }
  void stage(bool eco, int op, uint32_t now, bool h27) {
    if (busy()) return;
    if (h27) return finish("Espere a que termine el ajuste H27");
    if (op == 0) {
      if (active() && eco == eco_) finish("Cancelado");
      return;
    }
    if (op != 1 && op != 2) return finish("Solicitud no válida");
    if (!safe_ || now - sampled_ > 6500) return finish("Bloqueado. Revise red, salida AC y R75");
    eco_ = eco;
    enable_ = op == 1;
    base_ = current_;
    if (bool(base_ & bit()) == enable_) return finish("Sin cambios. Ya coincide con R75");
    since_ = now;
    phase_ = ARMED;
    std::snprintf(msg_, sizeof(msg_), "Confirme en 60 s para %s %s", enable_ ? "activar" : "desactivar", name());
  }
  void confirm(bool eco, uint32_t now) {
    if (phase_ != ARMED || eco_ != eco) return;
    if (now - since_ >= 60000 || !safe_ || now - sampled_ > 6500) return finish("Confirmación caducada o sin datos");
    phase_ = REQUEST;
    since_ = now;
    say("Comprobando red, salida AC y R75");
  }
  void lost() {
    safe_ = false;
    if (active()) finish(sent() ? "Sin verificación. Compruebe la salida AC y el modo" : "Cancelado por falta de datos fiables");
  }
  void failed() { safe_ = false; finish("Error de envío. Sin reintento. Revise el modo"); }
  void receive(const uint16_t *r, uint32_t now) {
    sampled_ = now;
    current_ = r[75];
    // Tensión (décimas), frecuencia de entrada (centésimas) y salida (décimas).
    safe_ = allowed(current_) && (r[53] & 0x20) &&
            r[8] >= 2070 && r[8] <= 2530 && r[9] >= 4900 && r[9] <= 5100 &&
            r[10] >= 2070 && r[10] <= 2530 && r[11] >= 490 && r[11] <= 510;
    if (!active()) return;
    if (!safe_) return finish(sent() ? "Sin verificar. Revise red, salida AC y R75" : "Cancelado. Red, salida AC o R75 no válidos");
    if (phase_ == VERIFY) {
      if (now - since_ >= 2500 || current_ != (base_ ^ bit())) return finish("R75 no confirmado. Compruebe el modo y la salida AC");
      phase_ = IDLE;
      std::snprintf(msg_, sizeof(msg_), "Verificado en R75. %s %s. AC encendida", name(), enable_ ? "ON" : "OFF");
    } else if (phase_ != SETTLE) {
      if (current_ != base_) return finish("R75 cambió. Vuelva a seleccionar");
      if (phase_ == PRECHECK) {
        if (now - since_ >= 1500) return finish("Lectura previa tardía. Sin envío");
        phase_ = READY;
      }
    }
  }
  Action next(uint32_t now, bool free) {
    const auto age = now - since_;
    if (phase_ == ARMED && age >= 60000) finish("Confirmación caducada");
    if (busy() && age >= 2500) { lost(); return NONE; }
    if (!free) return NONE;
    if (phase_ == REQUEST) { phase_ = PRECHECK; since_ = now; return POLL; }
    if (phase_ == READY) {
      if (now - sampled_ > 750 || !safe_ || current_ != base_) { lost(); return NONE; }
      phase_ = SENDING;
      return SEND;
    }
    if (phase_ == SETTLE && age >= 1500) { phase_ = VERIFY; since_ = now; return POLL; }
    return NONE;
  }
  bool encode(uint8_t (&buf)[9], uint32_t now, uint16_t (*crc)(const uint8_t *, uint16_t)) {
    if (phase_ != SENDING || !safe_ || now - sampled_ > 750 || current_ != base_ || !allowed(base_)) return false;
    const uint16_t target = base_ ^ bit();
    if (!allowed(target) || bool(target & bit()) != enable_) return false;
    // R75 solamente, una palabra. Comprobación final sobre los bytes a transmitir.
    buf[0]=0x11; buf[1]=0x05; buf[2]=75; buf[3]=0; buf[4]=1;
    buf[5]=uint8_t(target >> 8); buf[6]=uint8_t(target);
    const uint16_t diff = ((uint16_t(buf[5]) << 8) | buf[6]) ^ current_;
    if (!(buf[6] & 0x10) || (buf[5] & 0x40) || diff != (eco_ ? 0x2000 : 0x0040)) return false;
    const auto sum = crc(buf, 7);
    buf[7]=uint8_t(sum >> 8); buf[8]=uint8_t(sum);
    since_ = now;
    phase_ = SETTLE;
    say("Esperando lectura de verificación");
    return true;
  }
 private:
  // Solo bits documentados 1..7 y 13. Rechazar cualquier otro, incluido apagado (14).
  static bool allowed(uint16_t word) { return (word & 0x10) && !(word & ~0x20FEu); }
  uint16_t bit() const { return eco_ ? 0x2000 : 0x0040; }
  const char *name() const { return eco_ ? "ECO" : "carga silenciosa"; }
  enum Phase { IDLE, ARMED, REQUEST, PRECHECK, READY, SENDING, SETTLE, VERIFY };
  Phase phase_{IDLE};
  uint32_t sampled_{}, since_{};
  uint16_t current_{}, base_{};
  bool eco_{}, enable_{}, safe_{};
  char msg_[120]{"Seleccione el modo y confirme en 60 s"};
  bool sent() const { return phase_ == SETTLE || phase_ == VERIFY; }
  void say(const char *s) { std::snprintf(msg_, sizeof(msg_), "%s", s); }
  void finish(const char *s) { phase_ = IDLE; say(s); }
};
}  // namespace esphome::p180
