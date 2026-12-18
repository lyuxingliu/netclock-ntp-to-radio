#pragma once

#include <stdint.h>
#include <string.h>
#include <time.h>

enum JjyBitType : uint8_t {
  JJY_BIT_0 = 0, // JJY 800ms / BPC 00 / DCF77 100ms / WWVB 200ms / MSF 00
  JJY_BIT_1 = 1, // JJY 500ms / BPC 01 / DCF77 200ms / WWVB 500ms / MSF 10
  JJY_BIT_M = 2, // Marker (M)
  RADIO_SYM_2 = 3, // BPC 10 / MSF 01
  RADIO_SYM_3 = 4  // BPC 11 / MSF 11
};

#ifndef RADIO_FORMAT_DEFINED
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
#endif

inline const char* radioFormatName(uint8_t fmt) {
  switch (fmt) {
    case RADIO_JJY40: return "JJY40";
    case RADIO_BPC:   return "BPC";
    case RADIO_WWVB:  return "WWVB";
    case RADIO_DCF77: return "DCF77";
    case RADIO_MSF:   return "MSF";
    default:          return "JJY60";
  }
}

inline uint8_t quadToSym(uint8_t q) {
  switch (q & 0x03) {
    case 1:  return JJY_BIT_1;
    case 2:  return RADIO_SYM_2;
    case 3:  return RADIO_SYM_3;
    default: return JJY_BIT_0;
  }
}

inline uint8_t symToQuad(uint8_t sym) {
  switch (sym) {
    case JJY_BIT_1:   return 1;
    case RADIO_SYM_2: return 2;
    case RADIO_SYM_3: return 3;
    default:          return 0;
  }
}

inline uint8_t bpcQuadParity(const uint8_t* syms, uint8_t count) {
  uint8_t p = 0;
  for (uint8_t i = 0; i < count; ++i) {
    uint8_t q = symToQuad(syms[i]);
    p ^= ((q >> 1) & 1) ^ (q & 1);
  }
  return p & 1;
}

inline void buildJjyFrame(const struct tm& t, uint8_t frame[60]) {
  memset(frame, JJY_BIT_0, 60);

  // Position markers at 0, 9, 19, 29, 39, 49, 59
  static const uint8_t markers[] = {0, 9, 19, 29, 39, 49, 59};
  for (uint8_t i = 0; i < sizeof(markers); ++i) {
    frame[markers[i]] = JJY_BIT_M;
  }

  // Minutes (0..59) -> BCD
  int minVal = t.tm_min;
  if (minVal < 0) minVal = 0;
  if (minVal > 59) minVal = 59;
  int minTens = minVal / 10;
  int minOnes = minVal % 10;
  frame[1] = (minTens & 4) ? JJY_BIT_1 : JJY_BIT_0; // 40
  frame[2] = (minTens & 2) ? JJY_BIT_1 : JJY_BIT_0; // 20
  frame[3] = (minTens & 1) ? JJY_BIT_1 : JJY_BIT_0; // 10
  frame[5] = (minOnes & 8) ? JJY_BIT_1 : JJY_BIT_0; // 8
  frame[6] = (minOnes & 4) ? JJY_BIT_1 : JJY_BIT_0; // 4
  frame[7] = (minOnes & 2) ? JJY_BIT_1 : JJY_BIT_0; // 2
  frame[8] = (minOnes & 1) ? JJY_BIT_1 : JJY_BIT_0; // 1

  // Hours (0..23) -> BCD
  int hourVal = t.tm_hour;
  if (hourVal < 0) hourVal = 0;
  if (hourVal > 23) hourVal = 23;
  int hourTens = hourVal / 10;
  int hourOnes = hourVal % 10;
  frame[12] = (hourTens & 2) ? JJY_BIT_1 : JJY_BIT_0; // 20
  frame[13] = (hourTens & 1) ? JJY_BIT_1 : JJY_BIT_0; // 10
  frame[15] = (hourOnes & 8) ? JJY_BIT_1 : JJY_BIT_0; // 8
  frame[16] = (hourOnes & 4) ? JJY_BIT_1 : JJY_BIT_0; // 4
  frame[17] = (hourOnes & 2) ? JJY_BIT_1 : JJY_BIT_0; // 2
  frame[18] = (hourOnes & 1) ? JJY_BIT_1 : JJY_BIT_0; // 1

  // Day of Year (1..366) -> BCD
  int doy = t.tm_yday + 1;
  if (doy < 1) doy = 1;
  if (doy > 366) doy = 366;
  int doyHund = doy / 100;
  int doyTens = (doy / 10) % 10;
  int doyOnes = doy % 10;
  frame[22] = (doyHund & 2) ? JJY_BIT_1 : JJY_BIT_0; // 200
  frame[23] = (doyHund & 1) ? JJY_BIT_1 : JJY_BIT_0; // 100
  frame[25] = (doyTens & 8) ? JJY_BIT_1 : JJY_BIT_0; // 80
  frame[26] = (doyTens & 4) ? JJY_BIT_1 : JJY_BIT_0; // 40
  frame[27] = (doyTens & 2) ? JJY_BIT_1 : JJY_BIT_0; // 20
  frame[28] = (doyTens & 1) ? JJY_BIT_1 : JJY_BIT_0; // 10
  frame[30] = (doyOnes & 8) ? JJY_BIT_1 : JJY_BIT_0; // 8
  frame[31] = (doyOnes & 4) ? JJY_BIT_1 : JJY_BIT_0; // 4
  frame[32] = (doyOnes & 2) ? JJY_BIT_1 : JJY_BIT_0; // 2
  frame[33] = (doyOnes & 1) ? JJY_BIT_1 : JJY_BIT_0; // 1

  // Even parity bits PA1 (hours) and PA2 (minutes)
  uint8_t pa1 = frame[12] ^ frame[13] ^ frame[15] ^ frame[16] ^ frame[17] ^ frame[18];
  uint8_t pa2 = frame[1] ^ frame[2] ^ frame[3] ^ frame[5] ^ frame[6] ^ frame[7] ^ frame[8];
  frame[36] = (pa1 & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[37] = (pa2 & 1) ? JJY_BIT_1 : JJY_BIT_0;

  // Year (0..99) -> BCD
  int year = (t.tm_year + 1900) % 100;
  if (year < 0) year += 100;
  int yearTens = year / 10;
  int yearOnes = year % 10;
  frame[41] = (yearTens & 8) ? JJY_BIT_1 : JJY_BIT_0; // 80
  frame[42] = (yearTens & 4) ? JJY_BIT_1 : JJY_BIT_0; // 40
  frame[43] = (yearTens & 2) ? JJY_BIT_1 : JJY_BIT_0; // 20
  frame[44] = (yearTens & 1) ? JJY_BIT_1 : JJY_BIT_0; // 10
  frame[45] = (yearOnes & 8) ? JJY_BIT_1 : JJY_BIT_0; // 8
  frame[46] = (yearOnes & 4) ? JJY_BIT_1 : JJY_BIT_0; // 4
  frame[47] = (yearOnes & 2) ? JJY_BIT_1 : JJY_BIT_0; // 2
  frame[48] = (yearOnes & 1) ? JJY_BIT_1 : JJY_BIT_0; // 1

  // Day of Week (0=Sun..6=Sat) -> binary
  int wday = t.tm_wday;
  if (wday < 0 || wday > 6) wday = 0;
  frame[50] = (wday & 4) ? JJY_BIT_1 : JJY_BIT_0; // 4
  frame[51] = (wday & 2) ? JJY_BIT_1 : JJY_BIT_0; // 2
  frame[52] = (wday & 1) ? JJY_BIT_1 : JJY_BIT_0; // 1
}

inline uint16_t jjyPulseWidthMs(uint8_t bitType) {
  switch (bitType) {
    case JJY_BIT_M: return 200;
    case JJY_BIT_1: return 500;
    default:        return 800;
  }
}

inline void buildBpcFrame(const struct tm& t, uint8_t frame[60]) {
  int hour24 = t.tm_hour;
  if (hour24 < 0) hour24 = 0;
  if (hour24 > 23) hour24 = 23;
  int h12 = hour24 % 12;
  uint8_t pm = (hour24 >= 12) ? 1 : 0;

  int minVal = t.tm_min;
  if (minVal < 0) minVal = 0;
  if (minVal > 59) minVal = 59;

  int dow = (t.tm_wday == 0) ? 7 : t.tm_wday; // 1=Mon..7=Sun
  int day = t.tm_mday;
  if (day < 1) day = 1;
  if (day > 31) day = 31;
  int mon = t.tm_mon + 1;
  if (mon < 1) mon = 1;
  if (mon > 12) mon = 12;
  int yr = (t.tm_year + 1900) % 100;
  if (yr < 0) yr += 100;

  for (uint8_t b = 0; b < 3; ++b) {
    uint8_t* p = frame + b * 20;
    p[0]  = JJY_BIT_M;
    p[1]  = quadToSym(b);
    p[2]  = JJY_BIT_0;
    p[3]  = quadToSym((h12 >> 2) & 3);
    p[4]  = quadToSym(h12 & 3);
    p[5]  = quadToSym((minVal >> 4) & 3);
    p[6]  = quadToSym((minVal >> 2) & 3);
    p[7]  = quadToSym(minVal & 3);
    p[8]  = quadToSym((dow >> 2) & 3);
    p[9]  = quadToSym(dow & 3);
    uint8_t p3Par = (bpcQuadParity(p + 1, 9) ^ pm) & 1;
    p[10] = quadToSym((pm << 1) | p3Par);
    p[11] = quadToSym((day >> 4) & 3);
    p[12] = quadToSym((day >> 2) & 3);
    p[13] = quadToSym(day & 3);
    p[14] = quadToSym((mon >> 2) & 3);
    p[15] = quadToSym(mon & 3);
    p[16] = quadToSym((yr >> 4) & 3);
    p[17] = quadToSym((yr >> 2) & 3);
    p[18] = quadToSym(yr & 3);
    uint8_t yrB6 = (yr >> 6) & 1;
    uint8_t p4Par = (bpcQuadParity(p + 11, 8) ^ yrB6) & 1;
    p[19] = quadToSym((yrB6 << 1) | p4Par);
  }
}

inline void buildWwvbFrame(const struct tm& t, uint8_t frame[60]) {
  memset(frame, JJY_BIT_0, 60);
  static const uint8_t markers[] = {0, 9, 19, 29, 39, 49, 59};
  for (uint8_t i = 0; i < sizeof(markers); ++i) {
    frame[markers[i]] = JJY_BIT_M;
  }

  int minVal = t.tm_min;
  if (minVal < 0) minVal = 0;
  if (minVal > 59) minVal = 59;
  int minT = minVal / 10, minO = minVal % 10;
  frame[1] = (minT & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[2] = (minT & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[3] = (minT & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[5] = (minO & 8) ? JJY_BIT_1 : JJY_BIT_0;
  frame[6] = (minO & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[7] = (minO & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[8] = (minO & 1) ? JJY_BIT_1 : JJY_BIT_0;

  int hourVal = t.tm_hour;
  if (hourVal < 0) hourVal = 0;
  if (hourVal > 23) hourVal = 23;
  int hrT = hourVal / 10, hrO = hourVal % 10;
  frame[12] = (hrT & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[13] = (hrT & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[15] = (hrO & 8) ? JJY_BIT_1 : JJY_BIT_0;
  frame[16] = (hrO & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[17] = (hrO & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[18] = (hrO & 1) ? JJY_BIT_1 : JJY_BIT_0;

  int doy = t.tm_yday + 1;
  if (doy < 1) doy = 1;
  if (doy > 366) doy = 366;
  int doyH = doy / 100, doyT = (doy / 10) % 10, doyO = doy % 10;
  frame[22] = (doyH & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[23] = (doyH & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[25] = (doyT & 8) ? JJY_BIT_1 : JJY_BIT_0;
  frame[26] = (doyT & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[27] = (doyT & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[28] = (doyT & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[30] = (doyO & 8) ? JJY_BIT_1 : JJY_BIT_0;
  frame[31] = (doyO & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[32] = (doyO & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[33] = (doyO & 1) ? JJY_BIT_1 : JJY_BIT_0;

  int fullYear = t.tm_year + 1900;
  int yr = fullYear % 100;
  if (yr < 0) yr += 100;
  int yrT = yr / 10, yrO = yr % 10;
  frame[45] = (yrT & 8) ? JJY_BIT_1 : JJY_BIT_0;
  frame[46] = (yrT & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[47] = (yrT & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[48] = (yrT & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[50] = (yrO & 8) ? JJY_BIT_1 : JJY_BIT_0;
  frame[51] = (yrO & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[52] = (yrO & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[53] = (yrO & 1) ? JJY_BIT_1 : JJY_BIT_0;

  bool isLeap = (fullYear % 4 == 0 && fullYear % 100 != 0) || (fullYear % 400 == 0);
  frame[55] = isLeap ? JJY_BIT_1 : JJY_BIT_0;
}

inline void setLsbBcd(uint8_t* dst, uint8_t bitCount, int val) {
  int tens = val / 10;
  int ones = val % 10;
  for (uint8_t i = 0; i < 4 && i < bitCount; ++i) {
    dst[i] = ((ones >> i) & 1) ? JJY_BIT_1 : JJY_BIT_0;
  }
  for (uint8_t i = 4; i < bitCount; ++i) {
    dst[i] = ((tens >> (i - 4)) & 1) ? JJY_BIT_1 : JJY_BIT_0;
  }
}

inline uint8_t xorBits(const uint8_t* src, uint8_t count) {
  uint8_t p = 0;
  for (uint8_t i = 0; i < count; ++i) {
    p ^= (src[i] == JJY_BIT_1) ? 1 : 0;
  }
  return p;
}

inline void buildDcf77Frame(const struct tm& tNextMin, uint8_t frame[60]) {
  memset(frame, JJY_BIT_0, 60);
  frame[18] = JJY_BIT_1; // CET (standard time)
  frame[20] = JJY_BIT_1; // Start of time info

  int minVal = tNextMin.tm_min;
  if (minVal < 0) minVal = 0;
  if (minVal > 59) minVal = 59;
  setLsbBcd(frame + 21, 7, minVal);
  frame[28] = xorBits(frame + 21, 7) ? JJY_BIT_1 : JJY_BIT_0;

  int hourVal = tNextMin.tm_hour;
  if (hourVal < 0) hourVal = 0;
  if (hourVal > 23) hourVal = 23;
  setLsbBcd(frame + 29, 6, hourVal);
  frame[35] = xorBits(frame + 29, 6) ? JJY_BIT_1 : JJY_BIT_0;

  int day = tNextMin.tm_mday;
  if (day < 1) day = 1;
  if (day > 31) day = 31;
  setLsbBcd(frame + 36, 6, day);

  int dow = (tNextMin.tm_wday == 0) ? 7 : tNextMin.tm_wday; // 1=Mon..7=Sun
  frame[42] = (dow & 1) ? JJY_BIT_1 : JJY_BIT_0;
  frame[43] = (dow & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[44] = (dow & 4) ? JJY_BIT_1 : JJY_BIT_0;

  int mon = tNextMin.tm_mon + 1;
  if (mon < 1) mon = 1;
  if (mon > 12) mon = 12;
  setLsbBcd(frame + 45, 5, mon);

  int yr = (tNextMin.tm_year + 1900) % 100;
  if (yr < 0) yr += 100;
  setLsbBcd(frame + 50, 8, yr);

  frame[58] = xorBits(frame + 36, 22) ? JJY_BIT_1 : JJY_BIT_0;
  frame[59] = JJY_BIT_M;
}

inline void setMsbBcd(uint8_t* dst, uint8_t tensBits, int val) {
  int tens = val / 10;
  int ones = val % 10;
  for (uint8_t i = 0; i < tensBits; ++i) {
    uint8_t shift = (uint8_t)(tensBits - 1 - i);
    dst[i] = ((tens >> shift) & 1) ? JJY_BIT_1 : JJY_BIT_0;
  }
  for (uint8_t i = 0; i < 4; ++i) {
    uint8_t shift = (uint8_t)(3 - i);
    dst[tensBits + i] = ((ones >> shift) & 1) ? JJY_BIT_1 : JJY_BIT_0;
  }
}

inline void buildMsfFrame(const struct tm& tNextMin, uint8_t frame[60]) {
  memset(frame, JJY_BIT_0, 60);
  frame[0] = JJY_BIT_M;

  int yr = (tNextMin.tm_year + 1900) % 100;
  if (yr < 0) yr += 100;
  setMsbBcd(frame + 17, 4, yr);

  int mon = tNextMin.tm_mon + 1;
  if (mon < 1) mon = 1;
  if (mon > 12) mon = 12;
  setMsbBcd(frame + 25, 1, mon);

  int day = tNextMin.tm_mday;
  if (day < 1) day = 1;
  if (day > 31) day = 31;
  setMsbBcd(frame + 30, 2, day);

  int wday = tNextMin.tm_wday;
  if (wday < 0 || wday > 6) wday = 0;
  frame[36] = (wday & 4) ? JJY_BIT_1 : JJY_BIT_0;
  frame[37] = (wday & 2) ? JJY_BIT_1 : JJY_BIT_0;
  frame[38] = (wday & 1) ? JJY_BIT_1 : JJY_BIT_0;

  int hourVal = tNextMin.tm_hour;
  if (hourVal < 0) hourVal = 0;
  if (hourVal > 23) hourVal = 23;
  setMsbBcd(frame + 39, 2, hourVal);

  int minVal = tNextMin.tm_min;
  if (minVal < 0) minVal = 0;
  if (minVal > 59) minVal = 59;
  setMsbBcd(frame + 45, 3, minVal);

  // Bits 53..58: A=1, B carries DUT1(53=0), odd parities P1..P4(54..57), BST(58=0)
  frame[53] = JJY_BIT_1;
  uint8_t p1 = xorBits(frame + 17, 8) ^ 1;
  uint8_t p2 = xorBits(frame + 25, 11) ^ 1;
  uint8_t p3 = xorBits(frame + 36, 3) ^ 1;
  uint8_t p4 = xorBits(frame + 39, 13) ^ 1;
  frame[54] = p1 ? RADIO_SYM_3 : JJY_BIT_1;
  frame[55] = p2 ? RADIO_SYM_3 : JJY_BIT_1;
  frame[56] = p3 ? RADIO_SYM_3 : JJY_BIT_1;
  frame[57] = p4 ? RADIO_SYM_3 : JJY_BIT_1;
  frame[58] = JJY_BIT_1;
}

inline void buildRadioFrame(uint8_t fmt, time_t localEpoch, uint8_t frame[60]) {
  time_t targetEpoch = (fmt == RADIO_DCF77 || fmt == RADIO_MSF) ? (localEpoch + 60) : localEpoch;
  struct tm tmVal;
#ifdef ARDUINO
  gmtime_r(&targetEpoch, &tmVal);
#else
  struct tm* pTm = gmtime(&targetEpoch);
  if (pTm) tmVal = *pTm;
#endif
  switch (fmt) {
    case RADIO_BPC:   buildBpcFrame(tmVal, frame); break;
    case RADIO_WWVB:  buildWwvbFrame(tmVal, frame); break;
    case RADIO_DCF77: buildDcf77Frame(tmVal, frame); break;
    case RADIO_MSF:   buildMsfFrame(tmVal, frame); break;
    default:          buildJjyFrame(tmVal, frame); break;
  }
}

inline bool radioPulseActive(uint8_t fmt, uint8_t sym, uint16_t msInSec) {
  switch (fmt) {
    case RADIO_WWVB: {
      uint16_t offMs = (sym == JJY_BIT_M) ? 800 : ((sym == JJY_BIT_1) ? 500 : 200);
      return msInSec >= offMs;
    }
    case RADIO_DCF77:
      if (sym == JJY_BIT_M) return true;
      return msInSec >= ((sym == JJY_BIT_1) ? 200 : 100);
    case RADIO_BPC:
      if (sym == JJY_BIT_M) return true;
      if (sym == RADIO_SYM_3) return msInSec >= 400;
      if (sym == RADIO_SYM_2) return msInSec >= 300;
      if (sym == JJY_BIT_1)   return msInSec >= 200;
      return msInSec >= 100;
    case RADIO_MSF:
      if (sym == JJY_BIT_M)   return msInSec >= 500;
      if (sym == RADIO_SYM_3) return msInSec >= 300;
      if (sym == RADIO_SYM_2) return (msInSec >= 100 && msInSec < 200) || (msInSec >= 300);
      if (sym == JJY_BIT_1)   return msInSec >= 200;
      return msInSec >= 100;
    default: // RADIO_JJY60, RADIO_JJY40
      return msInSec < jjyPulseWidthMs(sym);
  }
}

#ifdef ARDUINO

#include <Arduino.h>
#include <Ticker.h>
#include <sys/time.h>
#include "config.h"
#include "ntp_client.h"

struct JjyStats {
  uint32_t framesComplete;
  uint32_t framesFailed;
  uint32_t totalSecondsEmitted;
  uint32_t timingErrors;
  uint32_t ponSessionsTotal;
  uint32_t ponSessionsOk;
};

extern JjyStats jjyStats;
extern PonSessionRecord ponHistory[MAX_PON_SESSIONS];
extern uint8_t ponHistoryHead;

static Ticker jjyTicker;
static bool jjyTickerRunning = false;
static uint8_t currentFrame[60];
static time_t currentFrameMinute = -1;
static volatile uint8_t currentSecInFrame = 0;
static volatile bool txActiveNow = false;
static volatile bool ponPinRawActive = false;
static volatile bool ponDebouncedActive = false;
static volatile bool ponJustActivatedFlag = false;
static volatile bool ponJustDeactivatedFlag = false;
static uint32_t ponDebounceStartMs = 0;
static bool ponLastRaw = false;

static bool forceTxEnabled = false;
static uint32_t forceTxEndMs = 0;

// Frame integrity tracking (accessed mainly inside ticker)
static bool frameTrackActive = false;
static time_t frameTrackMinute = -1;
static int8_t frameLastSec = -1;
static uint8_t frameEmittedCount = 0;
static bool frameHadError = false;

// Active PON session tracking
static bool ponSessionActive = false;
static time_t ponSessionStartEpoch = 0;
static uint32_t ponSessionStartMs = 0;
static uint16_t ponSessionFrames = 0;

inline bool readPonPinActive() {
  int val = digitalRead(PIN_PON);
  if (cfg.ponMode == PON_ACTIVE_HIGH) {
    return val == HIGH;
  }
  return val == LOW;
}

inline void writeTconOutput(bool pulseActive) {
  if (cfg.tconInverted) {
    digitalWrite(PIN_TCON, pulseActive ? LOW : HIGH);
  } else {
    digitalWrite(PIN_TCON, pulseActive ? HIGH : LOW);
  }
}

inline void setForceTx(bool enable, uint32_t durationSec = 600) {
  forceTxEnabled = enable;
  if (enable) {
    forceTxEndMs = millis() + durationSec * 1000UL;
  } else {
    forceTxEndMs = 0;
  }
}

inline bool isForceTxActive() {
  if (!forceTxEnabled) return false;
  if ((int32_t)(millis() - forceTxEndMs) >= 0) {
    forceTxEnabled = false;
    return false;
  }
  return true;
}

inline uint32_t getForceTxRemainingSec() {
  if (!isForceTxActive()) return 0;
  return (forceTxEndMs - millis()) / 1000UL;
}

inline void finalizePonSession() {
  if (!ponSessionActive) return;
  ponSessionActive = false;

  uint32_t durSec = (millis() - ponSessionStartMs) / 1000UL;
  if (durSec < 5) {
    return; // Ignore brief (< 5s) power-on or wakeup glitches
  }
  bool isOk = (ponSessionFrames >= 2);

  jjyStats.ponSessionsTotal++;
  if (isOk) {
    jjyStats.ponSessionsOk++;
  }

  PonSessionRecord rec;
  rec.startEpoch     = ponSessionStartEpoch;
  rec.durationSec    = durSec;
  rec.completeFrames = ponSessionFrames;
  rec.ok             = isOk;
  rec.valid          = true;

  ponHistory[ponHistoryHead] = rec;
  ponHistoryHead = (ponHistoryHead + 1) % MAX_PON_SESSIONS;
  markStatsDirty();
}

inline void jjySamplePon() {
  bool rawPon = readPonPinActive();
  ponPinRawActive = rawPon;
  uint32_t nowMs = millis();

  if (rawPon != ponLastRaw) {
    ponLastRaw = rawPon;
    ponDebounceStartMs = nowMs;
  } else if ((uint32_t)(nowMs - ponDebounceStartMs) >= 50) {
    if (ponDebouncedActive != rawPon) {
      ponDebouncedActive = rawPon;
      if (rawPon && cfg.ponMode != PON_ALWAYS_ON) {
        struct timeval tvNow;
        gettimeofday(&tvNow, nullptr);
        ponSessionActive = true;
        ponSessionStartEpoch = ntpStats.synced ? tvNow.tv_sec : 0;
        ponSessionStartMs = nowMs;
        ponSessionFrames = 0;
        ponJustActivatedFlag = true;
      } else if (!rawPon) {
        if (ponSessionActive) {
          finalizePonSession();
        }
        ponJustDeactivatedFlag = true;
      }
    }
  }
}

inline bool jjyConsumePonActivated() {
  bool v = ponJustActivatedFlag;
  ponJustActivatedFlag = false;
  return v;
}

inline bool jjyConsumePonDeactivated() {
  bool v = ponJustDeactivatedFlag;
  ponJustDeactivatedFlag = false;
  return v;
}

inline void jjyTick10ms() {
  // 1. Sample and debounce PON
  jjySamplePon();

  // 2. Determine whether JJY transmission should run
  bool wantTx = isForceTxActive() ||
                (cfg.ponMode == PON_ALWAYS_ON) ||
                ponDebouncedActive;

  if (!wantTx || !ntpStats.synced) {
    txActiveNow = false;
    frameTrackActive = false;
    writeTconOutput(false);
    return;
  }

  // 3. Get current local time with sub-second precision
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (ponSessionActive && ponSessionStartEpoch == 0) {
    ponSessionStartEpoch = tv.tv_sec;
  }
  time_t localEpoch = tv.tv_sec + (time_t)cfg.jjyTzHours * 3600;
  uint16_t msInSec = (uint16_t)(tv.tv_usec / 1000L);
  time_t minuteKey = localEpoch / 60;
  uint8_t sec = (uint8_t)(localEpoch % 60);
  currentSecInFrame = sec;

  // Rebuild 60-bit frame when entering a new minute
  if (minuteKey != currentFrameMinute) {
    buildRadioFrame(cfg.radioFormat, localEpoch, currentFrame);
    currentFrameMinute = minuteKey;
  }

  txActiveNow = true;

  // 4. Drive TCON pulse output
  writeTconOutput(radioPulseActive(cfg.radioFormat, currentFrame[sec], msInSec));

  // 5. Track frame encoding integrity per second transition
  if (!frameTrackActive) {
    if (sec == 0 && msInSec <= 60) {
      frameTrackActive = true;
      frameTrackMinute = minuteKey;
      frameLastSec = 0;
      frameEmittedCount = 1;
      frameHadError = false;
      jjyStats.totalSecondsEmitted++;
    }
  } else {
    if (minuteKey != frameTrackMinute) {
      // Minute rolled over before sec 59 completed
      jjyStats.framesFailed++;
      frameTrackActive = false;
      if (sec == 0 && msInSec <= 60) {
        frameTrackActive = true;
        frameTrackMinute = minuteKey;
        frameLastSec = 0;
        frameEmittedCount = 1;
        frameHadError = false;
        jjyStats.totalSecondsEmitted++;
      }
    } else if (sec != frameLastSec) {
      jjyStats.totalSecondsEmitted++;
      if (sec == frameLastSec + 1 && msInSec <= 60) {
        frameEmittedCount++;
      } else {
        frameHadError = true;
        jjyStats.timingErrors++;
      }
      frameLastSec = sec;

      if (sec == 59) {
        if (!frameHadError && frameEmittedCount == 60) {
          jjyStats.framesComplete++;
          if (ponSessionActive) {
            ponSessionFrames++;
          }
        } else {
          jjyStats.framesFailed++;
        }
        frameTrackActive = false;
      }
    }
  }
}

inline void jjyInvalidateFrame() {
  currentFrameMinute = -1;
}

inline void jjyStartTicker() {
  if (!jjyTickerRunning) {
    jjyTickerRunning = true;
    jjyTicker.attach_ms(10, jjyTick10ms);
  }
}

inline void jjyStopTicker() {
  if (jjyTickerRunning) {
    jjyTicker.detach();
    jjyTickerRunning = false;
  }
  txActiveNow = false;
  frameTrackActive = false;
  writeTconOutput(false);
}

inline void jjyPauseForOta() {
  jjyStopTicker();
}

inline void jjyResumeAfterOta() {
  if (ponDebouncedActive || isForceTxActive() || cfg.ponMode == PON_ALWAYS_ON) {
    jjyStartTicker();
  }
}

inline void jjyResetStats() {
  // Preserve ponHistory and ponHistoryHead across stats reset
  memset(&jjyStats, 0, sizeof(jjyStats));
}

inline void jjyInit() {
  memset(&jjyStats, 0, sizeof(jjyStats));
  memset(ponHistory, 0, sizeof(ponHistory));
  memset(currentFrame, JJY_BIT_0, sizeof(currentFrame));
  pinMode(PIN_PON, INPUT_PULLUP);
  pinMode(PIN_TCON, OUTPUT);
  writeTconOutput(false);

  ponLastRaw = readPonPinActive();
  ponPinRawActive = ponLastRaw;
  ponDebouncedActive = ponLastRaw;
  ponDebounceStartMs = millis();

  if (ponDebouncedActive && cfg.ponMode != PON_ALWAYS_ON) {
    ponSessionActive = true;
    ponSessionStartEpoch = 0;
    ponSessionStartMs = millis();
    ponSessionFrames = 0;
  }

  if (ponDebouncedActive || cfg.ponMode == PON_ALWAYS_ON) {
    jjyStartTicker();
  }
}

inline void jjyLoop() {
  if (!jjyTickerRunning) {
    jjySamplePon();
  }
  bool needTicker = ponDebouncedActive || isForceTxActive() || (cfg.ponMode == PON_ALWAYS_ON);
  if (needTicker && !jjyTickerRunning) {
    jjyStartTicker();
  } else if (!needTicker && jjyTickerRunning) {
    jjyStopTicker();
  }
}

#endif // ARDUINO
