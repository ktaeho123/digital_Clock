# 8장. Supabase 클라우드 연동 · 온습도 그래프 및 LCD 원격 메시지 구현

## 1. 구현 배경 및 개요

집과 학교(`403CLASS`)를 오가며 프로젝트를 테스트하는 과정에서 공유기(DHCP)가 보드에 새 IP 주소를 할당할 때마다 로컬 `index.html`이 `연결 끊김` 상태가 되는 불편이 있었습니다.

이를 근본적으로 해결하기 위해 **Supabase 클라우드 백엔드**를 도입하여 **IP 자동 발견 + 로컬 초고속 직통 하이브리드 구조**를 구축하고, 수집된 데이터를 활용하는 **온습도 변화 그래프 & 실내 쾌적도**, 그리고 양방향 시연 효과를 높이는 **1602 LCD 원격 메시지 기능**을 추가했습니다.

---

## 2. 하이브리드 연동 구조 (클라우드 IP 자동 발견 + 로컬 직통)

```text
[ESP8266 보드] ──(부팅 직후 1회 + 30초마다 IP·온습도·상태 보고)──▶ [Supabase DB (RLS/RPC)]
                                                                           │
[웹 브라우저 (index.html / Vercel)] ◀──(최신 IP·온습도·그래프 조회)────────┘
        │
        └──(같은 Wi-Fi 감지 시 0.01초 로컬 직통 제어: http://<최신IP>/api/...)
```

- **보드 부하 최소화**: ESP8266은 상시 클라우드 연결을 유지하지 않고, **부팅 직후 1회 + 이후 30초마다**만 가볍게 Supabase에 현재 IP·Wi-Fi 이름·온습도·상태를 보고합니다.
- **즉각 반응 유지**: 같은 Wi-Fi(집 또는 학교 `403CLASS`)에서는 웹 화면이 Supabase에서 받아온 최신 IP로 자동 직통 연결(**`초고속 직통 연결`**)되어, 알람·타이머·스톱워치·LCD 메시지가 **약 0.05초 내에 즉각 반응**합니다.
- **외부망 / Vercel 배포 완료**: `api/config.js`와 `vercel.json`을 구성해 Vercel에 배포(**https://digitalclock-azure.vercel.app/**)했으며, 환경 변수(`VITE_SUPABASE_URL`, `VITE_SUPABASE_ANON_KEY`)로 안전하게 연동됩니다. HTTPS 페이지에서는 보드의 최신 IP를 자동 감지해 원클릭 **`⚡ 로컬 직통 제어 열기`** 버튼을 제공합니다.

---

## 3. Supabase 데이터베이스 및 보안(RLS / RPC) 설계

모든 SQL 파일은 `GEMINI.md` 규칙에 따라 `supabase/migrations/` 폴더에 순서 번호를 붙여 관리하며, 재실행 시에도 오류가 나지 않도록 `if not exists` / `create or replace`를 적용했습니다.

### 3.1 `001_clock_schema.sql` — 실시간 상태 및 원격 명령 큐
- **`public.clock_state`**: 장치별 최신 시각, 날짜, 온도, 습도, 알람/타이머/스톱워치 상태, Wi-Fi SSID, 최신 IP 저장
- **`public.clock_commands`**: 웹에서 보낸 원격 제어 명령 큐 (60초 초과 미처리 명령 만료, 1일 경과 기록 자동 정리)
- **보안(RLS)**: 두 테이블 모두 `enable row level security` 적용 및 `anon`, `authenticated`의 직접 테이블 접근 차단(`revoke all`). 오직 검증된 `security definer` RPC 함수(`get_clock_state`, `enqueue_clock_command`, `sync_clock_device`)로만 접근 허용.

### 3.2 `002_sensor_logs.sql` — 온습도 시계열 자동 누적
- **`public.sensor_logs`**: `device_id`, `temp`, `humi`, `recorded_at` 저장 (RLS 활성화 및 직접 접근 차단)
- **보드 부하 0% 자동 로깅**: `sync_clock_device` SQL 함수 내부에서 마지막 기록 후 1분(55초) 이상 경과 시 자동으로 1행을 누적하고, 7일 이상 지난 오래된 기록은 자동 정리합니다.
- **`get_sensor_logs(p_hours, p_device_id)`**: 최근 1시간 / 6시간 / 24시간의 시계열 데이터와 최고·최저·평균 통계를 반환합니다.

### 3.3 비밀 키 분리 및 Git 보안
- ESP8266용 `secrets.h`와 로컬 웹용 `supabase_config.js`를 `.gitignore`에 등록해 GitHub 저장소에 키가 유출되지 않도록 분리하고, 안전한 템플릿 파일(`secrets.h.example`, `supabase_config.example.js`)만 제공합니다.
- Supabase 신형 **`sb_publishable_...`** 키와 구형 JWT(`eyJ...`) 키 모두 호환되도록 헤더 전송 로직을 분기 처리했습니다.

---

## 4. 온습도 변화 그래프 & 실내 쾌적도 구현

- **실내 환경 상태(불쾌지수 DI)**:
  - 현재 온도($T$)와 습도($H$)로 불쾌지수($0.81T + 0.01H(0.99T - 14.3) + 46.3$)와 건조도($H < 35\%$)를 계산해 홈 화면과 기록 화면에 `쾌적 😊`, `건조 💧`, `습함 🌧️`, `더움 ☀️` 등으로 실시간 표시합니다.
- **`📈 온습도 기록 & 그래프` 화면 (`index.html`)**:
  - 기간 선택: **`최근 1시간` / `최근 6시간` / `최근 24시간`**
  - 통계 카드: 최고/최저 온도, 최고/최저 습도, 평균 온습도, 실내 쾌적도, 누적 건수
  - 외부 차트 라이브러리 없이 **자체 SVG 2중 꺾은선 그래프**(온도: 코랄 / 습도: 스카이블루)를 구현해 오프라인·로컬·배포 환경 모두에서 안정적으로 렌더링됩니다.

---

## 5. 1602 LCD 원격 메시지 기능 구현

웹 브라우저에서 입력한 텍스트를 실제 1602 LCD(16칸 × 2줄)에 즉시 출력하는 양방향 시연 기능을 추가했습니다.

### 5.1 주요 기능
- **6가지 기본 프리셋 버튼** (클릭 시 입력창과 16×2 미리보기에 즉시 반영):
  - `🚪 부재중` (`AWAY FROM DESK` / `BE RIGHT BACK`)
  - `📚 공부 집중` (`FOCUS TIME!` / `YOU CAN DO IT!`)
  - `🔥 동기부여` (`NEVER GIVE UP!` / `KEEP GOING :)`)
  - `🎓 수업 중` (`IN CLASS NOW` / `PLEASE WAIT`)
  - `☕ 휴식 중` (`BREAK TIME` / `TAKE A REST`)
  - `👋 시연 인사` (`HELLO PROF!` / `ESP8266 READY`)
- **직접 입력 & 실시간 16×2 LCD 미리보기**: 1602 LCD 내장 폰트 특성에 맞춰 출력 가능한 ASCII(영문·숫자·기호)만 필터링해 깨짐을 방지합니다.
- **표시 시간 및 해제**: `10초`, `30초`, `1분`, `직접 끌 때까지 유지` 중 선택 가능하며, 시간 만료 시 자동 복귀하거나 웹 **`메시지 끄기`** 버튼 또는 보드 **`FLASH` 버튼**으로 즉시 시계 화면으로 돌아옵니다.
- **내장 웹 UI(`web_ui.h`) 동기화**: `index.html`과 `web_ui.h`를 동기화해 보드 IP(`http://<IP>`)로 직접 접속해도 동일한 최신 화면을 제공합니다.

### 5.2 LCD 메시지 REST API
- `POST /api/lcd/message` : `line1`, `line2`, `duration`(초, `0`은 유지) 전달 시 짧은 확인 비프음 1회와 함께 LCD 출력
- `POST /api/lcd/clear` : 메시지 즉시 종료 및 시계·온습도 화면 복귀

### 5.3 다중 알람(최대 6개) 및 부저 소리 모드 4단계 고도화
- **다중 알람 (`EEPROM_SIZE = 64`, `EEPROM_MAGIC = 0xA6`)**: 단일 알람 구조를 스마트폰 알람 앱 형태의 최대 6개 목록으로 확장해 추가(`POST /api/alarm/add`), 개별 ON/OFF(`POST /api/alarm/toggle`), 삭제(`POST /api/alarm/delete`)를 모두 EEPROM에 영구 저장합니다.
- **부저 소리 모드 4단계 (`POST /api/alarm/settings`)**: 능동 부저(`SM-1205C`)의 물리적 특성을 고려해 소리 깨짐 없이 체감 강도를 조절할 수 있도록 `무음(화면만) / 약하게(50ms×1회) / 보통(90ms×2회) / 강하게(90ms×3회)` 모드를 추가했습니다.

---

## 6. GitHub 연동 및 Vercel 웹 배포

로컬 PC의 `index.html` 파일 없이도 교수님 PC·스마트폰·학교 실습실 어디서나 접속할 수 있도록 GitHub 저장소와 Vercel을 연동해 웹 대시보드를 배포했습니다.

### 6.1 배포 구성 및 파일 역할
- **배포 주소**: https://digitalclock-azure.vercel.app/
- **GitHub 저장소**: https://github.com/ktaeho123/digital_Clock (`main` 브랜치 푸시 시 Vercel 자동 재배포)
- **`api/config.js` (Vercel Serverless Function)**:
  - 별도 프론트엔드 빌드 도구(Node.js/Vite) 설치 없이 정적 `index.html`을 그대로 배포하면서도, Vercel 서버 환경 변수(`VITE_SUPABASE_URL`, `VITE_SUPABASE_ANON_KEY`)를 안전하게 읽어 브라우저에 전달하는 경량 API 엔드포인트(`/api/config`)를 구성했습니다.
- **`vercel.json`**: 깔끔한 URL 라우팅(`cleanUrls: true`) 설정을 적용했습니다.
- **바로가기 파일**: 프로젝트 폴더에 `디지털시계_웹열기.url`을 생성해 Windows 탐색기에서도 바로 배포 주소로 접속할 수 있게 했습니다.

### 6.2 환경 변수 및 보안 처리
- 로컬 전용 키 파일(`secrets.h`, `supabase_config.js`)은 `.gitignore`로 GitHub 업로드를 원천 차단했습니다.
- Vercel 프로젝트 설정(`Settings → Environment Variables`)에 아래 두 변수를 등록해 코드와 키를 완전히 분리했습니다.
  - `VITE_SUPABASE_URL` : Supabase 프로젝트 URL (`https://...supabase.co`)
  - `VITE_SUPABASE_ANON_KEY` : RLS로 보호되는 `Publishable key` (`sb_publishable_...`) *(관리자 권한의 `Secret key`는 일절 사용하지 않음)*

### 6.3 배포 주소 동작 방식 (외부망 vs 같은 Wi-Fi)
- **외부망(LTE/5G, 다른 Wi-Fi)**: Supabase DB를 통해 현재 시각, 온습도, 실내 쾌적도, 온습도 변화 그래프 및 최고/최저 통계를 실시간으로 조회합니다.
- **같은 Wi-Fi(집 / 학교 `403CLASS`)**: HTTPS 페이지의 Mixed Content 보안을 우회해 0.05초 즉각 반응을 사용할 수 있도록, Supabase에서 받은 최신 보드 IP가 자동 연결된 **`⚡ 로컬 직통 제어 열기 (현재 IP)`** 원클릭 버튼을 표시합니다. 클릭 시 보드 내장 웹 UI(`http://<최신IP>`)가 새 탭으로 열려 알람·타이머·스톱워치·LCD 원격 메시지를 즉시 제어할 수 있습니다.

---

## 7. 트러블슈팅 및 안정화 기록

| 문제 현상 | 원인 분석 | 해결 방법 |
|---|---|---|
| **웹 `index.html` `연결 끊김`** | 공유기 DHCP가 보드 IP를 `192.168.45.176` → `192.168.45.73`으로 변경 | Supabase `clock_state`에 최신 IP 자동 보고 및 웹 자동 발견·직통 가속 적용 |
| **HTTPS `HTTP -11 (read Timeout)` 및 버튼 지연** | BearSSL에서 만료된 Keep-Alive 소켓 재사용(`setReuse(true)`) + 512B 송신 버퍼 부족으로 3.5초 대기 발생 | `setReuse(false)` + `TX 1024B` 버퍼 확장 + `FLASH` 버튼 하드웨어 인터럽트(`attachInterrupt`) 적용 |
| **보드 반복 재부팅 (`Reset: Software Watchdog`)** | 80MHz 클럭에서 빈번한 BearSSL 핸드셰이크가 3.2초 Soft WDT 초과 + 4KB 스택에 `WiFiClientSecure` 및 `reqBody[960]` 할당 | CPU **160 MHz**(`xtal=160`) 빌드, 버퍼 `static`/객체 힙(`unique_ptr`) 이동, POST 구간 `wdtDisable()/wdtEnable(WDTO_8S)`, `WiFi.setOutputPower(17.5)`, 부저 동작 중 HTTPS 보류 → **45초 스트레스 테스트 재부팅 0회·오류 0회·힙 38KB 고정** 확인 |
| **웹 시계 3초 점프 표시** | 클라우드 폴링 주기(3초)마다 서버 문자열만 덮어씀 | 브라우저에서 `performance.now()` 기반 1초 부드러운 보간 및 `updatedAt` 지연 보정 적용 |
| **로컬 반응 속도 최적화** | 2.5초마다 HTTPS 통신 시 간헐적 로컬 응답 지연 발생 | Supabase 보고를 부팅 직후 1회 + 30초 주기로 경량화하고, 같은 Wi-Fi에서는 로컬 직통(`0.05초`)으로 동작하도록 역할 분리 |
