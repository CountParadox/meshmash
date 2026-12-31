// The link to a companion node, over Bluetooth or the local network: which,
// the chosen node says (Peer::addrType). The Wi-Fi side speaks to stock
// "companion_radio_wifi" firmware (a TCP server on port 5000). Joining and
// connecting block, so they run in a task of their own, like NimbleCentral.
// Only the radio in use is started: both at once leave little memory.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include "app/remote/stream_framer.h"
#include "nimble_central.h"

class LanLink : public app::FrameLink {
public:
  void begin();   // reads the remembered network

  State state() const override { return _state; }
  bool send(const uint8_t* frame, int len) override;
  int recv(uint8_t* buf) override;
  void connect(const app::Peer& p, uint32_t pin) override;
  void disconnect() override { _want = false; }
  void off() { _want = false; _offPending = true; }   // the Wi-Fi radio too
  int8_t rssi() const override { return _rssi; }
  const char* lastError() const override { return _err; }

  bool hasLan() const override { return true; }
  void wifiScan() override;
  int wifiCount() const override { return _scanWanted ? -1 : _nNets; }
  bool wifiNet(int i, app::WifiNet& out) const override;
  void wifiJoin(const char* ssid, const char* password) override;
  void wifiForget() override;
  void keep(bool on);   // on the network with no node, and back on it if it drops
  const char* wifiSsid() const override { return _ssid; }
  bool wifiUp() const override { return _up; }
  const char* wifiError() const override { return _err; }
  void wifiAddress(char* out, int n) const override;

private:
  struct Frame {
    uint8_t len;
    uint8_t buf[app::cp::MAX_FRAME];
  };
  static constexpr int RX_FRAMES = 16, TX_FRAMES = 4, MAX_NETS = 12;

  void start();            // the task, once Wi-Fi is wanted
  static void taskMain(void* self) { ((LanLink*)self)->run(); }
  void run();
  bool join();             // onto the network
  bool attempt();          // to the node
  bool pump();             // frames both ways; false: the connection is gone
  void hangUp();
  void scanNow();
  void radio(bool on);
  void fail(const char* why);

  volatile State _state = State::Idle;
  volatile bool _want = false, _joinWanted = false, _scanWanted = false, _changed = false, _netChanged = false,
                _offPending = false, _up = false, _keep = false;
  volatile int _nNets = 0;
  volatile int8_t _rssi = 0;
  volatile uint8_t _reason = 0;   // why Wi-Fi last dropped us
  app::Peer _peer{};
  app::WifiNet _nets[MAX_NETS];
  char _ssid[33] = "", _pass[65] = "";
  char _err[40] = "";
  QueueHandle_t _rx = nullptr, _tx = nullptr;
  TaskHandle_t _task = nullptr;
  app::StreamFramer _framer;
  int _fd = -1;
  bool _radioOn = false, _events = false, _closedByNode = false;
  uint32_t _retryAt = 0, _backoff = 2000, _readyAt = 0, _rssiAt = 0, _usedAt = 0;
};

// Both, as one link.
class NodeLink : public app::FrameLink {
public:
  explicit NodeLink(const char* bleName) : _name(bleName) {}
  void begin() { _lan.begin(); }

  State state() const override { return _onLan && !_bleScan ? _lan.state() : _ble.state(); }
  bool send(const uint8_t* f, int len) override { return _onLan ? _lan.send(f, len) : _ble.send(f, len); }
  int recv(uint8_t* buf) override { return _onLan ? _lan.recv(buf) : _ble.recv(buf); }
  void startScan() override {
    ble().startScan();
    _bleScan = true;
  }
  void stopScan() override {
    if (_bleOn) _ble.stopScan();
    _bleScan = false;
  }
  int scanCount() const override { return _ble.scanCount(); }
  bool scanResult(int i, app::Peer& out) const override { return _ble.scanResult(i, out); }
  void connect(const app::Peer& p, uint32_t pin) override {
    _onLan = p.addrType == app::PEER_LAN;
    if (_onLan) {
      if (_bleOn) {
        _ble.disconnect();
        _restart = true;
      } else {
        _lan.connect(p, pin);
      }
    } else {
      _lan.off();
      ble().connect(p, pin);
    }
  }
  void disconnect() override {
    if (_onLan) _lan.disconnect();
    else if (_bleOn) _ble.disconnect();
  }
  void forget(const app::Peer& p) override {
    if (p.addrType == app::PEER_LAN) _lan.disconnect();
    else ble().forget(p);
  }
  int8_t rssi() const override { return _onLan ? _lan.rssi() : _ble.rssi(); }
  const char* lastError() const override { return _onLan ? _lan.lastError() : _ble.lastError(); }

  bool hasLan() const override { return true; }
  void wifiScan() override { _lan.wifiScan(); }
  int wifiCount() const override { return _lan.wifiCount(); }
  bool wifiNet(int i, app::WifiNet& out) const override { return _lan.wifiNet(i, out); }
  void wifiJoin(const char* s, const char* p) override { _lan.wifiJoin(s, p); }
  void wifiForget() override { _lan.wifiForget(); }
  void wifiKeep(bool on) { _lan.keep(on); }
  const char* wifiSsid() const override { return _lan.wifiSsid(); }
  bool wifiUp() const override { return _lan.wifiUp(); }
  const char* wifiError() const override { return _lan.wifiError(); }
  // Bluetooth was in use since the start and a node on Wi-Fi was chosen: a
  // restart gives its memory back (stopping NimBLE does not reliably).
  bool restartWanted() const { return _restart; }
  void wifiAddress(char* out, int n) const override { _lan.wifiAddress(out, n); }

private:
  NimbleCentral& ble() {
    if (!_bleOn) {
      _bleOn = true;
      _ble.begin(_name);
    }
    return _ble;
  }
  const char* _name;
  NimbleCentral _ble;
  LanLink _lan;
  bool _onLan = false, _bleOn = false, _bleScan = false, _restart = false;
};
