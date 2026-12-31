#include "lan_link.h"
#if MC_UI_REMOTE
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <nvs.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <errno.h>

using app::StreamFramer;

// ---- the remembered network: in NVS, never on the card

void LanLink::begin() {
  nvs_handle_t h;
  if (nvs_open("meshmash", NVS_READONLY, &h) != ESP_OK) return;
  size_t n = sizeof _ssid;
  if (nvs_get_str(h, "wifissid", _ssid, &n) != ESP_OK) _ssid[0] = 0;
  n = sizeof _pass;
  if (nvs_get_str(h, "wifipass", _pass, &n) != ESP_OK) _pass[0] = 0;
  nvs_close(h);
}

static void saveNetwork(const char* ssid, const char* pass) {
  nvs_handle_t h;
  if (nvs_open("meshmash", NVS_READWRITE, &h) != ESP_OK) return;
  if (*ssid) {
    nvs_set_str(h, "wifissid", ssid);
    nvs_set_str(h, "wifipass", pass);
  } else {
    nvs_erase_key(h, "wifissid");
    nvs_erase_key(h, "wifipass");
  }
  nvs_commit(h);
  nvs_close(h);
}

// ---- main loop side

void LanLink::start() {
  if (_task) return;
  _rx = xQueueCreate(RX_FRAMES, sizeof(Frame));
  _tx = xQueueCreate(TX_FRAMES, sizeof(Frame));
  xTaskCreatePinnedToCore(taskMain, "lan-link", 6144, this, 2, &_task, 0);
}

bool LanLink::send(const uint8_t* frame, int len) {
  if (_state != State::Ready || len <= 0 || len > app::cp::MAX_FRAME) return false;
  Frame f;
  f.len = (uint8_t)len;
  memcpy(f.buf, frame, len);
  return xQueueSend(_tx, &f, 0) == pdTRUE;
}

int LanLink::recv(uint8_t* buf) {
  Frame f;
  if (!_rx || xQueueReceive(_rx, &f, 0) != pdTRUE) return 0;
  memcpy(buf, f.buf, f.len);
  return f.len;
}

void LanLink::connect(const app::Peer& p, uint32_t) {
  _peer = p;
  _err[0] = 0;
  _backoff = 2000;
  _retryAt = millis();
  _closedByNode = false;
  _offPending = false;
  _changed = true;
  _want = true;
  start();
}

void LanLink::wifiScan() {
  _nNets = 0;
  _offPending = false;
  _scanWanted = true;
  start();
}

bool LanLink::wifiNet(int i, app::WifiNet& out) const {
  if (_scanWanted || i < 0 || i >= _nNets) return false;
  out = _nets[i];
  return true;
}

void LanLink::wifiJoin(const char* ssid, const char* password) {
  snprintf(_ssid, sizeof _ssid, "%s", ssid);
  snprintf(_pass, sizeof _pass, "%s", password);
  saveNetwork(_ssid, _pass);
  _err[0] = 0;
  _backoff = 2000;
  _retryAt = millis();
  _offPending = false;
  _netChanged = true;
  _joinWanted = true;
  start();
}

void LanLink::wifiForget() {
  _ssid[0] = _pass[0] = 0;
  saveNetwork("", "");
  _joinWanted = false;
  _netChanged = true;
}

void LanLink::keep(bool on) {
  _keep = on;
  if (on) start();
}

void LanLink::wifiAddress(char* out, int n) const {
  if (!_up) { if (n) out[0] = 0; return; }
  IPAddress a = WiFi.localIP();
  snprintf(out, n, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
}

// ---- the task

void LanLink::fail(const char* why) { snprintf(_err, sizeof _err, "%s", why); }

void LanLink::radio(bool on) {
  if (on == _radioOn) return;
  _radioOn = on;
  if (!on) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    return;
  }
  if (!_events) {
    _events = true;
    WiFi.onEvent([this](WiFiEvent_t, WiFiEventInfo_t info) { _reason = info.wifi_sta_disconnected.reason; },
                 ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  }
  WiFi.persistent(false);   // we keep the password, in one place
  WiFi.setAutoReconnect(false);
  WiFi.mode(WIFI_STA);
}

bool LanLink::join() {
  if (WiFi.status() == WL_CONNECTED) return true;
  _up = false;
  if (!_ssid[0]) { fail("Choose a Wi-Fi network first"); return false; }
  _state = State::Connecting;
  radio(true);
  _reason = 0;
  WiFi.disconnect();
  vTaskDelay(pdMS_TO_TICKS(100));
  _reason = 0;
  WiFi.begin(_ssid, _pass[0] ? _pass : nullptr);
  for (int i = 0; i < 150; i++) {   // 15 s
    if (WiFi.status() == WL_CONNECTED) { _up = true; return true; }
    if (_reason || _netChanged || _offPending || _scanWanted) break;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  switch (_reason) {
    case WIFI_REASON_NO_AP_FOUND: fail("Wi-Fi network not found"); break;
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_FAIL: fail("Wi-Fi refused us: wrong password?"); break;
    default: fail("Could not join the Wi-Fi"); break;
  }
  return false;
}

void LanLink::hangUp() {
  if (_fd >= 0) close(_fd);
  _fd = -1;
  _framer.reset();
  if (_tx) xQueueReset(_tx);
}

bool LanLink::attempt() {
  if (!join()) return false;
  _state = State::Connecting;
  char host[sizeof _peer.name], port[8];
  uint16_t portNo;
  if (!app::parseHost(_peer.name, host, sizeof host, portNo)) { fail("Not an address"); return false; }
  snprintf(port, sizeof port, "%u", portNo);
  addrinfo hints{}, *res = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, port, &hints, &res) || !res) { fail("No device by that name"); return false; }
  _fd = socket(AF_INET, SOCK_STREAM, 0);
  if (_fd < 0) { freeaddrinfo(res); fail("Out of memory"); return false; }
  fcntl(_fd, F_SETFL, fcntl(_fd, F_GETFL, 0) | O_NONBLOCK);
  int r = ::connect(_fd, res->ai_addr, res->ai_addrlen), err = r ? errno : 0;
  freeaddrinfo(res);
  if (r && err == EINPROGRESS) {
    fd_set w;
    FD_ZERO(&w);
    FD_SET(_fd, &w);
    timeval tv = {6, 0};
    socklen_t l = sizeof err;
    if (select(_fd + 1, nullptr, &w, nullptr, &tv) != 1) err = ETIMEDOUT;
    else getsockopt(_fd, SOL_SOCKET, SO_ERROR, &err, &l);
  }
  if (err) {
    hangUp();
    fail(err == ECONNREFUSED || err == ECONNRESET ? "That address has no node (refused)" : "No answer from that address");
    return false;
  }
  int one = 1, idle = 15, every = 5, tries = 3;
  setsockopt(_fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
  setsockopt(_fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one);   // a node that lost power never says goodbye
  setsockopt(_fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
  setsockopt(_fd, IPPROTO_TCP, TCP_KEEPINTVL, &every, sizeof every);
  setsockopt(_fd, IPPROTO_TCP, TCP_KEEPCNT, &tries, sizeof tries);
  Frame f;
  while (xQueueReceive(_rx, &f, 0) == pdTRUE) {}   // left from the last connection
  _err[0] = 0;
  _rssi = (int8_t)WiFi.RSSI();
  _readyAt = millis();
  _state = State::Ready;
  return true;
}

bool LanLink::pump() {
  Frame f;
  while (xQueueReceive(_tx, &f, 0) == pdTRUE) {
    uint8_t out[StreamFramer::HEADER + app::cp::MAX_FRAME];
    int n = StreamFramer::wrap(out, f.buf, f.len), at = 0;
    for (uint32_t t0 = millis(); at < n;) {
      int r = ::send(_fd, out + at, n - at, 0);
      if (r > 0) { at += r; continue; }
      if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && millis() - t0 < 5000) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
      fail("The connection broke");
      return false;
    }
  }
  // Take only what the main loop has room for: the rest waits in TCP.
  uint8_t in[128];
  while (uxQueueSpacesAvailable(_rx) >= 1) {
    int r = ::recv(_fd, in, sizeof in, MSG_PEEK);
    if (r == 0) { _closedByNode = true; return false; }
    if (r < 0) {
      if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
      fail("The connection broke");
      return false;
    }
    bool whole;
    int used = _framer.feed(in, r, whole);
    ::recv(_fd, in, used, 0);
    if (_framer.bad()) { fail("Not a MeshCore node"); return false; }
    if (whole) {
      f.len = (uint8_t)_framer.frameLen();
      memcpy(f.buf, _framer.frame(), f.len);
      xQueueSend(_rx, &f, 0);
    }
  }
  return true;
}

void LanLink::scanNow() {
  if (_state != State::Ready) WiFi.disconnect();   // joining and searching don't mix
  radio(true);
  int n = WiFi.scanNetworks(), kept = 0;   // strongest first
  for (int i = 0; i < n && kept < MAX_NETS; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool dup = false;
    for (int j = 0; j < kept; j++) dup |= !strcmp(_nets[j].ssid, s.c_str());
    if (dup) continue;
    snprintf(_nets[kept].ssid, sizeof _nets[0].ssid, "%s", s.c_str());
    _nets[kept].rssi = (int8_t)WiFi.RSSI(i);
    _nets[kept].open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    kept++;
  }
  WiFi.scanDelete();
  _nNets = kept;
  _scanWanted = false;
}

void LanLink::run() {
  for (;;) {
    if (_offPending) {
      _offPending = false;
      _joinWanted = false;
      hangUp();
      radio(false);
      _up = false;
    }
    if (_scanWanted) scanNow();
    if (_netChanged) {   // another network, or none
      _netChanged = false;
      hangUp();
      _up = false;
      if (_radioOn) WiFi.disconnect();
    }
    if (_changed || (!_want && _fd >= 0)) {
      _changed = false;
      hangUp();
    }
    uint32_t now = millis();
    if (_fd >= 0) {
      if (!pump()) {
        hangUp();
        // The node hangs up when another app connects: it serves the newest.
        // Come back once, soon; if it happens again, leave the node to that app
        // for a while rather than fight over it.
        bool again = _closedByNode && now - _readyAt < 120000;
        if (_closedByNode) fail(again ? "Another app has the node" : "The node closed the connection");
        _closedByNode = false;
        _backoff = again ? 300000 : 10000;
        _retryAt = millis() + _backoff;
        _state = _want ? State::Lost : State::Idle;
      } else if (now - _rssiAt > 5000) {
        _rssiAt = now;
        _rssi = (int8_t)WiFi.RSSI();
      }
    } else if (_want && (int32_t)(now - _retryAt) >= 0) {
      _joinWanted = false;
      if (attempt()) {
        _backoff = 2000;
      } else {
        _state = State::Lost;
        _retryAt = millis() + _backoff;
        _backoff = _backoff < 30000 ? _backoff * 2 : 30000;
      }
    } else if (_joinWanted) {   // a network chosen, no node yet
      _joinWanted = false;
      join();
    } else if (_keep && WiFi.status() != WL_CONNECTED) {
      if (!join()) vTaskDelay(pdMS_TO_TICKS(1500));
    }
    // Nothing chosen on the network: the radio does not stay on for it.
    if (_want || _keep || _netChanged || _scanWanted || _joinWanted || !_radioOn) _usedAt = millis();
    else if (millis() - _usedAt > 180000) _offPending = true;
    if (_up && WiFi.status() != WL_CONNECTED) _up = false;
    else if (!_up && _radioOn && WiFi.status() == WL_CONNECTED) _up = true;
    if (_fd < 0) _state = _want ? State::Lost : State::Idle;
    vTaskDelay(pdMS_TO_TICKS(_fd >= 0 ? 10 : 50));
  }
}

#endif
