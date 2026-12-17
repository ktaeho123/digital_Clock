# ESP8266 디지털 시계 & 온습도계 (Digital Clock)

> **🌐 웹 대시보드 (Vercel 고정 배포 주소)**: https://digitalclock-azure.vercel.app/  
> **🎬 시연 영상 (YouTube)**: https://youtu.be/Bb_JRdXq3TE  
> **📘 사용설명서**: [사용설명서.md](사용설명서.md)  
> *(어디서나 실시간 시각·온습도·그래프 확인 및 같은 Wi-Fi에서 원클릭 로컬 직통 제어 지원)*

컴퓨터전자공학과 1학년 학습 과제용 프로젝트입니다.  
**ESP8266 LoLin NodeMCU V3**, **1602 I2C LCD**, **DHT11 온습도 센서**를 사용하여 현재 시각(한국 표준시 KST, NTP 자동 동기화)과 온도/습도를 LCD 화면에 실시간으로 표시합니다.

---

## 1. 사용 부품 목록

- ESP8266 LoLin NodeMCU V3 × 1
- 1602 I2C LCD 모듈 × 1
- DHT11 온습도 센서 모듈 × 1
- (추후 확장용) SM-1205C 부저 × 1 (`D6` 핀 예약)
- 브레드보드, 점퍼선, USB 케이블 (추후 최종 제작 시 만능기판 + 암 핀헤더)

---

## 2. 브레드보드 권장 배선표

> **중요 (LoLin NodeMCU V3 전원 핀 주의)**  
> 1602 LCD는 5V 전원이 필요합니다. **LoLin NodeMCU V3** 보드에서는 USB 5V 전원이 **`VU`** 핀으로 출력됩니다. (`3V3`에 연결하면 LCD 백라이트가 어둡거나 글자가 보이지 않을 수 있습니다.)

### 1602 I2C LCD ↔ NodeMCU V3
| 1602 I2C LCD 핀 | NodeMCU V3 핀 | GPIO | 설명 |
|---|---|---|---|
| **VCC** | **VU** | (5V) | USB 5V 전원 |
| **GND** | **G** | (GND) | 접지 |
| **SDA** | **D2** | GPIO 4 | I2C 데이터 |
| **SCL** | **D1** | GPIO 5 | I2C 클럭 |

### DHT11 모듈 ↔ NodeMCU V3
| DHT11 모듈 핀 | NodeMCU V3 핀 | GPIO | 설명 |
|---|---|---|---|
| **VCC (+)** | **3V3** | (3.3V) | 3.3V 전원 |
| **GND (-)** | **G** | (GND) | 접지 |
| **DATA (OUT / S)** | **D5** | GPIO 14 | 데이터 신호 (부팅 간섭 없는 안전한 핀) |

### SM-1205C 부저 ↔ NodeMCU V3
| SM-1205C 부저 핀 | NodeMCU V3 핀 | GPIO | 설명 |
|---|---|---|---|
| **`+` (긴 다리)** | **`D6`** | GPIO 12 | 능동 부저 신호 (90ms 짧은 펄스 안전 구동) |
| **`-` (짧은 다리)** | **`G`** | (GND) | 접지 |

> **참고**: DHT11 3핀 모듈은 제조사마다 핀 순서(`VCC-DATA-GND` vs `DATA-VCC-GND`)가 다릅니다. 반드시 모듈 기판에 인쇄된 `+`, `-`, `OUT`(또는 `S`, `DAT`) 글자를 확인하고 연결하세요!

---

## 3. LCD 표시 화면 예시

```text
+----------------+
|12/05   21:18:56|  <- 1줄: 월/일 + 시:분:초 (KST)
|T:24.0°C  H: 45%|  <- 2줄: 온도(°C) + 습도(%)
+----------------+
```

---

## 4. 최초 Wi-Fi 연결 방법 (시간 자동 동기화)

ESP8266은 별도의 RTC 칩 없이 **2.4GHz Wi-Fi**로 인터넷 시간 서버(NTP)에 접속해 정확한 한국 시간을 가져옵니다.

1. 전원을 켜고 저장된 Wi-Fi가 없으면 LCD에 아래 메시지가 표시됩니다.
   - 1줄: `WiFi: Connect AP`
   - 2줄: `DigitalClock_AP`
2. 스마트폰(또는 노트북)의 Wi-Fi 목록에서 **`DigitalClock_AP`**에 연결합니다.
3. 자동으로 설정 페이지가 열립니다 (열리지 않으면 브라우저 주소창에 `http://192.168.4.1` 입력).
4. **Configure WiFi**를 누르고 **2.4GHz Wi-Fi** 이름과 비밀번호를 입력해 저장합니다.
   - *주의: ESP8266은 5GHz Wi-Fi를 지원하지 않습니다. 스마트폰 핫스팟 사용 시에도 2.4GHz 대역으로 설정하세요.*
5. 한 번 저장하면 보드 내부에 기억되므로 다음부터는 전원만 켜면 자동으로 연결됩니다.
   - 만약 Wi-Fi를 코드에 직접 고정하고 싶다면 `config.h`의 `WIFI_SSID`와 `WIFI_PASSWORD`를 채운 뒤 다시 업로드하세요.

---

## 5. 다시 컴파일 및 업로드하기 (arduino-cli)

PowerShell에서 아래 명령으로 수정한 코드를 바로 컴파일하고 `COM5`에 업로드할 수 있습니다. (PC 환경에 따라 포트 번호가 다를 수 있으며, 현재 PC에서는 `COM5`로 인식됩니다.)

```powershell
# 컴파일 (BearSSL HTTPS 안정화를 위해 CPU 160MHz 사용)
& "C:\Program Files\Arduino CLI\arduino-cli.exe" compile --fqbn esp8266:esp8266:nodemcuv2:xtal=160 "C:\Users\USER\source\digital_Clock"

# COM5에 업로드
& "C:\Program Files\Arduino CLI\arduino-cli.exe" upload -p COM5 --fqbn esp8266:esp8266:nodemcuv2:xtal=160 "C:\Users\USER\source\digital_Clock"

# 시리얼 모니터 확인 (115200 bps)
& "C:\Program Files\Arduino CLI\arduino-cli.exe" monitor -p COM5 -c baudrate=115200
```

시리얼 모니터에서 입력 가능한 명령어:
- `reset` : 저장된 Wi-Fi 설정을 지우고 다시 설정 모드로 진입
- `scan` : I2C 장치 주소(`0x27` / `0x3F`) 다시 탐색
- `beep` : SM-1205C 부저 짧은 테스트 알림음(2회) 울리기

---

## 6. 자주 겪는 문제 해결 (트러블슈팅)

1. **LCD에 불(백라이트)은 들어오는데 글자가 안 보여요 (또는 네모 블록만 보여요)**
   - LCD 뒷면(I2C 모듈)에 붙어 있는 **파란색 사각형 가변저항(십자 나사)**을 작은 드라이버로 천천히 좌우로 돌려 명암(Contrast)을 조절해 보세요! (가장 흔한 원인입니다.)
2. **LCD에 아무 반응이 없어요**
   - `VCC`가 `VU`(5V)에 제대로 꽂혀 있는지, `SDA=D2`, `SCL=D1`이 서로 바뀌지 않았는지 확인하세요.
   - 시리얼 모니터에서 `[I2C] 1602 LCD 감지됨: 0x27` (또는 `0x3F`) 메시지가 뜨는지 확인하세요.
3. **`DHT11 Reading...`만 뜨고 온습도가 안 나와요**
   - DHT11 모듈의 `+`, `-`, `OUT(S)` 핀 순서가 바뀌지 않았는지, 데이터 핀이 `D5`에 꽂혀 있는지 확인하세요.
4. **만능기판 납땜 시 팁**
   - 제공받은 **암 핀헤더 2개**를 만능기판에 먼저 납땜하고, 그 위에 ESP8266 NodeMCU를 꽂아 탈부착할 수 있게 만들면 보드 손상을 방지하고 수정이 훨씬 편합니다!

---

## 7. 파트별 제작 과정 문서 (`docs/`)

- [1장. 부품 확인 및 회로 연결](docs/01_부품확인_및_회로연결.md)
- [2장. 개발 환경 구축 및 보드 연결](docs/02_개발환경구축_및_보드연결.md)
- [3장. 핵심 기능 구현](docs/03_핵심기능.md)
- [4장. 테스트 및 오류 해결](docs/04_테스트_및_오류해결.md)
- [5장. 향후 개발 계획](docs/05_향후_개발계획.md)
- [6장. 웹 브라우저 기반 알람 기능 구현](docs/06_웹_알람_기능_구현.md)
- [7장. 타이머 · 스톱워치 기능 구현 및 웹 UI 개편](docs/07_타이머_스톱워치_및_웹UI_개편.md)
- [8장. Supabase 클라우드 연동 · 온습도 그래프 및 LCD 원격 메시지 구현](docs/08_Supabase_클라우드연동_온습도그래프_및_LCD원격메시지.md)
- [9장. Antigravity 에이전트 작업 규칙 (`GEMINI.md`)](docs/09_에이전트_작업규칙_GEMINI_md.md)
