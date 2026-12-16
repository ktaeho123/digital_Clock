-- ============================================================
-- 001_clock_schema.sql
-- ESP8266 디지털 시계 원격 상태 조회 및 제어용 Supabase 스키마
-- (재실행 가능: if not exists / create or replace)
-- ============================================================

-- 1. 보드 최신 상태 테이블 (장치당 1행)
create table if not exists public.clock_state (
  device_id text primary key default 'main',
  time_str text not null default '--:--:--',
  date_str text not null default '----/--/--',
  ntp_synced boolean not null default false,
  temp double precision,
  humi double precision,
  alarm_enabled boolean not null default false,
  alarm_hour smallint not null default 7 check (alarm_hour between 0 and 23),
  alarm_minute smallint not null default 0 check (alarm_minute between 0 and 59),
  alarm_ringing boolean not null default false,
  hourly_chime boolean not null default false,
  ip text not null default '',
  wifi_ssid text not null default '',
  timer_state text not null default 'idle',
  timer_remaining_sec integer not null default 0,
  sw_state text not null default 'idle',
  sw_elapsed_ms bigint not null default 0,
  sw_laps jsonb not null default '[]'::jsonb,
  updated_at timestamptz not null default now()
);

-- 2. 원격 제어 명령 큐 테이블 (웹 -> ESP8266)
create table if not exists public.clock_commands (
  id bigint generated always as identity primary key,
  device_id text not null default 'main',
  command text not null,
  payload jsonb not null default '{}'::jsonb,
  status text not null default 'pending' check (status in ('pending', 'done', 'expired')),
  created_at timestamptz not null default now(),
  processed_at timestamptz
);

create index if not exists idx_clock_commands_pending
  on public.clock_commands (device_id, status, id);

-- 3. RLS 활성화 및 직접 테이블 접근 차단 (RPC 함수로만 안전하게 접근)
alter table public.clock_state enable row level security;
alter table public.clock_commands enable row level security;

revoke all on public.clock_state from anon, authenticated;
revoke all on public.clock_commands from anon, authenticated;

-- 4. 웹 UI용: 최신 시계 상태 조회 함수
create or replace function public.get_clock_state(p_device_id text default 'main')
returns jsonb
language plpgsql
security definer
set search_path = public
as $$
declare
  rec public.clock_state%rowtype;
  v_online boolean;
begin
  select * into rec
  from public.clock_state
  where device_id = coalesce(nullif(trim(p_device_id), ''), 'main');

  if not found then
    return jsonb_build_object(
      'online', false,
      'time', '--:--:--',
      'date', '보드 연결 대기 중...',
      'ntpSynced', false,
      'temp', null,
      'humi', null,
      'alarmEnabled', false,
      'alarmHour', 7,
      'alarmMinute', 0,
      'alarmRinging', false,
      'hourlyChime', false,
      'ip', '',
      'ssid', '',
      'timerState', 'idle',
      'timerRemainingSec', 0,
      'swState', 'idle',
      'swElapsedMs', 0,
      'swLaps', '[]'::jsonb,
      'updatedAt', null
    );
  end if;

  -- 최근 70초 이내에 보드가 보고했으면 온라인으로 간주 (30초 주기 보고 기준)
  v_online := (now() - rec.updated_at) <= interval '70 seconds';

  return jsonb_build_object(
    'online', v_online,
    'time', rec.time_str,
    'date', rec.date_str,
    'ntpSynced', rec.ntp_synced,
    'temp', rec.temp,
    'humi', rec.humi,
    'alarmEnabled', rec.alarm_enabled,
    'alarmHour', rec.alarm_hour,
    'alarmMinute', rec.alarm_minute,
    'alarmRinging', rec.alarm_ringing,
    'hourlyChime', rec.hourly_chime,
    'ip', rec.ip,
    'ssid', rec.wifi_ssid,
    'timerState', rec.timer_state,
    'timerRemainingSec', rec.timer_remaining_sec,
    'swState', rec.sw_state,
    'swElapsedMs', rec.sw_elapsed_ms,
    'swLaps', rec.sw_laps,
    'updatedAt', rec.updated_at
  );
end;
$$;

-- 5. 웹 UI용: 원격 제어 명령 등록 함수
create or replace function public.enqueue_clock_command(
  p_command text,
  p_payload jsonb default '{}'::jsonb,
  p_device_id text default 'main'
)
returns bigint
language plpgsql
security definer
set search_path = public
as $$
declare
  v_id bigint;
  v_dev text := coalesce(nullif(trim(p_device_id), ''), 'main');
begin
  -- 허용된 명령만 등록 가능
  if p_command not in (
    'set_alarm', 'stop_alarm', 'buzzer_test',
    'timer_set', 'timer_start', 'timer_pause', 'timer_reset', 'timer_stop',
    'sw_enter', 'sw_start', 'sw_pause', 'sw_lap', 'sw_reset', 'sw_exit'
  ) then
    raise exception '허용되지 않은 명령입니다: %', p_command;
  end if;

  insert into public.clock_commands (device_id, command, payload)
  values (v_dev, p_command, coalesce(p_payload, '{}'::jsonb))
  returning id into v_id;

  return v_id;
end;
$$;

-- 6. ESP8266 보드용: 상태 업로드 + 대기 명령 일괄 수신 (1회 HTTPS 통신으로 처리)
create or replace function public.sync_clock_device(
  p_state jsonb,
  p_device_id text default 'main'
)
returns jsonb
language plpgsql
security definer
set search_path = public
as $$
declare
  v_dev text := coalesce(nullif(trim(p_device_id), ''), 'main');
  v_cmds jsonb;
begin
  -- 최신 상태 저장(Upsert)
  insert into public.clock_state (
    device_id, time_str, date_str, ntp_synced, temp, humi,
    alarm_enabled, alarm_hour, alarm_minute, alarm_ringing, hourly_chime,
    ip, wifi_ssid, timer_state, timer_remaining_sec,
    sw_state, sw_elapsed_ms, sw_laps, updated_at
  )
  values (
    v_dev,
    coalesce(p_state->>'time', '--:--:--'),
    coalesce(p_state->>'date', '----/--/--'),
    coalesce((p_state->>'ntpSynced')::boolean, false),
    case when p_state->>'temp' is null then null else (p_state->>'temp')::double precision end,
    case when p_state->>'humi' is null then null else (p_state->>'humi')::double precision end,
    coalesce((p_state->>'alarmEnabled')::boolean, false),
    greatest(0, least(23, coalesce((p_state->>'alarmHour')::smallint, 7))),
    greatest(0, least(59, coalesce((p_state->>'alarmMinute')::smallint, 0))),
    coalesce((p_state->>'alarmRinging')::boolean, false),
    coalesce((p_state->>'hourlyChime')::boolean, false),
    coalesce(p_state->>'ip', ''),
    coalesce(p_state->>'ssid', ''),
    coalesce(p_state->>'timerState', 'idle'),
    coalesce((p_state->>'timerRemainingSec')::integer, 0),
    coalesce(p_state->>'swState', 'idle'),
    coalesce((p_state->>'swElapsedMs')::bigint, 0),
    coalesce(p_state->'swLaps', '[]'::jsonb),
    now()
  )
  on conflict (device_id) do update set
    time_str = excluded.time_str,
    date_str = excluded.date_str,
    ntp_synced = excluded.ntp_synced,
    temp = excluded.temp,
    humi = excluded.humi,
    alarm_enabled = excluded.alarm_enabled,
    alarm_hour = excluded.alarm_hour,
    alarm_minute = excluded.alarm_minute,
    alarm_ringing = excluded.alarm_ringing,
    hourly_chime = excluded.hourly_chime,
    ip = excluded.ip,
    wifi_ssid = excluded.wifi_ssid,
    timer_state = excluded.timer_state,
    timer_remaining_sec = excluded.timer_remaining_sec,
    sw_state = excluded.sw_state,
    sw_elapsed_ms = excluded.sw_elapsed_ms,
    sw_laps = excluded.sw_laps,
    updated_at = now();

  -- 60초 이상 지난 미처리 명령은 만료 처리
  update public.clock_commands
  set status = 'expired', processed_at = now()
  where device_id = v_dev
    and status = 'pending'
    and created_at < now() - interval '60 seconds';

  -- 대기 중인 명령을 원자적으로 가져오고 완료 처리
  with claimed as (
    update public.clock_commands
    set status = 'done', processed_at = now()
    where id in (
      select id from public.clock_commands
      where device_id = v_dev and status = 'pending'
      order by id asc
      limit 5
    )
    returning id, command, payload
  )
  select coalesce(
    jsonb_agg(jsonb_build_object('id', id, 'cmd', command, 'payload', payload) order by id asc),
    '[]'::jsonb
  )
  into v_cmds
  from claimed;

  -- 하루 이상 지난 오래된 명령 기록 자동 정리
  delete from public.clock_commands
  where device_id = v_dev
    and status <> 'pending'
    and created_at < now() - interval '1 day';

  return jsonb_build_object('ok', true, 'commands', v_cmds);
end;
$$;

-- 7. 방문자(anon) / 인증 사용자에게 RPC 함수 실행 권한 부여
grant execute on function public.get_clock_state(text) to anon, authenticated;
grant execute on function public.enqueue_clock_command(text, jsonb, text) to anon, authenticated;
grant execute on function public.sync_clock_device(jsonb, text) to anon, authenticated;
