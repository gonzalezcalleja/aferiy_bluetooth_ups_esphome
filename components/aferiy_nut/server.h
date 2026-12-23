#pragma once
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <cstdio>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "lwip/sockets.h"
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#endif

namespace esphome::aferiy_nut {
using std::string;

struct Sample {
  float charge, minutes, charging, watts, vin, hz, vout, out_hz;
  bool grid, output;
};

struct Telemetry {
  Sample data{};
  uint32_t last{}, low_since{};
  uint32_t confirm_ms{15000};
  unsigned percent{5}, minutes{5};
  bool seen{}, valid{}, low{}, enable_lb{};
  void limits(float pct, float mins, float seconds) {
    if (!(pct >= 1 && pct <= 50 && mins >= 1 && mins <= 60 && seconds >= 5 && seconds <= 180)) return;
    if (percent == pct && minutes == mins && confirm_ms == seconds * 1000) return;
    percent = static_cast<unsigned>(pct);
    minutes = static_cast<unsigned>(mins);
    confirm_ms = static_cast<uint32_t>(seconds) * 1000;
    low = false;
  }
  void invalidate() { valid = low = false; }
  bool fresh(uint32_t now) {
    if (now - last >= 20000) invalidate();
    return valid;
  }
  void update(Sample s, uint32_t now) {
    fresh(now);
    // Una entrada incoherente o una salida sin tensión no demuestra un corte.
    if (!(s.charge >= 0 && s.charge <= 100 && s.output && s.vout >= 180 && s.vout <= 265 &&
          s.out_hz >= 45 && s.out_hz <= 65 &&
          (s.grid ? (s.hz >= 45 && s.hz <= 65 && s.vin >= 180 && s.vin <= 265)
                  : (s.hz == 0 && s.vin < 10 && s.vin >= 0)))) {
      invalidate();
      return;
    }
    // Las muestras llegan cada 5 s. Un sondeo perdido interrumpe la confirmación.
    if (now - last > 8000) low = false;
    seen = true;
    data = s;
    valid = true;
    last = now;
    bool critical = !s.grid && (s.charge <= percent || (s.minutes > 0 && s.minutes <= minutes));
    if (!low && critical) low_since = now;
    low = critical;
  }
  bool confirmed() const { return valid && low && last - low_since >= confirm_ms; }
  string status() const {
    // upsmon debe seguir recibiendo respuestas aunque falle BLE.
    if (!seen) return "";
    if (!valid) return data.grid ? "OL" : "OB";
    if (data.grid) return data.charging > 0 ? "OL CHRG" : "OL";
    return enable_lb && confirmed() ? "OB DISCHRG LB" : "OB DISCHRG";
  }
};

struct User {
  uint32_t ip;
  string name, password;
  uint64_t last_read{0};
  uint32_t denied{0};
  bool seen{false};
};
struct Peer {
  int fd{-1};
  uint32_t ip{}, activity{};
  string rx, tx, name, password;
  bool logged{}, closing{};
  void drop() {
    if (fd >= 0) ::close(fd);
    *this = Peer{};
  }
};

class Server {
 public:
  Telemetry telemetry;
  void allow(const char *ip, const char *name, const char *password) {
    users_.push_back({inet_addr(ip), name, password});
  }
  bool connected_user(const char *username) const {
    for (const auto &p : peers_)
      if (p.logged && !p.closing && p.name == username) return true;
    return false;
  }
  float read_age(const char *username) const {
    for (const auto &u : users_)
      if (u.name == username && u.seen) return (elapsed_ - u.last_read) / 1000ULL;
    return NAN;
  }
  bool active(const char *username) const { return read_age(username) < 150; }
  uint32_t denied_logins(const char *username) const {
    for (const auto &u : users_) if (u.name == username) return u.denied;
    return 0;
  }
  unsigned sessions() const {
    unsigned n = 0;
    for (const auto &p : peers_) if (p.logged) ++n;
    return n;
  }
  void stop() {
    if (listener_ >= 0) ::close(listener_);
    listener_ = -1;
    for (auto &p : peers_) if (p.fd >= 0) p.drop();
  }
  bool start(uint16_t port = 3493) {
    if (listener_ >= 0) return true;
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
#ifdef ESP_PLATFORM
    a.sin_addr.s_addr = htonl(INADDR_ANY);
#else
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#endif
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 ||
        ::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof(a)) < 0 || ::listen(fd, 8) < 0) {
      ::close(fd);
      return false;
    }
    listener_ = fd;
    return true;
  }
  int listener() const { return listener_; }
  void tick(uint32_t now) {
    // Acumular deltas para que el desbordamiento de millis() no reactive clientes.
    elapsed_ += uint32_t(now - previous_);
    previous_ = now;
    telemetry.fresh(now);
    for (auto &p : peers_) if (p.fd >= 0) pump(p, now);
    if (listener_ < 0) return;
    sockaddr_in from{};
    socklen_t len = sizeof(from);
    int fd = ::accept(listener_, reinterpret_cast<sockaddr *>(&from), &len);
    if (fd < 0 && (errno == EBADF || errno == ENOTSOCK || errno == EINVAL)) {
      // Un fallo del socket de escucha no debe expulsar a los clientes activos.
      ::close(listener_);
      listener_ = -1;
    }
    if (fd >= 0) {
      bool allowed = false;
      for (const auto &u : users_) allowed |= u.ip == from.sin_addr.s_addr;
      if (allowed && fcntl(fd, F_SETFL, O_NONBLOCK) == 0) {
        for (auto &p : peers_) if (p.fd < 0) {
          int one = 1;
          setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof(one));
          p.fd = fd;
          p.ip = from.sin_addr.s_addr;
          p.activity = now;
          fd = -1;
          break;
        }
      }
      if (fd >= 0) ::close(fd);
    }
  }

 private:
  uint64_t elapsed_{0};
  uint32_t previous_{0};
  int listener_{-1};
  std::array<Peer, 8> peers_{};
  std::vector<User> users_;
  static bool retry() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
  void pump(Peer &p, uint32_t now) {
    // Acotar las sesiones a medio abrir y los clientes que dejan de leer.
    if (now - p.activity >= (p.logged && p.tx.empty() ? 90000U : 15000U)) return p.drop();
    if (p.tx.empty()) {
      if (p.rx.find('\n') == string::npos) {
        char buf[128];
        int n = ::recv(p.fd, buf, sizeof(buf), 0);
        if (n < 0 && retry()) return;
        if (n <= 0) return p.drop();
        p.rx.append(buf, n);
      }
      auto end = p.rx.find('\n');
      if (end == string::npos) {
        if (p.rx.size() > 256) p.drop();
        return;
      }
      if (end > 256 || p.rx.find('\0') < end) return p.drop();
      string line = p.rx.substr(0, end);
      p.rx.erase(0, end + 1);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      p.tx = reply(p, line);
      // Las lecturas anónimas y los rechazos se atribuyen a la IP autorizada.
      const bool read_ok = p.tx.rfind("VAR aferiy ", 0) == 0 ||
                           p.tx.rfind("BEGIN LIST VAR aferiy", 0) == 0;
      const bool denied = line == "LOGIN aferiy" && p.closing;
      if (read_ok || denied) {
        for (auto &u : users_) {
          if (u.ip != p.ip || (p.logged && u.name != p.name)) continue;
          if (read_ok) {
            u.last_read = elapsed_;
            u.seen = true;
          }
          if (denied) ++u.denied;
          break;
        }
      }
    }
    int n = ::send(p.fd, p.tx.data(), p.tx.size(), 0);
    if (n < 0 && retry()) return;
    if (n <= 0) return p.drop();
    p.tx.erase(0, n);
    p.activity = now;
    if (p.closing && p.tx.empty()) p.drop();
  }

  string variables(const string &key, bool list) const {
    const auto &s = telemetry.data;
    string result;
    result.reserve(list ? 768 : 80);
    if (list) result = "BEGIN LIST VAR aferiy\n";
    auto add = [&](const char *k, const string &value) {
      if (list || key == k) result.append("VAR aferiy ").append(k).append(" \"").append(value).append("\"\n");
    };
    auto number = [&](const char *k, float v, int digits = 0) {
      if ((!list && key != k) || !std::isfinite(v) || v < 0) return;
      char buf[32];
      snprintf(buf, sizeof(buf), "%.*f", digits, (double) v);
      add(k, buf);
    };
    add("device.type", "ups");
    add("device.mfr", "AFERIY");
    add("device.model", "P180");
    add("ups.mfr", "AFERIY");
    add("ups.model", "P180");
    add("ups.status", telemetry.status());
    add("driver.state", telemetry.valid ? "normal" : "stale");
    if (!telemetry.valid) {
      if (list) result += "END LIST VAR aferiy\n";
      return result.empty() ? "ERR DATA-STALE\n" : result;
    }
    number("battery.charge", s.charge);
    if (telemetry.enable_lb) {
      number("battery.charge.low", telemetry.percent);
      number("battery.runtime.low", telemetry.minutes * 60);
    }
    if (!s.grid && s.minutes > 0 && s.minutes < 65535) number("battery.runtime", s.minutes * 60);
    number("input.voltage", s.vin, 1);
    number("input.frequency", s.hz, 2);
    number("output.voltage", s.vout, 1);
    number("output.frequency", s.out_hz, 1);
    number("ups.realpower.nominal", 1800);
    number("ups.realpower", s.watts);
    number("ups.load", s.watts / 18, 1);
    if (list) result += "END LIST VAR aferiy\n";
    return result.empty() ? "ERR VAR-NOT-SUPPORTED\n" : result;
  }

  string reply(Peer &p, const string &line) {
    if (line == "STARTTLS") return "ERR FEATURE-NOT-SUPPORTED\n";
    if (line == "VER") return "ESPHome AFERIY NUT\n";
    if (line == "NETVER" || line == "PROTVER") return "1.3\n";
    if (line == "LOGOUT") { p.closing = true; return "OK Goodbye\n"; }
    if (line == "LIST UPS") return "BEGIN LIST UPS\nUPS aferiy \"AFERIY P180\"\nEND LIST UPS\n";
    if (line == "GET UPSDESC aferiy") return "UPSDESC aferiy \"AFERIY P180\"\n";
    if (line == "GET NUMLOGINS aferiy") {
      const auto count = sessions();
      return "NUMLOGINS aferiy " + std::to_string(count) + "\n";
    }
    if (line == "LIST RW aferiy" || line == "LIST CMD aferiy")
      return "BEGIN " + line + "\nEND " + line + "\n";
    if (line.rfind("USERNAME ", 0) == 0 || line.rfind("PASSWORD ", 0) == 0) {
      if (p.logged) return "ERR ACCESS-DENIED\n";
      auto value = line.substr(9);
      if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
        value = value.substr(1, value.size()-2);
      (line[0] == 'U' ? p.name : p.password) = value;
      return "OK\n";
    }
    if (line == "LOGIN aferiy") {
      if (p.logged) return "ERR ALREADY-LOGGED-IN\n";
      for (const auto &u : users_) {
        if (p.ip == u.ip && p.name == u.name && p.password == u.password) p.logged = true;
      }
      p.password.clear();
      if (p.logged) return "OK\n";
      p.closing = true;
      return "ERR ACCESS-DENIED\n";
    }
    if (line == "LIST VAR aferiy" || line.rfind("GET VAR aferiy ", 0) == 0) {
      if (!telemetry.seen) return "ERR DATA-STALE\n";
      return line[0] == 'L' ? variables("", true) : variables(line.substr(15), false);
    }
    if (line.rfind("GET VAR ", 0) == 0 || line.rfind("LIST VAR ", 0) == 0 ||
        line.rfind("LOGIN ", 0) == 0) return "ERR UNKNOWN-UPS\n";
    return "ERR ACCESS-DENIED\n";
  }
};
}  // namespace esphome::aferiy_nut
