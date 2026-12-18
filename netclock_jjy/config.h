#pragma once

#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <bearssl/bearssl_hash.h>

// Hardware pin mapping for ESP-01S (do NOT call Serial.begin when DEBUG_SERIAL == 0)
#define DEBUG_SERIAL 0
static constexpr uint8_t PIN_TCON = 1; // TX (GPIO1) -> Clock TCON (carrier P pad)
static constexpr uint8_t PIN_PON  = 3; // RX (GPIO3) -> Clock PON (carrier T pad)

static constexpr uint32_t CONFIG_MAGIC        = 0x4A4A5901UL;
static constexpr uint16_t CONFIG_VERSION      = 6;
static constexpr size_t   EEPROM_SIZE         = 1024;
static constexpr int      CONFIG_BACKUP_OFFSET = 512;
static constexpr uint32_t STATS_FLASH_SECTOR  = 0xFA; // 0x0FA000 (4KB sector below EEPROM 0x0FB000)
static constexpr uint32_t STATS_FLASH_ADDR    = STATS_FLASH_SECTOR * 4096UL;
static constexpr uint32_t STATS_MAGIC         = 0x53544154UL;
static constexpr uint16_t STATS_VERSION       = 1;
static constexpr uint8_t  MAX_PON_SESSIONS    = 8;

static constexpr uint8_t PWR_FLAG_LIGHT_SLEEP = 0x01;
static constexpr uint8_t PWR_FLAG_LOW_TX      = 0x02;
static constexpr uint8_t PWR_FLAG_IDLE_SLEEP  = 0x04;
static constexpr uint8_t PWR_FLAG_TX_WIFI_OFF = 0x08;
static constexpr uint8_t PWR_FLAG_ALL         = 0x0F;

enum PonMode : uint8_t {
  PON_ACTIVE_LOW  = 0,
  PON_ACTIVE_HIGH = 1,
  PON_ALWAYS_ON   = 2
};

#define RADIO_FORMAT_DEFINED
enum RadioFormat : uint8_t {
  RADIO_JJY60        = 0,
  RADIO_JJY40        = 1,
  RADIO_BPC          = 2,
  RADIO_WWVB         = 3,
  RADIO_DCF77        = 4,
  RADIO_MSF          = 5,
  RADIO_FORMAT_COUNT = 6
};

struct AppConfigV1 {
  uint32_t magic;
  uint16_t version;
  char     wifiSsid[33];
  char     wifiPass[65];
  char     webUser[25];
  char     webPass[33];
  char     ntpServer1[65];
  char     ntpServer2[65];
  char     ntpServer3[65];
  int8_t   tzOffsetHours;
  uint16_t ntpIntervalMin;
  uint8_t  tconInverted;
  uint8_t  ponMode;
  uint32_t crc32;
};

struct AppConfigV2 {
  uint32_t magic;
  uint16_t version;
  char     wifiSsid[33];
  char     wifiPass[65];
  char     webUser[25];
  char     webPass[33];
  char     ntpServer1[65];
  char     ntpServer2[65];
  char     ntpServer3[65];
  int8_t   ntpTzHours;
  int8_t   jjyTzHours;
  uint16_t ntpIntervalMin;
  uint8_t  tconInverted;
  uint8_t  ponMode;
  uint32_t crc32;
};

struct AppConfigV3 {
  uint32_t magic;
  uint16_t version;
  char     wifiSsid[33];
  char     wifiPass[65];
  char     webUser[25];
  char     webPass[33];
  char     ntpServer1[65];
  char     ntpServer2[65];
  char     ntpServer3[65];
  int8_t   ntpTzHours;
  int8_t   jjyTzHours;
  uint16_t ntpIntervalMin;
  uint8_t  tconInverted;
  uint8_t  ponMode;
  uint8_t  powerSaveMode;
  uint16_t sleepIdleMin;
  uint8_t  lowTxPowerDbm;
  uint32_t crc32;
};

struct AppConfigV4 {
  uint32_t magic;
  uint16_t version;
  char     wifiSsid[33];
  char     wifiPass[65];
  char     webUser[25];
  char     webPass[33];
  char     ntpServer1[65];
  char     ntpServer2[65];
  char     ntpServer3[65];
  int8_t   ntpTzHours;
  int8_t   jjyTzHours;
  uint16_t ntpIntervalMin;
  uint8_t  tconInverted;
  uint8_t  ponMode;
  uint8_t  powerFlags;
  uint16_t sleepIdleMin;
  uint8_t  lowTxPowerDbm;
  uint32_t crc32;
};

struct AppConfigV5 {
  uint32_t magic;
  uint16_t version;
  char     wifiSsid[33];
  char     wifiPass[65];
  char     webUser[25];
  char     webPass[33];
  char     ntpServer1[65];
  char     ntpServer2[65];
  char     ntpServer3[65];
  int8_t   ntpTzHours;
  int8_t   jjyTzHours;
  uint16_t ntpIntervalMin;
  uint8_t  tconInverted;
  uint8_t  ponMode;
  uint8_t  powerFlags;
  uint16_t sleepIdleMin;
  uint8_t  lowTxPowerDbm;
  uint8_t  radioFormat;
  uint32_t crc32;
};

struct AppConfig {
  uint32_t magic;
  uint16_t version;
  char     wifiSsid[33];
  char     wifiPass[65];
  char     webUser[25];
  uint8_t  webPassSalt[8];
  uint8_t  webPassHash[32];
  uint8_t  isDefaultPass;
  char     ntpServer1[65];
  char     ntpServer2[65];
  char     ntpServer3[65];
  int8_t   ntpTzHours;
  int8_t   jjyTzHours;
  uint16_t ntpIntervalMin;
  uint8_t  tconInverted;
  uint8_t  ponMode;
  uint8_t  powerFlags;
  uint16_t sleepIdleMin;
  uint8_t  lowTxPowerDbm;
  uint8_t  radioFormat;
  uint32_t crc32;
};

struct PonSessionRecord {
  time_t   startEpoch;
  uint32_t durationSec;
  uint16_t completeFrames;
  bool     ok;
  bool     valid;
};

struct alignas(4) PersistentStats {
  uint32_t magic;
  uint16_t version;
  uint32_t ntpAttempts;
  uint32_t ntpSuccesses;
  uint32_t ntpFailures;
  uint32_t framesComplete;
  uint32_t framesFailed;
  uint32_t totalSecondsEmitted;
  uint32_t timingErrors;
  uint32_t ponSessionsTotal;
  uint32_t ponSessionsOk;
  uint8_t  ponHistoryHead;
  PonSessionRecord ponHistory[MAX_PON_SESSIONS];
  uint32_t crc32;
};

static_assert(sizeof(AppConfig) <= CONFIG_BACKUP_OFFSET, "AppConfig exceeds 512 bytes");
static_assert(CONFIG_BACKUP_OFFSET + sizeof(AppConfig) <= EEPROM_SIZE, "AppConfig backup exceeds EEPROM_SIZE");
static_assert(sizeof(PersistentStats) <= 4096, "PersistentStats exceeds 4KB flash sector");
static_assert((sizeof(PersistentStats) % 4) == 0, "PersistentStats must be 4-byte aligned");

extern AppConfig cfg;
extern void markStatsDirty();
extern void saveStatsNow();

inline uint32_t calcCrc32(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFUL;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; ++b) {
      crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320UL) : (crc >> 1);
    }
  }
  return ~crc;
}

inline bool constantTimeEquals(const uint8_t* a, const uint8_t* b, size_t len) {
  uint8_t diff = 0;
  for (size_t i = 0; i < len; ++i) {
    diff |= a[i] ^ b[i];
  }
  return diff == 0;
}

inline bool constantTimeStrEquals(const char* a, const char* b) {
  size_t la = strlen(a);
  size_t lb = strlen(b);
  size_t maxLen = (la > lb) ? la : lb;
  uint8_t diff = (uint8_t)(la != lb);
  for (size_t i = 0; i < maxLen; ++i) {
    uint8_t ca = (i < la) ? (uint8_t)a[i] : 0;
    uint8_t cb = (i < lb) ? (uint8_t)b[i] : 0;
    diff |= ca ^ cb;
  }
  return diff == 0;
}

inline void hashWebPassword(const uint8_t salt[8], const char* pass, uint8_t outHash[32]) {
  br_sha256_context ctx;
  br_sha256_init(&ctx);
  br_sha256_update(&ctx, salt, 8);
  br_sha256_update(&ctx, pass, strlen(pass));
  br_sha256_out(&ctx, outHash);
}

inline void setWebPassword(AppConfig& c, const char* newPass) {
  const char* p = (newPass && strlen(newPass) > 0) ? newPass : "admin";
  uint32_t r1 = ESP.random();
  uint32_t r2 = ESP.random();
  memcpy(c.webPassSalt, &r1, 4);
  memcpy(c.webPassSalt + 4, &r2, 4);
  hashWebPassword(c.webPassSalt, p, c.webPassHash);
  c.isDefaultPass = (strcmp(c.webUser, "admin") == 0 && strcmp(p, "admin") == 0) ? 1 : 0;
}

inline bool verifyWebPassword(const AppConfig& c, const char* inputPass) {
  if (!inputPass) return false;
  uint8_t candidate[32];
  hashWebPassword(c.webPassSalt, inputPass, candidate);
  return constantTimeEquals(c.webPassHash, candidate, 32);
}

inline void setDefaultConfig(AppConfig& c) {
  memset(&c, 0, sizeof(AppConfig));
  c.magic   = CONFIG_MAGIC;
  c.version = CONFIG_VERSION;
  strlcpy(c.wifiSsid, "", sizeof(c.wifiSsid));
  strlcpy(c.wifiPass, "", sizeof(c.wifiPass));
  strlcpy(c.webUser, "admin", sizeof(c.webUser));
  setWebPassword(c, "admin");
  strlcpy(c.ntpServer1, "ntp.nict.jp", sizeof(c.ntpServer1));
  strlcpy(c.ntpServer2, "time.google.com", sizeof(c.ntpServer2));
  strlcpy(c.ntpServer3, "tock.stdtime.gov.tw", sizeof(c.ntpServer3));
  c.ntpTzHours     = 8;
  c.jjyTzHours     = 9;
  c.ntpIntervalMin = 60;
  c.tconInverted   = 1;
  c.ponMode        = PON_ACTIVE_LOW;
  c.powerFlags     = PWR_FLAG_ALL;
  c.sleepIdleMin   = 30;
  c.lowTxPowerDbm  = 12;
  c.radioFormat    = RADIO_JJY60;
}

inline void sanitizeConfig(AppConfig& c) {
  c.wifiSsid[sizeof(c.wifiSsid) - 1]     = '\0';
  c.wifiPass[sizeof(c.wifiPass) - 1]     = '\0';
  c.webUser[sizeof(c.webUser) - 1]       = '\0';
  c.ntpServer1[sizeof(c.ntpServer1) - 1] = '\0';
  c.ntpServer2[sizeof(c.ntpServer2) - 1] = '\0';
  c.ntpServer3[sizeof(c.ntpServer3) - 1] = '\0';

  if (strlen(c.webUser) == 0) strlcpy(c.webUser, "admin", sizeof(c.webUser));
  c.isDefaultPass = (c.isDefaultPass != 0) ? 1 : 0;
  if (c.ntpTzHours < -12 || c.ntpTzHours > 14) c.ntpTzHours = 8;
  if (c.jjyTzHours < -12 || c.jjyTzHours > 14) c.jjyTzHours = 9;
  if (c.ntpIntervalMin < 5 || c.ntpIntervalMin > 1440) c.ntpIntervalMin = 60;
  c.tconInverted = (c.tconInverted != 0) ? 1 : 0;
  if (c.ponMode > PON_ALWAYS_ON) c.ponMode = PON_ACTIVE_LOW;
  c.powerFlags &= PWR_FLAG_ALL;
  if (c.sleepIdleMin < 2) c.sleepIdleMin = 2;
  if (c.sleepIdleMin > 30) c.sleepIdleMin = 30;
  if (c.lowTxPowerDbm < 4 || c.lowTxPowerDbm > 20) c.lowTxPowerDbm = 12;
  if (c.radioFormat >= RADIO_FORMAT_COUNT) c.radioFormat = RADIO_JJY60;
}

inline bool saveConfig() {
  sanitizeConfig(cfg);
  cfg.magic   = CONFIG_MAGIC;
  cfg.version = CONFIG_VERSION;
  cfg.crc32   = calcCrc32(reinterpret_cast<const uint8_t*>(&cfg), offsetof(AppConfig, crc32));
  EEPROM.put(0, cfg);
  EEPROM.put(CONFIG_BACKUP_OFFSET, cfg);
  return EEPROM.commit();
}

inline void loadConfig() {
  EEPROM.begin(EEPROM_SIZE);
  AppConfig tmp;
  EEPROM.get(0, tmp);
  uint32_t expectedCrc = calcCrc32(reinterpret_cast<const uint8_t*>(&tmp), offsetof(AppConfig, crc32));
  if (tmp.magic == CONFIG_MAGIC && tmp.version == CONFIG_VERSION && tmp.crc32 == expectedCrc) {
    memcpy(&cfg, &tmp, sizeof(AppConfig));
    sanitizeConfig(cfg);
    AppConfig bak;
    EEPROM.get(CONFIG_BACKUP_OFFSET, bak);
    uint32_t bakCrc = calcCrc32(reinterpret_cast<const uint8_t*>(&bak), offsetof(AppConfig, crc32));
    if (bak.magic != CONFIG_MAGIC || bak.version != CONFIG_VERSION || bak.crc32 != bakCrc) {
      EEPROM.put(CONFIG_BACKUP_OFFSET, cfg);
      EEPROM.commit();
    }
    return;
  }

  // Fallback to backup copy in EEPROM if primary was corrupted
  EEPROM.get(CONFIG_BACKUP_OFFSET, tmp);
  expectedCrc = calcCrc32(reinterpret_cast<const uint8_t*>(&tmp), offsetof(AppConfig, crc32));
  if (tmp.magic == CONFIG_MAGIC && tmp.version == CONFIG_VERSION && tmp.crc32 == expectedCrc) {
    memcpy(&cfg, &tmp, sizeof(AppConfig));
    sanitizeConfig(cfg);
    saveConfig();
    return;
  }

  // Migrate v5 -> v6 transparently (hash plaintext webPass)
  AppConfigV5 v5;
  EEPROM.get(0, v5);
  uint32_t v5Crc = calcCrc32(reinterpret_cast<const uint8_t*>(&v5), offsetof(AppConfigV5, crc32));
  if (v5.magic == CONFIG_MAGIC && v5.version == 5 && v5.crc32 == v5Crc) {
    setDefaultConfig(cfg);
    strlcpy(cfg.wifiSsid, v5.wifiSsid, sizeof(cfg.wifiSsid));
    strlcpy(cfg.wifiPass, v5.wifiPass, sizeof(cfg.wifiPass));
    strlcpy(cfg.webUser, v5.webUser, sizeof(cfg.webUser));
    setWebPassword(cfg, v5.webPass);
    strlcpy(cfg.ntpServer1, v5.ntpServer1, sizeof(cfg.ntpServer1));
    strlcpy(cfg.ntpServer2, v5.ntpServer2, sizeof(cfg.ntpServer2));
    strlcpy(cfg.ntpServer3, v5.ntpServer3, sizeof(cfg.ntpServer3));
    cfg.ntpTzHours     = v5.ntpTzHours;
    cfg.jjyTzHours     = v5.jjyTzHours;
    cfg.ntpIntervalMin = v5.ntpIntervalMin;
    cfg.tconInverted   = v5.tconInverted;
    cfg.ponMode        = v5.ponMode;
    cfg.powerFlags     = v5.powerFlags;
    cfg.sleepIdleMin   = v5.sleepIdleMin;
    cfg.lowTxPowerDbm  = v5.lowTxPowerDbm;
    cfg.radioFormat    = v5.radioFormat;
    saveConfig();
    return;
  }

  // Migrate v4 -> v6 transparently
  AppConfigV4 v4;
  EEPROM.get(0, v4);
  uint32_t v4Crc = calcCrc32(reinterpret_cast<const uint8_t*>(&v4), offsetof(AppConfigV4, crc32));
  if (v4.magic == CONFIG_MAGIC && v4.version == 4 && v4.crc32 == v4Crc) {
    setDefaultConfig(cfg);
    strlcpy(cfg.wifiSsid, v4.wifiSsid, sizeof(cfg.wifiSsid));
    strlcpy(cfg.wifiPass, v4.wifiPass, sizeof(cfg.wifiPass));
    strlcpy(cfg.webUser, v4.webUser, sizeof(cfg.webUser));
    setWebPassword(cfg, v4.webPass);
    strlcpy(cfg.ntpServer1, v4.ntpServer1, sizeof(cfg.ntpServer1));
    strlcpy(cfg.ntpServer2, v4.ntpServer2, sizeof(cfg.ntpServer2));
    strlcpy(cfg.ntpServer3, v4.ntpServer3, sizeof(cfg.ntpServer3));
    cfg.ntpTzHours     = v4.ntpTzHours;
    cfg.jjyTzHours     = v4.jjyTzHours;
    cfg.ntpIntervalMin = v4.ntpIntervalMin;
    cfg.tconInverted   = v4.tconInverted;
    cfg.ponMode        = v4.ponMode;
    cfg.powerFlags     = v4.powerFlags;
    cfg.sleepIdleMin   = v4.sleepIdleMin;
    cfg.lowTxPowerDbm  = v4.lowTxPowerDbm;
    cfg.radioFormat    = RADIO_JJY60;
    saveConfig();
    return;
  }

  // Migrate v3 -> v6 transparently
  AppConfigV3 v3;
  EEPROM.get(0, v3);
  uint32_t v3Crc = calcCrc32(reinterpret_cast<const uint8_t*>(&v3), offsetof(AppConfigV3, crc32));
  if (v3.magic == CONFIG_MAGIC && v3.version == 3 && v3.crc32 == v3Crc) {
    setDefaultConfig(cfg);
    strlcpy(cfg.wifiSsid, v3.wifiSsid, sizeof(cfg.wifiSsid));
    strlcpy(cfg.wifiPass, v3.wifiPass, sizeof(cfg.wifiPass));
    strlcpy(cfg.webUser, v3.webUser, sizeof(cfg.webUser));
    setWebPassword(cfg, v3.webPass);
    strlcpy(cfg.ntpServer1, v3.ntpServer1, sizeof(cfg.ntpServer1));
    strlcpy(cfg.ntpServer2, v3.ntpServer2, sizeof(cfg.ntpServer2));
    strlcpy(cfg.ntpServer3, v3.ntpServer3, sizeof(cfg.ntpServer3));
    cfg.ntpTzHours     = v3.ntpTzHours;
    cfg.jjyTzHours     = v3.jjyTzHours;
    cfg.ntpIntervalMin = v3.ntpIntervalMin;
    cfg.tconInverted   = v3.tconInverted;
    cfg.ponMode        = v3.ponMode;
    cfg.powerFlags     = (v3.powerSaveMode != 0) ? PWR_FLAG_ALL : 0;
    cfg.sleepIdleMin   = v3.sleepIdleMin;
    cfg.lowTxPowerDbm  = v3.lowTxPowerDbm;
    saveConfig();
    return;
  }

  // Migrate v2 -> v6 transparently
  AppConfigV2 v2;
  EEPROM.get(0, v2);
  uint32_t v2Crc = calcCrc32(reinterpret_cast<const uint8_t*>(&v2), offsetof(AppConfigV2, crc32));
  if (v2.magic == CONFIG_MAGIC && v2.version == 2 && v2.crc32 == v2Crc) {
    setDefaultConfig(cfg);
    strlcpy(cfg.wifiSsid, v2.wifiSsid, sizeof(cfg.wifiSsid));
    strlcpy(cfg.wifiPass, v2.wifiPass, sizeof(cfg.wifiPass));
    strlcpy(cfg.webUser, v2.webUser, sizeof(cfg.webUser));
    setWebPassword(cfg, v2.webPass);
    strlcpy(cfg.ntpServer1, v2.ntpServer1, sizeof(cfg.ntpServer1));
    strlcpy(cfg.ntpServer2, v2.ntpServer2, sizeof(cfg.ntpServer2));
    strlcpy(cfg.ntpServer3, v2.ntpServer3, sizeof(cfg.ntpServer3));
    cfg.ntpTzHours     = v2.ntpTzHours;
    cfg.jjyTzHours     = v2.jjyTzHours;
    cfg.ntpIntervalMin = v2.ntpIntervalMin;
    cfg.tconInverted   = v2.tconInverted;
    cfg.ponMode        = v2.ponMode;
    saveConfig();
    return;
  }

  // Migrate v1 -> v6 transparently so OTA update preserves existing Wi-Fi/NTP/auth settings
  AppConfigV1 v1;
  EEPROM.get(0, v1);
  uint32_t v1Crc = calcCrc32(reinterpret_cast<const uint8_t*>(&v1), offsetof(AppConfigV1, crc32));
  if (v1.magic == CONFIG_MAGIC && v1.version == 1 && v1.crc32 == v1Crc) {
    setDefaultConfig(cfg);
    strlcpy(cfg.wifiSsid, v1.wifiSsid, sizeof(cfg.wifiSsid));
    strlcpy(cfg.wifiPass, v1.wifiPass, sizeof(cfg.wifiPass));
    strlcpy(cfg.webUser, v1.webUser, sizeof(cfg.webUser));
    setWebPassword(cfg, v1.webPass);
    strlcpy(cfg.ntpServer1, v1.ntpServer1, sizeof(cfg.ntpServer1));
    strlcpy(cfg.ntpServer2, v1.ntpServer2, sizeof(cfg.ntpServer2));
    strlcpy(cfg.ntpServer3, v1.ntpServer3, sizeof(cfg.ntpServer3));
    cfg.ntpTzHours     = 8;
    cfg.jjyTzHours     = v1.tzOffsetHours;
    cfg.ntpIntervalMin = v1.ntpIntervalMin;
    cfg.tconInverted   = v1.tconInverted;
    cfg.ponMode        = v1.ponMode;
    saveConfig();
    return;
  }

  setDefaultConfig(cfg);
  saveConfig();
}

inline void resetConfig() {
  setDefaultConfig(cfg);
  saveConfig();
}

inline String getApSsid() {
  uint8_t mac[6] = {0};
  WiFi.macAddress(mac);
  char suffix[5];
  snprintf(suffix, sizeof(suffix), "%02X%02X", mac[4], mac[5]);
  return String("NET_CLOCK_") + suffix;
}
