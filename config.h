#pragma once

// ============================================================
// ESP8266 LoLin NodeMCU V3 디지털 시계 & 온습도계 설정 파일
// ============================================================

// 1. 핀 배선 설정 (NodeMCU V3 라벨 기준)
// [1602 I2C LCD]
//   VCC -> VU (USB 5V 출력, LoLin NodeMCU V3 기준)
//   GND -> G  (GND)
//   SDA -> D2 (GPIO 4)
//   SCL -> D1 (GPIO 5)
#define LCD_SDA_PIN D2
#define LCD_SCL_PIN D1
#define LCD_COLS    16
#define LCD_ROWS    2

// [DHT11 온습도 센서 모듈]
//   VCC      -> 3V3 (3.3V)
//   GND      -> G   (GND)
//   DATA/OUT -> D5  (GPIO 14, 부팅 간섭이 없는 안전한 핀)
#define DHT_PIN     D5
#define DHT_TYPE    DHT11

// [SM-1205C 능동 부저]
//   +(긴 다리) -> D6 (GPIO 12)
//   -(짧은 다리) -> G (GND)
//   ※ GPIO 과부하 방지를 위해 짧은 펄스(80~100ms)로만 구동합니다.
#define BUZZER_PIN          D6
#define BUZZER_ENABLED      true
#define BUZZER_HOURLY_CHIME true   // 매시 정각(00분 00초) 짧은 2회 알림음 기본값
#define BUZZER_BEEP_ON_MS   90     // 1회 울림 시간 (ms, 짧게 유지)
#define BUZZER_BEEP_OFF_MS  110    // 연속 울림 사이 휴지 시간 (ms)

// [알람 & 웹 서버 설정]
#define FLASH_BUTTON_PIN    D3     // NodeMCU 내장 FLASH 버튼 (GPIO 0, 알람 끄기용)
#define MDNS_HOSTNAME       "clock" // 브라우저 접속 주소: http://clock.local
#define WEB_SERVER_PORT     80
#define ALARM_MAX_RING_MS   15000  // 알람 최대 울림 시간 (15초 후 자동 정지)
#define TIMER_MAX_RING_MS   15000  // 타이머 종료 부저 최대 울림 시간 (15초 후 자동 정지)
#define ALARM_CYCLE_GAP_MS  700    // 알람 "삐-삐-" 패턴 사이 휴지 시간 (ms)
#define EEPROM_SIZE         64
#define EEPROM_MAGIC        0xA6

// 2. Wi-Fi 설정 (선택 사항)
//   - 아래 두 값을 비워두면("") WiFiManager가 자동으로 실행되어
//     스마트폰/노트북에서 "DigitalClock_Setup" Wi-Fi로 접속해 설정할 수 있습니다.
//   - 집/실습실의 2.4GHz Wi-Fi 이름과 비밀번호를 직접 입력해서 사용해도 됩니다.
//   ※ 주의: ESP8266은 2.4GHz Wi-Fi만 지원합니다 (5GHz 불가).
#define WIFI_SSID     "403CLASS"
#define WIFI_PASSWORD "403CLASS"

// WiFiManager 설정 포털(AP 모드) 이름 (16자 LCD에 안 잘리도록 15자 이내) 및 대기 시간(초)
#define AP_PORTAL_NAME    "DigitalClock_AP"
#define AP_PORTAL_TIMEOUT 180

// 3. 한국 표준시(KST, UTC+9) 및 NTP 서버 설정
#define KST_OFFSET_SEC 32400  // 9 * 3600
#define NTP_SERVER_1   "kr.pool.ntp.org"
#define NTP_SERVER_2   "pool.ntp.org"
#define NTP_SERVER_3   "time.google.com"

// 4. 갱신 주기 (ms)
#define CLOCK_UPDATE_INTERVAL_MS 1000
#define DHT_READ_INTERVAL_MS     2000  // DHT11 권장 최소 간격: 2초
