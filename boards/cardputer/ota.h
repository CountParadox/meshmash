// Updates over Wi-Fi, from the project's GitHub releases or from a computer on
// the local network. The new firmware goes to the unused half of the flash;
// settings, pairings and history are not touched. The bootloader starts it on
// trial: if it doesn't run for a while (TRIAL_MS), the next start is the old
// one again.
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_partition.h>
#include "app/update_info.h"
#include "hal/updater.h"
#include "lan_link.h"

class Ota : public hal::Updater {
public:
  explicit Ota(NodeLink& link) : _link(link) {}
  void begin();        // first thing in setup()
  void started();      // at the end of it
  void loop();
  bool looking() const { return _looking; }   // this run is for an update

  Build running() const override;
  const char* place() const override { return _place; }
  bool setPlace(const char* typed) override;
  void look(bool github) override;
  bool previous(Build& out) const override;
  bool goBack() override;
  int outcome() override { int o = _outcome; _outcome = 0; return o; }

  State state() const override { return _state; }
  bool fromGithub() const override { return _github; }
  Build offered() const override { return {_offer.build}; }
  uint32_t size() const override { return _offer.size; }
  int percent() const override { return _percent; }
  const char* error() const override { return _err; }
  void install() override { if (_state == State::Found) _go = true; }
  void again() override { if (_state == State::Failed) _go = true; }
  void leave() override { _restartAt = millis() | 1; }

private:
  static constexpr uint32_t TRIAL_MS = 15000;
  static void taskMain(void* self) { ((Ota*)self)->run(); }
  void run();
  bool join();
  bool check();
  bool load();
  bool fail(const char* why);
  struct Http;

  NodeLink& _link;
  bool _looking = false, _github = false, _trial = false;
  char _place[96] = "";
  int _outcome = 0;
  bool _half = false;      // the other half of the flash holds part of an update
  volatile State _state = State::Off;
  volatile bool _go = false;
  volatile int _percent = 0;
  volatile uint32_t _restartAt = 0;
  uint32_t _startedAt = 0;
  char _err[48] = "";
  app::UpdateOffer _offer{};
};
