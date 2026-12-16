#pragma once

// ============================================================
// Supabase 클라우드 양방향 동기화 모듈 (ESP8266 HTTPS)
// - 2.5초마다 현재 상태(시각·온습도·알람·타이머·스톱워치)를
//   Supabase RPC(sync_clock_device)로 전송하고,
//   웹에서 보낸 원격 명령을 받아 즉시 실행합니다.
// ============================================================

#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <memory>

#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #define SUPABASE_URL       ""
  #define SUPABASE_ANON_KEY  ""
  #define SUPABASE_DEVICE_ID "main"
#endif

constexpr unsigned long SUPABASE_SYNC_IDLE_MS   = 30000;
constexpr unsigned long SUPABASE_SYNC_ACTIVE_MS = 30000;
unsigned long lastSupabaseSyncMs = 0;
bool supabaseSyncNow = true; // 부팅 직후 1회는 즉시 IP·상태를 Supabase에 보고
bool supabaseEverConnected = false;

// 설정값이 유효한지 확인 (예시 문자열이 그대로 남아 있으면 통신 생략)
static bool isSupabaseConfigured() {
  const char* url = SUPABASE_URL;
  const char* key = SUPABASE_ANON_KEY;
  if (!url || !key || url[0] == '\0' || key[0] == '\0') return false;
  if (strstr(url, "supabase.co") == nullptr) return false;
  if (strstr(url, "여기에") != nullptr || strstr(key, "여기에") != nullptr) return false;
  return true;
}

// 간단한 JSON 조각에서 문자열 값 추출 ("key":"value")
static bool jsonExtractString(const String& obj, const char* key, String& out) {
  String pattern = String("\"") + key + "\"";
  int idx = obj.indexOf(pattern);
  if (idx < 0) return false;
  idx = obj.indexOf(':', idx + pattern.length());
  if (idx < 0) return false;
  int q1 = obj.indexOf('"', idx + 1);
  if (q1 < 0) return false;
  int q2 = obj.indexOf('"', q1 + 1);
  if (q2 < 0) return false;
  out = obj.substring(q1 + 1, q2);
  return true;
}

// 간단한 JSON 조각에서 정수/불리언 값 추출 ("key":123 또는 "key":true)
static bool jsonExtractInt(const String& obj, const char* key, long& out) {
  String pattern = String("\"") + key + "\"";
  int idx = obj.indexOf(pattern);
  if (idx < 0) return false;
  idx = obj.indexOf(':', idx + pattern.length());
  if (idx < 0) return false;
  idx++;
  while (idx < (int)obj.length() && (obj[idx] == ' ' || obj[idx] == '\t' || obj[idx] == '"')) {
    idx++;
  }
  if (idx >= (int)obj.length()) return false;
  if (obj.startsWith("true", idx))  { out = 1; return true; }
  if (obj.startsWith("false", idx)) { out = 0; return true; }
  char c = obj[idx];
  if (c != '-' && (c < '0' || c > '9')) return false;
  out = obj.substring(idx).toInt();
  return true;
}

// Supabase에서 내려온 개별 원격 명령 실행
static void executeRemoteCommand(const String& cmd, const String& payloadObj) {
  Serial.printf("[SUPABASE] 원격 명령 수신: %s | payload=%s\n", cmd.c_str(), payloadObj.c_str());

  if (cmd == "set_alarm") {
    long h = -1, m = -1, en = 1, ch = -1, bm = -1;
    if (jsonExtractInt(payloadObj, "chime", ch)) {
      alarmConfig.hourlyChime = (ch != 0) ? 1 : 0;
    }
    if (jsonExtractInt(payloadObj, "buzzerMode", bm) && bm >= 0 && bm <= 3) {
      alarmConfig.buzzerMode = (uint8_t)bm;
    }
    if (jsonExtractInt(payloadObj, "hour", h) && jsonExtractInt(payloadObj, "minute", m)) {
      jsonExtractInt(payloadObj, "enabled", en);
      if (h >= 0 && h <= 23 && m >= 0 && m <= 59) {
        addAlarmItem((uint8_t)h, (uint8_t)m, (uint8_t)(en != 0 ? 1 : 0));
      }
    } else {
      saveAlarmSettings();
    }
    if (!alarmRinging) triggerBuzzer(1);
    updateDisplay();
  } else if (cmd == "stop_alarm") {
    stopAlarm();
    updateDisplay();
  } else if (cmd == "buzzer_test") {
    triggerBuzzer(2);
  } else if (cmd == "timer_set") {
    long h = 0, m = 0, s = 0;
    jsonExtractInt(payloadObj, "hours", h);
    jsonExtractInt(payloadObj, "minutes", m);
    jsonExtractInt(payloadObj, "seconds", s);
    h = constrain(h, 0L, 99L);
    m = constrain(m, 0L, 59L);
    s = constrain(s, 0L, 59L);
    unsigned long totalSec = (unsigned long)h * 3600UL + (unsigned long)m * 60UL + (unsigned long)s;
    if (totalSec > 0) setTimerReady(totalSec);
  } else if (cmd == "timer_start") {
    long h = 0, m = 0, s = 0;
    bool hasDur = jsonExtractInt(payloadObj, "hours", h) |
                  jsonExtractInt(payloadObj, "minutes", m) |
                  jsonExtractInt(payloadObj, "seconds", s);
    if (hasDur) {
      h = constrain(h, 0L, 99L);
      m = constrain(m, 0L, 59L);
      s = constrain(s, 0L, 59L);
      unsigned long totalSec = (unsigned long)h * 3600UL + (unsigned long)m * 60UL + (unsigned long)s;
      if (totalSec > 0) startTimerWithDuration(totalSec);
    } else if ((timerState == TIMER_PAUSED || timerState == TIMER_READY) && timerRemainingMs > 0) {
      resumeTimer();
    }
  } else if (cmd == "timer_pause") {
    pauseTimer();
  } else if (cmd == "timer_reset" || cmd == "timer_stop") {
    resetTimer();
  } else if (cmd == "sw_enter") {
    setStopwatchReady();
  } else if (cmd == "sw_start" || cmd == "sw_pause") {
    toggleStopwatch();
  } else if (cmd == "sw_lap") {
    recordStopwatchLap();
  } else if (cmd == "sw_reset" || cmd == "sw_exit") {
    resetStopwatch();
  }
}

// 응답 JSON에서 "commands":[ {...}, {...} ] 배열을 순회하며 실행
static bool processSupabaseCommands(const String& body) {
  int arrStart = body.indexOf("\"commands\"");
  if (arrStart < 0) return false;
  arrStart = body.indexOf('[', arrStart);
  if (arrStart < 0) return false;

  bool executedAny = false;
  int pos = arrStart + 1;
  int len = (int)body.length();

  while (pos < len) {
    // 다음 명령 객체 '{' 찾기
    while (pos < len && body[pos] != '{' && body[pos] != ']') pos++;
    if (pos >= len || body[pos] == ']') break;

    // 중첩 중괄호 깊이 추적해서 명령 객체 끝 '}' 찾기
    int objStart = pos;
    int depth = 0;
    bool inStr = false;
    while (pos < len) {
      char c = body[pos];
      if (c == '"' && (pos == 0 || body[pos - 1] != '\\')) {
        inStr = !inStr;
      } else if (!inStr) {
        if (c == '{') depth++;
        else if (c == '}') {
          depth--;
          if (depth == 0) {
            pos++;
            break;
          }
        }
      }
      pos++;
    }

    String item = body.substring(objStart, pos);
    String cmdName;
    if (jsonExtractString(item, "cmd", cmdName)) {
      String payloadObj = "{}";
      int pIdx = item.indexOf("\"payload\"");
      if (pIdx >= 0) {
        int braceStart = item.indexOf('{', pIdx);
        int braceEnd = item.lastIndexOf('}');
        if (braceStart >= 0 && braceEnd > braceStart) {
          payloadObj = item.substring(braceStart, braceEnd + 1);
        }
      }
      executeRemoteCommand(cmdName, payloadObj);
      executedAny = true;
    }
  }
  return executedAny;
}

// 현재 보드 상태를 JSON으로 구성해 Supabase RPC(sync_clock_device) 호출
static void performSupabaseSync() {
  char timeBuf[16] = "--:--:--";
  char dateBuf[16] = "----/--/--";
  time_t now = time(nullptr);
  if (now >= 1700000000) {
    struct tm ti;
    localtime_r(&now, &ti);
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
    snprintf(dateBuf, sizeof(dateBuf), "%04d/%02d/%02d", ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday);
  }

  char tempBuf[16] = "null";
  char humiBuf[16] = "null";
  if (dhtHasValidReading) {
    snprintf(tempBuf, sizeof(tempBuf), "%.1f", currentTemp);
    snprintf(humiBuf, sizeof(humiBuf), "%.0f", currentHumi);
  }

  String ipStr = WiFi.localIP().toString();
  String ssidStr = WiFi.SSID();
  ssidStr.replace("\\", "\\\\");
  ssidStr.replace("\"", "\\\"");

  // 4KB ESP8266 스택 오버플로 방지를 위해 큰 버퍼는 static으로 배치
  static char lapsBuf[256];
  lapsBuf[0] = '[';
  lapsBuf[1] = '\0';
  size_t pos = 1;
  for (uint8_t i = 0; i < swLapCount && pos + 14 < sizeof(lapsBuf); i++) {
    int written = snprintf(lapsBuf + pos, sizeof(lapsBuf) - pos, "%s%lu", (i > 0) ? "," : "", swLaps[i]);
    if (written > 0) pos += (size_t)written;
  }
  if (pos + 2 <= sizeof(lapsBuf)) {
    lapsBuf[pos++] = ']';
    lapsBuf[pos] = '\0';
  }

  uint8_t primaryH = 7, primaryM = 0;
  getPrimaryAlarmTime(primaryH, primaryM);

  static char reqBody[960];
  snprintf(reqBody, sizeof(reqBody),
           "{\"p_device_id\":\"%s\",\"p_state\":{"
           "\"time\":\"%s\",\"date\":\"%s\",\"ntpSynced\":%s,"
           "\"temp\":%s,\"humi\":%s,"
           "\"alarmEnabled\":%s,\"alarmHour\":%u,\"alarmMinute\":%u,"
           "\"alarmRinging\":%s,\"hourlyChime\":%s,"
           "\"ip\":\"%s\",\"ssid\":\"%s\","
           "\"timerState\":\"%s\",\"timerRemainingSec\":%lu,"
           "\"swState\":\"%s\",\"swElapsedMs\":%lu,\"swLaps\":%s}}",
           SUPABASE_DEVICE_ID,
           timeBuf, dateBuf, ntpSynced ? "true" : "false",
           tempBuf, humiBuf,
           hasAnyAlarmEnabled() ? "true" : "false",
           primaryH, primaryM,
           alarmRinging ? "true" : "false",
           alarmConfig.hourlyChime ? "true" : "false",
           ipStr.c_str(), ssidStr.c_str(),
           getTimerStateStr(), getTimerRemainingSec(),
           getStopwatchStateStr(), getStopwatchElapsedMs(), lapsBuf);

  // 힙 메모리가 부족한 순간에는 TLS 핸드셰이크를 건너뛰어 크래시/리셋 방지
  if (ESP.getMaxFreeBlockSize() < 14000) {
    Serial.printf("[SUPABASE] 메모리 부족으로 이번 동기화 생략 (heap=%u, maxBlock=%u)\n",
                  ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
    return;
  }

  // BearSSL/HTTPClient는 4KB 스택이 아닌 힙(40KB)에 할당
  std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure());
  std::unique_ptr<HTTPClient> sbHttp(new HTTPClient());
  client->setInsecure();
  client->setBufferSizes(2048, 1024);
  client->setTimeout(3500);
  sbHttp->setReuse(false);
  sbHttp->setTimeout(3500);

  String endpoint = String(SUPABASE_URL) + "/rest/v1/rpc/sync_clock_device";
  if (!sbHttp->begin(*client, endpoint)) {
    Serial.println(F("[SUPABASE] HTTPS 연결 시작 실패"));
    client->stop();
    return;
  }

  sbHttp->addHeader("Content-Type", "application/json");
  sbHttp->addHeader("Connection", "close");
  sbHttp->addHeader("apikey", SUPABASE_ANON_KEY);
  // 구형 JWT(eyJ...) 키일 때만 Authorization 헤더를 추가 (신형 sb_publishable_ 키 호환)
  if (strncmp(SUPABASE_ANON_KEY, "eyJ", 3) == 0) {
    sbHttp->addHeader("Authorization", String("Bearer ") + SUPABASE_ANON_KEY);
  }

  // BearSSL TLS 핸드셰이크가 3.2초 Soft WDT에 걸려 재부팅되는 현상 방지
  // (8초 Hardware WDT는 그대로 살아있어 실제 멈춤은 여전히 보호됨)
  ESP.wdtFeed();
  ESP.wdtDisable();
  int httpCode = sbHttp->POST((uint8_t*)reqBody, strlen(reqBody));
  String resp;
  if (httpCode >= 200 && httpCode < 300) {
    resp = sbHttp->getString();
  }
  ESP.wdtEnable(WDTO_8S);
  ESP.wdtFeed();
  yield();

  sbHttp->end();
  client->stop();

  if (httpCode >= 200 && httpCode < 300) {
    if (!supabaseEverConnected) {
      supabaseEverConnected = true;
      Serial.println(F("[SUPABASE] 클라우드 동기화 연결 성공!"));
    }
    if (processSupabaseCommands(resp)) {
      // 원격 명령 실행 직후 바뀐 상태를 빠르게 재전송
      supabaseSyncNow = true;
    }
  } else {
    Serial.printf("[SUPABASE] 동기화 오류 (HTTP %d): %s\n",
                  httpCode, sbHttp->errorToString(httpCode).c_str());
  }
}

// loop()에서 호출되는 주기적 Supabase 동기화 진입점
void updateSupabaseSync() {
  if (!isSupabaseConfigured()) return;
  if (WiFi.status() != WL_CONNECTED) return;

  // 부저가 울리는 순간에는 전원 피크(전압 강하 리셋) 및 버튼 지연 방지를 위해 통신 일시 보류
  if (buzzerIsOn || buzzerRemainingBeeps > 0) return;

  bool isRingingNow = (alarmRinging || timerState == TIMER_RINGING);
  bool isActiveNow  = (timerState == TIMER_RUNNING || swState == SW_RUNNING);

  unsigned long interval = SUPABASE_SYNC_IDLE_MS;
  if (supabaseSyncNow) {
    interval = 600UL;
  } else if (isRingingNow) {
    interval = 5000UL;
  } else if (isActiveNow) {
    interval = SUPABASE_SYNC_ACTIVE_MS;
  }

  unsigned long nowMs = millis();
  if (nowMs - lastSupabaseSyncMs < interval) return;

  lastSupabaseSyncMs = nowMs;
  supabaseSyncNow = false;
  performSupabaseSync();
}
