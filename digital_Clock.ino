/*
 * ESP8266 LoLin NodeMCU V3 디지털 시계 & 온습도계
 *
 * 사용 부품:
 *  - ESP8266 LoLin NodeMCU V3
 *  - 1602 I2C LCD (PCF8574/PCF8574A 자동 주소 감지)
 *  - DHT11 온습도 센서 모듈
 *  - SM-1205C 능동 부저 (D6, 짧은 펄스 안전 구동)
 *
 * 권장 배선:
 *  - LCD VCC -> VU (5V), GND -> G, SDA -> D2, SCL -> D1
 *  - DHT11 VCC -> 3V3,   GND -> G, DATA -> D5
 *  - SM-1205C + -> D6,   - -> G
 *
 * 시리얼 모니터(115200 bps) 명령어:
 *  - reset : 저장된 Wi-Fi 설정을 초기화하고 재부팅
 *  - scan  : I2C 장치 주소 다시 스캔
 *  - beep  : 부저 짧은 알림음 테스트
 *  - ip    : 웹 알람 접속 주소(IP / clock.local) 출력
 *  - stop  : 울리고 있는 알람 정지
 */

#include <Arduino.h>
#include <Wire.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <EEPROM.h>
#include <WiFiManager.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>

#include "config.h"
#include "web_ui.h"

// 동적 주소 감지를 위해 포인터로 관리
LiquidCrystal_I2C* lcd = nullptr;
uint8_t detectedLcdAddr = 0;

DHT dht(DHT_PIN, DHT_TYPE);
ESP8266WebServer server(WEB_SERVER_PORT);

// 다중 알람 설정 (최대 6개, EEPROM 영구 저장)
constexpr uint8_t MAX_ALARMS = 6;

struct AlarmItem {
  uint8_t active;   // 1=등록됨, 0=빈 슬롯
  uint8_t enabled;  // 1=ON, 0=OFF
  uint8_t hour;     // 0~23
  uint8_t minute;   // 0~59
};

struct AlarmConfig {
  uint8_t magic;
  uint8_t hourlyChime;
  uint8_t buzzerMode; // 0=무음, 1=약하게(50ms x1), 2=보통(90ms x2), 3=강하게(90ms x3)
  AlarmItem items[MAX_ALARMS];
};

AlarmConfig alarmConfig = {EEPROM_MAGIC, BUZZER_HOURLY_CHIME ? 1 : 0, 2, {}};
bool alarmRinging = false;
uint8_t ringingAlarmHour = 0;
uint8_t ringingAlarmMinute = 0;
unsigned long alarmStartMs = 0;
int lastAlarmMinuteKey = -1;
bool webServerStarted = false;

bool hasAnyAlarmEnabled() {
  for (uint8_t i = 0; i < MAX_ALARMS; i++) {
    if (alarmConfig.items[i].active && alarmConfig.items[i].enabled) return true;
  }
  return false;
}

void getPrimaryAlarmTime(uint8_t& outH, uint8_t& outM) {
  for (uint8_t i = 0; i < MAX_ALARMS; i++) {
    if (alarmConfig.items[i].active && alarmConfig.items[i].enabled) {
      outH = alarmConfig.items[i].hour;
      outM = alarmConfig.items[i].minute;
      return;
    }
  }
  for (uint8_t i = 0; i < MAX_ALARMS; i++) {
    if (alarmConfig.items[i].active) {
      outH = alarmConfig.items[i].hour;
      outM = alarmConfig.items[i].minute;
      return;
    }
  }
  outH = 7;
  outM = 0;
}

// 타이머 상태 관리
enum TimerState {
  TIMER_IDLE = 0,
  TIMER_READY = 1,
  TIMER_RUNNING = 2,
  TIMER_PAUSED = 3,
  TIMER_RINGING = 4
};

TimerState timerState = TIMER_IDLE;
unsigned long timerRemainingMs = 0;
unsigned long timerEndMs = 0;
unsigned long timerRingStartMs = 0;

// 스톱워치 상태 관리
enum StopwatchState {
  SW_IDLE = 0,
  SW_READY = 1,
  SW_RUNNING = 2,
  SW_PAUSED = 3
};

StopwatchState swState = SW_IDLE;
unsigned long swElapsedMs = 0;
unsigned long swStartMs = 0;
const uint8_t MAX_SW_LAPS = 20;
unsigned long swLaps[MAX_SW_LAPS];
uint8_t swLapCount = 0;
unsigned long swLapBannerUntilMs = 0;

// 원격 LCD 메시지 표시 상태 (영문/숫자/기호 16x2)
bool lcdMsgActive = false;
char lcdMsgLine0[17] = "";
char lcdMsgLine1[17] = "";
unsigned long lcdMsgUntilMs = 0; // 0이면 직접 끌 때까지 유지

// 전방 선언
void updateDisplay();
void resetStopwatch();
void resetTimer();
void clearLcdMessage();

// 온습도 상태 변수
float currentTemp = NAN;
float currentHumi = NAN;
bool dhtHasValidReading = false;

// 시간 및 주기 관리
bool ntpSynced = false;
unsigned long lastClockUpdateMs = 0;
unsigned long lastDhtReadMs = 0;
unsigned long lastSerialLogMs = 0;

// 부저 비블로킹 제어 상태 (GPIO 보호용 짧은 펄스 구동)
uint8_t buzzerRemainingBeeps = 0;
bool buzzerIsOn = false;
unsigned long buzzerLastToggleMs = 0;
int lastChimeHour = -1;

// LCD 16칸 깜빡임 방지를 위한 이전 줄 버퍼
char prevLine0[17] = "";
char prevLine1[17] = "";

// ------------------------------------------------------------
// SM-1205C 부저 안전 구동 (비블로킹 짧은 펄스 방식)
// ------------------------------------------------------------
void initBuzzer() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
}

unsigned long getBuzzerOnMs() {
  return (alarmConfig.buzzerMode == 1) ? 50UL : (unsigned long)BUZZER_BEEP_ON_MS;
}

uint8_t getAlarmCycleBeeps() {
  if (alarmConfig.buzzerMode == 0) return 0;
  if (alarmConfig.buzzerMode == 1) return 1;
  if (alarmConfig.buzzerMode == 3) return 3;
  return 2;
}

void triggerBuzzer(uint8_t count) {
  if (!BUZZER_ENABLED || count == 0 || alarmConfig.buzzerMode == 0) return;
  buzzerRemainingBeeps = count;
  buzzerIsOn = true;
  buzzerLastToggleMs = millis();
  digitalWrite(BUZZER_PIN, HIGH);
}

void updateBuzzer() {
  if (buzzerRemainingBeeps == 0 && !buzzerIsOn) return;

  unsigned long nowMs = millis();
  if (buzzerIsOn) {
    if (nowMs - buzzerLastToggleMs >= getBuzzerOnMs()) {
      digitalWrite(BUZZER_PIN, LOW);
      buzzerIsOn = false;
      buzzerLastToggleMs = nowMs;
      if (buzzerRemainingBeeps > 0) {
        buzzerRemainingBeeps--;
      }
    }
  } else if (buzzerRemainingBeeps > 0) {
    if (nowMs - buzzerLastToggleMs >= BUZZER_BEEP_OFF_MS) {
      digitalWrite(BUZZER_PIN, HIGH);
      buzzerIsOn = true;
      buzzerLastToggleMs = nowMs;
    }
  }
}

void checkHourlyChime(const struct tm& ti) {
  if (!BUZZER_ENABLED || !alarmConfig.hourlyChime || alarmRinging || timerState == TIMER_RINGING) return;

  // 매시 정각(00분 00~02초)에 한 번만 짧게 2회 알림음
  if (ti.tm_min == 0 && ti.tm_sec <= 2 && ti.tm_hour != lastChimeHour) {
    lastChimeHour = ti.tm_hour;
    Serial.printf("[BUZZER] 정각 시보 (%02d:00)\n", ti.tm_hour);
    triggerBuzzer(2);
  }
}

// ------------------------------------------------------------
// EEPROM 알람 설정 저장 / 불러오기 및 알람 제어
// ------------------------------------------------------------
void loadAlarmSettings() {
  EEPROM.begin(EEPROM_SIZE);
  AlarmConfig stored;
  EEPROM.get(0, stored);

  if (stored.magic == EEPROM_MAGIC) {
    alarmConfig = stored;
    if (alarmConfig.buzzerMode > 3) alarmConfig.buzzerMode = 2;
    uint8_t cnt = 0;
    for (uint8_t i = 0; i < MAX_ALARMS; i++) {
      if (alarmConfig.items[i].active &&
          alarmConfig.items[i].hour < 24 &&
          alarmConfig.items[i].minute < 60) {
        alarmConfig.items[i].active = 1;
        alarmConfig.items[i].enabled = alarmConfig.items[i].enabled ? 1 : 0;
        cnt++;
      } else {
        alarmConfig.items[i] = {0, 0, 0, 0};
      }
    }
    Serial.printf("[ALARM] 다중 알람 로드 완료: %u개, 정각시보=%s, 부저모드=%u\n",
                  cnt, alarmConfig.hourlyChime ? "ON" : "OFF", alarmConfig.buzzerMode);
  } else {
    memset(&alarmConfig, 0, sizeof(alarmConfig));
    alarmConfig.magic = EEPROM_MAGIC;
    alarmConfig.hourlyChime = BUZZER_HOURLY_CHIME ? 1 : 0;
    alarmConfig.buzzerMode = 2;
    // 기본 예시 알람 1개 (07:00 OFF)
    alarmConfig.items[0] = {1, 0, 7, 0};
    EEPROM.put(0, alarmConfig);
    EEPROM.commit();
    Serial.println(F("[ALARM] 다중 알람 EEPROM 초기화 완료 (기본 07:00 OFF)"));
  }
}

void saveAlarmSettings() {
  alarmConfig.magic = EEPROM_MAGIC;
  EEPROM.put(0, alarmConfig);
  EEPROM.commit();
}

int addAlarmItem(uint8_t h, uint8_t m, uint8_t en) {
  if (h > 23 || m > 59) return -1;
  // 같은 시각이 이미 있으면 덮어쓰고 ON/OFF만 갱신
  for (uint8_t i = 0; i < MAX_ALARMS; i++) {
    if (alarmConfig.items[i].active &&
        alarmConfig.items[i].hour == h &&
        alarmConfig.items[i].minute == m) {
      alarmConfig.items[i].enabled = en ? 1 : 0;
      lastAlarmMinuteKey = -1;
      saveAlarmSettings();
      return (int)i;
    }
  }
  for (uint8_t i = 0; i < MAX_ALARMS; i++) {
    if (!alarmConfig.items[i].active) {
      alarmConfig.items[i] = {1, (uint8_t)(en ? 1 : 0), h, m};
      lastAlarmMinuteKey = -1;
      saveAlarmSettings();
      return (int)i;
    }
  }
  return -2; // 최대 개수 초과
}

bool toggleAlarmItem(int idx, uint8_t en) {
  if (idx < 0 || idx >= MAX_ALARMS || !alarmConfig.items[idx].active) return false;
  alarmConfig.items[idx].enabled = en ? 1 : 0;
  lastAlarmMinuteKey = -1;
  if (!hasAnyAlarmEnabled() && alarmRinging) stopAlarm();
  saveAlarmSettings();
  return true;
}

bool deleteAlarmItem(int idx) {
  if (idx < 0 || idx >= MAX_ALARMS || !alarmConfig.items[idx].active) return false;
  for (int i = idx; i < MAX_ALARMS - 1; i++) {
    alarmConfig.items[i] = alarmConfig.items[i + 1];
  }
  alarmConfig.items[MAX_ALARMS - 1] = {0, 0, 0, 0};
  lastAlarmMinuteKey = -1;
  if (!hasAnyAlarmEnabled() && alarmRinging) stopAlarm();
  saveAlarmSettings();
  return true;
}

void startAlarm(uint8_t h, uint8_t m) {
  alarmRinging = true;
  ringingAlarmHour = h;
  ringingAlarmMinute = m;
  alarmStartMs = millis();
  Serial.printf("[ALARM] 알람 울림 시작! (%02d:%02d, 모드=%u)\n",
                h, m, alarmConfig.buzzerMode);
  triggerBuzzer(getAlarmCycleBeeps());
}

void stopAlarm() {
  if (!alarmRinging) return;
  alarmRinging = false;
  buzzerRemainingBeeps = 0;
  buzzerIsOn = false;
  digitalWrite(BUZZER_PIN, LOW);
  Serial.println(F("[ALARM] 알람이 정지되었습니다."));
}

void checkAlarm(const struct tm& ti) {
  if (alarmRinging) return;

  int minuteKey = ti.tm_yday * 1440 + ti.tm_hour * 60 + ti.tm_min;
  if (ti.tm_sec > 2 || minuteKey == lastAlarmMinuteKey) return;

  for (uint8_t i = 0; i < MAX_ALARMS; i++) {
    if (alarmConfig.items[i].active &&
        alarmConfig.items[i].enabled &&
        ti.tm_hour == alarmConfig.items[i].hour &&
        ti.tm_min == alarmConfig.items[i].minute) {
      lastAlarmMinuteKey = minuteKey;
      startAlarm(alarmConfig.items[i].hour, alarmConfig.items[i].minute);
      return;
    }
  }
}

void updateAlarm() {
  if (!alarmRinging) return;

  unsigned long nowMs = millis();
  // 최대 울림 시간 초과 시 GPIO 보호를 위해 자동 정지
  if (nowMs - alarmStartMs >= ALARM_MAX_RING_MS) {
    Serial.println(F("[ALARM] 최대 울림 시간(15초) 경과로 자동 정지합니다."));
    stopAlarm();
    return;
  }

  // 설정된 부저 모드에 따라 짧은 펄스 후 700ms 쉬고 반복
  if (!buzzerIsOn && buzzerRemainingBeeps == 0) {
    if (nowMs - buzzerLastToggleMs >= ALARM_CYCLE_GAP_MS) {
      triggerBuzzer(getAlarmCycleBeeps());
    }
  }
}

// ------------------------------------------------------------
// 타이머 제어 (웹 / FLASH 버튼 / 15초 부저 알림)
// ------------------------------------------------------------
unsigned long getTimerRemainingSec() {
  unsigned long ms = timerRemainingMs;
  if (timerState == TIMER_RUNNING) {
    long diff = (long)(timerEndMs - millis());
    ms = (diff > 0) ? (unsigned long)diff : 0;
  }
  return (ms > 0) ? (ms + 999UL) / 1000UL : 0;
}

const char* getTimerStateStr() {
  switch (timerState) {
    case TIMER_READY:   return "ready";
    case TIMER_RUNNING: return "running";
    case TIMER_PAUSED:  return "paused";
    case TIMER_RINGING: return "ringing";
    default:            return "idle";
  }
}

void setTimerReady(unsigned long totalSec) {
  if (totalSec == 0) return;
  if (swState != SW_IDLE) resetStopwatch();
  if (timerState == TIMER_RINGING) {
    buzzerRemainingBeeps = 0;
    buzzerIsOn = false;
    digitalWrite(BUZZER_PIN, LOW);
  }
  timerRemainingMs = totalSec * 1000UL;
  timerState = TIMER_READY;
  Serial.printf("[TIMER] 시간 설정 완료 (FLASH 대기): %lu초\n", totalSec);
  updateDisplay();
}

void startTimerWithDuration(unsigned long totalSec) {
  if (totalSec == 0) return;
  if (swState != SW_IDLE) resetStopwatch();
  if (timerState == TIMER_RINGING) {
    buzzerRemainingBeeps = 0;
    buzzerIsOn = false;
    digitalWrite(BUZZER_PIN, LOW);
  }
  timerRemainingMs = totalSec * 1000UL;
  timerEndMs = millis() + timerRemainingMs;
  timerState = TIMER_RUNNING;
  Serial.printf("[TIMER] 시작: %lu초\n", totalSec);
  updateDisplay();
}

void resumeTimer() {
  if ((timerState != TIMER_PAUSED && timerState != TIMER_READY) || timerRemainingMs == 0) return;
  bool wasReady = (timerState == TIMER_READY);
  timerEndMs = millis() + timerRemainingMs;
  timerState = TIMER_RUNNING;
  Serial.printf("[TIMER] %s (남은 시간: %lu초)\n", wasReady ? "시작" : "재개", getTimerRemainingSec());
  updateDisplay();
}

void pauseTimer() {
  if (timerState == TIMER_RUNNING) {
    long diff = (long)(timerEndMs - millis());
    timerRemainingMs = (diff > 0) ? (unsigned long)diff : 0;
    timerState = TIMER_PAUSED;
    Serial.printf("[TIMER] 일시정지 (남은 시간: %lu초)\n", getTimerRemainingSec());
    updateDisplay();
  } else if (timerState == TIMER_RINGING) {
    timerState = TIMER_IDLE;
    timerRemainingMs = 0;
    buzzerRemainingBeeps = 0;
    buzzerIsOn = false;
    digitalWrite(BUZZER_PIN, LOW);
    Serial.println(F("[TIMER] 타이머 알람 정지 및 초기화"));
    updateDisplay();
  }
}

void resetTimer() {
  if (timerState == TIMER_RINGING) {
    buzzerRemainingBeeps = 0;
    buzzerIsOn = false;
    digitalWrite(BUZZER_PIN, LOW);
  }
  timerState = TIMER_IDLE;
  timerRemainingMs = 0;
  Serial.println(F("[TIMER] 초기화 -> 시계 화면 복귀"));
  updateDisplay();
}

void startTimerRinging() {
  timerState = TIMER_RINGING;
  timerRemainingMs = 0;
  timerRingStartMs = millis();
  Serial.println(F("[TIMER] 시간 종료! 15초 부저 알람 시작"));
  triggerBuzzer(getAlarmCycleBeeps());
  updateDisplay();
}

void updateTimer() {
  unsigned long nowMs = millis();

  if (timerState == TIMER_RUNNING) {
    long diff = (long)(timerEndMs - nowMs);
    if (diff <= 0) {
      startTimerRinging();
    } else {
      timerRemainingMs = (unsigned long)diff;
    }
  } else if (timerState == TIMER_RINGING) {
    if (nowMs - timerRingStartMs >= TIMER_MAX_RING_MS) {
      Serial.println(F("[TIMER] 최대 울림 시간(15초) 경과로 자동 정지합니다."));
      resetTimer();
      return;
    }
    if (!buzzerIsOn && buzzerRemainingBeeps == 0) {
      if (nowMs - buzzerLastToggleMs >= ALARM_CYCLE_GAP_MS) {
        triggerBuzzer(getAlarmCycleBeeps());
      }
    }
  }
}

// ------------------------------------------------------------
// 스톱워치 제어 (웹 / FLASH 버튼 / ms 단위 표시)
// ------------------------------------------------------------
unsigned long getStopwatchElapsedMs() {
  if (swState == SW_RUNNING) {
    return swElapsedMs + (millis() - swStartMs);
  }
  return swElapsedMs;
}

const char* getStopwatchStateStr() {
  switch (swState) {
    case SW_READY:   return "ready";
    case SW_RUNNING: return "running";
    case SW_PAUSED:  return "paused";
    default:         return "idle";
  }
}

void setStopwatchReady() {
  if (timerState != TIMER_IDLE) resetTimer();
  swElapsedMs = 0;
  swLapCount = 0;
  swLapBannerUntilMs = 0;
  swState = SW_READY;
  Serial.println(F("[SW] 시작 대기 상태 (FLASH 버튼 또는 웹에서 시작)"));
  updateDisplay();
}

void addStopwatchLapMs(unsigned long lapMs) {
  if (swLapCount < MAX_SW_LAPS) {
    swLaps[swLapCount++] = lapMs;
  } else {
    for (uint8_t i = 1; i < MAX_SW_LAPS; i++) {
      swLaps[i - 1] = swLaps[i];
    }
    swLaps[MAX_SW_LAPS - 1] = lapMs;
  }
  swLapBannerUntilMs = millis() + 1000UL;
  Serial.printf("[SW] 랩 #%u 기록: %lu ms\n", swLapCount, lapMs);
}

void toggleStopwatch() {
  if (timerState != TIMER_IDLE) resetTimer();
  if (swState == SW_IDLE || swState == SW_READY) {
    swElapsedMs = 0;
    swLapCount = 0;
    swLapBannerUntilMs = 0;
    swStartMs = millis();
    swState = SW_RUNNING;
    Serial.println(F("[SW] 스톱워치 시작"));
    updateDisplay();
  } else if (swState == SW_RUNNING) {
    swElapsedMs += (millis() - swStartMs);
    swState = SW_PAUSED;
    addStopwatchLapMs(swElapsedMs);
    Serial.printf("[SW] 스톱워치 정지 (%lu ms)\n", swElapsedMs);
    updateDisplay();
  } else if (swState == SW_PAUSED) {
    swStartMs = millis();
    swState = SW_RUNNING;
    Serial.printf("[SW] 스톱워치 재개 (%lu ms)\n", swElapsedMs);
    updateDisplay();
  }
}

bool recordStopwatchLap() {
  if (swState != SW_RUNNING) return false;
  addStopwatchLapMs(getStopwatchElapsedMs());
  updateDisplay();
  return true;
}

void resetStopwatch() {
  swState = SW_IDLE;
  swElapsedMs = 0;
  swLapCount = 0;
  swLapBannerUntilMs = 0;
  Serial.println(F("[SW] 스톱워치 초기화 -> 시계 화면 복귀"));
  updateDisplay();
}

// ------------------------------------------------------------
// 원격 1602 LCD 메시지 표시 제어
// ------------------------------------------------------------
void sanitizeLcdText(const String& src, char* dst, size_t maxLen) {
  size_t outIdx = 0;
  for (size_t i = 0; i < src.length() && outIdx + 1 < maxLen; i++) {
    char c = src[i];
    // 1602 LCD 내장 폰트 범위(출력 가능한 ASCII)만 허용
    if (c >= 32 && c <= 126) {
      dst[outIdx++] = c;
    }
  }
  dst[outIdx] = '\0';
}

void showLcdMessage(const String& line0, const String& line1, unsigned long durationSec) {
  sanitizeLcdText(line0, lcdMsgLine0, sizeof(lcdMsgLine0));
  sanitizeLcdText(line1, lcdMsgLine1, sizeof(lcdMsgLine1));
  if (lcdMsgLine0[0] == '\0' && lcdMsgLine1[0] == '\0') return;

  lcdMsgActive = true;
  lcdMsgUntilMs = (durationSec > 0) ? (millis() + durationSec * 1000UL) : 0;
  Serial.printf("[LCD-MSG] 표시 시작 (%lus): \"%s\" / \"%s\"\n",
                durationSec, lcdMsgLine0, lcdMsgLine1);
  if (!alarmRinging && timerState != TIMER_RINGING) {
    triggerBuzzer(1);
  }
  updateDisplay();
}

void clearLcdMessage() {
  if (!lcdMsgActive) return;
  lcdMsgActive = false;
  lcdMsgUntilMs = 0;
  lcdMsgLine0[0] = '\0';
  lcdMsgLine1[0] = '\0';
  Serial.println(F("[LCD-MSG] 메시지 종료 -> 시계 화면 복귀"));
  updateDisplay();
}

void updateLcdMessage() {
  if (!lcdMsgActive || lcdMsgUntilMs == 0) return;
  if ((long)(millis() - lcdMsgUntilMs) >= 0) {
    clearLcdMessage();
  }
}

// FLASH 버튼 하드웨어 인터럽트: HTTPS 통신 중 짧게 눌러도 절대 놓치지 않음
volatile bool flashIrqPressed = false;
volatile unsigned long flashIrqLastMs = 0;

void IRAM_ATTR onFlashButtonFall() {
  unsigned long now = millis();
  if (now - flashIrqLastMs > 180) {
    flashIrqPressed = true;
    flashIrqLastMs = now;
  }
}

void checkFlashButton() {
  static bool btnPressed = false;
  static unsigned long btnPressStartMs = 0;
  static bool longPressHandled = false;

  bool isLow = (digitalRead(FLASH_BUTTON_PIN) == LOW);
  unsigned long nowMs = millis();

  // HTTPS 통신 도중 짧게 눌렀다 뗀 경우 인터럽트 플래그로 즉시 복구 처리
  if (flashIrqPressed && !isLow && !btnPressed) {
    flashIrqPressed = false;
    if (alarmRinging) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 알람을 껐습니다."));
      stopAlarm();
    } else if (timerState == TIMER_RINGING) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 타이머 알람을 껐습니다."));
      resetTimer();
    } else if (lcdMsgActive) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 LCD 메시지를 껐습니다."));
      clearLcdMessage();
    } else if (swState != SW_IDLE) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 스톱워치 시작/정지"));
      toggleStopwatch();
    } else if (timerState == TIMER_READY) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 타이머를 시작했습니다."));
      resumeTimer();
    } else if (timerState == TIMER_RUNNING) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 타이머를 정지했습니다."));
      pauseTimer();
    } else if (timerState == TIMER_PAUSED) {
      Serial.println(F("[BUTTON-IRQ] FLASH 버튼으로 타이머를 재개했습니다."));
      resumeTimer();
    }
    return;
  }
  if (isLow) {
    flashIrqPressed = false;
  }

  if (isLow) {
    if (!btnPressed) {
      btnPressed = true;
      btnPressStartMs = nowMs;
      longPressHandled = false;
    } else if (!longPressHandled && (nowMs - btnPressStartMs >= 2000)) {
      // 2초 이상 길게 누름: Wi-Fi 연결을 유지한 채 스톱워치 또는 타이머 초기화
      longPressHandled = true;
      if (swState != SW_IDLE) {
        Serial.println(F("[BUTTON] FLASH 길게 누름 -> 스톱워치 초기화 (Wi-Fi 유지)"));
        resetStopwatch();
        triggerBuzzer(1);
      } else if (timerState != TIMER_IDLE) {
        Serial.println(F("[BUTTON] FLASH 길게 누름 -> 타이머 초기화 (Wi-Fi 유지)"));
        resetTimer();
        triggerBuzzer(1);
      }
    }
  } else if (btnPressed) {
    unsigned long heldMs = nowMs - btnPressStartMs;
    btnPressed = false;

    // 50ms 이상 짧게 눌렀다 뗀 경우
    if (!longPressHandled && heldMs >= 50) {
      if (alarmRinging) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 알람을 껐습니다."));
        stopAlarm();
      } else if (timerState == TIMER_RINGING) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 타이머 알람을 껐습니다."));
        resetTimer();
      } else if (lcdMsgActive) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 LCD 메시지를 껐습니다."));
        clearLcdMessage();
      } else if (swState != SW_IDLE) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 스톱워치 시작/정지"));
        toggleStopwatch();
      } else if (timerState == TIMER_READY) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 타이머를 시작했습니다."));
        resumeTimer();
      } else if (timerState == TIMER_RUNNING) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 타이머를 정지했습니다."));
        pauseTimer();
      } else if (timerState == TIMER_PAUSED) {
        Serial.println(F("[BUTTON] FLASH 버튼으로 타이머를 재개했습니다."));
        resumeTimer();
      }
    }
  }
}

// ------------------------------------------------------------
// 내장 웹 서버 (알람 제어 페이지 & REST API)
// ------------------------------------------------------------
void sendCorsHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

void handleOptions() {
  sendCorsHeaders();
  server.send(204);
}

void handleRoot() {
  sendCorsHeaders();
  server.send_P(200, "text/html; charset=utf-8", WEB_UI_HTML);
}

void handleApiStatus() {
  sendCorsHeaders();

  char timeBuf[16] = "--:--:--";
  char dateBuf[16] = "";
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

  String ipStr = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "";
  unsigned long timerRemSec = getTimerRemainingSec();
  unsigned long swMs = getStopwatchElapsedMs();
  char lapsBuf[256] = "[";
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

  char alarmsBuf[256] = "[";
  size_t aPos = 1;
  bool firstAlarm = true;
  for (uint8_t i = 0; i < MAX_ALARMS && aPos + 36 < sizeof(alarmsBuf); i++) {
    if (!alarmConfig.items[i].active) continue;
    int w = snprintf(alarmsBuf + aPos, sizeof(alarmsBuf) - aPos,
                     "%s{\"h\":%u,\"m\":%u,\"en\":%s}",
                     firstAlarm ? "" : ",",
                     alarmConfig.items[i].hour,
                     alarmConfig.items[i].minute,
                     alarmConfig.items[i].enabled ? "true" : "false");
    if (w > 0) { aPos += (size_t)w; firstAlarm = false; }
  }
  if (aPos + 2 <= sizeof(alarmsBuf)) {
    alarmsBuf[aPos++] = ']';
    alarmsBuf[aPos] = '\0';
  }

  static char json[1152];
  snprintf(json, sizeof(json),
           "{\"time\":\"%s\",\"date\":\"%s\",\"ntpSynced\":%s,"
           "\"temp\":%s,\"humi\":%s,"
           "\"alarmEnabled\":%s,\"alarmHour\":%u,\"alarmMinute\":%u,"
           "\"alarms\":%s,"
           "\"alarmRinging\":%s,\"hourlyChime\":%s,\"buzzerMode\":%u,\"ip\":\"%s\","
           "\"timerState\":\"%s\",\"timerRemainingSec\":%lu,"
           "\"swState\":\"%s\",\"swElapsedMs\":%lu,\"swLaps\":%s,"
           "\"lcdMsgActive\":%s}",
           timeBuf, dateBuf, ntpSynced ? "true" : "false",
           tempBuf, humiBuf,
           hasAnyAlarmEnabled() ? "true" : "false",
           primaryH, primaryM,
           alarmsBuf,
           alarmRinging ? "true" : "false",
           alarmConfig.hourlyChime ? "true" : "false",
           alarmConfig.buzzerMode,
           ipStr.c_str(),
           getTimerStateStr(),
           timerRemSec,
           getStopwatchStateStr(),
           swMs,
           lapsBuf,
           lcdMsgActive ? "true" : "false");

  server.send(200, "application/json", json);
}

void handleApiAlarm() {
  sendCorsHeaders();
  if (server.hasArg("chime")) {
    alarmConfig.hourlyChime = (server.arg("chime").toInt() != 0) ? 1 : 0;
  }
  if (server.hasArg("buzzerMode")) {
    int bm = server.arg("buzzerMode").toInt();
    if (bm >= 0 && bm <= 3) alarmConfig.buzzerMode = (uint8_t)bm;
  }
  if (server.hasArg("hour") && server.hasArg("minute")) {
    int h = server.arg("hour").toInt();
    int m = server.arg("minute").toInt();
    int en = server.hasArg("enabled") ? (server.arg("enabled").toInt() != 0 ? 1 : 0) : 1;
    int res = addAlarmItem((uint8_t)h, (uint8_t)m, (uint8_t)en);
    if (res == -2) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"max alarms reached\"}");
      return;
    }
  } else {
    saveAlarmSettings();
  }
  if (!alarmRinging) triggerBuzzer(1);
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiAlarmAdd() {
  sendCorsHeaders();
  if (!server.hasArg("hour") || !server.hasArg("minute")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing hour/minute\"}");
    return;
  }
  int h = server.arg("hour").toInt();
  int m = server.arg("minute").toInt();
  int en = server.hasArg("enabled") ? (server.arg("enabled").toInt() != 0 ? 1 : 0) : 1;
  int res = addAlarmItem((uint8_t)h, (uint8_t)m, (uint8_t)en);
  if (res == -2) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"최대 6개까지 등록할 수 있습니다.\"}");
    return;
  }
  if (res < 0) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid time\"}");
    return;
  }
  Serial.printf("[WEB] 알람 추가: %02d:%02d (%s)\n", h, m, en ? "ON" : "OFF");
  if (!alarmRinging) triggerBuzzer(1);
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiAlarmToggle() {
  sendCorsHeaders();
  if (!server.hasArg("index") || !server.hasArg("enabled")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing index/enabled\"}");
    return;
  }
  int idx = server.arg("index").toInt();
  uint8_t en = (server.arg("enabled").toInt() != 0) ? 1 : 0;
  if (!toggleAlarmItem(idx, en)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid index\"}");
    return;
  }
  Serial.printf("[WEB] 알람 #%d %s\n", idx + 1, en ? "ON" : "OFF");
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiAlarmDelete() {
  sendCorsHeaders();
  if (!server.hasArg("index")) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"missing index\"}");
    return;
  }
  int idx = server.arg("index").toInt();
  if (!deleteAlarmItem(idx)) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid index\"}");
    return;
  }
  Serial.printf("[WEB] 알람 #%d 삭제 완료\n", idx + 1);
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiAlarmSettings() {
  sendCorsHeaders();
  if (server.hasArg("chime")) {
    alarmConfig.hourlyChime = (server.arg("chime").toInt() != 0) ? 1 : 0;
  }
  if (server.hasArg("buzzerMode")) {
    int bm = server.arg("buzzerMode").toInt();
    if (bm >= 0 && bm <= 3) alarmConfig.buzzerMode = (uint8_t)bm;
  }
  saveAlarmSettings();
  Serial.printf("[WEB] 공통 알람 설정 저장: 정각시보=%s, 부저모드=%u\n",
                alarmConfig.hourlyChime ? "ON" : "OFF", alarmConfig.buzzerMode);
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiAlarmStop() {
  sendCorsHeaders();
  stopAlarm();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiBuzzerTest() {
  sendCorsHeaders();
  if (server.hasArg("buzzerMode")) {
    int bm = server.arg("buzzerMode").toInt();
    if (bm >= 0 && bm <= 3) {
      alarmConfig.buzzerMode = (uint8_t)bm;
      saveAlarmSettings();
    }
  }
  Serial.printf("[WEB] 부저 테스트 요청 (모드=%u)\n", alarmConfig.buzzerMode);
  triggerBuzzer(getAlarmCycleBeeps());
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiTimerSet() {
  sendCorsHeaders();
  if (server.hasArg("hours") || server.hasArg("minutes") || server.hasArg("seconds")) {
    long h = server.hasArg("hours") ? server.arg("hours").toInt() : 0;
    long m = server.hasArg("minutes") ? server.arg("minutes").toInt() : 0;
    long s = server.hasArg("seconds") ? server.arg("seconds").toInt() : 0;
    if (h < 0) h = 0;
    if (h > 99) h = 99;
    if (m < 0) m = 0;
    if (m > 59) m = 59;
    if (s < 0) s = 0;
    if (s > 59) s = 59;
    unsigned long totalSec = (unsigned long)h * 3600UL + (unsigned long)m * 60UL + (unsigned long)s;
    if (totalSec == 0) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"duration must be > 0\"}");
      return;
    }
    setTimerReady(totalSec);
    server.send(200, "application/json", "{\"ok\":true}");
    return;
  }
  server.send(400, "application/json", "{\"ok\":false,\"error\":\"no timer duration\"}");
}

void handleApiTimerStart() {
  sendCorsHeaders();
  if (server.hasArg("hours") || server.hasArg("minutes") || server.hasArg("seconds")) {
    long h = server.hasArg("hours") ? server.arg("hours").toInt() : 0;
    long m = server.hasArg("minutes") ? server.arg("minutes").toInt() : 0;
    long s = server.hasArg("seconds") ? server.arg("seconds").toInt() : 0;
    if (h < 0) h = 0;
    if (h > 99) h = 99;
    if (m < 0) m = 0;
    if (m > 59) m = 59;
    if (s < 0) s = 0;
    if (s > 59) s = 59;
    unsigned long totalSec = (unsigned long)h * 3600UL + (unsigned long)m * 60UL + (unsigned long)s;
    if (totalSec == 0) {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"duration must be > 0\"}");
      return;
    }
    startTimerWithDuration(totalSec);
  } else if ((timerState == TIMER_PAUSED || timerState == TIMER_READY) && timerRemainingMs > 0) {
    resumeTimer();
  } else {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"no timer duration\"}");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiTimerPause() {
  sendCorsHeaders();
  pauseTimer();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiTimerReset() {
  sendCorsHeaders();
  resetTimer();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiStopwatchReady() {
  sendCorsHeaders();
  setStopwatchReady();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiStopwatchToggle() {
  sendCorsHeaders();
  toggleStopwatch();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiStopwatchLap() {
  sendCorsHeaders();
  if (!recordStopwatchLap()) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"stopwatch not running\"}");
    return;
  }
  char resp[48];
  snprintf(resp, sizeof(resp), "{\"ok\":true,\"lapCount\":%u}", swLapCount);
  server.send(200, "application/json", resp);
}

void handleApiStopwatchReset() {
  sendCorsHeaders();
  resetStopwatch();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiLcdMessage() {
  sendCorsHeaders();
  String l0 = server.hasArg("line1") ? server.arg("line1") : "";
  String l1 = server.hasArg("line2") ? server.arg("line2") : "";
  long dur = server.hasArg("duration") ? server.arg("duration").toInt() : 15;
  if (dur < 0) dur = 0;
  if (dur > 3600) dur = 3600;

  char test0[17], test1[17];
  sanitizeLcdText(l0, test0, sizeof(test0));
  sanitizeLcdText(l1, test1, sizeof(test1));
  if (test0[0] == '\0' && test1[0] == '\0') {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"empty or non-ascii message\"}");
    return;
  }
  showLcdMessage(l0, l1, (unsigned long)dur);
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiLcdClear() {
  sendCorsHeaders();
  clearLcdMessage();
  server.send(200, "application/json", "{\"ok\":true}");
}

void initWebServer() {
  if (WiFi.status() != WL_CONNECTED) return;

  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", WEB_SERVER_PORT);
    Serial.printf("[WEB] mDNS 시작됨: http://%s.local\n", MDNS_HOSTNAME);
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleApiStatus);
  server.on("/api/alarm", HTTP_POST, handleApiAlarm);
  server.on("/api/alarm", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm/add", HTTP_POST, handleApiAlarmAdd);
  server.on("/api/alarm/add", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm/toggle", HTTP_POST, handleApiAlarmToggle);
  server.on("/api/alarm/toggle", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm/delete", HTTP_POST, handleApiAlarmDelete);
  server.on("/api/alarm/delete", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm/settings", HTTP_POST, handleApiAlarmSettings);
  server.on("/api/alarm/settings", HTTP_OPTIONS, handleOptions);
  server.on("/api/alarm/stop", HTTP_POST, handleApiAlarmStop);
  server.on("/api/alarm/stop", HTTP_OPTIONS, handleOptions);
  server.on("/api/buzzer/test", HTTP_POST, handleApiBuzzerTest);
  server.on("/api/buzzer/test", HTTP_OPTIONS, handleOptions);
  server.on("/api/timer/set", HTTP_POST, handleApiTimerSet);
  server.on("/api/timer/set", HTTP_OPTIONS, handleOptions);
  server.on("/api/timer/start", HTTP_POST, handleApiTimerStart);
  server.on("/api/timer/start", HTTP_OPTIONS, handleOptions);
  server.on("/api/timer/pause", HTTP_POST, handleApiTimerPause);
  server.on("/api/timer/pause", HTTP_OPTIONS, handleOptions);
  server.on("/api/timer/reset", HTTP_POST, handleApiTimerReset);
  server.on("/api/timer/reset", HTTP_OPTIONS, handleOptions);
  server.on("/api/stopwatch/ready", HTTP_POST, handleApiStopwatchReady);
  server.on("/api/stopwatch/ready", HTTP_OPTIONS, handleOptions);
  server.on("/api/stopwatch/toggle", HTTP_POST, handleApiStopwatchToggle);
  server.on("/api/stopwatch/toggle", HTTP_OPTIONS, handleOptions);
  server.on("/api/stopwatch/lap", HTTP_POST, handleApiStopwatchLap);
  server.on("/api/stopwatch/lap", HTTP_OPTIONS, handleOptions);
  server.on("/api/stopwatch/reset", HTTP_POST, handleApiStopwatchReset);
  server.on("/api/stopwatch/reset", HTTP_OPTIONS, handleOptions);
  server.on("/api/lcd/message", HTTP_POST, handleApiLcdMessage);
  server.on("/api/lcd/message", HTTP_OPTIONS, handleOptions);
  server.on("/api/lcd/clear", HTTP_POST, handleApiLcdClear);
  server.on("/api/lcd/clear", HTTP_OPTIONS, handleOptions);

  server.begin();
  webServerStarted = true;
  Serial.printf("[WEB] 알람 웹 서버 시작됨: http://%s\n", WiFi.localIP().toString().c_str());

  // LCD에 접속 주소를 2.5초간 표시
  lcdPrintLine(0, "Web Alarm Ready");
  lcdPrintLine(1, WiFi.localIP().toString().c_str());
  delay(2500);
}

// ------------------------------------------------------------
// LCD 출력 도우미 (항상 16칸으로 패딩하고 바뀐 줄만 업데이트)
// ------------------------------------------------------------
void lcdPrintLine(uint8_t row, const char* text) {
  if (!lcd) return;

  char buf[17];
  int len = strlen(text);
  for (int i = 0; i < 16; i++) {
    buf[i] = (i < len) ? text[i] : ' ';
  }
  buf[16] = '\0';

  char* prev = (row == 0) ? prevLine0 : prevLine1;
  if (strcmp(prev, buf) == 0) {
    return;
  }

  strcpy(prev, buf);
  lcd->setCursor(0, row);
  lcd->print(buf);
}

// ------------------------------------------------------------
// I2C 버스 스캔 및 LCD 주소 자동 감지 (0x27, 0x3F 우선 확인)
// ------------------------------------------------------------
uint8_t scanI2CLcdAddress() {
  Serial.println(F("[I2C] 장치 스캔 시작 (SDA=D2, SCL=D1)..."));

  // 1602 I2C 백팩에서 가장 흔한 주소 우선 체크
  const uint8_t commonAddrs[] = {0x27, 0x3F};
  for (uint8_t addr : commonAddrs) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("[I2C] 1602 LCD 감지됨: 0x%02X\n", addr);
      return addr;
    }
  }

  // 전체 I2C 주소 대역 스캔
  uint8_t foundAddr = 0;
  for (uint8_t addr = 0x08; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("[I2C] 장치 발견: 0x%02X\n", addr);
      if (foundAddr == 0) {
        foundAddr = addr;
      }
    }
  }

  if (foundAddr == 0) {
    Serial.println(F("[I2C] 경고: I2C 장치를 찾지 못했습니다!"));
    Serial.println(F("      배선(SDA->D2, SCL->D1, VCC->VU, GND->G)을 확인하세요."));
  }
  return foundAddr;
}

void initLcd() {
  Wire.begin(LCD_SDA_PIN, LCD_SCL_PIN);
  detectedLcdAddr = scanI2CLcdAddress();

  // 스캔에 실패하더라도 기본 주소(0x27)로 초기화 시도
  uint8_t addrToUse = (detectedLcdAddr != 0) ? detectedLcdAddr : 0x27;
  lcd = new LiquidCrystal_I2C(addrToUse, LCD_COLS, LCD_ROWS);
  lcd->init();
  lcd->backlight();
  lcd->clear();

  lcdPrintLine(0, "Digital Clock");
  lcdPrintLine(1, "Starting...");
}

// ------------------------------------------------------------
// Wi-Fi 연결 (고정 설정 또는 WiFiManager 포털)
// ------------------------------------------------------------
void onPortalStarted(WiFiManager* myWiFiManager) {
  Serial.println(F("[WiFi] 설정 포털(AP 모드)이 시작되었습니다."));
  Serial.printf("       스마트폰에서 '%s' Wi-Fi에 연결하세요.\n", AP_PORTAL_NAME);
  Serial.printf("       접속 주소: http://%s\n", WiFi.softAPIP().toString().c_str());

  lcdPrintLine(0, "WiFi: Connect AP");
  lcdPrintLine(1, AP_PORTAL_NAME);
}

void initWifi() {
  WiFi.mode(WIFI_STA);

  // config.h에 SSID가 직접 입력되어 있으면 바로 연결 시도
  if (strlen(WIFI_SSID) > 0) {
    Serial.printf("[WiFi] '%s'에 연결 중", WIFI_SSID);
    lcdPrintLine(0, "Connecting WiFi");
    lcdPrintLine(1, WIFI_SSID);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long startMs = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - startMs < 15000) {
      delay(500);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("[WiFi] 연결 성공! IP: %s\n", WiFi.localIP().toString().c_str());
      lcdPrintLine(0, "WiFi Connected!");
      lcdPrintLine(1, WiFi.localIP().toString().c_str());
      delay(1200);
      return;
    }
    Serial.println(F("[WiFi] 지정된 Wi-Fi 연결 실패 -> 설정 포털로 전환합니다."));
  }

  // WiFiManager로 저장된 Wi-Fi 자동 연결 또는 설정 포털 오픈
  lcdPrintLine(0, "WiFi Connecting");
  lcdPrintLine(1, "Please wait...");

  WiFiManager wm;
  wm.setAPCallback(onPortalStarted);
  wm.setConfigPortalTimeout(AP_PORTAL_TIMEOUT);

  if (wm.autoConnect(AP_PORTAL_NAME)) {
    Serial.printf("[WiFi] 연결 성공! SSID: %s, IP: %s\n",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
    lcdPrintLine(0, "WiFi Connected!");
    lcdPrintLine(1, WiFi.localIP().toString().c_str());
    delay(1200);
  } else {
    Serial.println(F("[WiFi] 설정 시간 초과 -> 오프라인 모드로 동작합니다."));
    lcdPrintLine(0, "WiFi Offline");
    lcdPrintLine(1, "Sensor Only Mode");
    delay(1500);
  }
}

// ------------------------------------------------------------
// NTP 시간 동기화 (한국 표준시 KST = UTC+9)
// ------------------------------------------------------------
void initNtpTime() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  Serial.println(F("[NTP] 한국 표준시(KST) 동기화 중..."));
  lcdPrintLine(0, "Syncing Time...");
  lcdPrintLine(1, "NTP (KST UTC+9)");

  configTime(KST_OFFSET_SEC, 0, NTP_SERVER_1, NTP_SERVER_2, NTP_SERVER_3);

  unsigned long startMs = millis();
  time_t now = time(nullptr);
  // 2023년 이후의 정상적인 타임스탬프가 들어올 때까지 최대 10초 대기
  while (now < 1700000000 && millis() - startMs < 10000) {
    delay(250);
    now = time(nullptr);
  }

  if (now >= 1700000000) {
    ntpSynced = true;
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    Serial.printf("[NTP] 동기화 완료: %04d-%02d-%02d %02d:%02d:%02d KST\n",
                  timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                  timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  } else {
    Serial.println(F("[NTP] 초기 동기화 지연 중 (백그라운드에서 계속 시도합니다)."));
  }
}

// ------------------------------------------------------------
// DHT11 센서 읽기
// ------------------------------------------------------------
void readDhtSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();  // 섭씨(°C)

  if (isnan(h) || isnan(t)) {
    Serial.println(F("[DHT11] 읽기 실패 - 센서 배선(DATA=D5, VCC=3V3, GND=G)을 확인하세요."));
    return;
  }

  currentTemp = t;
  currentHumi = h;
  dhtHasValidReading = true;
}

// ------------------------------------------------------------
// LCD 화면 갱신 (1줄: 날짜/시간, 2줄: 온도/습도)
// ------------------------------------------------------------
void updateDisplay() {
  char line0[17];
  char line1[17];

  // 알람/정각시보 체크는 타이머 화면 중에도 백그라운드에서 유지
  time_t now = time(nullptr);
  if (now >= 1700000000) {
    ntpSynced = true;
    struct tm ti;
    localtime_r(&now, &ti);
    checkAlarm(ti);
    checkHourlyChime(ti);
  }

  // 원격 LCD 메시지가 활성화된 경우 (알람/타이머 울림보다 낮은 우선순위)
  if (lcdMsgActive && !alarmRinging && timerState != TIMER_RINGING) {
    lcdPrintLine(0, lcdMsgLine0);
    lcdPrintLine(1, lcdMsgLine1);
    return;
  }

  // 스톱워치 활성 시 LCD를 스톱워치 화면으로 전환 (1줄: 00:00:00.00, 2줄: 상태)
  if (swState != SW_IDLE) {
    unsigned long msTotal = getStopwatchElapsedMs();
    unsigned long cs = (msTotal % 1000UL) / 10UL;
    unsigned long secTotal = msTotal / 1000UL;
    unsigned long hh = (secTotal / 3600UL) % 100UL;
    unsigned long mm = (secTotal % 3600UL) / 60UL;
    unsigned long ss = secTotal % 60UL;
    snprintf(line0, sizeof(line0), "  %02lu:%02lu:%02lu.%02lu   ", hh, mm, ss, cs);
    if (swState == SW_READY) {
      snprintf(line1, sizeof(line1), "  PRESS FLASH   ");
    } else if (swLapBannerUntilMs > 0 && (long)(swLapBannerUntilMs - millis()) > 0) {
      snprintf(line1, sizeof(line1), " LAP #%02u SAVED  ", swLapCount);
    } else if (swState == SW_PAUSED) {
      snprintf(line1, sizeof(line1), " STOPWATCH STOP ");
    } else {
      snprintf(line1, sizeof(line1), "  STOPWATCH RUN ");
    }
    lcdPrintLine(0, line0);
    lcdPrintLine(1, line1);
    return;
  }

  // 타이머 활성 시 LCD를 타이머 화면으로 전환 (1줄: 00 : 00 : 00, 2줄: 상태)
  if (timerState != TIMER_IDLE) {
    unsigned long rem = getTimerRemainingSec();
    unsigned long hh = rem / 3600UL;
    unsigned long mm = (rem % 3600UL) / 60UL;
    unsigned long ss = rem % 60UL;
    snprintf(line0, sizeof(line0), "  %02lu : %02lu : %02lu  ", hh, mm, ss);
    if (timerState == TIMER_RINGING) {
      snprintf(line1, sizeof(line1), "  TIMER DONE!   ");
    } else if (timerState == TIMER_READY) {
      snprintf(line1, sizeof(line1), "  PRESS FLASH   ");
    } else if (timerState == TIMER_PAUSED) {
      snprintf(line1, sizeof(line1), "  TIMER PAUSED  ");
    } else {
      snprintf(line1, sizeof(line1), "  TIMER RUN     ");
    }
    lcdPrintLine(0, line0);
    lcdPrintLine(1, line1);
    return;
  }

  // 1번째 줄: 현재 날짜 및 시각 (알람 ON 시 '*' 표시, 울릴 때 'ALARM!' 표시)
  if (now >= 1700000000) {
    struct tm ti;
    localtime_r(&now, &ti);
    if (alarmRinging) {
      snprintf(line0, sizeof(line0), "ALARM!  %02d:%02d:%02d",
               ti.tm_hour, ti.tm_min, ti.tm_sec);
    } else if (hasAnyAlarmEnabled()) {
      snprintf(line0, sizeof(line0), "%02d/%02d*  %02d:%02d:%02d",
               ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec);
    } else {
      snprintf(line0, sizeof(line0), "%02d/%02d   %02d:%02d:%02d",
               ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec);
    }
  } else if (WiFi.status() == WL_CONNECTED) {
    snprintf(line0, sizeof(line0), "Time Syncing... ");
  } else {
    // 오프라인일 때 부팅 후 경과 시간 표시
    unsigned long sec = millis() / 1000;
    unsigned int hh = (sec / 3600) % 24;
    unsigned int mm = (sec / 60) % 60;
    unsigned int ss = sec % 60;
    snprintf(line0, sizeof(line0), "NoWiFi  %02u:%02u:%02u", hh, mm, ss);
  }

  // 2번째 줄: 온도 및 습도 (HD44780 문자코드 0xDF = '°' 기호)
  // 예: "T:24.0°C  H: 45%" (정확히 16자)
  if (dhtHasValidReading) {
    snprintf(line1, sizeof(line1), "T:%4.1f%cC  H:%3.0f%%",
             currentTemp, (char)0xDF, currentHumi);
  } else {
    snprintf(line1, sizeof(line1), "DHT11 Reading...");
  }

  lcdPrintLine(0, line0);
  lcdPrintLine(1, line1);
}

// ------------------------------------------------------------
// 시리얼 모니터 명령어 처리
// ------------------------------------------------------------
void handleSerialCommands() {
  if (!Serial.available()) return;

  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  cmd.toLowerCase();

  if (cmd == "reset") {
    Serial.println(F("[SYS] 저장된 Wi-Fi 설정을 초기화하고 재부팅합니다..."));
    lcdPrintLine(0, "WiFi Resetting..");
    lcdPrintLine(1, "Rebooting...");
    WiFiManager wm;
    wm.resetSettings();
    delay(1000);
    ESP.restart();
  } else if (cmd == "scan") {
    scanI2CLcdAddress();
  } else if (cmd == "beep") {
    Serial.println(F("[BUZZER] 테스트 비프음 (2회)"));
    triggerBuzzer(2);
  } else if (cmd == "ip") {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("[WEB] 접속 주소: http://%s 또는 http://%s.local\n",
                    WiFi.localIP().toString().c_str(), MDNS_HOSTNAME);
    } else {
      Serial.println(F("[WEB] Wi-Fi에 연결되어 있지 않습니다."));
    }
  } else if (cmd == "stop") {
    stopAlarm();
  }
}

#include "supabase_sync.h"

// ------------------------------------------------------------
// Arduino setup / loop
// ------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println(F("========================================"));
  Serial.println(F(" ESP8266 Digital Clock & DHT11 Monitor"));
  Serial.println(F("========================================"));
  Serial.printf("[SYS] Reset: %s | FreeHeap: %u\n",
                ESP.getResetReason().c_str(), ESP.getFreeHeap());

  pinMode(FLASH_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(FLASH_BUTTON_PIN), onFlashButtonFall, FALLING);
  initBuzzer();
  loadAlarmSettings();
  dht.begin();
  initLcd();

  // 부저 연결 확인용 짧은 비프음 1회 (90ms)
  triggerBuzzer(1);
  while (buzzerIsOn || buzzerRemainingBeeps > 0) {
    updateBuzzer();
    delay(5);
  }

  // Wi-Fi 설정 전에 DHT11 초기 인식 상태 먼저 확인 (센서 안정화 1.2초 대기)
  delay(1200);
  readDhtSensor();
  if (dhtHasValidReading) {
    Serial.printf("[DHT11] OK! Temp: %.1f C, Humi: %.0f %%\n", currentTemp, currentHumi);
    char initSensorLine[17];
    snprintf(initSensorLine, sizeof(initSensorLine), "T:%4.1f%cC  H:%3.0f%%",
             currentTemp, (char)0xDF, currentHumi);
    lcdPrintLine(1, initSensorLine);
    delay(1000);
  } else {
    Serial.println(F("[DHT11] Initial read failed (check wiring: DATA=D5, VCC=3V3, GND=G)"));
  }

  initWifi();
  WiFi.setOutputPower(17.5f); // USB 전원 강하(브라운아웃 리셋) 방지
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setAutoReconnect(true);
  initNtpTime();
  initWebServer();

  // 첫 측정 및 화면 출력
  readDhtSensor();
  updateDisplay();
}

void loop() {
  unsigned long nowMs = millis();

  if (webServerStarted) {
    server.handleClient();
    MDNS.update();
  }
  updateSupabaseSync();
  handleSerialCommands();
  checkFlashButton();
  updateBuzzer();
  updateAlarm();
  updateTimer();
  updateLcdMessage();

  // 2초마다 DHT11 온습도 읽기
  if (nowMs - lastDhtReadMs >= DHT_READ_INTERVAL_MS) {
    lastDhtReadMs = nowMs;
    readDhtSensor();
  }

  // 스톱워치 작동 중 50ms(ms 표시), 타이머 작동 중 250ms, 평소 1초마다 LCD 갱신
  unsigned long displayInterval = CLOCK_UPDATE_INTERVAL_MS;
  if (swState == SW_RUNNING) {
    displayInterval = 50UL;
  } else if (timerState != TIMER_IDLE) {
    displayInterval = 250UL;
  }
  if (nowMs - lastClockUpdateMs >= displayInterval) {
    lastClockUpdateMs = nowMs;
    updateDisplay();
  }

  // 5초마다 시리얼 모니터로 상태 로그 출력
  if (nowMs - lastSerialLogMs >= 5000) {
    lastSerialLogMs = nowMs;
    time_t now = time(nullptr);
    char timeStr[24] = "Not synced";
    if (now >= 1700000000) {
      struct tm ti;
      localtime_r(&now, &ti);
      snprintf(timeStr, sizeof(timeStr), "%04d-%02d-%02d %02d:%02d:%02d",
               ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
               ti.tm_hour, ti.tm_min, ti.tm_sec);
    }
    Serial.printf("[STATUS] Time: %s | Temp: %.1f C | Humi: %.0f %% | WiFi: %s | Heap: %u\n",
                  timeStr,
                  dhtHasValidReading ? currentTemp : -99.9f,
                  dhtHasValidReading ? currentHumi : -1.0f,
                  WiFi.status() == WL_CONNECTED ? WiFi.SSID().c_str() : "Offline",
                  ESP.getFreeHeap());
  }
}
