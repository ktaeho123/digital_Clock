#pragma once
#include <pgmspace.h>

// ============================================================
// ESP8266 내장 웹 서버용 제어 페이지 (index.html과 동일)
// Flash 메모리(PROGMEM)에 저장하여 RAM 사용량을 최소화합니다.
// ============================================================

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
    .container { width: 100%; max-width: 540px; display: flex; flex-direction: column; gap: 18px; }
    .card {
      background: rgba(30, 41, 59, 0.92);
      border: 1px solid var(--card-border);
      border-radius: 22px;
      padding: 28px;
      box-shadow: 0 16px 36px rgba(0, 0, 0, 0.38);
    }
    .header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 16px; }
    .title { font-size: 1.2rem; font-weight: 700; color: var(--accent); }
    .badge {
      font-size: 0.85rem; padding: 5px 12px; border-radius: 999px;
      background: rgba(34, 197, 94, 0.18); color: #86efac;
      border: 1px solid rgba(34, 197, 94, 0.35); font-weight: 600;
    }
    .badge.offline { background: rgba(239, 68, 68, 0.18); color: #fca5a5; border-color: rgba(239, 68, 68, 0.35); }
    .badge.warn { background: rgba(245, 158, 11, 0.18); color: #fcd34d; border-color: rgba(245, 158, 11, 0.35); }
    .clock-time {
      font-size: 4.2rem; font-weight: 800; letter-spacing: 3px;
      text-align: center; font-variant-numeric: tabular-nums; margin: 10px 0 8px; line-height: 1.1;
    }
    .clock-date { text-align: center; color: var(--muted); font-size: 1.08rem; margin-bottom: 22px; }
    .sensors { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
    .sensor-box {
      background: rgba(15, 23, 42, 0.65); border: 1px solid var(--card-border);
      border-radius: 16px; padding: 18px 14px; text-align: center;
    }
    .sensor-label { font-size: 0.9rem; color: var(--muted); margin-bottom: 6px; }
    .sensor-val { font-size: 1.7rem; font-weight: 800; }
    .nav-grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 12px; }
    .nav-btn {
      background: rgba(30, 41, 59, 0.92); border: 1px solid var(--card-border);
      border-radius: 18px; padding: 20px 16px; color: var(--text);
      font-size: 1.08rem; font-weight: 700; cursor: pointer;
      display: flex; flex-direction: column; align-items: center; gap: 8px;
      box-shadow: 0 10px 24px rgba(0, 0, 0, 0.28);
      transition: transform 0.12s, border-color 0.2s, background 0.2s;
    }
    .nav-btn:hover { border-color: var(--accent); background: rgba(30, 41, 59, 1); transform: translateY(-2px); }
    .nav-btn:active { transform: scale(0.98); }
    .nav-icon { font-size: 1.75rem; line-height: 1; }
    .nav-sub { font-size: 0.8rem; color: var(--muted); font-weight: 500; }
    .sub-bar { display: flex; justify-content: space-between; align-items: center; gap: 10px; }
    .back-btn {
      background: rgba(30, 41, 59, 0.92); border: 1px solid var(--card-border);
      color: var(--text); border-radius: 12px; padding: 10px 16px;
      font-size: 0.92rem; font-weight: 700; cursor: pointer;
    }
    .back-btn:hover { border-color: var(--accent); background: #334155; }
    .mini-clock { font-size: 0.95rem; font-weight: 700; color: var(--muted); font-variant-numeric: tabular-nums; }
    .view { display: none; flex-direction: column; gap: 18px; }
    .view.active { display: flex; }
    .ringing-banner {
      display: none; background: linear-gradient(135deg, #b91c1c, #ef4444);
      border-radius: 20px; padding: 22px; text-align: center;
      animation: pulse 1s infinite alternate;
      box-shadow: 0 0 24px rgba(239, 68, 68, 0.55);
    }
    .ringing-banner.active { display: block; }
    .ringing-banner h2 { font-size: 1.3rem; margin-bottom: 12px; }
    @keyframes pulse { from { transform: scale(1); } to { transform: scale(1.02); } }
    .section-title { font-size: 1.2rem; font-weight: 700; margin-bottom: 16px; }
    .row {
      display: flex; justify-content: space-between; align-items: center;
      padding: 12px 0; border-bottom: 1px solid rgba(51, 65, 85, 0.6);
    }
    .row:last-of-type { border-bottom: none; }
    label { font-size: 1rem; color: #e2e8f0; }
    input[type="time"] {
      background: #0f172a; color: var(--text); border: 1px solid var(--card-border);
      border-radius: 12px; padding: 10px 14px; font-size: 1.2rem; font-weight: 700; color-scheme: dark;
    }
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
    .timer-display {
      font-size: 3rem; font-weight: 800; letter-spacing: 3px;
      text-align: center; font-variant-numeric: tabular-nums; margin: 8px 0 18px; color: var(--accent);
    }
    .timer-inputs { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 10px; margin-bottom: 16px; }
    .timer-field {
      background: rgba(15, 23, 42, 0.65); border: 1px solid var(--card-border);
      border-radius: 14px; padding: 10px; text-align: center;
    }
    .timer-field label { display: block; font-size: 0.8rem; color: var(--muted); margin-bottom: 4px; }
    .timer-field input {
      width: 100%; background: transparent; border: none; color: var(--text);
      text-align: center; font-size: 1.4rem; font-weight: 700; outline: none;
    }
    .btn-group { display: flex; flex-direction: column; gap: 10px; margin-top: 14px; }
    .btn-row { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
    .btn-row-3 { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 10px; }
    button {
      border: none; border-radius: 14px; padding: 14px 16px; font-size: 1rem;
      font-weight: 700; cursor: pointer; transition: background 0.2s, transform 0.1s; color: white;
    }
    button:active { transform: scale(0.98); }
    .btn-primary { background: var(--accent); color: #0f172a; }
    .btn-primary:hover { background: var(--accent-hover); color: #fff; }
    .btn-secondary { background: #334155; color: #f8fafc; }
    .btn-secondary:hover { background: #475569; }
    .btn-danger { background: #ffffff; color: #b91c1c; width: 100%; font-size: 1.08rem; }
    .btn-danger:hover { background: #fee2e2; }
    .toast { text-align: center; font-size: 0.9rem; color: #86efac; min-height: 22px; margin-top: 12px; }
    .toast.err { color: #fca5a5; }
    .footer-note { text-align: center; font-size: 0.82rem; color: var(--muted); line-height: 1.55; }
    .lap-box {
      margin-top: 14px; background: rgba(15, 23, 42, 0.55); border: 1px solid var(--card-border);
      border-radius: 14px; padding: 12px 14px; max-height: 210px; overflow-y: auto;
    }
    .lap-header {
      display: flex; justify-content: space-between; font-size: 0.8rem; color: var(--muted);
      padding-bottom: 6px; margin-bottom: 6px; border-bottom: 1px solid rgba(51, 65, 85, 0.7);
    }
    .lap-item {
      display: flex; justify-content: space-between; align-items: center; padding: 6px 0;
      font-size: 0.92rem; font-variant-numeric: tabular-nums; border-bottom: 1px solid rgba(51, 65, 85, 0.35);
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
  </style>
</head>
<body>
  <div class="container">
    <div id="ringingBanner" class="ringing-banner">
      <h2 id="ringingTitle">🔔 알람이 울리고 있습니다!</h2>
      <button class="btn-danger" onclick="stopRinging()">알람 끄기 (STOP)</button>
    </div>

    <div id="view-home" class="view active">
      <div class="card">
        <div class="header">
          <span class="title">ESP8266 디지털 시계</span>
          <span id="connBadge" class="badge">연결 중...</span>
        </div>
        <div id="clockTime" class="clock-time">--:--:--</div>
        <div id="clockDate" class="clock-date">날짜 불러오는 중...</div>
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
      </div>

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
      </div>
    </div>

    <div id="view-alarm" class="view">
      <div class="sub-bar">
        <button class="back-btn" onclick="switchView('home')">← 시계로 돌아가기</button>
        <span id="miniClockAlarm" class="mini-clock">--:--:--</span>
      </div>
      <div class="card">
        <div class="section-title">⏰ 알람 설정</div>
        <div class="row">
          <label for="alarmTime">알람 시각</label>
          <input type="time" id="alarmTime" value="07:00" />
        </div>
        <div class="row">
          <label for="alarmEnabled">알람 켜기 / 끄기</label>
          <label class="switch">
            <input type="checkbox" id="alarmEnabled" />
            <span class="slider"></span>
          </label>
        </div>
        <div class="row">
          <label for="hourlyChime">매시 정각 시보 알림</label>
          <label class="switch">
            <input type="checkbox" id="hourlyChime" checked />
            <span class="slider"></span>
          </label>
        </div>
        <div class="btn-group">
          <button class="btn-primary" onclick="saveAlarm()">알람 설정 저장</button>
          <div class="btn-row">
            <button class="btn-secondary" onclick="setOneMinuteLater()">+1분 뒤 테스트</button>
            <button class="btn-secondary" onclick="testBuzzer()">부저 테스트</button>
          </div>
        </div>
        <div id="toast" class="toast"></div>
      </div>
      <div class="footer-note">보드 내장 FLASH 버튼을 눌러도 알람을 끌 수 있습니다.</div>
    </div>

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
          <div class="lap-header"><span>랩</span><span>구간</span><span>누적 시간</span></div>
          <div id="swLapList" class="lap-empty">기록된 랩타임이 없습니다.</div>
        </div>
        <div id="swToast" class="toast"></div>
      </div>
      <div class="footer-note">
        FLASH 짧게: 스톱워치 시작 / 정지(정지 시 랩타임 자동 기록)<br />
        FLASH 2초 길게: 스톱워치 및 랩타임 초기화 (Wi-Fi 유지)
      </div>
    </div>
  </div>

  <script>
    let initializedForm = false;
    let currentTimerState = "idle";
    let currentAlarmRinging = false;
    let currentSwState = "idle";
    let swBaseElapsedMs = 0;
    let swSyncPerfMs = performance.now();

    function switchView(name) {
      document.querySelectorAll(".view").forEach((el) => el.classList.remove("active"));
      const target = document.getElementById("view-" + name);
      if (target) target.classList.add("active");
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

    async function fetchStatus() {
      try {
        const res = await fetch("/api/status", { cache: "no-store" });
        if (!res.ok) throw new Error("HTTP " + res.status);
        const data = await res.json();

        const timeText = data.time || "--:--:--";
        document.getElementById("clockTime").textContent = timeText;
        document.getElementById("miniClockAlarm").textContent = timeText;
        document.getElementById("miniClockTimer").textContent = timeText;
        document.getElementById("miniClockSw").textContent = timeText;
        document.getElementById("clockDate").textContent =
          (data.date ? data.date + " (KST)" : "시간 동기화 중") +
          (data.ip ? " · " + data.ip : "");
        document.getElementById("tempVal").textContent =
          data.temp !== null ? data.temp.toFixed(1) + " °C" : "--.- °C";
        document.getElementById("humiVal").textContent =
          data.humi !== null ? Math.round(data.humi) + " %" : "-- %";

        const badge = document.getElementById("connBadge");
        badge.textContent = "연결됨";
        badge.className = "badge";

        document.getElementById("navAlarmSub").textContent = data.alarmEnabled
          ? `${pad2(data.alarmHour)}:${pad2(data.alarmMinute)} ON`
          : "OFF";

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

        const formattedTimer = formatTimer(data.timerRemainingSec);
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
          document.getElementById("alarmTime").value =
            pad2(data.alarmHour) + ":" + pad2(data.alarmMinute);
          document.getElementById("alarmEnabled").checked = !!data.alarmEnabled;
          document.getElementById("hourlyChime").checked = !!data.hourlyChime;
          initializedForm = true;
        }
      } catch (e) {
        const badge = document.getElementById("connBadge");
        badge.textContent = "연결 끊김";
        badge.className = "badge offline";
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
        const res = await fetch("/api/timer/set", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body: `hours=${h}&minutes=${m}&seconds=${s}`
        });
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast("시간 설정 완료! 보드의 FLASH 버튼을 누르면 시작됩니다.", false, "timerToast");
        fetchStatus();
      } catch (e) {
        showToast("타이머 설정 실패: 연결을 확인하세요.", true, "timerToast");
      }
    }

    async function startTimer() {
      try {
        let body = "";
        if (currentTimerState !== "paused" && currentTimerState !== "ready") {
          const h = Math.max(0, Math.min(99, parseInt(document.getElementById("timerH").value, 10) || 0));
          const m = Math.max(0, Math.min(59, parseInt(document.getElementById("timerM").value, 10) || 0));
          const s = Math.max(0, Math.min(59, parseInt(document.getElementById("timerS").value, 10) || 0));
          if (h === 0 && m === 0 && s === 0) {
            showToast("1초 이상의 시간을 입력하세요.", true, "timerToast");
            return;
          }
          body = `hours=${h}&minutes=${m}&seconds=${s}`;
        }
        const res = await fetch("/api/timer/start", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body
        });
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast(currentTimerState === "paused" ? "타이머를 재개했습니다." : "타이머를 시작했습니다!", false, "timerToast");
        fetchStatus();
      } catch (e) {
        showToast("타이머 시작 실패: 연결을 확인하세요.", true, "timerToast");
      }
    }

    async function pauseTimer() {
      try {
        await fetch("/api/timer/pause", { method: "POST" });
        showToast("타이머를 정지했습니다.", false, "timerToast");
        fetchStatus();
      } catch (e) {
        showToast("타이머 정지 실패", true, "timerToast");
      }
    }

    async function resetTimer() {
      try {
        await fetch("/api/timer/reset", { method: "POST" });
        showToast("타이머를 초기화했습니다.", false, "timerToast");
        fetchStatus();
      } catch (e) {
        showToast("타이머 초기화 실패", true, "timerToast");
      }
    }

    async function stopRinging() {
      if (currentTimerState === "ringing") await resetTimer();
      if (currentAlarmRinging) await stopAlarm();
    }

    async function saveAlarm() {
      const timeVal = document.getElementById("alarmTime").value;
      if (!timeVal || !timeVal.includes(":")) {
        showToast("알람 시각을 선택하세요.", true);
        return;
      }
      const [h, m] = timeVal.split(":").map(Number);
      const enabled = document.getElementById("alarmEnabled").checked ? 1 : 0;
      const chime = document.getElementById("hourlyChime").checked ? 1 : 0;

      try {
        const body = `enabled=${enabled}&hour=${h}&minute=${m}&chime=${chime}`;
        const res = await fetch("/api/alarm", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded" },
          body
        });
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast(
          enabled
            ? `알람 저장 완료! (${pad2(h)}:${pad2(m)} ON)`
            : "알람이 꺼짐 상태로 저장되었습니다."
        );
        fetchStatus();
      } catch (e) {
        showToast("저장 실패: 시계와 연결을 확인하세요.", true);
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
      document.getElementById("alarmEnabled").checked = true;
      saveAlarm();
    }

    async function stopAlarm() {
      try {
        await fetch("/api/alarm/stop", { method: "POST" });
        showToast("알람을 껐습니다.");
        fetchStatus();
      } catch (e) {
        showToast("알람 정지 요청 실패", true);
      }
    }

    async function testBuzzer() {
      try {
        await fetch("/api/buzzer/test", { method: "POST" });
        showToast("부저 테스트 신호를 보냈습니다!");
      } catch (e) {
        showToast("부저 테스트 실패", true);
      }
    }

    async function readyStopwatch() {
      try {
        const res = await fetch("/api/stopwatch/ready", { method: "POST" });
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast("시작 대기 상태입니다. FLASH 또는 시작/정지 버튼을 누르세요.", false, "swToast");
        fetchStatus();
      } catch (e) {
        showToast("스톱워치 대기 요청 실패", true, "swToast");
      }
    }

    async function toggleStopwatch() {
      try {
        const res = await fetch("/api/stopwatch/toggle", { method: "POST" });
        if (!res.ok) throw new Error("HTTP " + res.status);
        showToast(currentSwState === "running" ? "스톱워치를 정지했습니다." : "스톱워치를 시작했습니다!", false, "swToast");
        fetchStatus();
      } catch (e) {
        showToast("스톱워치 시작/정지 실패", true, "swToast");
      }
    }

    async function recordLap() {
      try {
        const res = await fetch("/api/stopwatch/lap", { method: "POST" });
        if (!res.ok) {
          showToast("스톱워치가 작동 중일 때만 랩타임을 기록할 수 있습니다.", true, "swToast");
          return;
        }
        showToast("랩타임을 기록했습니다!", false, "swToast");
        fetchStatus();
      } catch (e) {
        showToast("랩타임 기록 실패", true, "swToast");
      }
    }

    async function resetStopwatch() {
      try {
        await fetch("/api/stopwatch/reset", { method: "POST" });
        showToast("스톱워치를 초기화했습니다.", false, "swToast");
        fetchStatus();
      } catch (e) {
        showToast("스톱워치 초기화 실패", true, "swToast");
      }
    }

    fetchStatus();
    setInterval(fetchStatus, 1000);
    setInterval(renderStopwatchSmooth, 40);
  </script>
</body>
</html>
)rawliteral";
