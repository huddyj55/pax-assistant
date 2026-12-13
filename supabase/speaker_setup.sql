-- Pax Assistant: a mailbox between the phone mic page and the ESP32-C3 speaker.
-- The phone drops what you said in here, the ESP32 picks it up, asks Pax (pax-cloud),
-- speaks the answer, and writes the answer back so the phone can show it too.
create table if not exists public.pax_speaker_msgs (
  id bigint generated always as identity primary key,
  account_id uuid not null references public.pax_accounts(id) on delete cascade,
  heard text not null,
  reply text,
  status text not null default 'waiting',      -- waiting → working → done
  created_at timestamptz not null default now(),
  picked_at timestamptz
);
create index if not exists pax_speaker_msgs_pending on public.pax_speaker_msgs (account_id, status, id);
alter table public.pax_speaker_msgs enable row level security;
revoke all on public.pax_speaker_msgs from anon, authenticated;

-- phone: "I heard this"
create or replace function public.pax_speaker_send(p_token text, p_text text)
returns bigint language plpgsql security definer set search_path = '' as $$
declare a uuid := public.pax_account(p_token); i bigint;
begin
  if coalesce(trim(p_text), '') = '' then raise exception 'Nothing to send'; end if;
  delete from public.pax_speaker_msgs where account_id = a and created_at < now() - interval '1 day';
  insert into public.pax_speaker_msgs(account_id, heard) values (a, left(trim(p_text), 1000)) returning id into i;
  return i;
end $$;

-- ESP32: "anything for me?"  (also re-hands a message the speaker grabbed but never finished)
create or replace function public.pax_speaker_next(p_token text)
returns json language plpgsql security definer set search_path = '' as $$
declare a uuid := public.pax_account(p_token); r public.pax_speaker_msgs;
begin
  select * into r from public.pax_speaker_msgs
   where account_id = a and created_at > now() - interval '2 minutes'
     and (status = 'waiting' or (status = 'working' and picked_at < now() - interval '60 seconds'))
   order by id limit 1 for update skip locked;
  if r.id is null then return null; end if;
  update public.pax_speaker_msgs set status = 'working', picked_at = now() where id = r.id;
  return json_build_object('id', r.id, 'text', r.heard);
end $$;

-- ESP32: "here's what Pax said"
create or replace function public.pax_speaker_done(p_token text, p_id bigint, p_reply text)
returns void language plpgsql security definer set search_path = '' as $$
declare a uuid := public.pax_account(p_token);
begin
  update public.pax_speaker_msgs set status = 'done', reply = left(coalesce(p_reply, ''), 4000)
   where id = p_id and account_id = a;
end $$;

-- phone: "what did Pax say?"
create or replace function public.pax_speaker_get(p_token text, p_id bigint)
returns json language plpgsql security definer set search_path = '' as $$
declare a uuid := public.pax_account(p_token); r public.pax_speaker_msgs;
begin
  select * into r from public.pax_speaker_msgs where id = p_id and account_id = a;
  if r.id is null then return null; end if;
  return json_build_object('id', r.id, 'status', r.status, 'reply', r.reply);
end $$;

revoke all on function public.pax_speaker_send(text, text), public.pax_speaker_next(text),
  public.pax_speaker_done(text, bigint, text), public.pax_speaker_get(text, bigint) from public;
grant execute on function public.pax_speaker_send(text, text), public.pax_speaker_next(text),
  public.pax_speaker_done(text, bigint, text), public.pax_speaker_get(text, bigint) to anon, authenticated;

-- app: give the speaker its own Pax login (same account), over Bluetooth.
-- The speaker also calls this with its own login once a day so it never runs out.
create or replace function public.pax_speaker_pair(p_token text)
returns json language plpgsql security definer set search_path = '' as $$
declare a uuid := public.pax_account(p_token); u text;
begin
  select username into u from public.pax_accounts where id = a;
  delete from public.pax_sessions where account_id = a and expires_at < now();
  return json_build_object('token', public.pax_new_session(a), 'username', u);
end $$;
revoke all on function public.pax_speaker_pair(text) from public;
grant execute on function public.pax_speaker_pair(text) to anon, authenticated;

-- Speaker Wi-Fi list kept in the Pax account: the app adds networks, the speaker downloads them.
create table if not exists public.pax_speaker_wifi (
  account_id uuid not null references public.pax_accounts(id) on delete cascade,
  ssid text not null,
  pass text not null default '',
  added_at timestamptz not null default now(),
  primary key (account_id, ssid)
);
alter table public.pax_speaker_wifi enable row level security;
revoke all on public.pax_speaker_wifi from anon, authenticated;
create table if not exists public.pax_speaker_seen (
  account_id uuid primary key references public.pax_accounts(id) on delete cascade,
  seen_at timestamptz not null default now(),
  wifi text
);
alter table public.pax_speaker_seen enable row level security;
revoke all on public.pax_speaker_seen from anon, authenticated;
-- functions: pax_speaker_wifi_add(token, ssid, pass), pax_speaker_wifi_remove(token, ssid),
-- pax_speaker_wifi_list(token, speaker_wifi default null)  (see the migration "pax_speaker_wifi")

-- Natural voice: the phone makes it, the speaker downloads and plays it.
-- pax_speaker_msgs: + voice (phone will make the voice), + voice_state (none | making | ready | failed)
-- pax_speaker_audio(msg_id, account_id, audio bytea): 8-bit mu-law, 22050 Hz mono
-- functions: pax_speaker_send(token, text, voice default false), pax_speaker_voice_state(token, id, state),
--            pax_speaker_audio_put(token, id, base64), pax_speaker_audio_state(token, id), pax_speaker_audio_get(token, id)
-- (see the migration "pax_speaker_natural_voice")
