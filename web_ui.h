#pragma once
#include <pgmspace.h>

// ============================================================
// ESP8266 내장 웹 서버용 알람 제어 페이지 (index.html과 동일)
// Flash 메모리(PROGMEM)에 저장하여 RAM 사용량을 최소화합니다.
// ============================================================

const char WEB_UI_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>ESP8266 디지털 시계 & 알람</title>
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
      padding: 20px;
    }
    .container { width: 100%; max-width: 420px; display: flex; flex-direction: column; gap: 16px; }
    .card {
      background: rgba(30, 41, 59, 0.92);
      border: 1px solid var(--card-border);
      border-radius: 18px;
      padding: 20px;
      box-shadow: 0 12px 30px rgba(0, 0, 0, 0.35);
    }
    .header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 12px; }
    .title { font-size: 1rem; font-weight: 700; color: var(--accent); }
    .badge {
      font-size: 0.75rem; padding: 4px 10px; border-radius: 999px;
      background: rgba(34, 197, 94, 0.18); color: #86efac;
      border: 1px solid rgba(34, 197, 94, 0.35);
    }
    .badge.offline {
      background: rgba(239, 68, 68, 0.18); color: #fca5a5;
      border-color: rgba(239, 68, 68, 0.35);
    }
    .clock-time {
      font-size: 3rem; font-weight: 800; letter-spacing: 2px;
      text-align: center; font-variant-numeric: tabular-nums; margin: 6px 0;
    }
    .clock-date { text-align: center; color: var(--muted); font-size: 0.95rem; margin-bottom: 14px; }
    .sensors { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
    .sensor-box {
      background: rgba(15, 23, 42, 0.65); border: 1px solid var(--card-border);
      border-radius: 12px; padding: 12px; text-align: center;
    }
    .sensor-label { font-size: 0.8rem; color: var(--muted); margin-bottom: 4px; }
    .sensor-val { font-size: 1.35rem; font-weight: 700; }
    .ringing-banner {
      display: none; background: linear-gradient(135deg, #b91c1c, #ef4444);
      border-radius: 18px; padding: 20px; text-align: center;
      animation: pulse 1s infinite alternate;
      box-shadow: 0 0 24px rgba(239, 68, 68, 0.55);
    }
    .ringing-banner.active { display: block; }
    .ringing-banner h2 { font-size: 1.25rem; margin-bottom: 12px; }
    @keyframes pulse { from { transform: scale(1); } to { transform: scale(1.02); } }
    .section-title { font-size: 1.05rem; font-weight: 700; margin-bottom: 14px; }
    .row {
      display: flex; justify-content: space-between; align-items: center;
      padding: 10px 0; border-bottom: 1px solid rgba(51, 65, 85, 0.6);
    }
    .row:last-of-type { border-bottom: none; }
    label { font-size: 0.95rem; color: #e2e8f0; }
    input[type="time"] {
      background: #0f172a; color: var(--text); border: 1px solid var(--card-border);
      border-radius: 10px; padding: 8px 12px; font-size: 1.15rem; font-weight: 700; color-scheme: dark;
    }
    .switch { position: relative; display: inline-block; width: 50px; height: 28px; }
    .switch input { opacity: 0; width: 0; height: 0; }
    .slider {
      position: absolute; cursor: pointer; inset: 0; background-color: #475569;
      transition: 0.25s; border-radius: 999px;
    }
    .slider:before {
      position: absolute; content: ""; height: 20px; width: 20px; left: 4px; bottom: 4px;
      background-color: white; transition: 0.25s; border-radius: 50%;
    }
    input:checked + .slider { background-color: var(--accent); }
    input:checked + .slider:before { transform: translateX(22px); }
    .btn-group { display: flex; flex-direction: column; gap: 10px; margin-top: 16px; }
    .btn-row { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
    button {
      border: none; border-radius: 12px; padding: 12px 14px; font-size: 0.95rem;
      font-weight: 700; cursor: pointer; transition: background 0.2s, transform 0.1s; color: white;
    }
    button:active { transform: scale(0.98); }
    .btn-primary { background: var(--accent); color: #0f172a; }
    .btn-primary:hover { background: var(--accent-hover); color: #fff; }
    .btn-secondary { background: #334155; color: #f8fafc; }
    .btn-secondary:hover { background: #475569; }
    .btn-danger { background: #ffffff; color: #b91c1c; width: 100%; font-size: 1.05rem; }
    .btn-danger:hover { background: #fee2e2; }
    .toast { text-align: center; font-size: 0.85rem; color: #86efac; min-height: 20px; margin-top: 10px; }
    .toast.err { color: #fca5a5; }
    .footer-note { text-align: center; font-size: 0.78rem; color: var(--muted); }
  </style>
</head>
<body>
  <div class="container">
    <div id="ringingBanner" class="ringing-banner">
      <h2>🔔 알람이 울리고 있습니다!</h2>
      <button class="btn-danger" onclick="stopAlarm()">알람 끄기 (STOP)</button>
    </div>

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

  <script>
    let initializedForm = false;
    function showToast(msg, isError = false) {
      const el = document.getElementById("toast");
      el.textContent = msg;
      el.className = isError ? "toast err" : "toast";
    }
    function pad2(n) { return String(n).padStart(2, "0"); }

    async function fetchStatus() {
      try {
        const res = await fetch("/api/status", { cache: "no-store" });
        if (!res.ok) throw new Error("HTTP " + res.status);
        const data = await res.json();

        document.getElementById("clockTime").textContent = data.time || "--:--:--";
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

        const banner = document.getElementById("ringingBanner");
        banner.classList.toggle("active", !!data.alarmRinging);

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

    fetchStatus();
    setInterval(fetchStatus, 1000);
  </script>
</body>
</html>
)rawliteral";
