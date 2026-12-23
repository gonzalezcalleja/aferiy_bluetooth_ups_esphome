#pragma once
#include <cstdint>
#include <cmath>

namespace esphome::p180 {
// Solo el bloque completo de estado renueva la telemetría.
// Los avisos espontáneos son indistinguibles de una respuesta a la consulta.
struct BleHealth {
  uint32_t last{}, sent{}, missed{}, crc_errors{}, incomplete{}, reconnects{}, latency{};
  bool seen{}, fresh{}, waiting{}, session{}, timed{}, saturated{};
  void poll(uint32_t now) {
    if (waiting) ++missed;
    sent = now;
    waiting = true;
  }
  void valid(uint32_t now) {
    if (waiting) {
      latency = now - sent;
      timed = true;
    }
    if (!session && seen) ++reconnects;
    waiting = saturated = false;
    seen = fresh = session = true;
    missed = 0;
    last = now;
  }
  bool expire(uint32_t now) {
    if (seen && now - last >= 0xFFFF0000u) saturated = true;
    if (!fresh || now - last < 20000u) return false;
    fresh = false;
    timed = false;
    return true;
  }
  void disconnect() {
    session = waiting = timed = fresh = false;
    missed = 0;
  }
  float age(uint32_t now) const {
    if (!seen) return NAN;
    return (saturated ? 0xFFFF0000u : now - last) / 1000u;
  }
};
}  // namespace esphome::p180
