# Bobby

> **A Tamagotchi in reverse. You think you're looking after Bobby. Bobby is looking after you.**

Bobby is a small character who lives on an ESP-Mosaico on Atuk's table. You can blow him
away, tickle him, tuck him into bed and talk to him in BM or Manglish. Behind the play, Bobby
quietly checks in every day. If the house goes quiet, he asks if Atuk is okay. If Atuk
doesn't answer, the family's phone knows. And the family can call Atuk *through* Bobby.

Built for **Physical AI Hackathon Malaysia** (Agora × Espressif, 28 Nov 2026) · Track: **Social Impact**

---

## Why Bobby

- Malaysia is projected to reach ~15% aged 60+ around 2030. A Malaysian study found **32.6%** of
  older adults reporting social loneliness and **39.9%** emotional loneliness.
- Korea's Hyodol companion doll reached **10,000+** seniors living alone, with reported reductions
  in depressive symptoms. Nothing like it exists for Malaysia, in our languages, with the family in the loop.
- Every interaction on Bobby is also a gentle signal that Atuk is up and about. **Play is the check-in.**

---

## Hardware

| Part | Slot | Used for |
|---|---|---|
| ESP-Mosaico (ESP32-S31) | — | 480×480 touch screen, mic + speaker (ES8311), IMU (BMI270), vibration motor |
| Interaction module | **right** | PIR motion, ambient light, 2 touch buttons, 6 RGB LEDs, IR emitter |
| Camera module | **left (only slot it supports)** | "Bobby, look at this" photos |

> ⚠ With the camera attached, USB Serial/JTAG logging is disabled (GPIO33 is shared with camera D2).
> Flash over USB in download mode, read logs over **UART**. See `esp-mosaico-bsp/examples/camera_photo_app`.

---

## Interactions (the fun part)

Every interaction has an **instant local reaction** (animation + haptics + LEDs, no cloud) and some
also become a **care fact** the check-in logic can use.

| # | You do | Sensor | Bobby does | Care fact |
|---|---|---|---|---|
| 1 | **Blow** on Bobby | mic loudness burst | Gets **blown off the screen**, tumbles back dizzy. Harder blow, further flight | `active` |
| 2 | Shake the board | IMU | Giggles, bounces, motor buzz | `active` |
| 3 | Tilt the board | IMU | Slides to the low side, clings to the edge | — |
| 4 | Put it face-down | IMU | "Selamat malam", sleeps, check-ins pause | `goodnight` |
| 5 | Pick it up | IMU | Wakes, stretches, "Selamat pagi!" | `morning_pickup` |
| 6 | Hold it still in your palm | IMU (gyro tremor) | Eyes close, **purrs** through the motor | `active` |
| 7 | Pat / tickle / poke the screen | touch | Happy / laughs / "Aduh!" | `active` |
| 8 | Walk past | **PIR** | Turns and waves "Hai Atuk!" (max once per 10 min) | `presence` |
| 9 | Turn the lights off / on | **ambient light** | Yawns + nightcap / wakes up with the room | `lights_on`, `lights_off` |
| 10 | Press left button | touch button | "Okay! Bobby tell family Atuk sihat." | `im_okay` |
| 11 | Hold right button | touch button | Calls the family (Agora RTC) | `call_family` |
| 12 | — | **6 LEDs** | Glow = mood · gentle pulse = family message waiting · amber pulse = check-in waiting | — |
| 13 | "Bobby, tengok ni!" | **camera** | Snaps a photo, comments on it ("Wah, nasi lemak!"), sends it to the family feed | `photo` |
| 14 | Family sets a birthday | mic | Cake with candles appears. **Atuk blows them out.** Family gets the photo | `active` |
| 15 | "Bobby, buka kipas" | **IR emitter** | Turns on the fan (stretch, needs a known NEC code) | — |

---

## The care loop

```
 play / move / talk / lights / PIR  ──►  facts (sensor-only, timestamped)
                                              │
                         quiet for 3 h in the day?
                                              ▼
            Bobby nudges (worried face, LED amber, heartbeat buzz, "Atuk? Bobby rindu…")
                                              │  no response in 30 min
                                              ▼
                        Family dashboard: AMBER → RED, with the last fact shown
                                              │
                     Family taps "Call Atuk" → their voice comes out of Bobby
```

- **Routines** (water, medicine, lunch): Bobby reminds once, asks once more, then stays quiet.
  Done only when Atuk **touches** Bobby or **shows a photo**. Reminders never alert the family.
- **Messages:** family sends text → Bobby walks in with an envelope and reads it aloud.
  Atuk says "Bobby, bagitau Aisyah…" → his own words land on her dashboard.

### Rules we don't break
1. **Facts come from sensors, never from the AI.** The LLM can *read* facts. It can't mark a routine done,
   raise an alert or clear one. If Atuk says "dah makan ubat", Bobby says "Bagus! Tap me so I can tell Aisyah."
2. **Bobby reminds and checks in. He does not monitor health, diagnose or give medical advice.**
3. **Family sees facts, not conversations.** Transcripts never go to the family page.
4. **Demo data only lives in memory.** Nothing is stored after the session.

---

## Architecture

```
 ESP-Mosaico + interaction + camera            Agora Cloud
 ┌──────────────────────────────┐     audio   ┌────────────────────────────────────┐
 │ Bobby UI (LVGL)               │◄───WHIP───►│ RTC channel  bobby-<id>             │
 │ sensors → events              │            │  device uid 1001 · family uid 2001  │
 │ commands → anims/LEDs/motor   │            │  agent  uid 9000 (Bobby's voice)    │
 └──────────────┬───────────────┘            │  STT → CustomLLM ─┐ → TTS            │
                │ HTTPS /device/sync (1 s)    └───────────────────┼────────────────┘
                ▼                                                 │
 ┌──────────────────────────────────────────┐                     │
 │ Backend (FastAPI)                         │◄────────────────────┘ POST /v1/chat/completions
 │  /session/start  /device/sync  /photo     │   proxy: inject LIVE FACTS, strip [emote] tags,
 │  facts + check-in rules + routines        │          forward to an OpenAI-compatible model
 │  /v1/chat/completions (LLM proxy)         │
 │  /family/*  (WebSocket + RTC token)       │◄──── Family page (phone): status, timeline,
 └──────────────────────────────────────────┘      messages, "Call Atuk" (agora-rtc-sdk-ng)
       exposed via a tunnel (cloudflared) so Agora's cloud can reach the proxy
```

**Firmware base:** [`qiuyanli1990/mosaico-BotStation`](https://github.com/qiuyanli1990/mosaico-BotStation)
(Agora MyBot WebRTC client for Mosaico, already builds on our laptop). We change **one call**:
`main/session.c → start_active()` calls `bot_station_start_conversation(&conversation)`. We replace it with
`bobby_backend_start_conversation(&conversation)`, which asks *our* backend for `app_id / channel / uid /
agent_uid`. Our backend starts the Agora agent with *our* persona and LLM proxy. WebRTC, AEC and audio stay untouched.

---

## Interface contract (agree on this first, then work in parallel)

Device → backend, every 1 s, `POST /device/sync`:
```json
{
  "device_id": "bobby-01",
  "events": [
    {"t": 1732780000123, "type": "blow", "strength": 0.8},
    {"t": 1732780001200, "type": "pir"},
    {"t": 1732780002000, "type": "light", "level": 12},
    {"t": 1732780003000, "type": "touch", "zone": "head"},
    {"t": 1732780004000, "type": "button", "id": "left"}
  ]
}
```
Event `type` values: `blow, shake, tilt, face_down, face_up, held, touch, pir, light, button, photo_taken`.
Unknown types are rejected by the backend (HTTP 422), never silently ignored.

Backend → device (response):
```json
{
  "commands": [
    {"type": "emote", "name": "happy"},
    {"type": "leds", "pattern": "pulse", "color": [255, 160, 0]},
    {"type": "haptic", "pattern": "HEARTBEAT"},
    {"type": "deliver", "from": "Aisyah"},
    {"type": "incoming_call", "from": "Aisyah"},
    {"type": "call_ended"},
    {"type": "birthday", "name": "Atuk"}
  ],
  "status": {"alert": "ok", "pet_time": "09:30"}
}
```
Emotes: `happy, sad, sleepy, worried, love, excited, dizzy, eating`.
Photos: `POST /device/photo` (JPEG body, `X-Device-Id` header) → backend stores in memory, runs vision, `session.say()` the comment.

---

## Team split (2 people)

The ESP-IDF toolchain is already installed on Haz's laptop, so firmware lives there.
Person B only needs Python, Node-free web (one HTML file) and an Agora App ID.

### Person A — Device (C / ESP-IDF)
- [ ] Flash stock BotStation and talk to the stock agent once (proves audio path)
- [ ] Run BSP examples `interaction_board_demo` and `camera_photo_app` once (proves both modules)
- [ ] Seam swap: `bobby_backend.c` + `session.c` edits; skip Bot Station pairing
- [ ] Bobby on screen: idle, happy, sleepy, worried, dizzy, blown-away, eating, envelope
- [ ] Sensor task: IMU gestures (thresholds from `examples/imu_gesture`), blow detection from mic level
- [ ] Interaction task: `mosaico_interact_read_inputs()` → PIR, light, buttons; LED patterns via `mosaico_interact_led_*`
- [ ] Haptics task (`bsp_motor_set`): BOUNCE, PURR, HEARTBEAT
- [ ] `/device/sync` client + command handler
- [ ] Camera: capture one JPEG on command or voice trigger → `POST /device/photo`
- [ ] Stretch: birthday candles, IR fan (`mosaico_interact_ir_send_nec`)

### Person B — Brain + Family (Python + web)
- [ ] Agora project: App ID + App Certificate with ConvoAI enabled → share with A for `sdkconfig.local`
- [ ] Backend skeleton (FastAPI) + `cloudflared` tunnel; pin deps (`pip freeze`)
- [ ] `/session/start`: start agent with `CustomLLM(base_url=<tunnel>/v1/chat/completions)` + Bobby persona
- [ ] LLM proxy: inject LIVE FACTS, strip `[emote]` tags → device commands, in-character failure line
- [ ] Facts + check-in rules + routines on an accelerated clock (1 real min = 1 Bobby hour) + `/dev/clock` jump
- [ ] Family page: status (green/amber/red + why), facts timeline, messages, photo feed
- [ ] Family call: page joins the RTC channel (`generate_client_token`), proxy stays silent during the call
- [ ] Vision for `/device/photo`
- [ ] pytest for check-in, routines, proxy tag-splitting, contract validation
- [ ] Owns the submission: README, architecture image, Agora explanation, 2-min video edit

### Timeline
| Time | Person A (Device) | Person B (Brain + Family) |
|---|---|---|
| 10:00–11:00 | Flash stock firmware; run interaction + camera examples | Agora project, backend skeleton, tunnel, persona draft |
| 11:00–11:15 | **Together: confirm the interface contract above** | |
| 11:15–12:30 | Seam swap, Bobby on screen, IMU + blow + touch | `/session/start`, proxy, `/device/sync`, facts |
| 12:30–1:30 | Interaction module (PIR, light, buttons, LEDs), haptics | Check-in rules, routines, family page live |
| **1:30** | **Checkpoint: voice works on the board + check-in loop works end to end** | |
| 1:30–2:15 | Camera photo, deliver/call UI | Family call, messages, vision |
| 2:15–2:45 | Birthday candles, polish | Record clips, README, architecture image |
| 2:45–3:20 | Freeze. Help record | Edit video, Agora explanation |
| 3:20–3:30 | **Submit. Test links in a private window** | |

**1:30 fallback:** if voice doesn't run on the board, run Bobby's voice from a laptop beside it
(web page in the same Agora channel) and keep all sensing on the board.

---

## Demo script (2 min)

| Time | Action | Shown |
|---|---|---|
| 0:00 | Lights off, Bobby asleep on the bedside table | "Atuk lives alone in Ipoh. Aisyah is in KL." |
| 0:08 | Lights on, Atuk walks past (PIR) | Bobby wakes with the room, waves "Selamat pagi Atuk!" |
| 0:18 | Atuk blows on Bobby | Bobby flies off-screen, tumbles back dizzy. Laugh |
| 0:28 | "Bobby, tengok ni!" holds up breakfast | Photo + "Wah, roti canai!" → appears on Aisyah's phone |
| 0:40 | Medicine reminder; Atuk *says* "dah makan" | "Bagus! Tap Bobby so I can tell Aisyah." → tap → ✓ on phone |
| 0:55 | Clock jumps 3 h, house quiet | Bobby worried, LEDs amber, heartbeat buzz → phone turns **amber** |
| 1:08 | Aisyah taps **Call Atuk** | Her voice comes **out of Bobby**. Phone back to green |
| 1:25 | Aisyah sets a birthday | Cake appears. Atuk blows out the candles. Photo to Aisyah |
| 1:45 | Lights off | Bobby puts on his nightcap. "Selamat malam, Atuk." |
| 1:52 | End card | "Bobby. You look after him. He looks after you." |

---

## Run it

### Firmware (Person A)
Toolchain is the pinned ESP-IDF from `mosaico-BotStation` (`scripts/bootstrap.py --install-idf`, ~1.7 GB).
Its `.tools/` contains absolute paths: don't copy it, symlink it from the existing checkout.
```sh
cp sdkconfig.local.example sdkconfig.local     # CONFIG_MYBOT_APP_ID / CONFIG_MYBOT_APP_CERT (gitignored)
bash scripts/idf.sh --preview set-target esp32s31
bash scripts/idf.sh build
# download mode: power off, hold BOOT, tap POWER
bash scripts/idf.sh -p /dev/cu.usbmodemXXXX flash
```
Recovery: the official web flasher at https://mosaico.ai/en/firmware restores Vibe Mode.

### Backend (Person B)
```sh
cd backend && python3 -m venv .venv && source .venv/bin/activate
pip install --timeout 60 agora-agents fastapi uvicorn httpx pytest && pip freeze > requirements.txt
cp .env.example .env        # AGORA_APP_ID, AGORA_APP_CERTIFICATE, LLM key, PUBLIC_URL
uvicorn app:app --port 8000
cloudflared tunnel --url http://localhost:8000     # put the https URL in PUBLIC_URL
pytest
```

---

## Submission checklist (deadline 3:30 PM)
- [ ] Public repo (this one), tested in a private window
- [ ] Demo video ≤ 2 min, real board, full care loop
- [ ] Architecture image in this README
- [ ] Agora explanation: ConvoAI = Bobby's voice + brain; RTC = family call into the same device
- [ ] Track: Social Impact

## On hold
**Wi-Fi presence sensing (CSI).** Verified that the ESP32-S31 supports it (`SOC_WIFI_CSI_SUPPORT`, and
`esp_wifi_set_csi_rx_cb` is in the S31 Wi-Fi library). Parked to keep scope. PIR covers presence for now.

## Credits
- [`qiuyanli1990/mosaico-BotStation`](https://github.com/qiuyanli1990/mosaico-BotStation): firmware base (Agora WebRTC on Mosaico)
- [`esp-mosaico/esp-mosaico-bsp`](https://github.com/esp-mosaico/esp-mosaico-bsp): board, interaction and camera drivers, IMU gesture thresholds
- [`AgoraIO/agora-agents-python`](https://github.com/AgoraIO/agora-agents-python): Conversational AI SDK
