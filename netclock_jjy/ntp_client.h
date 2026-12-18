#pragma once

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include <sys/time.h>
#include "config.h"

struct NtpStats {
  uint32_t attempts;
  uint32_t successes;
  uint32_t failures;
  uint32_t lastSyncMillis;
  time_t   lastSyncEpoch;
  uint32_t lastRttMs;
  char     activeServer[65];
  char     lastError[48];
  bool     synced;
};

extern NtpStats ntpStats;

static WiFiUDP ntpUdp;
static bool ntpUdpReady = false;
static bool ntpManualRequested = false;
static uint32_t ntpNextAttemptMs = 0;
static uint32_t ntpRetryDelayMs = 30000UL;
static bool ntpInitialSyncDone = false;

static constexpr uint16_t NTP_LOCAL_PORT = 2390;
static constexpr uint16_t NTP_SERVER_PORT = 123;
static constexpr uint32_t NTP_UNIX_EPOCH_DELTA = 2208988800UL;
static constexpr uint32_t NTP_TIMEOUT_MS = 1800;

inline void ntpResetStats() {
  bool wasSynced = ntpStats.synced;
  time_t lastEpoch = ntpStats.lastSyncEpoch;
  uint32_t lastMs = ntpStats.lastSyncMillis;
  char srv[65];
  strlcpy(srv, ntpStats.activeServer, sizeof(srv));
  memset(&ntpStats, 0, sizeof(ntpStats));
  ntpStats.synced = wasSynced;
  ntpStats.lastSyncEpoch = lastEpoch;
  ntpStats.lastSyncMillis = lastMs;
  strlcpy(ntpStats.activeServer, srv, sizeof(ntpStats.activeServer));
}

inline void ntpInit() {
  memset(&ntpStats, 0, sizeof(ntpStats));
  strlcpy(ntpStats.activeServer, "-", sizeof(ntpStats.activeServer));
  strlcpy(ntpStats.lastError, "尚未同步", sizeof(ntpStats.lastError));
  ntpUdpReady = ntpUdp.begin(NTP_LOCAL_PORT);
  ntpNextAttemptMs = 1500;
}

inline void triggerManualSync() {
  ntpManualRequested = true;
}

inline void ntpStopUdp() {
  if (ntpUdpReady) {
    ntpUdp.stop();
    ntpUdpReady = false;
  }
}

inline void ntpInvalidateSync() {
  ntpStats.synced = false;
  ntpInitialSyncDone = false;
  ntpNextAttemptMs = millis();
}

inline bool querySingleNtpServer(const char* host, uint32_t& outRttMs, char* errBuf, size_t errLen) {
  if (!host || strlen(host) == 0) {
    strlcpy(errBuf, "Empty host", errLen);
    return false;
  }

  IPAddress serverIp;
  if (!WiFi.hostByName(host, serverIp)) {
    strlcpy(errBuf, "DNS lookup failed", errLen);
    return false;
  }

  // Drain any stale packets
  while (ntpUdp.parsePacket() > 0) {
    ntpUdp.flush();
  }

  uint8_t pkt[48];
  memset(pkt, 0, sizeof(pkt));
  pkt[0] = 0xE3; // LI=3 (unsync), Version=4, Mode=3 (client)
  pkt[1] = 0;    // Stratum
  pkt[2] = 6;    // Polling interval
  pkt[3] = 0xEC; // Peer clock precision

  uint32_t tSendMs = millis();
  if (!ntpUdp.beginPacket(serverIp, NTP_SERVER_PORT)) {
    strlcpy(errBuf, "UDP beginPacket failed", errLen);
    return false;
  }
  ntpUdp.write(pkt, sizeof(pkt));
  if (!ntpUdp.endPacket()) {
    strlcpy(errBuf, "UDP endPacket failed", errLen);
    return false;
  }

  while ((uint32_t)(millis() - tSendMs) < NTP_TIMEOUT_MS) {
    int cb = ntpUdp.parsePacket();
    if (cb >= 48) {
      if (ntpUdp.remoteIP() != serverIp || ntpUdp.remotePort() != NTP_SERVER_PORT) {
        ntpUdp.flush();
        continue;
      }
      uint32_t tRecvMs = millis();
      uint8_t resp[48];
      ntpUdp.read(resp, sizeof(resp));

      // Verify server mode (4), stratum, and LI
      uint8_t mode = resp[0] & 0x07;
      uint8_t stratum = resp[1];
      uint8_t li = (resp[0] >> 6) & 0x03;
      if (mode != 4 || stratum == 0 || li == 3) {
        strlcpy(errBuf, "Server unsynchronized", errLen);
        return false;
      }

      uint32_t secsSince1900 = ((uint32_t)resp[40] << 24) |
                               ((uint32_t)resp[41] << 16) |
                               ((uint32_t)resp[42] << 8)  |
                               ((uint32_t)resp[43]);
      if (secsSince1900 < NTP_UNIX_EPOCH_DELTA) {
        strlcpy(errBuf, "Invalid NTP timestamp", errLen);
        return false;
      }

      uint32_t frac = ((uint32_t)resp[44] << 24) |
                      ((uint32_t)resp[45] << 16) |
                      ((uint32_t)resp[46] << 8)  |
                      ((uint32_t)resp[47]);

      uint32_t rttMs = tRecvMs - tSendMs;
      outRttMs = rttMs;

      uint64_t unixSec = (uint64_t)(secsSince1900 - NTP_UNIX_EPOCH_DELTA);
      uint64_t usec = ((uint64_t)frac * 1000000ULL) >> 32;
      // Compensate for one-way delay (~RTT / 2)
      usec += (uint64_t)(rttMs / 2UL) * 1000ULL;
      while (usec >= 1000000ULL) {
        unixSec += 1;
        usec -= 1000000ULL;
      }

      struct timeval tv;
      tv.tv_sec  = (time_t)unixSec;
      tv.tv_usec = (suseconds_t)usec;
      settimeofday(&tv, nullptr);

      ntpStats.lastSyncEpoch = (time_t)unixSec;
      ntpStats.lastSyncMillis = tRecvMs;
      ntpStats.lastRttMs = rttMs;
      return true;
    }
    delay(5);
    yield();
  }

  strlcpy(errBuf, "NTP timeout", errLen);
  return false;
}

inline bool performNtpSyncNow() {
  if (!ntpUdpReady) {
    ntpUdpReady = ntpUdp.begin(NTP_LOCAL_PORT);
    if (!ntpUdpReady) {
      ntpStats.attempts++;
      ntpStats.failures++;
      strlcpy(ntpStats.lastError, "UDP socket error", sizeof(ntpStats.lastError));
      return false;
    }
  }

  if (WiFi.status() != WL_CONNECTED) {
    ntpStats.attempts++;
    ntpStats.failures++;
    strlcpy(ntpStats.lastError, "Wi-Fi not connected", sizeof(ntpStats.lastError));
    return false;
  }

  ntpStats.attempts++;
  const char* servers[3] = {cfg.ntpServer1, cfg.ntpServer2, cfg.ntpServer3};
  char lastErr[48] = "No NTP server configured";

  for (uint8_t i = 0; i < 3; ++i) {
    if (strlen(servers[i]) == 0) continue;
    uint32_t rtt = 0;
    if (querySingleNtpServer(servers[i], rtt, lastErr, sizeof(lastErr))) {
      ntpStats.successes++;
      ntpStats.synced = true;
      strlcpy(ntpStats.activeServer, servers[i], sizeof(ntpStats.activeServer));
      strlcpy(ntpStats.lastError, "OK", sizeof(ntpStats.lastError));
      ntpInitialSyncDone = true;
      ntpRetryDelayMs = 30000UL;
      markStatsDirty();
      return true;
    }
  }

  ntpStats.failures++;
  strlcpy(ntpStats.lastError, lastErr, sizeof(ntpStats.lastError));
  markStatsDirty();
  return false;
}

inline void ntpLoop() {
  uint32_t now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    // Wait until STA is connected, reset short retry when it connects
    if (ntpManualRequested) {
      ntpManualRequested = false;
      ntpStats.attempts++;
      ntpStats.failures++;
      strlcpy(ntpStats.lastError, "Wi-Fi not connected", sizeof(ntpStats.lastError));
      markStatsDirty();
    }
    return;
  }

  bool due = ntpManualRequested;
  if (!due) {
    if (!ntpInitialSyncDone) {
      if ((int32_t)(now - ntpNextAttemptMs) >= 0) {
        due = true;
      }
    } else {
      uint32_t intervalMs = (uint32_t)cfg.ntpIntervalMin * 60000UL;
      if ((uint32_t)(now - ntpStats.lastSyncMillis) >= intervalMs &&
          (int32_t)(now - ntpNextAttemptMs) >= 0) {
        due = true;
      }
    }
  }

  if (due) {
    ntpManualRequested = false;
    bool ok = performNtpSyncNow();
    if (ok) {
      ntpNextAttemptMs = millis() + (uint32_t)cfg.ntpIntervalMin * 60000UL;
    } else {
      ntpNextAttemptMs = millis() + ntpRetryDelayMs;
      if (ntpRetryDelayMs < 300000UL) {
        ntpRetryDelayMs = min<uint32_t>(ntpRetryDelayMs * 2UL, 300000UL);
      }
    }
  }
}
