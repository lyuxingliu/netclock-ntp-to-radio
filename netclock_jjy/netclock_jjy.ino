#include <ESP8266WiFi.h>
extern "C" {
  #include "user_interface.h"
  #include "gpio.h"
}
#include "config.h"
#include "ntp_client.h"
#include "jjy_encoder.h"
#include "web_ui.h"

AppConfig cfg;
NtpStats ntpStats;
JjyStats jjyStats;
PonSessionRecord ponHistory[MAX_PON_SESSIONS];
uint8_t ponHistoryHead = 0;

bool apActive = false;
bool otaInProgress = false;
float currentTxPowerDbm = 20.5f;
float adaptiveLowPowerDbm = 12.0f;
bool wifiInLightSleep = false;
uint32_t sleepWakeCount = 0;

static volatile bool statsDirty = false;
static uint32_t statsDirtySinceMs = 0;
static uint32_t lastStatsSaveMs = 0;

static uint32_t idleSinceMs = 0;
static bool wifiReconnectFlag = false;
static uint32_t wifiReconnectAtMs = 0;
static uint32_t lastStaRetryMs = 0;
static uint32_t staDisconnectedSinceMs = 0;
static bool wasStaConnected = false;

struct WifiFastCache {
  IPAddress ip;
  IPAddress gw;
  IPAddress subnet;
  IPAddress dns1;
  IPAddress dns2;
  uint8_t   bssid[6];
  int32_t   channel;
  bool      valid;
};

static WifiFastCache fastCache = {};
static bool wifiOffForTx = false;
static uint32_t ponIdleForWifiRestoreMs = 0;
static uint32_t lastWebHttpMs = 0;

static constexpr uint32_t FAST_CONNECT_TIMEOUT_MS      = 5000UL;
static constexpr uint32_t WIFI_OFF_TX_RESTORE_DELAY_MS = 10000UL;
static constexpr uint32_t WEB_ACTIVE_GRACE_MS          = 15000UL;
static constexpr uint32_t STA_CONNECT_TIMEOUT_MS       = 20000UL;
static constexpr uint32_t STA_FALLBACK_DELAY_MS        = 60000UL;
static constexpr uint32_t STA_RETRY_INTERVAL_MS        = 300000UL;

void noteWebHttpActivity() {
  lastWebHttpMs = millis();
}

void markStatsDirty() {
  if (!statsDirty) {
    statsDirty = true;
    statsDirtySinceMs = millis();
  }
}

void saveStatsNow() {
  if (!statsDirty) return;
  PersistentStats ps;
  memset(&ps, 0, sizeof(ps));
  ps.magic               = STATS_MAGIC;
  ps.version             = STATS_VERSION;
  ps.ntpAttempts         = ntpStats.attempts;
  ps.ntpSuccesses        = ntpStats.successes;
  ps.ntpFailures         = ntpStats.failures;
  ps.framesComplete      = jjyStats.framesComplete;
  ps.framesFailed        = jjyStats.framesFailed;
  ps.totalSecondsEmitted = jjyStats.totalSecondsEmitted;
  ps.timingErrors        = jjyStats.timingErrors;
  ps.ponSessionsTotal    = jjyStats.ponSessionsTotal;
  ps.ponSessionsOk       = jjyStats.ponSessionsOk;
  ps.ponHistoryHead      = ponHistoryHead;
  memcpy(ps.ponHistory, ponHistory, sizeof(ponHistory));
  ps.crc32 = calcCrc32(reinterpret_cast<const uint8_t*>(&ps), offsetof(PersistentStats, crc32));
  if (ESP.flashEraseSector(STATS_FLASH_SECTOR) &&
      ESP.flashWrite(STATS_FLASH_ADDR, reinterpret_cast<uint32_t*>(&ps), sizeof(ps))) {
    statsDirty = false;
    lastStatsSaveMs = millis();
  }
}

void loadStats() {
  PersistentStats ps;
  if (ESP.flashRead(STATS_FLASH_ADDR, reinterpret_cast<uint32_t*>(&ps), sizeof(ps))) {
    uint32_t expectedCrc = calcCrc32(reinterpret_cast<const uint8_t*>(&ps), offsetof(PersistentStats, crc32));
    if (ps.magic == STATS_MAGIC && ps.version == STATS_VERSION && ps.crc32 == expectedCrc) {
      ntpStats.attempts            = ps.ntpAttempts;
      ntpStats.successes           = ps.ntpSuccesses;
      ntpStats.failures            = ps.ntpFailures;
      jjyStats.framesComplete      = ps.framesComplete;
      jjyStats.framesFailed        = ps.framesFailed;
      jjyStats.totalSecondsEmitted = ps.totalSecondsEmitted;
      jjyStats.timingErrors        = ps.timingErrors;
      jjyStats.ponSessionsTotal    = ps.ponSessionsTotal;
      jjyStats.ponSessionsOk       = ps.ponSessionsOk;
      ponHistoryHead               = (ps.ponHistoryHead < MAX_PON_SESSIONS) ? ps.ponHistoryHead : 0;
      memcpy(ponHistory, ps.ponHistory, sizeof(ponHistory));
    }
  }
  statsDirty = false;
}

void statsLoop() {
  if (!statsDirty) return;
  uint32_t now = millis();
  bool idleToSave = !txActiveNow && ((uint32_t)(now - statsDirtySinceMs) >= 1500UL);
  bool periodicFlush = (uint32_t)(now - lastStatsSaveMs) >= 300000UL;
  if (idleToSave || periodicFlush) {
    saveStatsNow();
  }
}

void resetPowerIdleTimer() {
  idleSinceMs = millis();
}

void resetAdaptiveTxPower() {
  adaptiveLowPowerDbm = (float)cfg.lowTxPowerDbm;
}

static bool canSleepNow() {
  return (cfg.powerFlags & PWR_FLAG_IDLE_SLEEP) != 0 &&
         strlen(cfg.wifiSsid) > 0 &&
         !apActive &&
         !otaInProgress &&
         !wifiOffForTx &&
         WiFi.status() == WL_CONNECTED &&
         !ponDebouncedActive &&
         !isForceTxActive() &&
         cfg.ponMode != PON_ALWAYS_ON;
}

uint32_t getSleepCountdownSec() {
  if (!canSleepNow()) return 0;
  uint32_t timeoutMs = (uint32_t)cfg.sleepIdleMin * 60000UL;
  uint32_t elapsed = millis() - idleSinceMs;
  if (elapsed >= timeoutMs) return 0;
  return (timeoutMs - elapsed) / 1000UL;
}

void saveFastCache() {
  if (WiFi.status() != WL_CONNECTED) return;
  uint8_t* bssid = WiFi.BSSID();
  if (!bssid) return;
  fastCache.ip      = WiFi.localIP();
  fastCache.gw      = WiFi.gatewayIP();
  fastCache.subnet  = WiFi.subnetMask();
  fastCache.dns1    = WiFi.dnsIP(0);
  fastCache.dns2    = WiFi.dnsIP(1);
  memcpy(fastCache.bssid, bssid, 6);
  fastCache.channel = WiFi.channel();
  fastCache.valid   = true;
}

void invalidateFastCache() {
  fastCache.valid = false;
  WiFi.config(IPAddress((uint32_t)0), IPAddress((uint32_t)0), IPAddress((uint32_t)0));
}

void requestWifiReconnect() {
  invalidateFastCache();
  wifiReconnectFlag = true;
  wifiReconnectAtMs = millis() + 350;
}

void setFullPowerMode() {
  if (wifiInLightSleep || currentTxPowerDbm < 20.0f) {
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    currentTxPowerDbm = 20.5f;
    WiFi.setOutputPower(currentTxPowerDbm);
    wifiInLightSleep = false;
  }
}

void startApMode(bool keepSta) {
  setFullPowerMode();
  String apSsid = getApSsid();
  WiFi.mode(keepSta ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(apSsid.c_str());
  apActive = true;
  webStartDns();
}

void stopApMode() {
  if (!apActive) return;
  webStopDns();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apActive = false;
}

void connectWifi() {
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  setFullPowerMode();

  if (strlen(cfg.wifiSsid) == 0) {
    WiFi.disconnect(false);
    startApMode(false);
    wasStaConnected = false;
    return;
  }

  if (apActive) {
    webStopDns();
    WiFi.softAPdisconnect(true);
    apActive = false;
  }

  WiFi.mode(WIFI_STA);
  WiFi.hostname(getApSsid());

  if (fastCache.valid) {
    WiFi.config(fastCache.ip, fastCache.gw, fastCache.subnet, fastCache.dns1, fastCache.dns2);
    WiFi.begin(cfg.wifiSsid, cfg.wifiPass, fastCache.channel, fastCache.bssid, true);
    uint32_t fastStartMs = millis();
    while (WiFi.status() != WL_CONNECTED && (uint32_t)(millis() - fastStartMs) < FAST_CONNECT_TIMEOUT_MS) {
      delay(50);
      yield();
    }
    if (WiFi.status() != WL_CONNECTED) {
      invalidateFastCache();
      WiFi.disconnect(false);
    }
  }

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
    uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (uint32_t)(millis() - startMs) < STA_CONNECT_TIMEOUT_MS) {
      delay(100);
      yield();
    }
  }

  if (WiFi.status() == WL_CONNECTED) {
    wasStaConnected = true;
    staDisconnectedSinceMs = 0;
    saveFastCache();
    triggerManualSync();
  } else {
    wasStaConnected = false;
    staDisconnectedSinceMs = millis();
    lastStaRetryMs = millis();
    startApMode(true);
    WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
  }
}

void onFpmWakeup() {
  // Minimal callback required by ESP8266 FPM Light Sleep SDK
}

void enterForcedLightSleep() {
  saveStatsNow();
  jjyStopTicker();
  ntpStopUdp();

  WiFi.disconnect(false);
  WiFi.mode(WIFI_OFF);
  wifi_set_opmode_current(NULL_MODE);

  wifi_fpm_set_sleep_type(LIGHT_SLEEP_T);
  wifi_fpm_open();

  GPIO_INT_TYPE wakeType = (cfg.ponMode == PON_ACTIVE_HIGH)
                           ? GPIO_PIN_INTR_HILEVEL
                           : GPIO_PIN_INTR_LOLEVEL;

  while (!readPonPinActive()) {
    gpio_pin_wakeup_enable(GPIO_ID_PIN(PIN_PON), wakeType);
    wifi_fpm_set_wakeup_cb(onFpmWakeup);
    wifi_fpm_do_sleep(0xFFFFFFF);
    delay(100);
  }

  gpio_pin_wakeup_disable();
  wifi_fpm_do_wakeup();
  wifi_fpm_close();
  wifi_fpm_set_sleep_type(NONE_SLEEP_T);
  WiFi.forceSleepWake();
  delay(10);

  sleepWakeCount++;
  ntpInvalidateSync();
  wifiInLightSleep = false;
  currentTxPowerDbm = 20.5f;
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setOutputPower(currentTxPowerDbm);

  connectWifi();
  if (WiFi.status() == WL_CONNECTED) {
    performNtpSyncNow();
  }
  idleSinceMs = millis();
}

void wifiLoop() {
  uint32_t now = millis();

  if (wifiOffForTx) {
    return;
  }

  if (wifiReconnectFlag && (int32_t)(now - wifiReconnectAtMs) >= 0) {
    wifiReconnectFlag = false;
    connectWifi();
    return;
  }

  if (strlen(cfg.wifiSsid) == 0) {
    return;
  }

  bool connected = (WiFi.status() == WL_CONNECTED);
  if (connected) {
    if (!wasStaConnected) {
      wasStaConnected = true;
      staDisconnectedSinceMs = 0;
      saveFastCache();
      if (apActive) {
        stopApMode();
      }
      triggerManualSync();
    }
  } else {
    if (wasStaConnected) {
      wasStaConnected = false;
      staDisconnectedSinceMs = now;
      if ((cfg.powerFlags & PWR_FLAG_LOW_TX) && currentTxPowerDbm < 20.0f && adaptiveLowPowerDbm < 20.5f) {
        adaptiveLowPowerDbm = min(20.5f, adaptiveLowPowerDbm + 2.0f);
      }
      setFullPowerMode();
    }
    if (!apActive && staDisconnectedSinceMs > 0 &&
        (uint32_t)(now - staDisconnectedSinceMs) >= STA_FALLBACK_DELAY_MS) {
      startApMode(true);
      lastStaRetryMs = now;
    }
    if (apActive && (uint32_t)(now - lastStaRetryMs) >= STA_RETRY_INTERVAL_MS) {
      lastStaRetryMs = now;
      WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
    }
  }
}

void powerLoop() {
  if (jjyConsumePonActivated()) {
    setFullPowerMode();
    triggerManualSync();
    idleSinceMs = millis();
  }
  if (jjyConsumePonDeactivated()) {
    idleSinceMs = millis();
  }

  bool useTxWifiOff = (cfg.powerFlags & PWR_FLAG_TX_WIFI_OFF) != 0;

  // Wait 10s after PON goes idle before reconnecting Wi-Fi so brief gaps between clock scans are never blocked
  if (wifiOffForTx) {
    bool abortTxWifiOff = !useTxWifiOff || isForceTxActive() || apActive || otaInProgress ||
                          cfg.ponMode == PON_ALWAYS_ON;
    if (!abortTxWifiOff && ponDebouncedActive) {
      ponIdleForWifiRestoreMs = 0;
      idleSinceMs = millis();
      return;
    }
    if (!abortTxWifiOff) {
      if (ponIdleForWifiRestoreMs == 0) {
        ponIdleForWifiRestoreMs = millis();
        return;
      }
      if ((uint32_t)(millis() - ponIdleForWifiRestoreMs) < WIFI_OFF_TX_RESTORE_DELAY_MS) {
        return;
      }
    }
    ponIdleForWifiRestoreMs = 0;
    wifiOffForTx = false;
    WiFi.forceSleepWake();
    delay(10);
    connectWifi();
    idleSinceMs = millis();
    return;
  }

  // After NTP sync succeeds during a PON session, shut down Wi-Fi RF while keeping 10ms radio TX running
  if (ponDebouncedActive && ntpStats.synced && useTxWifiOff && !isForceTxActive() &&
      !apActive && !otaInProgress && cfg.ponMode != PON_ALWAYS_ON) {
    if (!wifiOffForTx) {
      ntpStopUdp();
      WiFi.disconnect(false);
      WiFi.mode(WIFI_OFF);
      WiFi.forceSleepBegin();
      wifiOffForTx = true;
      ponIdleForWifiRestoreMs = 0;
      wifiInLightSleep = false;
    }
    idleSinceMs = millis();
    return;
  }

  bool webActive = (lastWebHttpMs > 0) && ((uint32_t)(millis() - lastWebHttpMs) < WEB_ACTIVE_GRACE_MS);
  bool activeBusy = ponDebouncedActive || isForceTxActive() ||
                    (cfg.ponMode == PON_ALWAYS_ON) || apActive || otaInProgress;

  if (activeBusy) {
    setFullPowerMode();
    idleSinceMs = millis();
    return;
  }

  if (webActive) {
    setFullPowerMode();
    return;
  }

  bool useLightSleep = (cfg.powerFlags & PWR_FLAG_LIGHT_SLEEP) != 0;
  bool useLowTx      = (cfg.powerFlags & PWR_FLAG_LOW_TX) != 0;
  bool useIdleSleep  = (cfg.powerFlags & PWR_FLAG_IDLE_SLEEP) != 0;

  if (!useLightSleep && !useLowTx && !useIdleSleep) {
    setFullPowerMode();
    return;
  }

  if (WiFi.status() == WL_CONNECTED) {
    float targetDbm = useLowTx ? adaptiveLowPowerDbm : 20.5f;
    if (fabsf(currentTxPowerDbm - targetDbm) > 0.2f) {
      currentTxPowerDbm = targetDbm;
      WiFi.setOutputPower(currentTxPowerDbm);
    }

    if (useLightSleep && !wifiInLightSleep) {
      WiFi.setSleepMode(WIFI_LIGHT_SLEEP, 3);
      wifiInLightSleep = true;
    } else if (!useLightSleep && wifiInLightSleep) {
      WiFi.setSleepMode(WIFI_NONE_SLEEP);
      wifiInLightSleep = false;
    }

    if (useIdleSleep &&
        (uint32_t)(millis() - idleSinceMs) >= (uint32_t)cfg.sleepIdleMin * 60000UL) {
      enterForcedLightSleep();
    }
  }
}

void setup() {
  // Note: Do NOT call Serial.begin(); GPIO1 (TX) = TCON, GPIO3 (RX) = PON.
  pinMode(0, INPUT);
  pinMode(2, INPUT);
  loadConfig();
  resetAdaptiveTxPower();
  jjyInit();
  ntpInit();
  loadStats();
  connectWifi();
  webInit();
  idleSinceMs = millis();
}

void loop() {
  wifiLoop();
  webLoop();
  ntpLoop();
  jjyLoop();
  powerLoop();
  statsLoop();
  delay(wifiInLightSleep ? 40 : 2);
}
