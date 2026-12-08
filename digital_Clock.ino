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

// 알람 설정 (EEPROM 영구 저장)
struct AlarmConfig {
  uint8_t magic;
  uint8_t enabled;
  uint8_t hour;
  uint8_t minute;
  uint8_t hourlyChime;
};

AlarmConfig alarmConfig = {EEPROM_MAGIC, 0, 7, 0, BUZZER_HOURLY_CHIME ? 1 : 0};
bool alarmRinging = false;
unsigned long alarmStartMs = 0;
int lastAlarmMinuteKey = -1;
bool webServerStarted = false;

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

void triggerBuzzer(uint8_t count) {
  if (!BUZZER_ENABLED || count == 0) return;
  buzzerRemainingBeeps = count;
  buzzerIsOn = true;
  buzzerLastToggleMs = millis();
  digitalWrite(BUZZER_PIN, HIGH);
}

void updateBuzzer() {
  if (buzzerRemainingBeeps == 0 && !buzzerIsOn) return;

  unsigned long nowMs = millis();
  if (buzzerIsOn) {
    if (nowMs - buzzerLastToggleMs >= BUZZER_BEEP_ON_MS) {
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
  if (!BUZZER_ENABLED || !alarmConfig.hourlyChime || alarmRinging) return;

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

  if (stored.magic == EEPROM_MAGIC && stored.hour < 24 && stored.minute < 60) {
    alarmConfig = stored;
    Serial.printf("[ALARM] 저장된 설정 로드: %s (%02d:%02d), 정각시보=%s\n",
                  alarmConfig.enabled ? "ON" : "OFF",
                  alarmConfig.hour, alarmConfig.minute,
                  alarmConfig.hourlyChime ? "ON" : "OFF");
  } else {
    alarmConfig.magic = EEPROM_MAGIC;
    alarmConfig.enabled = 0;
    alarmConfig.hour = 7;
    alarmConfig.minute = 0;
    alarmConfig.hourlyChime = BUZZER_HOURLY_CHIME ? 1 : 0;
    EEPROM.put(0, alarmConfig);
    EEPROM.commit();
    Serial.println(F("[ALARM] 기본 알람 설정 초기화 완료 (07:00 OFF)"));
  }
}

void saveAlarmSettings() {
  alarmConfig.magic = EEPROM_MAGIC;
  EEPROM.put(0, alarmConfig);
  EEPROM.commit();
}

void startAlarm() {
  alarmRinging = true;
  alarmStartMs = millis();
  Serial.printf("[ALARM] 알람 울림 시작! (%02d:%02d)\n", alarmConfig.hour, alarmConfig.minute);
  triggerBuzzer(2);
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
  if (!alarmConfig.enabled || alarmRinging) return;

  int minuteKey = ti.tm_yday * 1440 + ti.tm_hour * 60 + ti.tm_min;
  if (ti.tm_hour == alarmConfig.hour &&
      ti.tm_min == alarmConfig.minute &&
      ti.tm_sec <= 2 &&
      minuteKey != lastAlarmMinuteKey) {
    lastAlarmMinuteKey = minuteKey;
    startAlarm();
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

  // "삐-삐-" 2회 짧은 펄스 후 700ms 쉬고 다시 반복
  if (!buzzerIsOn && buzzerRemainingBeeps == 0) {
    if (nowMs - buzzerLastToggleMs >= ALARM_CYCLE_GAP_MS) {
      triggerBuzzer(2);
    }
  }
}

void checkFlashButton() {
  static unsigned long lastPressMs = 0;
  if (digitalRead(FLASH_BUTTON_PIN) == LOW && millis() - lastPressMs > 300) {
    lastPressMs = millis();
    if (alarmRinging) {
      Serial.println(F("[BUTTON] FLASH 버튼으로 알람을 껐습니다."));
      stopAlarm();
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
  char json[320];
  snprintf(json, sizeof(json),
           "{\"time\":\"%s\",\"date\":\"%s\",\"ntpSynced\":%s,"
           "\"temp\":%s,\"humi\":%s,"
           "\"alarmEnabled\":%s,\"alarmHour\":%u,\"alarmMinute\":%u,"
           "\"alarmRinging\":%s,\"hourlyChime\":%s,\"ip\":\"%s\"}",
           timeBuf, dateBuf, ntpSynced ? "true" : "false",
           tempBuf, humiBuf,
           alarmConfig.enabled ? "true" : "false",
           alarmConfig.hour, alarmConfig.minute,
           alarmRinging ? "true" : "false",
           alarmConfig.hourlyChime ? "true" : "false",
           ipStr.c_str());

  server.send(200, "application/json", json);
}

void handleApiAlarm() {
  sendCorsHeaders();

  if (server.hasArg("hour") && server.hasArg("minute")) {
    int h = server.arg("hour").toInt();
    int m = server.arg("minute").toInt();
    if (h >= 0 && h <= 23 && m >= 0 && m <= 59) {
      alarmConfig.hour = (uint8_t)h;
      alarmConfig.minute = (uint8_t)m;
    }
  }
  if (server.hasArg("enabled")) {
    alarmConfig.enabled = (server.arg("enabled").toInt() != 0) ? 1 : 0;
  }
  if (server.hasArg("chime")) {
    alarmConfig.hourlyChime = (server.arg("chime").toInt() != 0) ? 1 : 0;
  }

  // 새 알람 시각으로 바꿨을 때 같은 분 재트리거 방지 해제
  lastAlarmMinuteKey = -1;
  if (!alarmConfig.enabled && alarmRinging) {
    stopAlarm();
  }

  saveAlarmSettings();
  Serial.printf("[WEB] 알람 설정 저장: %02d:%02d (%s), 정각시보=%s\n",
                alarmConfig.hour, alarmConfig.minute,
                alarmConfig.enabled ? "ON" : "OFF",
                alarmConfig.hourlyChime ? "ON" : "OFF");

  // 저장 확인용 짧은 비프 1회
  if (!alarmRinging) {
    triggerBuzzer(1);
  }

  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiAlarmStop() {
  sendCorsHeaders();
  stopAlarm();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleApiBuzzerTest() {
  sendCorsHeaders();
  Serial.println(F("[WEB] 부저 테스트 요청"));
  triggerBuzzer(2);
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
  server.on("/api/alarm/stop", HTTP_POST, handleApiAlarmStop);
  server.on("/api/alarm/stop", HTTP_OPTIONS, handleOptions);
  server.on("/api/buzzer/test", HTTP_POST, handleApiBuzzerTest);
  server.on("/api/buzzer/test", HTTP_OPTIONS, handleOptions);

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

  // 1번째 줄: 현재 날짜 및 시각 (알람 ON 시 '*' 표시, 울릴 때 'ALARM!' 표시)
  time_t now = time(nullptr);
  if (now >= 1700000000) {
    ntpSynced = true;
    struct tm ti;
    localtime_r(&now, &ti);
    checkAlarm(ti);
    checkHourlyChime(ti);
    if (alarmRinging) {
      snprintf(line0, sizeof(line0), "ALARM!  %02d:%02d:%02d",
               ti.tm_hour, ti.tm_min, ti.tm_sec);
    } else if (alarmConfig.enabled) {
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

  pinMode(FLASH_BUTTON_PIN, INPUT_PULLUP);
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
  handleSerialCommands();
  checkFlashButton();
  updateBuzzer();
  updateAlarm();

  // 2초마다 DHT11 온습도 읽기
  if (nowMs - lastDhtReadMs >= DHT_READ_INTERVAL_MS) {
    lastDhtReadMs = nowMs;
    readDhtSensor();
  }

  // 1초마다 LCD 시계/온습도 갱신
  if (nowMs - lastClockUpdateMs >= CLOCK_UPDATE_INTERVAL_MS) {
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
    Serial.printf("[STATUS] Time: %s | Temp: %.1f C | Humi: %.0f %% | WiFi: %s | LCD: 0x%02X\n",
                  timeStr,
                  dhtHasValidReading ? currentTemp : -99.9f,
                  dhtHasValidReading ? currentHumi : -1.0f,
                  WiFi.status() == WL_CONNECTED ? WiFi.SSID().c_str() : "Offline",
                  detectedLcdAddr);
  }
}
