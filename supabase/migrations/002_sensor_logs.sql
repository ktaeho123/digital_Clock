-- ============================================================
-- 002_sensor_logs.sql
-- 온습도 이력(sensor_logs) 자동 누적 및 그래프/통계 조회 RPC
-- (재실행 가능: if not exists / create or replace)
-- ============================================================

-- 1. 온습도 시계열 기록 테이블
create table if not exists public.sensor_logs (
  id bigint generated always as identity primary key,
  device_id text not null default 'main',
  temp double precision not null,
  humi double precision not null,
  recorded_at timestamptz not null default now()
);

create index if not exists idx_sensor_logs_device_time
  on public.sensor_logs (device_id, recorded_at desc);

-- 2. RLS 활성화 및 직접 접근 차단 (RPC 함수로만 안전하게 접근)
alter table public.sensor_logs enable row level security;
revoke all on public.sensor_logs from anon, authenticated;

-- 3. 기존 sync_clock_device 확장:
--    보드가 상태를 보고할 때 유효한 온습도 값이 있고, 마지막 기록 후 1분 이상 지났으면
--    sensor_logs에 자동으로 1행 누적 (ESP8266 펌웨어 수정 불필요, 보드 부하 0% 증가)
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
  v_temp double precision := case when p_state->>'temp' is null then null else (p_state->>'temp')::double precision end;
  v_humi double precision := case when p_state->>'humi' is null then null else (p_state->>'humi')::double precision end;
  v_last_log timestamptz;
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
    v_temp,
    v_humi,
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

  -- 온습도 이력 자동 누적 (1분 간격, 비정상 범위 제외)
  if v_temp is not null and v_humi is not null
     and v_temp between -20 and 80
     and v_humi between 0 and 100 then
    select max(recorded_at) into v_last_log
    from public.sensor_logs
    where device_id = v_dev;

    if v_last_log is null or (now() - v_last_log) >= interval '55 seconds' then
      insert into public.sensor_logs (device_id, temp, humi, recorded_at)
      values (v_dev, v_temp, v_humi, now());

      -- 7일 이상 지난 오래된 센서 로그는 자동 정리 (무료 용량 유지)
      delete from public.sensor_logs
      where device_id = v_dev
        and recorded_at < now() - interval '7 days';
    end if;
  end if;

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

-- 4. 웹 UI용: 기간별 온습도 그래프 & 통계 조회 함수
create or replace function public.get_sensor_logs(
  p_hours integer default 24,
  p_device_id text default 'main'
)
returns jsonb
language plpgsql
security definer
set search_path = public
as $$
declare
  v_dev text := coalesce(nullif(trim(p_device_id), ''), 'main');
  v_hours integer := greatest(1, least(168, coalesce(p_hours, 24)));
  v_logs jsonb;
  v_stats jsonb;
begin
  -- 최근 지정 시간 내 로그 (최대 180개, 시간순 정렬)
  with recent as (
    select temp, humi, recorded_at
    from public.sensor_logs
    where device_id = v_dev
      and recorded_at >= now() - make_interval(hours => v_hours)
    order by recorded_at desc
    limit 180
  )
  select coalesce(
    jsonb_agg(
      jsonb_build_object(
        'temp', temp,
        'humi', humi,
        'recordedAt', recorded_at
      )
      order by recorded_at asc
    ),
    '[]'::jsonb
  )
  into v_logs
  from recent;

  -- 지정 기간 내 최고/최저/평균 통계
  select jsonb_build_object(
    'count', count(*),
    'minTemp', min(temp),
    'maxTemp', max(temp),
    'avgTemp', round(avg(temp)::numeric, 1),
    'minHumi', min(humi),
    'maxHumi', max(humi),
    'avgHumi', round(avg(humi)::numeric, 1)
  )
  into v_stats
  from public.sensor_logs
  where device_id = v_dev
    and recorded_at >= now() - make_interval(hours => v_hours);

  return jsonb_build_object(
    'hours', v_hours,
    'stats', v_stats,
    'logs', v_logs
  );
end;
$$;

-- 5. 방문자(anon) / 인증 사용자에게 RPC 함수 실행 권한 부여
grant execute on function public.get_sensor_logs(integer, text) to anon, authenticated;
grant execute on function public.sync_clock_device(jsonb, text) to anon, authenticated;
