// A Bluetooth link between a companion node and our remote model, in one
// process: the node's end is a MeshCore BaseSerialInterface, ours a
// FrameLink. It behaves like stock's BLE interface: the node's frames wait
// in a 4-frame queue (more are dropped) and go out at most one per 60 ms.
#pragma once
#include <deque>
#include <vector>
#include <string.h>
#include <Arduino.h>
#include <helpers/BaseSerialInterface.h>
#include "app/remote/frame_link.h"

class PipeLink : public BaseSerialInterface, public app::FrameLink {
public:
  // ---- the node's side (BaseSerialInterface) ----
  void enable() override { _enabled = true; }
  void disable() override { _enabled = false; _up = false; }
  bool isEnabled() const override { return _enabled; }
  bool isConnected() const override { return _up; }
  bool isWriteBusy() const override { return millis() < _lastOut + 60; }
  size_t writeFrame(const uint8_t src[], size_t len) override {
    if (!_up || len == 0 || len > MAX_FRAME_SIZE || _toApp.size() >= 4) {
      if (_up && len) dropped++;
      return 0;
    }
    _toApp.emplace_back(src, src + len);
    return len;
  }
  size_t checkRecvFrame(uint8_t dest[]) override {
    // Pace what the node sends, as stock's BLE notify loop does.
    if (!_toApp.empty() && millis() >= _lastOut + 60) {
      _lastOut = millis();
      if (lose) lose--;
      else _arrived.push_back(_toApp.front());
      _toApp.pop_front();
    }
    if (_toNode.empty()) return 0;
    std::vector<uint8_t> f = _toNode.front();
    _toNode.pop_front();
    memcpy(dest, f.data(), f.size());
    return f.size();
  }

  // ---- our side (FrameLink) ----
  State state() const override { return _up ? State::Ready : State::Idle; }
  bool send(const uint8_t* frame, int len) override {
    if (!_up) return false;
    _toNode.emplace_back(frame, frame + len);
    return true;
  }
  int recv(uint8_t* buf) override {
    if (_arrived.empty()) return 0;
    std::vector<uint8_t> f = _arrived.front();
    _arrived.pop_front();
    memcpy(buf, f.data(), f.size());
    return (int)f.size();
  }
  // Like a real scan: a new one starts empty, the node shows up a moment later.
  void startScan() override {
    if (!_scanning) _scanStart = millis();
    _scanning = true;
  }
  void stopScan() override { _scanning = false; }
  int scanCount() const override { return _enabled && (!_scanning || millis() - _scanStart >= 300) ? 1 : 0; }
  bool scanResult(int i, app::Peer& out) const override {
    if (i != 0 || scanCount() == 0) return false;
    memset(&out, 0, sizeof out);
    snprintf(out.name, sizeof out.name, "MeshCore-%s", peerName);
    out.addr[5] = 0xA0;
    out.rssi = -60;
    return true;
  }
  void connect(const app::Peer& p, uint32_t pin) override {
    if (p.addrType == app::PEER_LAN) {   // over Wi-Fi: no PIN, but its address
      _up = _enabled && !_blocked && _wifiUp && !strcmp(p.name, "192.168.1.20");
      snprintf(_err, sizeof _err, "%s", _up ? "" : _wifiUp ? "No answer from that address" : "Choose a Wi-Fi network first");
      return;
    }
    _up = _enabled && !_blocked && pin == this->pin;
    snprintf(_err, sizeof _err, "%s", _up || !_enabled ? "" : "Pairing failed: wrong PIN?");
  }
#ifdef MC_REMOTE_ONLY   // as the original Cardputer: Wi-Fi too, with two networks around
  bool hasLan() const override { return true; }
  void wifiScan() override { _netsAt = millis(); }
  int wifiCount() const override { return !_netsAt ? 0 : millis() - _netsAt < 1500 ? -1 : 2; }
  bool wifiNet(int i, app::WifiNet& out) const override {
    if (i < 0 || i >= wifiCount()) return false;
    snprintf(out.ssid, sizeof out.ssid, "%s", i ? "Cafe" : "HomeNet");
    out.rssi = (int8_t)(i ? -83 : -51);
    out.open = i == 1;
    return true;
  }
  void wifiJoin(const char* ssid, const char* pw) override {
    snprintf(_ssid, sizeof _ssid, "%s", ssid);
    _wifiUp = !strcmp(ssid, "Cafe") || !strcmp(pw, "correct horse");
    snprintf(_err, sizeof _err, "%s", _wifiUp ? "" : "Wi-Fi refused us: wrong password?");
  }
  void wifiForget() override { _ssid[0] = 0; _wifiUp = false; }
  const char* wifiSsid() const override { return _ssid; }
  bool wifiUp() const override { return _wifiUp; }
  const char* wifiError() const override { return _err; }
  void wifiAddress(char* out, int n) const override { snprintf(out, n, "%s", _wifiUp ? "192.168.1.57" : ""); }
#endif
  const char* lastError() const override { return _err; }
  void disconnect() override {
    _up = false;
    _toApp.clear();
    _arrived.clear();
    _toNode.clear();
  }
  int8_t rssi() const override { return _up ? -60 : 0; }

  // Scenario controls.
  // Out of range (off) or back (on); while off, connecting fails.
  void linkUp(bool up) {
    _blocked = !up;
    if (up) _up = _enabled;
    else disconnect();
  }
  char peerName[32] = "Base";
  uint32_t pin = 123456;
  int lose = 0;            // the node's next frames never arrive
  uint32_t dropped = 0;    // node frames lost to a full queue

private:
  bool _enabled = false, _up = false, _scanning = false, _blocked = false;
  unsigned long _scanStart = 0;
  char _err[40] = "", _ssid[33] = "";
  bool _wifiUp = false;
  unsigned long _netsAt = 0;
  unsigned long _lastOut = 0;
  std::deque<std::vector<uint8_t>> _toApp, _arrived, _toNode;
};
