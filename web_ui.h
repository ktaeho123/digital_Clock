#pragma once
#include <pgmspace.h>

const char WEB_UI_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>ESP8266 디지털 시계</title>
  <style>
    :root {
      --bg: #0f172a;
      --card: #1e293b;
      --card-border: #334155;
      --text: #f8fafc;
      --muted: #94a3b8;
      --accent: #38bdf8;
      --accent-hover: #0ea5e9;
      --danger: #ef4444;
      --success: #22c55e;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Noto Sans KR", sans-serif;
      background: linear-gradient(135deg, #0f172a 0%, #1e1b4b 100%);
      color: var(--text);
      min-height: 100vh;
      display: flex;
      justify-content: center;
      align-items: center;
      padding: 24px;
    }
    .container {
      width: 100%;
      max-width: 540px;
      display: flex;
      flex-direction: column;
      gap: 18px;
    }
    .card {
      background: rgba(30, 41, 59, 0.92);
      border: 1px solid var(--card-border);
      border-radius: 22px;
      padding: 28px;
      box-shadow: 0 16px 36px rgba(0, 0, 0, 0.38);
    }
    .header {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin-bottom: 16px;
    }
    .title { font-size: 1.2rem; font-weight: 700; color: var(--accent); }
    .badge {
      font-size: 0.85rem;
      padding: 5px 12px;
      border-radius: 999px;
      background: rgba(34, 197, 94, 0.18);
      color: #86efac;
      border: 1px solid rgba(34, 197, 94, 0.35);
      font-weight: 600;
    }
    .badge.offline {
      background: rgba(239, 68, 68, 0.18);
      color: #fca5a5;
      border-color: rgba(239, 68, 68, 0.35);
    }
    .badge.warn {
      background: rgba(245, 158, 11, 0.18);
      color: #fcd34d;
      border-color: rgba(245, 158, 11, 0.35);
    }

    /* 메인 시계 & 온습도 (확대) */
    .clock-time {
      font-size: 4.2rem;
      font-weight: 800;
      letter-spacing: 3px;
      text-align: center;
      font-variant-numeric: tabular-nums;
      margin: 10px 0 8px;
      line-height: 1.1;
    }
    .clock-date {
      text-align: center;
      color: var(--muted);
      font-size: 1.08rem;
      margin-bottom: 22px;
    }
    .sensors {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 14px;
    }
    .sensor-box {
      background: rgba(15, 23, 42, 0.65);
      border: 1px solid var(--card-border);
      border-radius: 16px;
      padding: 18px 14px;
      text-align: center;
    }
    .sensor-label { font-size: 0.9rem; color: var(--muted); margin-bottom: 6px; }
    .sensor-val { font-size: 1.7rem; font-weight: 800; }

    /* 홈 하단 기능 메뉴 버튼 (2x2 그리드) */
    .nav-grid {
      display: grid;
      grid-template-columns: repeat(2, 1fr);
      gap: 12px;
    }
    .nav-btn {
      background: rgba(30, 41, 59, 0.92);
      border: 1px solid var(--card-border);
      border-radius: 18px;
      padding: 20px 16px;
      color: var(--text);
      font-size: 1.08rem;
      font-weight: 700;
      cursor: pointer;
      display: flex;
      flex-direction: column;
      align-items: center;
      gap: 8px;
      box-shadow: 0 10px 24px rgba(0, 0, 0, 0.28);
      transition: transform 0.12s, border-color 0.2s, background 0.2s;
    }
    .nav-btn:hover {
      border-color: var(--accent);
      background: rgba(30, 41, 59, 1);
      transform: translateY(-2px);
    }
    .nav-btn:active { transform: scale(0.98); }
    .nav-icon { font-size: 1.75rem; line-height: 1; }
    .nav-sub { font-size: 0.8rem; color: var(--muted); font-weight: 500; }

    /* 서브 화면 상단 뒤로가기 바 */
    .sub-bar {
      display: flex;
      justify-content: space-between;
      align-items: center;
      gap: 10px;
    }
    .back-btn {
      background: rgba(30, 41, 59, 0.92);
      border: 1px solid var(--card-border);
      color: var(--text);
      border-radius: 12px;
      padding: 10px 16px;
      font-size: 0.92rem;
      font-weight: 700;
      cursor: pointer;
      transition: border-color 0.2s, background 0.2s;
    }
    .back-btn:hover {
      border-color: var(--accent);
      background: #334155;
    }
    .mini-clock {
      font-size: 0.95rem;
      font-weight: 700;
      color: var(--muted);
      font-variant-numeric: tabular-nums;
    }

    /* 화면 전환 */
    .view { display: none; flex-direction: column; gap: 18px; }
    .view.active { display: flex; }

    /* 알람/타이머 울림 배너 */
    .ringing-banner {
      display: none;
      background: linear-gradient(135deg, #b91c1c, #ef4444);
      border-radius: 20px;
      padding: 22px;
      text-align: center;
      animation: pulse 1s infinite alternate;
      box-shadow: 0 0 24px rgba(239, 68, 68, 0.55);
    }
    .ringing-banner.active { display: block; }
    .ringing-banner h2 { font-size: 1.3rem; margin-bottom: 12px; }
    @keyframes pulse { from { transform: scale(1); } to { transform: scale(1.02); } }

    /* 로컬 file:// 접속용 IP 설정 바 */
    .local-connect {
      display: none;
      gap: 10px;
      align-items: center;
      flex-wrap: wrap;
      padding: 20px 24px;
    }
    .local-connect.show { display: flex; }
    .local-connect input {
      flex: 1;
      min-width: 180px;
      padding: 12px 14px;
      border-radius: 12px;
      border: 1px solid var(--card-border);
      background: #0f172a;
      color: var(--text);
      font-size: 0.98rem;
    }

    /* 알람 & 타이머 폼 */
    .section-title { font-size: 1.2rem; font-weight: 700; margin-bottom: 16px; }
    .row {
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 12px 0;
      border-bottom: 1px solid rgba(51, 65, 85, 0.6);
    }
    .row:last-of-type { border-bottom: none; }
    label { font-size: 1rem; color: #e2e8f0; }

    input[type="time"] {
      background: #0f172a;
      color: var(--text);
      border: 1px solid var(--card-border);
      border-radius: 12px;
      padding: 10px 14px;
      font-size: 1.2rem;
      font-weight: 700;
      color-scheme: dark;
    }

    /* 토글 스위치 */
    .switch { position: relative; display: inline-block; width: 52px; height: 30px; }
    .switch input { opacity: 0; width: 0; height: 0; }
    .slider {
      position: absolute; cursor: pointer; inset: 0; background-color: #475569;
      transition: 0.25s; border-radius: 999px;
    }
    .slider:before {
      position: absolute; content: ""; height: 22px; width: 22px; left: 4px; bottom: 4px;
      background-color: white; transition: 0.25s; border-radius: 50%;
    }
    input:checked + .slider { background-color: var(--accent); }
    input:checked + .slider:before { transform: translateX(22px); }

    /* 타이머 */
    .timer-display {
      font-size: 3rem;
      font-weight: 800;
      letter-spacing: 3px;
      text-align: center;
      font-variant-numeric: tabular-nums;
      margin: 8px 0 18px;
      color: var(--accent);
    }
    .timer-inputs {
      display: grid;
      grid-template-columns: 1fr 1fr 1fr;
      gap: 10px;
      margin-bottom: 16px;
    }
    .timer-field {
      background: rgba(15, 23, 42, 0.65);
      border: 1px solid var(--card-border);
      border-radius: 14px;
      padding: 10px;
      text-align: center;
    }
    .timer-field label {
      display: block;
      font-size: 0.8rem;
      color: var(--muted);
      margin-bottom: 4px;
    }
    .timer-field input {
      width: 100%;
      background: transparent;
      border: none;
      color: var(--text);
      text-align: center;
      font-size: 1.4rem;
      font-weight: 700;
      outline: none;
    }

    .btn-group { display: flex; flex-direction: column; gap: 10px; margin-top: 14px; }
    .btn-row { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
    .btn-row-3 { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 10px; }
    button {
      border: none;
      border-radius: 14px;
      padding: 14px 16px;
      font-size: 1rem;
      font-weight: 700;
      cursor: pointer;
      transition: background 0.2s, transform 0.1s;
      color: white;
    }
    button:active { transform: scale(0.98); }
    .btn-primary { background: var(--accent); color: #0f172a; }
    .btn-primary:hover { background: var(--accent-hover); color: #fff; }
    .btn-secondary { background: #334155; color: #f8fafc; }
    .btn-secondary:hover { background: #475569; }
    .btn-danger { background: #ffffff; color: #b91c1c; width: 100%; font-size: 1.08rem; }
    .btn-danger:hover { background: #fee2e2; }

    .toast {
      text-align: center;
      font-size: 0.9rem;
      color: #86efac;
      min-height: 22px;
      margin-top: 12px;
    }
    .toast.err { color: #fca5a5; }
    .footer-note {
      text-align: center;
      font-size: 0.82rem;
      color: var(--muted);
      line-height: 1.55;
    }
    .lap-box {
      margin-top: 14px;
      background: rgba(15, 23, 42, 0.55);
      border: 1px solid var(--card-border);
      border-radius: 14px;
      padding: 12px 14px;
      max-height: 210px;
      overflow-y: auto;
    }
    .lap-header {
      display: flex;
      justify-content: space-between;
      font-size: 0.8rem;
      color: var(--muted);
      padding-bottom: 6px;
      margin-bottom: 6px;
      border-bottom: 1px solid rgba(51, 65, 85, 0.7);
    }
    .lap-item {
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 6px 0;
      font-size: 0.92rem;
      font-variant-numeric: tabular-nums;
      border-bottom: 1px solid rgba(51, 65, 85, 0.35);
    }
    .lap-item:last-child { border-bottom: none; }
    .lap-num { color: var(--accent); font-weight: 700; min-width: 48px; }
    .lap-diff { color: var(--muted); font-size: 0.85rem; }
    .lap-total { font-weight: 700; }
    .lap-empty { text-align: center; font-size: 0.85rem; color: var(--muted); padding: 8px 0; }

    @media (max-width: 460px) {
      .card { padding: 20px; }
      .clock-time { font-size: 3.1rem; }
      .timer-display { font-size: 2.3rem; }
    }
    .comfort-bar {
      margin-top: 12px;
      padding: 10px 14px;
      border-radius: 12px;
      background: rgba(15, 23, 42, 0.55);
      border: 1px solid var(--card-border);
      display: flex;
      justify-content: space-between;
      align-items: center;
      font-size: 0.88rem;
      color: var(--muted);
    }
    .comfort-val { font-weight: 700; color: #e2e8f0; }
    .range-tabs {
      display: flex;
      gap: 8px;
      margin-bottom: 14px;
    }
    .range-btn {
      flex: 1;
      padding: 9px 10px;
      border-radius: 10px;
      border: 1px solid var(--card-border);
      background: rgba(15, 23, 42, 0.65);
      color: var(--muted);
      font-size: 0.88rem;
      font-weight: 700;
      cursor: pointer;
    }
    .range-btn.active {
      background: rgba(56, 189, 248, 0.2);
      border-color: var(--accent);
      color: #e0f2fe;
    }
    .stat-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 10px;
      margin-bottom: 16px;
    }
    .stat-card {
      background: rgba(15, 23, 42, 0.65);
      border: 1px solid var(--card-border);
      border-radius: 14px;
      padding: 12px 14px;
    }
    .stat-label { font-size: 0.8rem; color: var(--muted); margin-bottom: 4px; }
    .stat-val { font-size: 1.05rem; font-weight: 700; color: var(--text); }
    .chart-wrap {
      background: rgba(15, 23, 42, 0.72);
      border: 1px solid var(--card-border);
      border-radius: 16px;
      padding: 14px 10px 10px;
      margin-bottom: 14px;
    }
    .chart-legend {
      display: flex;
      justify-content: space-between;
      align-items: center;
      font-size: 0.8rem;
      color: var(--muted);
      padding: 0 6px 8px;
    }
    .legend-dot {
      display: inline-block;
      width: 9px;
      height: 9px;
      border-radius: 50%;
      margin-right: 5px;
      vertical-align: middle;
    }
    .log-list {
      max-height: 190px;
      overflow-y: auto;
      background: rgba(15, 23, 42, 0.55);
      border: 1px solid var(--card-border);
      border-radius: 14px;
      padding: 8px 12px;
      font-size: 0.86rem;
    }
    .log-row {
      display: flex;
      justify-content: space-between;
      padding: 7px 2px;
      border-bottom: 1px solid rgba(51, 65, 85, 0.5);
      font-variant-numeric: tabular-nums;
    }
    .log-row:last-child { border-bottom: none; }
    .nav-btn.wide {
      grid-column: 1 / -1;
      flex-direction: row;
      justify-content: center;
      padding: 16px 18px;
      gap: 10px;
    }
    .lcd-preview {
      background: linear-gradient(180deg, #064e3b 0%, #065f46 100%);
      border: 2px solid #10b981;
      border-radius: 12px;
      padding: 14px 16px;
      margin-bottom: 14px;
      font-family: "Consolas", "Courier New", monospace;
      font-size: 1.25rem;
      font-weight: 700;
      letter-spacing: 2px;
      color: #a7f3d0;
      text-shadow: 0 0 8px rgba(167, 243, 208, 0.5);
      line-height: 1.6;
      text-align: center;
      white-space: pre;
      overflow: hidden;
    }
    .preset-grid {
      display: grid;
      grid-template-columns: repeat(2, 1fr);
      gap: 8px;
      margin-bottom: 14px;
    }
    .preset-btn {
      padding: 10px 10px;
      border-radius: 11px;
      border: 1px solid var(--card-border);
      background: rgba(15, 23, 42, 0.65);
      color: #e2e8f0;
      font-size: 0.86rem;
      font-weight: 700;
      cursor: pointer;
      text-align: left;
    }
    .preset-btn:hover {
      border-color: var(--accent);
      background: rgba(56, 189, 248, 0.14);
    }
    .preset-sub {
      display: block;
      font-size: 0.72rem;
      font-weight: 500;
      color: var(--muted);
      margin-top: 2px;
    }
    .lcd-input {
      width: 100%;
      background: #0f172a;
      border: 1px solid var(--card-border);
      border-radius: 10px;
      padding: 10px 12px;
      color: var(--text);
      font-family: "Consolas", "Courier New", monospace;
      font-size: 0.98rem;
      margin-bottom: 8px;
    }
    .lcd-select {
      width: 100%;
      background: #0f172a;
      border: 1px solid var(--card-border);
      border-radius: 10px;
      padding: 10px 12px;
      color: var(--text);
      font-size: 0.92rem;
      margin-bottom: 12px;
    }
    .alarm-add-bar {
      display: flex;
      gap: 8px;
      align-items: center;
      margin-bottom: 14px;
    }
    .alarm-add-bar input[type="time"] {
      flex: 1;
      min-width: 0;
    }
    .alarm-list {
      display: flex;
      flex-direction: column;
      gap: 10px;
      margin-bottom: 18px;
    }
    .alarm-item {
      display: flex;
      align-items: center;
      justify-content: space-between;
      background: rgba(15, 23, 42, 0.72);
      border: 1px solid var(--card-border);
      border-radius: 14px;
      padding: 12px 14px;
      gap: 10px;
    }
    .alarm-item.off .alarm-item-time {
      color: var(--muted);
    }
    .alarm-item-time {
      font-size: 1.55rem;
      font-weight: 800;
      font-variant-numeric: tabular-nums;
      letter-spacing: 1px;
    }
    .alarm-item-actions {
      display: flex;
      align-items: center;
      gap: 10px;
    }
    .alarm-del-btn {
      background: rgba(239, 68, 68, 0.16);
      border: 1px solid rgba(239, 68, 68, 0.4);
      color: #fca5a5;
      border-radius: 9px;
      padding: 6px 10px;
      font-size: 0.82rem;
      font-weight: 700;
      cursor: pointer;
    }
    .alarm-del-btn:hover {
      background: rgba(239, 68, 68, 0.3);
    }
    .alarm-empty {
      text-align: center;
      color: var(--muted);
      font-size: 0.88rem;
      padding: 18px 10px;
      background: rgba(15, 23, 42, 0.45);
      border: 1px dashed var(--card-border);
      border-radius: 14px;
    }
    .divider {
      height: 1px;
      background: var(--card-border);
      margin: 14px 0;
    }
    .help-section {
      background: rgba(15, 23, 42, 0.58);
      border: 1px solid var(--card-border);
      border-radius: 14px;
      padding: 14px 16px;
      margin-bottom: 12px;
    }
    .help-section:last-child { margin-bottom: 0; }
    .help-heading {
      font-size: 0.98rem;
      font-weight: 700;
      color: var(--accent);
      margin-bottom: 8px;
    }
    .help-list {
      list-style: none;
      display: flex;
      flex-direction: column;
      gap: 6px;
      font-size: 0.88rem;
      color: #e2e8f0;
      line-height: 1.55;
    }
    .help-list li {
      padding-left: 14px;
      position: relative;
    }
    .help-list li::before {
      content: "•";
      position: absolute;
      left: 0;
      color: var(--accent);
      font-weight: 700;
    }
    .help-table {
      width: 100%;
      border-collapse: collapse;
      font-size: 0.84rem;
      margin-top: 4px;
    }
    .help-table th, .help-table td {
      border-bottom: 1px solid rgba(51, 65, 85, 0.65);
      padding: 7px 6px;
      text-align: left;
      line-height: 1.45;
    }
    .help-table th {
      color: var(--muted);
      font-weight: 700;
    }
    .help-table tr:last-child td { border-bottom: none; }
  </style>
</head>
<body>
  <div class="container">
    <!-- 알람/타이머 울림 시 모든 화면 상단에 표시 -->
    <div id="ringingBanner" class="ringing-banner">
      <h2 id="ringingTitle">🔔 알람이 울리고 있습니다!</h2>
      <button class="btn-danger" onclick="stopRinging()">알람 끄기 (STOP)</button>
    </div>

    <!-- [화면 1] 기본 홈 화면: 네트워크 연결 + 시계/온습도 + 기능 선택 버튼 -->
    <div id="view-home" class="view active">
      <!-- 로컬 file:// 직접 열기 지원 -->
      <div id="localConnectCard" class="card local-connect">
        <div style="width:100%;font-size:0.88rem;color:#94a3b8;line-height:1.5;">
          로컬 HTML로 열었습니다. ESP8266 시계 IP 주소를 입력하세요.<br />
          (예: <strong style="color:#e2e8f0;">10.74.252.151</strong> 또는 mDNS 지원 환경에서 <strong style="color:#e2e8f0;">clock.local</strong> 입력 가능)
        </div>
        <input id="deviceIpInput" type="text" placeholder="예: 10.74.252.151 또는 clock.local" />
        <button class="btn-primary" style="padding:12px 18px;" onclick="saveDeviceIp()">연결</button>
      </div>

      <!-- 실시간 시계 및 온습도 -->
      <div class="card">
        <div class="header">
          <span class="title">ESP8266 디지털 시계</span>
          <span id="connBadge" class="badge">연결 중...</span>
        </div>
        <div id="clockTime" class="clock-time">--:--:--</div>
        <div id="clockDate" class="clock-date">날짜 불러오는 중...</div>
        <div id="directLinkWrap" style="display:none;text-align:center;margin:-10px 0 18px;">
          <a id="directLinkBtn" href="#" target="_blank" rel="noopener" style="display:inline-block;padding:8px 16px;border-radius:999px;background:rgba(56,189,248,0.16);border:1px solid rgba(56,189,248,0.45);color:#7dd3fc;font-size:0.86rem;font-weight:700;text-decoration:none;">⚡ 로컬 직통 제어 열기</a>
        </div>
        <div class="sensors">
          <div class="sensor-box">
            <div class="sensor-label">현재 온도</div>
            <div id="tempVal" class="sensor-val">--.- °C</div>
          </div>
          <div class="sensor-box">
            <div class="sensor-label">현재 습도</div>
            <div id="humiVal" class="sensor-val">-- %</div>
          </div>
        </div>
        <div class="comfort-bar">
          <span>실내 환경 상태</span>
          <span id="comfortVal" class="comfort-val">측정 중...</span>
        </div>
      </div>

      <!-- 기능 화면 이동 버튼 -->
      <div class="nav-grid">
        <button class="nav-btn" onclick="switchView('alarm')">
          <span class="nav-icon">⏰</span>
          <span>알람 설정</span>
          <span id="navAlarmSub" class="nav-sub">OFF</span>
        </button>
        <button class="nav-btn" onclick="switchView('timer')">
          <span class="nav-icon">⏱️</span>
          <span>타이머</span>
          <span id="navTimerSub" class="nav-sub">대기 중</span>
        </button>
        <button class="nav-btn" onclick="switchView('stopwatch')">
          <span class="nav-icon">⏲️</span>
          <span>스톱워치</span>
          <span id="navSwSub" class="nav-sub">대기 중</span>
        </button>
        <button class="nav-btn" onclick="switchView('history')">
          <span class="nav-icon">📈</span>
          <span>온습도 기록</span>
          <span id="navHistSub" class="nav-sub">그래프 · 통계</span>
        </button>
        <button class="nav-btn wide" onclick="switchView('lcdmsg')">
          <span class="nav-icon" style="font-size:1.4rem;">💬</span>
          <span>LCD 원격 메시지 띄우기</span>
          <span id="navLcdSub" class="nav-sub" style="margin-left:auto;">프리셋 · 직접 입력</span>
        </button>
        <button class="nav-btn wide" onclick="switchView('help')">
          <span class="nav-icon" style="font-size:1.4rem;">❓</span>
          <span>사용 설명 도움말</span>
          <span class="nav-sub" style="margin-left:auto;">기능 안내 · 버튼 조작법</span>
        </button>
      </div>
    </div>

    <!-- [화면 2] 알람 설정 화면 -->
    <div id="view-alarm" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockAlarm" class="mini-clock">--:--:--</span>
      </div>

      <div class="card">
        <div class="header" style="margin-bottom:12px;">
          <span class="section-title" style="margin-bottom:0;">⏰ 알람 목록</span>
          <span id="alarmCountBadge" class="badge">0 / 6</span>
        </div>

        <div class="alarm-add-bar">
          <input type="time" id="alarmTime" value="07:00" />
          <button class="btn-primary" style="padding:11px 16px;white-space:nowrap;" onclick="addAlarm()">+ 알람 추가</button>
        </div>

        <div id="alarmList" class="alarm-list">
          <div class="alarm-empty">알람 목록을 불러오는 중...</div>
        </div>

        <div class="divider"></div>

        <div class="row">
          <label for="hourlyChime">매시 정각 시보 알림</label>
          <label class="switch">
            <input type="checkbox" id="hourlyChime" checked onchange="saveSoundSettings()" />
            <span class="slider"></span>
          </label>
        </div>

        <div class="row">
          <label for="buzzerMode">부저 소리 모드</label>
          <select id="buzzerMode" class="lcd-select" style="width:auto;margin-bottom:0;padding:8px 10px;" onchange="saveSoundSettings()">
            <option value="0">무음 (화면만)</option>
            <option value="1">약하게 (짧은 1회)</option>
            <option value="2" selected>보통 (기본 2회)</option>
            <option value="3">강하게 (빠른 3회)</option>
          </select>
        </div>

        <div class="btn-group">
          <div class="btn-row">
            <button class="btn-secondary" onclick="setOneMinuteLater()">+1분 뒤 테스트</button>
            <button class="btn-secondary" onclick="testBuzzer()">부저 테스트</button>
          </div>
        </div>

        <div id="toast" class="toast"></div>
      </div>

      <div class="footer-note">보드 내장 FLASH 버튼을 눌러도 알람을 끌 수 있습니다.</div>
    </div>

    <!-- [화면 3] 타이머 화면 -->
    <div id="view-timer" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockTimer" class="mini-clock">--:--:--</span>
      </div>

      <div class="card">
        <div class="header" style="margin-bottom:8px;">
          <span class="section-title" style="margin-bottom:0;">⏱️ 타이머</span>
          <span id="timerBadge" class="badge">대기 중</span>
        </div>

        <div id="timerDisplay" class="timer-display">00 : 00 : 00</div>

        <div class="timer-inputs">
          <div class="timer-field">
            <label for="timerH">시 (0~99)</label>
            <input type="number" id="timerH" min="0" max="99" value="0" />
          </div>
          <div class="timer-field">
            <label for="timerM">분 (0~59)</label>
            <input type="number" id="timerM" min="0" max="59" value="1" />
          </div>
          <div class="timer-field">
            <label for="timerS">초 (0~59)</label>
            <input type="number" id="timerS" min="0" max="59" value="0" />
          </div>
        </div>

        <div class="btn-group" style="margin-top:8px;">
          <div class="btn-row">
            <button class="btn-primary" onclick="setTimer()">시간 설정</button>
            <button id="timerStartBtn" class="btn-primary" onclick="startTimer()">바로 시작</button>
          </div>
          <div class="btn-row">
            <button class="btn-secondary" onclick="pauseTimer()">정지</button>
            <button class="btn-secondary" onclick="resetTimer()">초기화</button>
          </div>
        </div>

        <div id="timerToast" class="toast"></div>
      </div>

      <div class="footer-note">
        FLASH 짧게: 타이머 시작·정지·재개 / 알람 끄기<br />
        FLASH 2초 길게: 타이머 초기화 (Wi-Fi 유지)
      </div>
    </div>

    <!-- [화면 4] 스톱워치 화면 -->
    <div id="view-stopwatch" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockSw" class="mini-clock">--:--:--</span>
      </div>

      <div class="card">
        <div class="header" style="margin-bottom:8px;">
          <span class="section-title" style="margin-bottom:0;">⏲️ 스톱워치</span>
          <span id="swBadge" class="badge">대기 중</span>
        </div>

        <div id="swDisplay" class="timer-display">00:00:00.00</div>

        <div class="btn-group" style="margin-top:8px;">
          <div class="btn-row-3">
            <button class="btn-primary" onclick="readyStopwatch()">시작 대기</button>
            <button id="swToggleBtn" class="btn-primary" onclick="toggleStopwatch()">시작/정지</button>
            <button class="btn-secondary" onclick="resetStopwatch()">초기화</button>
          </div>
          <button class="btn-secondary" onclick="recordLap()">🏁 랩타임 기록</button>
        </div>

        <div class="lap-box">
          <div class="lap-header">
            <span>랩</span>
            <span>구간</span>
            <span>누적 시간</span>
          </div>
          <div id="swLapList" class="lap-empty">기록된 랩타임이 없습니다.</div>
        </div>

        <div id="swToast" class="toast"></div>
      </div>

      <div class="footer-note">
        FLASH 짧게: 스톱워치 시작 / 정지(정지 시 랩타임 자동 기록)<br />
        FLASH 2초 길게: 스톱워치 및 랩타임 초기화 (Wi-Fi 유지)
      </div>
    </div>

    <!-- [화면 5] 온습도 변화 그래프 및 기록 (Supabase) -->
    <div id="view-history" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockHist" class="mini-clock">--:--:--</span>
      </div>

      <div class="card">
        <div class="header" style="margin-bottom:12px;">
          <span class="section-title" style="margin-bottom:0;">📈 온습도 기록 & 그래프</span>
          <span id="histCountBadge" class="badge">0건</span>
        </div>

        <div class="range-tabs">
          <button id="rangeBtn1" class="range-btn active" onclick="loadSensorHistory(1)">최근 1시간</button>
          <button id="rangeBtn6" class="range-btn" onclick="loadSensorHistory(6)">최근 6시간</button>
          <button id="rangeBtn24" class="range-btn" onclick="loadSensorHistory(24)">최근 24시간</button>
        </div>

        <div class="stat-grid">
          <div class="stat-card">
            <div class="stat-label">최고 / 최저 온도</div>
            <div id="statTempRange" class="stat-val">--.- / --.- °C</div>
          </div>
          <div class="stat-card">
            <div class="stat-label">최고 / 최저 습도</div>
            <div id="statHumiRange" class="stat-val">-- / -- %</div>
          </div>
          <div class="stat-card">
            <div class="stat-label">평균 온도 / 습도</div>
            <div id="statAvg" class="stat-val">--.- °C · -- %</div>
          </div>
          <div class="stat-card">
            <div class="stat-label">실내 쾌적도</div>
            <div id="statComfort" class="stat-val">측정 중...</div>
          </div>
        </div>

        <div class="chart-wrap">
          <div class="chart-legend">
            <span>
              <span class="legend-dot" style="background:#fb7185;"></span>온도(°C)
              &nbsp;&nbsp;
              <span class="legend-dot" style="background:#38bdf8;"></span>습도(%)
            </span>
            <button onclick="loadSensorHistory(currentHistHours)" style="background:none;border:none;color:#7dd3fc;font-size:0.8rem;font-weight:700;cursor:pointer;">↻ 새로고침</button>
          </div>
          <div id="chartBox" style="width:100%;min-height:190px;display:flex;align-items:center;justify-content:center;color:#94a3b8;font-size:0.88rem;">
            데이터를 불러오는 중...
          </div>
        </div>

        <div class="stat-label" style="margin-bottom:6px;">최근 기록 (Supabase 자동 저장 · 1분 간격)</div>
        <div id="histLogList" class="log-list">
          <div style="text-align:center;color:#94a3b8;padding:12px;">기록이 없습니다.</div>
        </div>
      </div>

      <div class="footer-note">
        보드가 Supabase에 30초마다 보고할 때 1분 간격으로 자동 누적됩니다 (최근 7일 보관).
      </div>
    </div>

    <!-- [화면 6] 1602 LCD 원격 메시지 띄우기 -->
    <div id="view-lcdmsg" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockLcd" class="mini-clock">--:--:--</span>
      </div>

      <div class="card">
        <div class="header" style="margin-bottom:12px;">
          <span class="section-title" style="margin-bottom:0;">💬 LCD 원격 메시지</span>
          <span id="lcdMsgBadge" class="badge">대기 중</span>
        </div>

        <div id="lcdPreview" class="lcd-preview">HELLO PROF!     
ESP8266 READY   </div>

        <div class="stat-label" style="margin-bottom:6px;">기본 프리셋 메시지 (누르면 바로 입력)</div>
        <div class="preset-grid">
          <button class="preset-btn" onclick="applyLcdPreset('AWAY FROM DESK', 'BE RIGHT BACK')">
            🚪 부재중
            <span class="preset-sub">AWAY FROM DESK</span>
          </button>
          <button class="preset-btn" onclick="applyLcdPreset('FOCUS TIME!', 'YOU CAN DO IT!')">
            📚 공부 집중
            <span class="preset-sub">FOCUS TIME!</span>
          </button>
          <button class="preset-btn" onclick="applyLcdPreset('NEVER GIVE UP!', 'KEEP GOING :)')">
            🔥 동기부여
            <span class="preset-sub">NEVER GIVE UP!</span>
          </button>
          <button class="preset-btn" onclick="applyLcdPreset('IN CLASS NOW', 'PLEASE WAIT')">
            🎓 수업 중
            <span class="preset-sub">IN CLASS NOW</span>
          </button>
          <button class="preset-btn" onclick="applyLcdPreset('BREAK TIME', 'TAKE A REST')">
            ☕ 휴식 중
            <span class="preset-sub">BREAK TIME</span>
          </button>
          <button class="preset-btn" onclick="applyLcdPreset('HELLO PROF!', 'ESP8266 READY')">
            👋 시연 인사
            <span class="preset-sub">HELLO PROF!</span>
          </button>
        </div>

        <div class="stat-label" style="margin-bottom:6px;">직접 입력 (영문 · 숫자 · 기호, 각 줄 최대 16자)</div>
        <input id="lcdLine1" class="lcd-input" type="text" maxlength="16" value="HELLO PROF!" placeholder="1번째 줄 (예: FOCUS TIME!)" oninput="updateLcdPreview()" />
        <input id="lcdLine2" class="lcd-input" type="text" maxlength="16" value="ESP8266 READY" placeholder="2번째 줄 (예: YOU CAN DO IT!)" oninput="updateLcdPreview()" />

        <div class="stat-label" style="margin-bottom:6px;">표시 시간</div>
        <select id="lcdDuration" class="lcd-select">
          <option value="10">10초 동안 표시</option>
          <option value="30" selected>30초 동안 표시</option>
          <option value="60">1분 동안 표시</option>
          <option value="0">직접 끌 때까지 유지</option>
        </select>

        <div class="btn-group">
          <div class="btn-row">
            <button class="btn-primary" onclick="sendLcdMessage()">LCD에 띄우기</button>
            <button class="btn-secondary" onclick="clearLcdMessage()">메시지 끄기</button>
          </div>
        </div>

        <div id="lcdToast" class="toast"></div>
      </div>

      <div class="footer-note">
        1602 LCD는 영문·숫자·기본 기호만 표시됩니다.<br />
        보드의 FLASH 버튼을 짧게 누르면 언제든 시계 화면으로 돌아옵니다.
      </div>
    </div>

    <!-- [화면 7] 사용 설명 도움말 -->
    <div id="view-help" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockHelp" class="mini-clock">--:--:--</span>
      </div>

      <div class="card">
        <div class="header" style="margin-bottom:14px;">
          <span class="section-title" style="margin-bottom:0;">❓ 사용 설명 도움말</span>
          <span class="badge">가이드</span>
        </div>

        <div class="help-section">
          <div class="help-heading">1. 초기 Wi-Fi 연결 및 접속 방법</div>
          <ul class="help-list">
            <li>보드는 기본적으로 <strong>2.4GHz Wi-Fi (403CLASS)</strong>에 자동 연결되며, 실패 시 <strong>DigitalClock_AP</strong> 설정 모드로 전환됩니다.</li>
            <li>외부망(LTE/5G 등)에서는 클라우드(Supabase)를 통해 실시간 상태와 온습도 그래프를 조회할 수 있습니다.</li>
            <li>보드와 같은 Wi-Fi에 연결된 경우 홈 화면의 <strong>⚡ 로컬 직통 제어 열기</strong> 버튼으로 지연 없이(약 0.05초) 즉시 제어할 수 있습니다.</li>
          </ul>
        </div>

        <div class="help-section">
          <div class="help-heading">2. 주요 기능 사용법</div>
          <ul class="help-list">
            <li><strong>⏰ 알람 설정</strong>: 최대 6개 알람을 추가·켜기/끄기·삭제할 수 있으며 보드 EEPROM에 영구 저장됩니다. 정각 시보와 부저 소리 모드(무음~강하게)도 조절 가능합니다.</li>
            <li><strong>⏱️ 타이머</strong>: 시/분/초 입력 후 <strong>시간 설정</strong>(FLASH 대기) 또는 <strong>바로 시작</strong>을 누르면 LCD가 타이머 화면으로 전환되고, 종료 시 15초간 부저가 울립니다.</li>
            <li><strong>⏲️ 스톱워치</strong>: 0.01초 단위(<code>00:00:00.00</code>)로 측정되며, 작동 중 정지하거나 <strong>🏁 랩타임 기록</strong>을 누르면 구간·누적 기록이 최대 20개까지 저장됩니다.</li>
            <li><strong>📈 온습도 기록</strong>: 1분 간격으로 누적된 온습도 변화를 최근 1시간·6시간·24시간 그래프와 통계(최고/최저/평균/쾌적도)로 확인할 수 있습니다.</li>
            <li><strong>💬 LCD 원격 메시지</strong>: 프리셋 또는 영문·숫자 직접 입력(16자×2줄)으로 1602 LCD 화면에 원하는 문구를 원격으로 띄울 수 있습니다.</li>
          </ul>
        </div>

        <div class="help-section">
          <div class="help-heading">3. 보드 내장 FLASH 버튼 조작법</div>
          <table class="help-table">
            <thead>
              <tr><th>현재 상태</th><th>짧게 누르기</th><th>2초 길게 누르기</th></tr>
            </thead>
            <tbody>
              <tr><td>알람 / 타이머 울림</td><td>부저 즉시 정지</td><td>초기화 및 시계 복귀</td></tr>
              <tr><td>타이머 대기·작동·정지</td><td>시작 → 정지 → 재개</td><td>타이머 초기화 (Wi-Fi 유지)</td></tr>
              <tr><td>스톱워치 대기·작동·정지</td><td>시작 → 정지(랩 기록) → 재개</td><td>스톱워치·랩 초기화 (Wi-Fi 유지)</td></tr>
              <tr><td>LCD 원격 메시지 표시</td><td>시계 화면으로 복귀</td><td>시계 화면으로 복귀</td></tr>
            </tbody>
          </table>
        </div>
      </div>

      <div class="footer-note">
        ESP8266 LoLin NodeMCU V3 · 1602 I2C LCD · DHT11 · SM-1205C 부저
      </div>
    </div>
  </div>

  <script src="./supabase_config.js" onerror="/* Vercel 배포 시 /api/config에서 로드 */"></script>
  <script>
    const isLocalFile = window.location.protocol === "file:";
    const isHttpsPage = window.location.protocol === "https:";
    let mode = "local"; // "supabase" | "local"
    let sbConfig = { url: "", anonKey: "", deviceId: "main" };
    let apiBase = "";
    let discoveredLocalBase = ""; // Supabase에서 자동 발견한 최신 보드 IP (같은 Wi-Fi일 때 0.05초 직통 가속)
    let localDirectOk = false;
    let localDirectFailCount = 0;
    let lastLocalProbeMs = 0;
    let statusFetching = false; // 이전 요청 완료 전 중복 폴링 방지
    let initializedForm = false;
    let currentTimerState = "idle";
    let currentAlarmRinging = false;
    let currentSwState = "idle";
    let swBaseElapsedMs = 0;
    let swSyncPerfMs = performance.now();
    // 클라우드 동기화(3초 주기) 사이에도 웹 시계·타이머가 1초마다 부드럽게 흐르도록 보간
    let clockBaseSecOfDay = null;
    let clockSyncPerfMs = performance.now();
    let clockIsOnline = false;
    let timerBaseRemainingSec = 0;
    let timerSyncPerfMs = performance.now();

    function sbHeaders() {
      const h = {
        "Content-Type": "application/json",
        apikey: sbConfig.anonKey,
      };
      if (sbConfig.anonKey.startsWith("eyJ")) {
        h.Authorization = "Bearer " + sbConfig.anonKey;
      }
      return h;
    }

    async function sbRpc(fnName, bodyObj) {
      const res = await fetch(`${sbConfig.url.replace(/\/$/, "")}/rest/v1/rpc/${fnName}`, {
        method: "POST",
        headers: sbHeaders(),
        body: JSON.stringify(bodyObj || {}),
        cache: "no-store",
      });
      if (!res.ok) throw new Error("Supabase HTTP " + res.status);
      return await res.json();
    }

    async function fetchWithTimeout(url, opts, timeoutMs) {
      const ctrl = new AbortController();
      const timer = setTimeout(() => ctrl.abort(), timeoutMs);
      try {
        return await fetch(url, { ...(opts || {}), signal: ctrl.signal, cache: "no-store" });
      } finally {
        clearTimeout(timer);
      }
    }

    async function sendCommand(cmdName, payloadObj, localPath, localBody) {
      // 1) 같은 Wi-Fi + 비-HTTPS(로컬 HTML) 환경이면 Supabase가 찾아준 최신 IP로 0.05초 직통 제어 시도
      if (!isHttpsPage && discoveredLocalBase) {
        try {
          const opts = { method: "POST" };
          if (localBody !== undefined) {
            opts.headers = { "Content-Type": "application/x-www-form-urlencoded" };
            opts.body = localBody;
          }
          const res = await fetchWithTimeout(discoveredLocalBase + localPath, opts, 2500);
          if (res.ok) {
            localDirectOk = true;
            localDirectFailCount = 0;
            setTimeout(fetchStatus, 120);
            return "local";
          }
        } catch (e) {
          // 단발성 지연으로 직통 모드를 즉시 해제하지 않음 (클라우드 백업만 수행)
        }
      }

      // 2) 외부망 / Vercel HTTPS / 직통 실패 시 자동으로 Supabase 클라우드 경유
      if (mode === "supabase") {
        await sbRpc("enqueue_clock_command", {
          p_command: cmdName,
          p_payload: payloadObj || {},
          p_device_id: sbConfig.deviceId || "main",
        });
        return "supabase";
      }
      if (isLocalFile && !apiBase) {
        throw new Error("NO_LOCAL_IP");
      }
      const opts = { method: "POST" };
      if (localBody !== undefined) {
        opts.headers = { "Content-Type": "application/x-www-form-urlencoded" };
        opts.body = localBody;
      }
      const res = await fetch(apiBase + localPath, opts);
      if (!res.ok) throw new Error("HTTP " + res.status);
      return "local";
    }

    async function initConnection() {
      // 1) 로컬 supabase_config.js 확인
      if (window.SUPABASE_CONFIG && window.SUPABASE_CONFIG.url && window.SUPABASE_CONFIG.anonKey) {
        sbConfig = {
          url: window.SUPABASE_CONFIG.url,
          anonKey: window.SUPABASE_CONFIG.anonKey,
          deviceId: window.SUPABASE_CONFIG.deviceId || "main",
        };
        mode = "supabase";
      } else if (!isLocalFile) {
        // 2) Vercel 배포 환경: /api/config 에서 환경 변수 로드
        try {
          const res = await fetch("/api/config", { cache: "no-store" });
          if (res.ok) {
            const cfg = await res.json();
            if (cfg.url && cfg.anonKey) {
              sbConfig = {
                url: cfg.url,
                anonKey: cfg.anonKey,
                deviceId: cfg.deviceId || "main",
              };
              mode = "supabase";
            }
          }
        } catch (e) {
          // ESP8266 내장 웹서버 직접 접속 환경이면 로컬 모드로 자동 유지
        }
      }

      if (mode === "supabase") {
        document.getElementById("localConnectCard").classList.remove("show");
      } else if (isLocalFile) {
        const savedIp = localStorage.getItem("esp_clock_ip") || "";
        document.getElementById("localConnectCard").classList.add("show");
        document.getElementById("deviceIpInput").value = savedIp;
        if (savedIp) {
          apiBase = "http://" + savedIp.replace(/^https?:\/\//, "").replace(/\/$/, "");
        }
      }

      await fetchStatus();
      setInterval(fetchStatus, mode === "supabase" ? 700 : 1000);
    }

    function switchView(name) {
      document.querySelectorAll(".view").forEach((el) => el.classList.remove("active"));
      const target = document.getElementById("view-" + name);
      if (target) target.classList.add("active");
      if (name === "history") {
        loadSensorHistory(currentHistHours);
      }
    }

    let currentHistHours = 1;

    function calcComfortText(temp, humi) {
      if (temp === null || temp === undefined || humi === null || humi === undefined) {
        return "측정 중...";
      }
      const t = Number(temp);
      const h = Number(humi);
      // 불쾌지수(DI) 공식 + 실내 건조도 체크
      const di = 0.81 * t + 0.01 * h * (0.99 * t - 14.3) + 46.3;
      if (h < 35) return `건조 💧 (DI ${di.toFixed(0)})`;
      if (h > 70) return `습함 🌧️ (DI ${di.toFixed(0)})`;
      if (di >= 80) return `매우 더움 🥵 (DI ${di.toFixed(0)})`;
      if (di >= 75) return `약간 더움 ☀️ (DI ${di.toFixed(0)})`;
      if (di < 65) return `선선함 🍃 (DI ${di.toFixed(0)})`;
      return `쾌적 😊 (DI ${di.toFixed(0)})`;
    }

    function formatKstShort(isoStr) {
      const d = new Date(isoStr);
      if (isNaN(d.getTime())) return "--:--";
      return d.toLocaleTimeString("ko-KR", { hour: "2-digit", minute: "2-digit", hour12: false });
    }

    function renderSensorChart(logs) {
      const box = document.getElementById("chartBox");
      if (!box) return;
      if (!Array.isArray(logs) || logs.length < 2) {
        box.innerHTML = `<div style="text-align:center;line-height:1.6;">기록이 2건 이상 쌓이면 그래프가 표시됩니다.<br/><span style="font-size:0.8rem;">(현재 ${Array.isArray(logs) ? logs.length : 0}건 · 1분마다 자동 저장)</span></div>`;
        return;
      }

      const W = 460, H = 190, padL = 38, padR = 38, padT = 16, padB = 26;
      const plotW = W - padL - padR;
      const plotH = H - padT - padB;

      const temps = logs.map((d) => Number(d.temp));
      const humis = logs.map((d) => Number(d.humi));
      let minT = Math.floor(Math.min(...temps) - 1);
      let maxT = Math.ceil(Math.max(...temps) + 1);
      if (maxT - minT < 4) { minT -= 1; maxT += 1; }
      let minH = Math.max(0, Math.floor(Math.min(...humis) - 5));
      let maxH = Math.min(100, Math.ceil(Math.max(...humis) + 5));
      if (maxH - minH < 10) { minH = Math.max(0, minH - 5); maxH = Math.min(100, maxH + 5); }

      const xAt = (i) => padL + (plotW * i) / (logs.length - 1);
      const yTemp = (v) => padT + plotH * (1 - (v - minT) / (maxT - minT));
      const yHumi = (v) => padT + plotH * (1 - (v - minH) / (maxH - minH));

      const tempPts = logs.map((d, i) => `${xAt(i).toFixed(1)},${yTemp(Number(d.temp)).toFixed(1)}`).join(" ");
      const humiPts = logs.map((d, i) => `${xAt(i).toFixed(1)},${yHumi(Number(d.humi)).toFixed(1)}`).join(" ");

      let grid = "";
      for (let g = 0; g <= 3; g++) {
        const y = padT + (plotH * g) / 3;
        const tv = (maxT - ((maxT - minT) * g) / 3).toFixed(1);
        const hv = Math.round(maxH - ((maxH - minH) * g) / 3);
        grid += `<line x1="${padL}" y1="${y}" x2="${W - padR}" y2="${y}" stroke="#334155" stroke-dasharray="3 3" stroke-width="1"/>`;
        grid += `<text x="${padL - 5}" y="${y + 3}" text-anchor="end" fill="#fb7185" font-size="10">${tv}°</text>`;
        grid += `<text x="${W - padR + 5}" y="${y + 3}" text-anchor="start" fill="#38bdf8" font-size="10">${hv}%</text>`;
      }

      const firstLbl = formatKstShort(logs[0].recordedAt);
      const midLbl = formatKstShort(logs[Math.floor(logs.length / 2)].recordedAt);
      const lastLbl = formatKstShort(logs[logs.length - 1].recordedAt);

      const lastIdx = logs.length - 1;
      const lastTx = xAt(lastIdx).toFixed(1);
      const lastTy = yTemp(Number(logs[lastIdx].temp)).toFixed(1);
      const lastHy = yHumi(Number(logs[lastIdx].humi)).toFixed(1);

      box.innerHTML = `
        <svg viewBox="0 0 ${W} ${H}" style="width:100%;height:auto;display:block;">
          ${grid}
          <polyline fill="none" stroke="#38bdf8" stroke-width="2.2" stroke-linejoin="round" stroke-linecap="round" points="${humiPts}" opacity="0.9"/>
          <polyline fill="none" stroke="#fb7185" stroke-width="2.5" stroke-linejoin="round" stroke-linecap="round" points="${tempPts}"/>
          <circle cx="${lastTx}" cy="${lastTy}" r="3.8" fill="#fb7185"/>
          <circle cx="${lastTx}" cy="${lastHy}" r="3.5" fill="#38bdf8"/>
          <text x="${padL}" y="${H - 6}" text-anchor="start" fill="#94a3b8" font-size="10">${firstLbl}</text>
          <text x="${padL + plotW / 2}" y="${H - 6}" text-anchor="middle" fill="#94a3b8" font-size="10">${midLbl}</text>
          <text x="${W - padR}" y="${H - 6}" text-anchor="end" fill="#94a3b8" font-size="10">${lastLbl}</text>
        </svg>`;
    }

    async function loadSensorHistory(hours = 1) {
      currentHistHours = hours;
      [1, 6, 24].forEach((h) => {
        const b = document.getElementById("rangeBtn" + h);
        if (b) b.classList.toggle("active", h === hours);
      });

      if (!sbConfig.url || !sbConfig.anonKey) {
        document.getElementById("chartBox").textContent = "Supabase 연결 설정이 필요합니다.";
        return;
      }

      try {
        const res = await sbRpc("get_sensor_logs", {
          p_hours: hours,
          p_device_id: sbConfig.deviceId || "main",
        });
        const st = res.stats || {};
        const logs = res.logs || [];

        document.getElementById("histCountBadge").textContent = `${st.count || 0}건`;
        document.getElementById("statTempRange").textContent =
          st.maxTemp !== null && st.maxTemp !== undefined
            ? `${Number(st.maxTemp).toFixed(1)} / ${Number(st.minTemp).toFixed(1)} °C`
            : "--.- / --.- °C";
        document.getElementById("statHumiRange").textContent =
          st.maxHumi !== null && st.maxHumi !== undefined
            ? `${Math.round(Number(st.maxHumi))} / ${Math.round(Number(st.minHumi))} %`
            : "-- / -- %";
        document.getElementById("statAvg").textContent =
          st.avgTemp !== null && st.avgTemp !== undefined
            ? `${Number(st.avgTemp).toFixed(1)} °C · ${Math.round(Number(st.avgHumi))} %`
            : "--.- °C · -- %";

        renderSensorChart(logs);

        const listEl = document.getElementById("histLogList");
        if (logs.length === 0) {
          listEl.innerHTML = `<div style="text-align:center;color:#94a3b8;padding:12px;">아직 누적된 기록이 없습니다. (1분마다 자동 저장)</div>`;
        } else {
          const latest = logs.slice(-12).reverse();
          listEl.innerHTML = latest.map((row) => `
            <div class="log-row">
              <span style="color:#94a3b8;">${formatKstShort(row.recordedAt)}</span>
              <span style="color:#fda4af;font-weight:700;">${Number(row.temp).toFixed(1)} °C</span>
              <span style="color:#7dd3fc;font-weight:700;">${Math.round(Number(row.humi))} %</span>
            </div>`).join("");
        }
      } catch (e) {
        document.getElementById("chartBox").textContent = "기록 조회 실패: Supabase SQL(002_sensor_logs.sql) 실행 여부를 확인하세요.";
      }
    }

    function saveDeviceIp() {
      const ip = document.getElementById("deviceIpInput").value.trim();
      if (!ip) return;
      localStorage.setItem("esp_clock_ip", ip);
      apiBase = "http://" + ip.replace(/^https?:\/\//, "").replace(/\/$/, "");
      initializedForm = false;
      fetchStatus();
    }

    function showToast(msg, isError = false, elId = "toast") {
      const el = document.getElementById(elId);
      if (!el) return;
      el.textContent = msg;
      el.className = isError ? "toast err" : "toast";
    }

    function pad2(n) { return String(n).padStart(2, "0"); }
    function pad3(n) { return String(n).padStart(3, "0"); }

    function formatTimer(sec) {
      const s = Math.max(0, Number(sec) || 0);
      const hh = Math.floor(s / 3600);
      const mm = Math.floor((s % 3600) / 60);
      const ss = s % 60;
      return `${pad2(hh)} : ${pad2(mm)} : ${pad2(ss)}`;
    }

    function formatStopwatch(ms) {
      const total = Math.max(0, Math.floor(Number(ms) || 0));
      const cs = Math.floor((total % 1000) / 10);
      const totalSec = Math.floor(total / 1000);
      const hh = Math.floor(totalSec / 3600) % 100;
      const mm = Math.floor((totalSec % 3600) / 60);
      const ss = totalSec % 60;
      return `${pad2(hh)}:${pad2(mm)}:${pad2(ss)}.${pad2(cs)}`;
    }

    function renderLaps(laps) {
      const box = document.getElementById("swLapList");
      if (!box) return;
      if (!Array.isArray(laps) || laps.length === 0) {
        box.className = "lap-empty";
        box.textContent = "기록된 랩타임이 없습니다.";
        return;
      }
      box.className = "";
      let html = "";
      for (let i = laps.length - 1; i >= 0; i--) {
        const total = Number(laps[i]) || 0;
        const prev = i > 0 ? (Number(laps[i - 1]) || 0) : 0;
        const diff = Math.max(0, total - prev);
        html += `<div class="lap-item"><span class="lap-num">Lap ${i + 1}</span><span class="lap-diff">+${formatStopwatch(diff)}</span><span class="lap-total">${formatStopwatch(total)}</span></div>`;
      }
      box.innerHTML = html;
    }

    function renderStopwatchSmooth() {
      const displayMs = (currentSwState === "running")
        ? swBaseElapsedMs + (performance.now() - swSyncPerfMs)
        : swBaseElapsedMs;
      const text = formatStopwatch(displayMs);
      const el = document.getElementById("swDisplay");
      if (el) el.textContent = text;
      const navSub = document.getElementById("navSwSub");
      if (navSub && currentSwState === "running") {
        navSub.textContent = text;
      }
    }

    function renderClockAndTimerSmooth() {
      if (clockBaseSecOfDay !== null && clockIsOnline) {
        const elapsedSec = Math.floor((performance.now() - clockSyncPerfMs) / 1000);
        const curSec = (clockBaseSecOfDay + elapsedSec) % 86400;
        const hh = Math.floor(curSec / 3600);
        const mm = Math.floor((curSec % 3600) / 60);
        const ss = curSec % 60;
        const timeText = `${pad2(hh)}:${pad2(mm)}:${pad2(ss)}`;
        document.getElementById("clockTime").textContent = timeText;
        document.getElementById("miniClockAlarm").textContent = timeText;
        document.getElementById("miniClockTimer").textContent = timeText;
        document.getElementById("miniClockSw").textContent = timeText;
        const mHist = document.getElementById("miniClockHist");
        if (mHist) mHist.textContent = timeText;
        const mLcd = document.getElementById("miniClockLcd");
        if (mLcd) mLcd.textContent = timeText;
        const mHelp = document.getElementById("miniClockHelp");
        if (mHelp) mHelp.textContent = timeText;
      }

      if (currentTimerState === "running") {
        const elapsedSec = Math.floor((performance.now() - timerSyncPerfMs) / 1000);
        const rem = Math.max(0, timerBaseRemainingSec - elapsedSec);
        const formatted = formatTimer(rem);
        document.getElementById("timerDisplay").textContent = formatted;
        document.getElementById("navTimerSub").textContent = formatted;
      }
    }

    async function fetchStatus() {
      if (mode === "local" && isLocalFile && !apiBase) return;
      if (statusFetching) return;
      statusFetching = true;
      try {
        let data = null;
        let usedDirect = false;

        // 같은 Wi-Fi 로컬 직통이 활성화된 경우 0.05초 직통 조회 우선 시도
        if (mode === "supabase" && !isHttpsPage && discoveredLocalBase && localDirectOk) {
          try {
            // 30초마다 보드가 Supabase에 보고하는 ~1초 구간을 여유 있게 넘기도록 3초 타임아웃 적용
            const res = await fetchWithTimeout(discoveredLocalBase + "/api/status", {}, 3000);
            if (res.ok) {
              data = await res.json();
              data.online = true;
              usedDirect = true;
              localDirectFailCount = 0;
            }
          } catch (e) {
            localDirectFailCount++;
            // 일시적인 지연으로 클라우드로 튀지 않도록 5회 연속 실패 시에만 전환
            if (localDirectFailCount >= 5) {
              localDirectOk = false;
            } else {
              return;
            }
          }
        }

        if (!data) {
          if (mode === "supabase") {
            data = await sbRpc("get_clock_state", { p_device_id: sbConfig.deviceId || "main" });
            // 30초 주기 보고 기준: updatedAt이 70초 이내면 온라인으로 판정
            if (data.updatedAt) {
              const ageMs = Date.now() - Date.parse(data.updatedAt);
              if (!isNaN(ageMs) && ageMs <= 70000) data.online = true;
            }
            if (data.ip) {
              const candidate = "http://" + data.ip;
              const directWrap = document.getElementById("directLinkWrap");
              const directBtn = document.getElementById("directLinkBtn");
              if (directWrap && directBtn && isHttpsPage) {
                directBtn.href = candidate;
                directBtn.textContent = `⚡ 로컬 직통 제어 열기 (${data.ip})`;
                directWrap.style.display = "block";
              }
              const nowMs = Date.now();
              if (!isHttpsPage && (discoveredLocalBase !== candidate || (!localDirectOk && nowMs - lastLocalProbeMs > 8000))) {
                discoveredLocalBase = candidate;
                lastLocalProbeMs = nowMs;
                // 새 IP 발견 또는 클라우드 상태일 때 직통 복귀 자동 확인
                fetchWithTimeout(candidate + "/api/status", {}, 1500)
                  .then((r) => { if (r.ok) { localDirectOk = true; localDirectFailCount = 0; } })
                  .catch(() => { localDirectOk = false; });
              }
            }
          } else {
            const res = await fetch(apiBase + "/api/status", { cache: "no-store" });
            if (!res.ok) throw new Error("HTTP " + res.status);
            data = await res.json();
          }
        }

        const timeText = data.time || "--:--:--";
        clockIsOnline = (mode === "supabase") ? !!data.online : true;
        if (/^\d{2}:\d{2}:\d{2}$/.test(timeText)) {
          const [th, tm, ts] = timeText.split(":").map(Number);
          let serverSec = th * 3600 + tm * 60 + ts;
          // Supabase updatedAt과의 경과 시간(초)까지 보정해 실제 시각과 오차 최소화
          if (mode === "supabase" && !usedDirect && data.updatedAt && data.online) {
            const lagSec = Math.max(0, Math.min(5, Math.floor((Date.now() - Date.parse(data.updatedAt)) / 1000)));
            serverSec = (serverSec + lagSec) % 86400;
          }
          clockBaseSecOfDay = serverSec;
          clockSyncPerfMs = performance.now();
          renderClockAndTimerSmooth();
        } else {
          clockBaseSecOfDay = null;
          document.getElementById("clockTime").textContent = timeText;
          document.getElementById("miniClockAlarm").textContent = timeText;
          document.getElementById("miniClockTimer").textContent = timeText;
          document.getElementById("miniClockSw").textContent = timeText;
        }

        const netMeta = data.ssid
          ? `${data.ssid}${data.ip ? " (" + data.ip + ")" : ""}`
          : (data.ip || "");
        document.getElementById("clockDate").textContent =
          (data.date ? data.date + " (KST)" : "시간 동기화 중") +
          (netMeta ? " · " + netMeta : "");

        document.getElementById("tempVal").textContent =
          data.temp !== null && data.temp !== undefined ? Number(data.temp).toFixed(1) + " °C" : "--.- °C";
        document.getElementById("humiVal").textContent =
          data.humi !== null && data.humi !== undefined ? Math.round(Number(data.humi)) + " %" : "-- %";
        const comfortStr = calcComfortText(data.temp, data.humi);
        const cEl = document.getElementById("comfortVal");
        if (cEl) cEl.textContent = comfortStr;
        const scEl = document.getElementById("statComfort");
        if (scEl) scEl.textContent = comfortStr;

        const badge = document.getElementById("connBadge");
        if (mode === "supabase") {
          if (usedDirect) {
            badge.textContent = "초고속 직통 연결";
            badge.className = "badge";
          } else if (data.online) {
            badge.textContent = "클라우드 연결됨";
            badge.className = "badge";
          } else {
            badge.textContent = "보드 오프라인";
            badge.className = "badge offline";
          }
        } else {
          badge.textContent = "연결됨";
          badge.className = "badge";
        }

        if (Array.isArray(data.alarms)) {
          renderAlarmList(data.alarms);
          const enabledAlarms = data.alarms.filter((a) => a.en);
          if (enabledAlarms.length === 0) {
            document.getElementById("navAlarmSub").textContent = "OFF";
          } else if (enabledAlarms.length === 1) {
            document.getElementById("navAlarmSub").textContent =
              `${pad2(enabledAlarms[0].h)}:${pad2(enabledAlarms[0].m)} ON`;
          } else {
            document.getElementById("navAlarmSub").textContent =
              `${pad2(enabledAlarms[0].h)}:${pad2(enabledAlarms[0].m)} 외 ${enabledAlarms.length - 1}개`;
          }
        } else {
          document.getElementById("navAlarmSub").textContent = data.alarmEnabled
            ? `${pad2(data.alarmHour)}:${pad2(data.alarmMinute)} ON`
            : "OFF";
        }

        const lcdBadge = document.getElementById("lcdMsgBadge");
        const navLcdSub = document.getElementById("navLcdSub");
        if (lcdBadge && navLcdSub && data.lcdMsgActive !== undefined) {
          if (data.lcdMsgActive) {
            lcdBadge.textContent = "표시 중";
            lcdBadge.className = "badge warn";
            navLcdSub.textContent = "LCD 표시 중";
          } else {
            lcdBadge.textContent = "대기 중";
            lcdBadge.className = "badge";
            navLcdSub.textContent = "프리셋 · 직접 입력";
          }
        }

        currentAlarmRinging = !!data.alarmRinging;
        currentTimerState = data.timerState || "idle";

        const banner = document.getElementById("ringingBanner");
        const titleEl = document.getElementById("ringingTitle");
        if (currentTimerState === "ringing") {
          titleEl.textContent = "⏱️ 타이머가 종료되었습니다!";
          banner.classList.add("active");
        } else if (currentAlarmRinging) {
          titleEl.textContent = "🔔 알람이 울리고 있습니다!";
          banner.classList.add("active");
        } else {
          banner.classList.remove("active");
        }

        timerBaseRemainingSec = Number(data.timerRemainingSec) || 0;
        timerSyncPerfMs = performance.now();
        const formattedTimer = formatTimer(timerBaseRemainingSec);
        document.getElementById("timerDisplay").textContent = formattedTimer;
        const tBadge = document.getElementById("timerBadge");
        const tStartBtn = document.getElementById("timerStartBtn");
        const navTimerSub = document.getElementById("navTimerSub");

        if (currentTimerState === "ready") {
          tBadge.textContent = "FLASH 대기";
          tBadge.className = "badge warn";
          tStartBtn.textContent = "지금 시작";
          navTimerSub.textContent = "대기 · " + formattedTimer;
        } else if (currentTimerState === "running") {
          tBadge.textContent = "작동 중";
          tBadge.className = "badge";
          tStartBtn.textContent = "새 시간 시작";
          navTimerSub.textContent = formattedTimer;
        } else if (currentTimerState === "paused") {
          tBadge.textContent = "일시정지";
          tBadge.className = "badge warn";
          tStartBtn.textContent = "타이머 재개";
          navTimerSub.textContent = "정지 · " + formattedTimer;
        } else if (currentTimerState === "ringing") {
          tBadge.textContent = "종료!";
          tBadge.className = "badge offline";
          tStartBtn.textContent = "바로 시작";
          navTimerSub.textContent = "종료!";
        } else {
          tBadge.textContent = "대기 중";
          tBadge.className = "badge";
          tStartBtn.textContent = "바로 시작";
          navTimerSub.textContent = "대기 중";
        }

        // 스톱워치 UI 동기화
        currentSwState = data.swState || "idle";
        swBaseElapsedMs = Number(data.swElapsedMs) || 0;
        swSyncPerfMs = performance.now();
        const swText = formatStopwatch(swBaseElapsedMs);
        document.getElementById("swDisplay").textContent = swText;
        renderLaps(data.swLaps);
        const swBadge = document.getElementById("swBadge");
        const navSwSub = document.getElementById("navSwSub");
        if (currentSwState === "ready") {
          swBadge.textContent = "FLASH 대기";
          swBadge.className = "badge warn";
          navSwSub.textContent = "시작 대기";
        } else if (currentSwState === "running") {
          swBadge.textContent = "작동 중";
          swBadge.className = "badge";
          navSwSub.textContent = swText;
        } else if (currentSwState === "paused") {
          swBadge.textContent = "정지";
          swBadge.className = "badge warn";
          navSwSub.textContent = "정지 · " + swText;
        } else {
          swBadge.textContent = "대기 중";
          swBadge.className = "badge";
          navSwSub.textContent = "대기 중";
        }

        if (!initializedForm) {
          document.getElementById("hourlyChime").checked = !!data.hourlyChime;
          if (data.buzzerMode !== undefined && data.buzzerMode !== null) {
            document.getElementById("buzzerMode").value = String(data.buzzerMode);
          }
          initializedForm = true;
        }
      } catch (e) {
        const badge = document.getElementById("connBadge");
        badge.textContent = "연결 끊김";
        badge.className = "badge offline";
      } finally {
        statusFetching = false;
      }
    }

    async function setTimer() {
      const h = Math.max(0, Math.min(99, parseInt(document.getElementById("timerH").value, 10) || 0));
      const m = Math.max(0, Math.min(59, parseInt(document.getElementById("timerM").value, 10) || 0));
      const s = Math.max(0, Math.min(59, parseInt(document.getElementById("timerS").value, 10) || 0));
      if (h === 0 && m === 0 && s === 0) {
        showToast("1초 이상의 시간을 입력하세요.", true, "timerToast");
        return;
      }
      try {
        await sendCommand("timer_set", { hours: h, minutes: m, seconds: s }, "/api/timer/set", `hours=${h}&minutes=${m}&seconds=${s}`);
        showToast("시간 설정 전송 완료! (약 1~3초 내 보드에 반영됩니다)", false, "timerToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("타이머 설정 실패: 연결을 확인하세요.", true, "timerToast");
      }
    }

    async function startTimer() {
      try {
        let payload = {};
        let body = "";
        if (currentTimerState !== "paused" && currentTimerState !== "ready") {
          const h = Math.max(0, Math.min(99, parseInt(document.getElementById("timerH").value, 10) || 0));
          const m = Math.max(0, Math.min(59, parseInt(document.getElementById("timerM").value, 10) || 0));
          const s = Math.max(0, Math.min(59, parseInt(document.getElementById("timerS").value, 10) || 0));
          if (h === 0 && m === 0 && s === 0) {
            showToast("1초 이상의 시간을 입력하세요.", true, "timerToast");
            return;
          }
          payload = { hours: h, minutes: m, seconds: s };
          body = `hours=${h}&minutes=${m}&seconds=${s}`;
        }
        await sendCommand("timer_start", payload, "/api/timer/start", body);
        showToast(currentTimerState === "paused" ? "타이머 재개 요청을 보냈습니다." : "타이머 시작 요청을 보냈습니다!", false, "timerToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("타이머 시작 실패: 연결을 확인하세요.", true, "timerToast");
      }
    }

    async function pauseTimer() {
      try {
        await sendCommand("timer_pause", {}, "/api/timer/pause");
        showToast("타이머 정지 요청을 보냈습니다.", false, "timerToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("타이머 정지 실패", true, "timerToast");
      }
    }

    async function resetTimer() {
      try {
        await sendCommand("timer_reset", {}, "/api/timer/reset");
        showToast("타이머 초기화 요청을 보냈습니다.", false, "timerToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("타이머 초기화 실패", true, "timerToast");
      }
    }

    async function stopRinging() {
      if (currentTimerState === "ringing") await resetTimer();
      if (currentAlarmRinging) await stopAlarm();
    }

    let lastAlarmsJson = "";
    function renderAlarmList(alarms) {
      const box = document.getElementById("alarmList");
      const badge = document.getElementById("alarmCountBadge");
      if (badge) badge.textContent = `${alarms.length} / 6`;
      if (!box) return;
      const serialized = JSON.stringify(alarms || []);
      if (serialized === lastAlarmsJson) return; // 목록 변화 없으면 DOM 유지 (버튼 클릭 끊김 방지)
      lastAlarmsJson = serialized;
      if (!alarms || alarms.length === 0) {
        box.innerHTML = `<div class="alarm-empty">등록된 알람이 없습니다.<br/>위에서 시간을 고르고 <strong>+ 알람 추가</strong>를 눌러보세요!</div>`;
        return;
      }
      box.innerHTML = alarms.map((a, idx) => `
        <div class="alarm-item ${a.en ? "" : "off"}">
          <span class="alarm-item-time">${pad2(a.h)}:${pad2(a.m)}</span>
          <div class="alarm-item-actions">
            <label class="switch">
              <input type="checkbox" ${a.en ? "checked" : ""} onchange="toggleAlarmItem(${idx}, this.checked)" />
              <span class="slider"></span>
            </label>
            <button class="alarm-del-btn" onclick="deleteAlarmItem(${idx})">삭제</button>
          </div>
        </div>
      `).join("");
    }

    function getLocalApiTarget() {
      return (!isHttpsPage && discoveredLocalBase) ? discoveredLocalBase : apiBase;
    }

    async function addAlarm() {
      const timeVal = document.getElementById("alarmTime").value;
      if (!timeVal || !timeVal.includes(":")) {
        showToast("추가할 알람 시각을 선택하세요.", true);
        return;
      }
      const [h, m] = timeVal.split(":").map(Number);
      const targetBase = getLocalApiTarget();
      try {
        const res = await fetchWithTimeout((targetBase || "") + "/api/alarm/add", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body: `hour=${h}&minute=${m}&enabled=1`
        }, 4000);
        if (!res.ok) {
          const err = await res.json().catch(() => ({}));
          showToast(err.error || "알람 추가 실패 (최대 6개)", true);
          return;
        }
        showToast(`알람 ${pad2(h)}:${pad2(m)} 추가 완료!`);
        setTimeout(fetchStatus, 150);
      } catch (e) {
        showToast("알람 추가 실패: 로컬 직통 연결을 확인하세요.", true);
      }
    }

    async function toggleAlarmItem(idx, enabled) {
      const targetBase = getLocalApiTarget();
      try {
        const res = await fetchWithTimeout((targetBase || "") + "/api/alarm/toggle", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body: `index=${idx}&enabled=${enabled ? 1 : 0}`
        }, 4000);
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast(enabled ? "알람을 켰습니다." : "알람을 껐습니다.");
        setTimeout(fetchStatus, 150);
      } catch (e) {
        showToast("알람 ON/OFF 변경 실패", true);
        lastAlarmsJson = "";
        fetchStatus();
      }
    }

    let deletingAlarm = false;
    async function deleteAlarmItem(idx) {
      if (deletingAlarm) return;
      deletingAlarm = true;
      const targetBase = getLocalApiTarget();
      try {
        const res = await fetchWithTimeout((targetBase || "") + "/api/alarm/delete", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body: `index=${idx}`
        }, 4000);
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast("알람을 삭제했습니다.");
        lastAlarmsJson = "";
        setTimeout(fetchStatus, 150);
      } catch (e) {
        showToast("알람 삭제 실패: 잠시 후 다시 눌러주세요.", true);
        lastAlarmsJson = "";
        setTimeout(fetchStatus, 300);
      } finally {
        deletingAlarm = false;
      }
    }

    async function saveSoundSettings() {
      const chime = document.getElementById("hourlyChime").checked ? 1 : 0;
      const buzzerMode = parseInt(document.getElementById("buzzerMode").value, 10);
      const targetBase = getLocalApiTarget();
      try {
        const res = await fetchWithTimeout((targetBase || "") + "/api/alarm/settings", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body: `chime=${chime}&buzzerMode=${buzzerMode}`
        }, 4000);
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast("소리 설정이 저장되었습니다.");
      } catch (e) {
        showToast("소리 설정 저장 실패", true);
      }
    }

    function setOneMinuteLater() {
      const timeText = document.getElementById("clockTime").textContent;
      let base = new Date();
      if (/^\d{2}:\d{2}:\d{2}$/.test(timeText)) {
        const [hh, mm] = timeText.split(":").map(Number);
        base.setHours(hh, mm, 0, 0);
      }
      base.setMinutes(base.getMinutes() + 1);
      document.getElementById("alarmTime").value =
        pad2(base.getHours()) + ":" + pad2(base.getMinutes());
      addAlarm();
    }

    async function stopAlarm() {
      try {
        await sendCommand("stop_alarm", {}, "/api/alarm/stop");
        showToast("알람 중지 요청을 보냈습니다.");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("알람 정지 요청 실패", true);
      }
    }

    async function testBuzzer() {
      const buzzerMode = parseInt(document.getElementById("buzzerMode").value, 10);
      try {
        await sendCommand("buzzer_test", { buzzerMode }, "/api/buzzer/test", `buzzerMode=${buzzerMode}`);
        showToast(buzzerMode === 0 ? "무음 모드입니다 (부저가 울리지 않습니다)." : "선택한 모드로 부저 테스트를 울렸습니다!");
      } catch (e) {
        showToast("부저 테스트 실패: 연결을 확인하세요.", true);
      }
    }

    async function readyStopwatch() {
      try {
        await sendCommand("sw_enter", {}, "/api/stopwatch/ready");
        showToast("시작 대기 요청을 보냈습니다.", false, "swToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("스톱워치 대기 요청 실패", true, "swToast");
      }
    }

    async function toggleStopwatch() {
      try {
        await sendCommand(
          currentSwState === "running" ? "sw_pause" : "sw_start",
          {},
          "/api/stopwatch/toggle"
        );
        showToast(currentSwState === "running" ? "스톱워치 정지 요청을 보냈습니다." : "스톱워치 시작 요청을 보냈습니다!", false, "swToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("스톱워치 시작/정지 실패", true, "swToast");
      }
    }

    async function recordLap() {
      if (currentSwState !== "running") {
        showToast("스톱워치가 작동 중일 때만 랩타임을 기록할 수 있습니다.", true, "swToast");
        return;
      }
      try {
        await sendCommand("sw_lap", {}, "/api/stopwatch/lap");
        showToast("랩타임 기록 요청을 보냈습니다!", false, "swToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("랩타임 기록 실패", true, "swToast");
      }
    }

    async function resetStopwatch() {
      try {
        await sendCommand("sw_reset", {}, "/api/stopwatch/reset");
        showToast("스톱워치 초기화 요청을 보냈습니다.", false, "swToast");
        setTimeout(fetchStatus, 1500);
      } catch (e) {
        showToast("스톱워치 초기화 실패", true, "swToast");
      }
    }

    function sanitizeAscii16(str) {
      return String(str || "").replace(/[^\x20-\x7E]/g, "").slice(0, 16);
    }

    function updateLcdPreview() {
      const l1 = sanitizeAscii16(document.getElementById("lcdLine1").value);
      const l2 = sanitizeAscii16(document.getElementById("lcdLine2").value);
      const box = document.getElementById("lcdPreview");
      if (box) {
        box.textContent = l1.padEnd(16, " ") + "\n" + l2.padEnd(16, " ");
      }
    }

    function applyLcdPreset(line1, line2) {
      document.getElementById("lcdLine1").value = line1;
      document.getElementById("lcdLine2").value = line2;
      updateLcdPreview();
      showToast("프리셋이 입력되었습니다. 'LCD에 띄우기'를 눌러 전송하세요!", false, "lcdToast");
    }

    async function sendLcdMessage() {
      const raw1 = document.getElementById("lcdLine1").value;
      const raw2 = document.getElementById("lcdLine2").value;
      const l1 = sanitizeAscii16(raw1);
      const l2 = sanitizeAscii16(raw2);
      const dur = parseInt(document.getElementById("lcdDuration").value, 10) || 0;

      if (!l1 && !l2) {
        showToast("영문·숫자·기호로 메시지를 입력해 주세요. (한글 불가)", true, "lcdToast");
        return;
      }
      const targetBase = (!isHttpsPage && discoveredLocalBase) ? discoveredLocalBase : apiBase;
      if (!targetBase && isHttpsPage) {
        showToast("LCD 메시지는 같은 Wi-Fi의 '로컬 직통 제어' 화면에서 즉시 전송됩니다.", true, "lcdToast");
        return;
      }
      try {
        const body = `line1=${encodeURIComponent(l1)}&line2=${encodeURIComponent(l2)}&duration=${dur}`;
        const res = await fetchWithTimeout((targetBase || "") + "/api/lcd/message", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body
        }, 1200);
        if (!res.ok) throw new Error("HTTP " + res.status);
        if (targetBase) localDirectOk = true;
        const lcdBadge = document.getElementById("lcdMsgBadge");
        const navLcdSub = document.getElementById("navLcdSub");
        if (lcdBadge) { lcdBadge.textContent = "표시 중"; lcdBadge.className = "badge warn"; }
        if (navLcdSub) { navLcdSub.textContent = "LCD 표시 중"; }
        showToast(dur > 0 ? `LCD에 ${dur}초 동안 표시했습니다!` : "LCD에 메시지를 고정 표시했습니다!", false, "lcdToast");
        setTimeout(fetchStatus, 150);
      } catch (e) {
        showToast("전송 실패: 보드와 같은 Wi-Fi 연결 상태를 확인하세요.", true, "lcdToast");
      }
    }

    async function clearLcdMessage() {
      const targetBase = (!isHttpsPage && discoveredLocalBase) ? discoveredLocalBase : apiBase;
      try {
        const res = await fetchWithTimeout((targetBase || "") + "/api/lcd/clear", { method: "POST" }, 1200);
        if (!res.ok) throw new Error("HTTP " + res.status);
        if (targetBase) localDirectOk = true;
        const lcdBadge = document.getElementById("lcdMsgBadge");
        const navLcdSub = document.getElementById("navLcdSub");
        if (lcdBadge) { lcdBadge.textContent = "대기 중"; lcdBadge.className = "badge"; }
        if (navLcdSub) { navLcdSub.textContent = "프리셋 · 직접 입력"; }
        showToast("메시지를 끄고 시계 화면으로 복귀했습니다.", false, "lcdToast");
        setTimeout(fetchStatus, 150);
      } catch (e) {
        showToast("메시지 끄기 실패: 연결을 확인하세요.", true, "lcdToast");
      }
    }

    updateLcdPreview();
    initConnection();
    setInterval(renderClockAndTimerSmooth, 250);
    setInterval(renderStopwatchSmooth, 40);
  </script>
</body>
</html>

)rawliteral";
