#include "ota.h"
#include <Arduino.h>
#include <esp_app_format.h>
#include <esp_http_client.h>
#include <esp_ota_ops.h>
#include <esp_task_wdt.h>
#include <mbedtls/sha256.h>
#include <nvs.h>
#include "build_number.h"

// IDF's certificate bundle (its header is shadowed by an Arduino library's of the same name).
extern "C" esp_err_t esp_crt_bundle_attach(void* conf);

// The project's own releases. Only names go in between, from a file in the same repository.
static const char* const kGithubOffer =
    "https://raw.githubusercontent.com/CountParadox/meshmash/cardputer-original/update/cardputer.txt";
static const char* const kGithubFile = "https://github.com/CountParadox/meshmash/releases/download/%s/%s";
static const char* const kLanOffer = "cardputer.txt";
static const char* const kBoard = "cardputer-original";

extern "C" const __attribute__((section(".rodata_custom_desc"), used)) app::BuildInfo mc_build_info = {
    {'M', 'C', 'B', 'U', 'I', 'L', 'D', '1'}, "cardputer-original", CARDPUTER_BUILD, app::BuildInfo::FLITE, {}};

// Arduino would call a new image good before setup() has even run.
extern "C" bool verifyRollbackLater() { return true; }

// Kept over a restart, not over a power cut.
static RTC_NOINIT_ATTR uint32_t s_look;
static constexpr uint32_t LOOK_GITHUB = 0x4C4B4748, LOOK_LAN = 0x4C4B4C4E;

static void remember(const char* key, const char* text) {
  nvs_handle_t h;
  if (nvs_open("meshmash", NVS_READWRITE, &h) != ESP_OK) return;
  if (text) nvs_set_str(h, key, text);
  else nvs_erase_key(h, key);
  nvs_commit(h);
  nvs_close(h);
}

// Whether `label` holds only part of an update: a download into it broke off.
static bool halfWritten(const char* label) {
  nvs_handle_t h;
  char v[17] = "";
  size_t n = sizeof v;
  if (nvs_open("meshmash", NVS_READONLY, &h) != ESP_OK) return false;
  const bool yes = nvs_get_str(h, "updhalf", v, &n) == ESP_OK && !strcmp(v, label);
  nvs_close(h);
  return yes;
}

void Ota::begin() {
  const uint32_t want = s_look;
  s_look = 0;   // once: whatever happens next, the start after it is a normal one
  _looking = esp_reset_reason() == ESP_RST_SW && (want == LOOK_GITHUB || want == LOOK_LAN);
  _github = want == LOOK_GITHUB;

  const esp_partition_t* me = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  _trial = esp_ota_get_state_partition(me, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
  if (_trial) {   // a setup() that hangs must end too
    esp_task_wdt_init(30, true);
    enableLoopWDT();
  }
  nvs_handle_t h;
  if (nvs_open("meshmash", NVS_READONLY, &h) != ESP_OK) return;
  size_t n = sizeof _place;
  if (nvs_get_str(h, "updplace", _place, &n) != ESP_OK) _place[0] = 0;
  char slot[17];
  n = sizeof slot;
  if (nvs_get_str(h, "updslot", slot, &n) == ESP_OK) _outcome = strcmp(slot, me->label) ? -1 : 1;
  nvs_close(h);
  if (_outcome < 0) remember("updslot", nullptr);
  const esp_partition_t* other = esp_ota_get_next_update_partition(nullptr);
  _half = other && halfWritten(other->label);
}

void Ota::started() {
  _startedAt = millis();
  if (!_looking) return;
  _state = State::Joining;
  xTaskCreatePinnedToCore(taskMain, "update", 10240, this, 1, nullptr, 0);
}

void Ota::loop() {
  if (_restartAt && (int32_t)(millis() - _restartAt) >= 0) ESP.restart();
  if (_startedAt && _trial && millis() - _startedAt > TRIAL_MS) {
    _trial = false;
    esp_ota_mark_app_valid_cancel_rollback();
    remember("updslot", nullptr);
  }
}

hal::Updater::Build Ota::running() const { return {mc_build_info.build}; }

bool Ota::setPlace(const char* typed) {
  char p[sizeof _place];
  if (!app::updateBase(typed, p, sizeof p)) return false;
  strcpy(_place, p);
  remember("updplace", _place);
  return true;
}

void Ota::look(bool github) {
  s_look = github ? LOOK_GITHUB : LOOK_LAN;
  _restartAt = (millis() + 300) | 1;   // the screen says so first
}

bool Ota::previous(Build& out) const {
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  esp_ota_img_states_t st;
  if (!p || _half || (esp_ota_get_state_partition(p, &st) == ESP_OK && (st == ESP_OTA_IMG_INVALID || st == ESP_OTA_IMG_ABORTED))) return false;
  esp_app_desc_t d;
  if (esp_ota_get_partition_description(p, &d) != ESP_OK) return false;
  uint8_t head[app::BuildInfo::OFFSET + sizeof(app::BuildInfo)];
  app::BuildInfo b;
  bool known = esp_partition_read(p, 0, head, sizeof head) == ESP_OK && app::readBuildInfo(head, sizeof head, b);
  if (known && strcmp(b.board, kBoard)) return false;
  out = known ? Build{b.build} : Build{0};
  return true;
}

bool Ota::goBack() {
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  if (_trial || !p || esp_ota_set_boot_partition(p) != ESP_OK) return false;   // it checks the whole image first
  _restartAt = (millis() + 300) | 1;
  return true;
}

// ---- the task

bool Ota::fail(const char* why) {
  snprintf(_err, sizeof _err, "%s", why);
  return false;
}

// One download. On GitHub the address leads on to another, always over TLS.
struct Ota::Http {
  esp_http_client_handle_t c = nullptr;
  int length = 0;
  ~Http() {
    if (c) esp_http_client_cleanup(c);
  }
  // nullptr, or what went wrong.
  const char* open(const char* url, bool secureOnly) {
    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = 15000;
    cfg.buffer_size = 4096;       // a release file's real address is long
    cfg.buffer_size_tx = 2048;
    cfg.user_agent = "meshmash";
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.disable_auto_redirect = true;
    c = esp_http_client_init(&cfg);
    if (!c) return "Out of memory";
    for (int hop = 0; hop < 5; hop++) {
      if (esp_http_client_open(c, 0) != ESP_OK)
        return !strncmp(url, "https", 5) ? "No secure connection to it" : "No answer from that address";
      length = esp_http_client_fetch_headers(c);
      const int status = esp_http_client_get_status_code(c);
      if (status == 200) return nullptr;
      if (status == 404) return "No update file there";
      if (!secureOnly || (status != 301 && status != 302 && status != 303 && status != 307 && status != 308))
        return "It answered with an error";
      if (esp_http_client_set_redirection(c) != ESP_OK) return "It answered with an error";
      esp_http_client_close(c);
      char next[16] = "";
      esp_http_client_get_url(c, next, sizeof next);   // cut short, which is enough to see how it starts
      if (strncmp(next, "https://", 8)) return "It led somewhere unsafe";
    }
    return "It answered with an error";
  }
};

void Ota::run() {
  for (;;) {
    _go = false;
    if (join() && check()) {
      if (_github && _offer.build <= mc_build_info.build) {
        _state = State::Newest;
        vTaskDelete(nullptr);
      }
      _state = State::Found;
      while (!_go) vTaskDelay(pdMS_TO_TICKS(50));
      _percent = 0;
      _state = State::Loading;
      if (load()) {
        _state = State::Done;
        _restartAt = (millis() + 2500) | 1;
        vTaskDelete(nullptr);
      }
    }
    _go = false;
    _state = State::Failed;
    while (!_go) vTaskDelay(pdMS_TO_TICKS(50));
  }
}

bool Ota::join() {
  _state = State::Joining;
  _link.wifiKeep(true);
  for (int i = 0; i < 450; i++) {   // 45 s: a few tries
    if (_link.wifiUp()) return true;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  return fail(_link.wifiError()[0] ? _link.wifiError() : "Could not join the Wi-Fi");
}

bool Ota::check() {
  _state = State::Checking;
  char url[160], text[1025];
  if (_github) snprintf(url, sizeof url, "%s", kGithubOffer);
  else snprintf(url, sizeof url, "%s/%s", _place, kLanOffer);
  Http h;
  if (const char* why = h.open(url, _github)) return fail(why);
  int n = 0, r;
  while (n < (int)sizeof text - 1 && (r = esp_http_client_read(h.c, text + n, sizeof text - 1 - n)) > 0) n += r;
  text[n] = 0;
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  if (!p) return fail("No room for an update");
  const char* why = app::parseOffer(text, kBoard, p->size, _github, _offer);
  return why ? fail(why) : true;
}

bool Ota::load() {
  char url[224];
  if (_github) snprintf(url, sizeof url, kGithubFile, _offer.tag, _offer.file);
  else snprintf(url, sizeof url, "%s/%s", _place, _offer.file);
  Http h;
  if (const char* why = h.open(url, _github)) return fail(why);
  if (h.length > 0 && (uint32_t)h.length != _offer.size) return fail("It isn't the file it said");

  constexpr int CHUNK = 4096;
  uint8_t* buf = (uint8_t*)malloc(CHUNK);
  if (!buf) return fail("Out of memory");
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  esp_ota_handle_t ota = 0;
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts_ret(&sha, 0);
  const char* why = nullptr;
  uint32_t got = 0;
  while (!why && got < _offer.size) {
    int n = 0;
    while (n < CHUNK && got + n < _offer.size) {
      int r = esp_http_client_read(h.c, (char*)buf + n, CHUNK - n);
      if (r <= 0) break;
      n += r;
    }
    if (n < CHUNK && got + n < _offer.size) { why = "The connection broke"; break; }
    if (!got) {   // the first piece says what it is: nothing is written before that
      app::BuildInfo b;
      if (!app::readBuildInfo(buf, n, b) || strcmp(b.board, kBoard)) why = "That isn't for this device";
      else if (b.build != _offer.build) why = "It isn't the file it said";
      else {
        remember("updhalf", p->label);
        _half = true;
        if (esp_ota_begin(p, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) { ota = 0; why = "The flash refused it"; }
      }
      if (why) break;
    }
    mbedtls_sha256_update_ret(&sha, buf, n);
    if (esp_ota_write(ota, buf, n) != ESP_OK) why = "Writing to the flash failed";
    got += n;
    _percent = (int)((uint64_t)got * 100 / _offer.size);
    vTaskDelay(1);
  }
  uint8_t sum[32];
  mbedtls_sha256_finish_ret(&sha, sum);
  mbedtls_sha256_free(&sha);
  free(buf);
  if (!why && memcmp(sum, _offer.sha256, sizeof sum)) why = "The download was damaged";
  if (why) {
    if (ota) esp_ota_abort(ota);
    return fail(why);
  }
  if (esp_ota_end(ota) != ESP_OK) return fail("The download was damaged");
  remember("updhalf", nullptr);
  _half = false;
  remember("updslot", p->label);
  if (esp_ota_set_boot_partition(p) != ESP_OK) {
    remember("updslot", nullptr);
    return fail("The flash refused it");
  }
  return true;
}
