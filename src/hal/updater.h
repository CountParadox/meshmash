// Firmware updates, on boards that can fetch their own. Looking for one starts
// the device afresh with nothing else running (the memory a secure connection
// needs is not there otherwise); that run ends with another restart, into the
// new firmware or back to normal.
#pragma once
#include <stdint.h>

namespace hal {

class Updater {
public:
  virtual ~Updater() {}
  struct Build {
    uint16_t number;     // 0: not known (made before builds had one)
    uint8_t voice;       // 0: none, 1: espeak-ng, 2: Flite
  };
  virtual Build running() const = 0;

  // Normal running.
  virtual const char* place() const = 0;             // where to look on the local network; "" none yet
  virtual bool setPlace(const char* typed) = 0;      // false: not an address
  virtual void look(bool github) = 0;                // restarts
  virtual bool previous(Build& out) const = 0;       // the build in the other half of the flash, if it can start
  virtual bool goBack() = 0;                         // restarts; false: it is damaged
  // How the last update went, once: 0 nothing to tell, 1 it is running, -1 it
  // didn't start and this is the build from before.
  virtual int outcome() = 0;

  // Looking for an update.
  enum class State : uint8_t { Off, Joining, Checking, Found, Newest, Loading, Done, Failed };
  virtual State state() const = 0;
  virtual bool fromGithub() const = 0;
  virtual Build offered() const = 0;
  virtual uint32_t size() const = 0;
  virtual int percent() const = 0;
  virtual const char* error() const = 0;
  virtual void install() = 0;                        // the one found
  virtual void again() = 0;                          // after Failed
  virtual void leave() = 0;                          // restarts, changing nothing
};

}  // namespace hal
