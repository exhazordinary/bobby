# Bobby

> **A Tamagotchi in reverse. You think you're looking after Bobby. Bobby is looking after you.**

Bobby is a small character who lives on an ESP-Mosaico on Atuk's table. You can blow him
away, tickle him, tuck him into bed and chat with him in simple English. Behind the play, Bobby
quietly checks in every day. If the house goes quiet, he asks if Atuk is okay. If Atuk
doesn't answer, the family's phone knows. And the family can call Atuk *through* Bobby.

Built for **Physical AI Hackathon Malaysia** (Agora × Espressif, 28 Nov 2026) · Track: **Social Impact**

---

## Why Bobby

- Malaysia is projected to reach ~15% aged 60+ around 2030. A Malaysian study found **32.6%** of
  older adults reporting social loneliness and **39.9%** emotional loneliness.
- Korea's Hyodol companion doll reached **10,000+** seniors living alone, with reported reductions
  in depressive symptoms. Nothing like it exists for Malaysia with the family in the loop.
- Every interaction on Bobby is also a gentle signal that Atuk is up and about. **Play is the check-in.**

---

## Hardware

| Part | Slot | Used for |
|---|---|---|
| ESP-Mosaico (ESP32-S31) | — | 480×480 touch screen, mic + speaker (ES8311), IMU (BMI270), vibration motor |
| Interaction module | **right** | PIR motion, ambient light, 2 touch buttons, 6 RGB LEDs, IR emitter |
| Camera module | **left (only slot it supports)** | "Bobby, look at this" photos |

> The camera's D2 pin shares GPIO33 with the USB Serial/JTAG port, which this firmware keeps switched off.
> Logs come over the USB-OTG serial port instead, and that keeps working with the camera attached
> (checked on the board, 28 Nov).

---

## Interactions (the fun part)

Every interaction has an **instant local reaction** (animation + haptics + LEDs, no cloud) and some
also become a **care fact** the check-in logic can use.

| # | You do | Sensor | Bobby does | Care fact |
|---|---|---|---|---|
| 1 | **Blow** on Bobby | mic loudness burst | Gets **blown off the screen**, tumbles back dizzy. Harder blow, further flight | `active` |
| 2 | Shake the board | IMU | Giggles, bounces, motor buzz | `active` |
| 3 | Tilt the board | IMU | Slides to the low side, clings to the edge | — |
| 4 | Put it face-down | IMU | "Good night", sleeps, check-ins pause | `goodnight` |
| 5 | Pick it up | IMU | Wakes, stretches, "Good morning!" | `morning_pickup` |
| 6 | Hold it still in your palm | IMU (gyro tremor) | Eyes close, **purrs** through the motor | `active` |
| 7 | Pat / tickle / poke the screen | touch | Happy / laughs / "Ouch!" | `active` |
| 8 | Walk past | **PIR** | Turns and waves "Hi Atuk!" (max once per 10 min) | `presence` |
| 9 | Turn the lights off / on | **ambient light** | Yawns + nightcap / wakes up with the room | `lights_on`, `lights_off` |
| 10 | Press left button | touch button | "Okay! Bobby will tell Aisyah that Atuk is doing fine." | `im_okay` |
| 11 | Hold right button | touch button | Calls the family (Agora RTC) | `call_family` |
| 12 | — | **6 LEDs** | Glow = mood · gentle pulse = family message waiting · amber pulse = check-in waiting | — |
| 13 | "Bobby, look at this!" | **camera** | Snaps a photo, comments on it ("Wow, nasi lemak!"), sends it to the family feed | `photo` |
| 14 | Family sets a birthday | mic | Cake with candles appears. **Atuk blows them out.** Family gets the photo | `active`, `photo` |
| 15 | "Bobby, turn on the fan" | **IR emitter** | Turns on the fan (stretch, needs a known NEC code) | — |

---

## The care loop

```
 play / move / talk / lights / PIR  ──►  facts (sensor-only, timestamped)
                                              │
                         quiet for 3 h in the day?
                                              ▼
            Bobby nudges (worried face, LED amber, heartbeat buzz, "Atuk? Bobby misses you…")
                                              │  no response in 30 min
                                              ▼
                        Family dashboard: AMBER → RED, with the last fact shown
                                              │
                     Family taps "Call Atuk" → their voice comes out of Bobby
```

- **Routines** (water, medicine, lunch): Bobby reminds once, asks once more, then stays quiet.
  Done only when Atuk **touches** Bobby or **shows a photo**. Reminders never alert the family.
- **Messages:** the family sends text → an envelope appears beside Bobby → Atuk taps Bobby and he reads it aloud.
  Atuk says "Bobby, tell Aisyah…" → his own words land on her dashboard.

### Rules we don't break
1. **Facts come from sensors, never from the AI.** The LLM can *read* facts. It can't mark a routine done,
   raise an alert or clear one. If Atuk says "I took my medicine", Bobby says "Well done! Tap me so I can tell Aisyah."
2. **Bobby reminds and checks in. He does not monitor health, diagnose or give medical advice.**
3. **Family sees facts, not conversations.** Transcripts never go to the family page.
4. **Demo data only lives in memory.** Nothing is stored after the session.

---

## Architecture

```
 ESP-Mosaico + interaction + camera            Agora Cloud (ConvoAI, all Agora-managed models)
 ┌──────────────────────────────┐     audio   ┌──────────────────────────────────────────────┐
 │ Bobby UI (LVGL)               │◄───WHIP───►│ RTC channel bobby-01 (string uids)            │
 │ sensors → events              │            │  device 1001 · family 2001 · agent 9000       │
 │ commands → anims/LEDs/motor   │            │  Ares STT → gpt-4.1-mini → MiniMax/OpenAI TTS │
 └──────────────┬───────────────┘            └──────────────────────┬───────────────────────┘
                │ HTTPS /device/sync (1 s)              MCP tools    │  ▲ start · say · update
                ▼                                (streamable HTTP)  ▼  │ (agora-agents SDK)
 ┌──────────────────────────────────────────────────────────────────────┴──────┐
 │ Backend (FastAPI, backend/)                                                  │
 │  /session/start|stop   start/stop Bobby's agent, WHIP token for the board    │
 │  /device/sync /photo   events → facts → care engine + routines → commands    │
 │  /mcp                  take_photo · show_emote · send_message_to_family ·    │
 │                        get_care_summary (no tool can create facts)           │
 │  /family/<token>       live page over WebSocket, messages, photos, Call Atuk │
 └──────────────────────────────────────────────────────────────────────────────┘
       exposed through a cloudflared tunnel so Agora's cloud can reach /mcp
```

**No vendor keys.** Speech-to-text (Ares), the LLM (`gpt-4.1-mini`) and text-to-speech run as
Agora-managed models, so the backend needs only the Agora App ID and Certificate. Bobby acts in the
world through **MCP tools** on our backend. Live facts reach the LLM through `session.update()`
(debounced), and scripted lines (reminders, nudges, greetings) go out through `session.say()`.

**Functional core, imperative shell.** `backend/src/bobby/domain` is pure: the event contract,
event → fact mapping, the care state machine (`OK → NUDGING → AMBER → RED`), routines and the
persona. `services/` holds the I/O: the hub, the effect runner, the Agora voice adapter, tokens,
the family bus and vision. `api/` holds the FastAPI routers.

**Firmware seam:** [`qiuyanli1990/mosaico-BotStation`](https://github.com/qiuyanli1990/mosaico-BotStation)
`main/session.c → start_active()` calls our `POST /session/start` instead of Bot Station. The response
keeps the stock `data` shape (`parse_conversation()` still works, minus the bound-agent check) and adds
`data.whip {url, token}`, signed on the server, so the app certificate can leave the device.

---

## Interface contract v2

Every device call sends `X-Device-Key: <API_KEY>`.

Device → backend, every 1 s, `POST /device/sync`:
```json
{
  "device_id": "bobby-01",
  "events": [
    {"type": "blow", "strength": 0.8},
    {"type": "pir"},
    {"type": "light", "state": "off"},
    {"type": "touch", "zone": "head"},
    {"type": "button", "id": "left", "action": "press"}
  ]
}
```
- Events: `blow{strength 0..1}`, `shake`, `tilt`, `face_down`, `face_up`, `held`,
  `touch{zone: head|body|envelope|cake}`, `pir`, `light{state: on|off}` (the device does the hysteresis),
  `button{id: left|right, action: press|hold}`, `photo_taken`.
- `t` is optional; the backend stamps arrival time. At most 100 events per sync.
- Unknown types or extra fields are rejected with HTTP 422, never silently ignored.

Backend → device (response):
```json
{
  "commands": [
    {"type": "emote", "name": "happy"},
    {"type": "haptic", "pattern": "HEARTBEAT"},
    {"type": "deliver", "from": "Aisyah"},
    {"type": "incoming_call", "from": "Aisyah"},
    {"type": "call_ended"},
    {"type": "birthday", "name": "Atuk"},
    {"type": "take_photo"}
  ],
  "status": {"alert": "ok", "mode": "awake", "pet_time": "09:30",
             "pending": {"message": false, "checkin": false}}
}
```
- Emotes: `happy, sad, sleepy, worried, love, excited, dizzy, eating`. `leds{pattern, color}` is also
  available.
- LEDs follow `status`: `alert != ok` or `pending.checkin` = amber pulse, `pending.message` = gentle pulse.
- Session: `POST /session/start {"device_id"}` → 201. `POST /session/stop {"device_id", "reason"}` → 204.
- Photos: `POST /device/photo`, raw JPEG body (max 2 MB), headers `Content-Type: image/jpeg` and
  `X-Device-Id`. The photo is the `photo` fact. Bobby comments on it out loud, and it lands in the
  family feed.

---

## Team split (2 people)

Person A builds the firmware on their own laptop. Haz's laptop has the pinned ESP-IDF as a fallback
build station. Person B only needs Python (uv), one HTML file and the Agora App ID + Certificate.

### Person A — Device (C / ESP-IDF)
- [ ] Flash stock BotStation and talk to the stock agent once (proves audio path)
- [ ] Run BSP examples `interaction_board_demo` and `camera_photo_app` once (proves both modules)
- [x] Seam swap: `bobby_backend.c` calls `POST /session/start` and passes `data.whip.url/token` to `start_webrtc()`; skip Bot Station pairing (`app_set_pairing_ready(true)`)
- [x] Bobby on screen: a squishy blob mascot in the voice screen's badge (idle, happy, sleepy, worried, dizzy, eating, envelope). Its outline follows the voice state; blown-away is still to do
- [ ] Sensor task: IMU gestures (thresholds from `examples/imu_gesture`), blow detection from mic level
- [ ] Interaction task: `mosaico_interact_read_inputs()` → PIR, light, buttons; LED patterns via `mosaico_interact_led_*`
- [ ] Haptics task (`bsp_motor_set`): BOUNCE, PURR, HEARTBEAT
- [x] `/device/sync` client + command handler
- [x] Camera: capture one JPEG on the `take_photo` command → `POST /device/photo` (the backend turns it upright)
- [ ] Stretch: birthday candles, IR fan (`mosaico_interact_ir_send_nec`)

### Person B — Brain + Family (Python + web)
- [ ] Agora project: App ID + App Certificate with ConvoAI enabled
- [x] Backend (FastAPI, uv, pinned deps) + `cloudflared` tunnel
- [x] `/session/start`: Agora-managed agent (Ares STT, `gpt-4.1-mini`, managed TTS) + Bobby persona + MCP tools
- [x] Facts + check-in engine + routines on an accelerated clock (1 real min = 1 Bobby hour) + dev clock controls
- [x] Family page: status (green/amber/red + why), timeline, routines, messages, photo feed, birthday
- [x] Family call: agent steps out, the page joins the channel as uid 2001, agent rejoins after the call
- [x] Vision for `/device/photo` (Gemini when `GEMINI_API_KEY` is set, scripted comment otherwise)
- [x] pytest for contract, facts, care, routines, runner, voice config, MCP tools, APIs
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
| 0:08 | Lights on, Atuk walks past (PIR) | Bobby wakes with the room, waves "Hi Atuk!" |
| 0:18 | Atuk blows on Bobby | Bobby flies off-screen, tumbles back dizzy. Laugh |
| 0:28 | "Bobby, look at this!" holds up breakfast | Photo + "Wow, roti canai!" → appears on Aisyah's phone |
| 0:40 | Medicine reminder; Atuk *says* "I took it" | "Well done! Tap Bobby so I can tell Aisyah." → tap → ✓ on phone |
| 0:55 | Clock jumps 3 h, house quiet | Bobby worried, LEDs amber, heartbeat buzz → phone turns **amber** |
| 1:08 | Aisyah taps **Call Atuk** | Her voice comes **out of Bobby**. Phone back to green |
| 1:25 | Aisyah sets a birthday | Cake appears. Atuk blows out the candles. Photo to Aisyah |
| 1:45 | Lights off | Bobby puts on his nightcap. "Good night, Atuk." |
| 1:52 | End card | "Bobby. You look after him. He looks after you." |

---

## Run it

Start the backend first. The board needs its tunnel URL baked into the firmware.

### Backend (Person B)

**Once:** install [uv](https://docs.astral.sh/uv/) and `cloudflared` (`brew install cloudflared`), then:
```sh
cd backend
uv sync                                                  # Python 3.12, exact pins from uv.lock
cp .env.example .env
python3 -c "import secrets; print(secrets.token_urlsafe(24))"   # run 3x: API_KEY, FAMILY_TOKEN, MCP_TOKEN
```
In `.env`, fill in `AGORA_APP_ID` and `AGORA_APP_CERTIFICATE` (ConvoAI enabled) and the three tokens.
`GEMINI_API_KEY` is optional; without it, photos get a scripted comment instead of an AI caption.

**Terminal 1, the tunnel** (leave it running all day; a restart gives a new URL):
```sh
cloudflared tunnel --no-autoupdate --url http://localhost:8000
```
Copy the `https://<words>.trycloudflare.com` URL it prints into:
- `PUBLIC_URL` in `backend/.env` (so Agora's cloud can reach `/mcp`)
- `CONFIG_MYBOT_BOBBY_BACKEND_URL` in `firmware/mosaico-BotStation/sdkconfig.local`, then rebuild and flash the board

**Terminal 2, the backend:**
```sh
cd backend
uv run uvicorn bobby.main:create_app --factory --port 8000
```

**Check it:**
```sh
curl https://<tunnel>/healthz                            # {"status":"ok"}
cd backend && echo "$(grep ^PUBLIC_URL= .env | cut -d= -f2)/family/$(grep ^FAMILY_TOKEN= .env | cut -d= -f2)"
```
The second line prints the family page link (status, messages, photo feed, Call Atuk). Add `?dev=1` for
the demo clock controls and **Be Bobby**, which makes the laptop Bobby's mic and speaker.

- **Restarting uvicorn stops Bobby's voice agent.** Tap **Stop**, then **Start** on Bobby's screen to get it back.
  Messages and photos live in memory and reset on restart.
- MCP tools: `https://<tunnel>/mcp` with `Authorization: Bearer <MCP_TOKEN>`. Browse them with
  `npx @modelcontextprotocol/inspector` (transport: Streamable HTTP).
- `PHOTO_ROTATE_CCW` (default `90`) turns camera photos upright. Change it if the camera is mounted differently.
- Stop everything with Ctrl+C in both terminals.
- Checks: `uv run pytest && uv run ruff check src && uv run mypy src`

### Firmware (Person A)
Toolchain is the pinned ESP-IDF from `mosaico-BotStation`. Bootstrap also applies the third-party patches,
including the PSRAM DMA fix that stops the screen freezing. Re-run it after every pull.
```sh
cd firmware/mosaico-BotStation
python3 scripts/bootstrap.py --install-idf     # first time ~1.7 GB; later runs only reapply patches
cp sdkconfig.local.example sdkconfig.local     # gitignored, see below
bash scripts/idf.sh --preview set-target esp32s31   # first build only: it regenerates sdkconfig
bash scripts/idf.sh build
# download mode: power off, hold BOOT, tap POWER, release BOOT
bash scripts/idf.sh -p /dev/cu.usbmodemXXXX flash   # about 2 minutes; it reboots by itself
bash scripts/idf.sh -p /dev/cu.usbmodemYYYY monitor --no-reset   # the running board shows up on a different port
```
`sdkconfig.local` needs `CONFIG_MYBOT_BOBBY_BACKEND_URL` (the tunnel URL), `CONFIG_MYBOT_BOBBY_DEVICE_KEY`
(same value as `API_KEY`) and `CONFIG_MYBOT_BOBBY_DEVICE_ID` (`bobby-01`). The URL is compiled in, so a new
tunnel means rebuild + reflash. UI previews without the board: `bash tests/ui/run_ui_tests.sh`.
If `.tools/` already exists in another checkout, symlink it: it contains absolute paths.
Recovery: the official web flasher at https://mosaico.ai/en/firmware restores Vibe Mode.

---

## Submission checklist (deadline 3:30 PM)
- [ ] Public repo (this one), tested in a private window
- [ ] Demo video ≤ 2 min, real board, full care loop
- [ ] Architecture image in this README
- [ ] Agora explanation: ConvoAI (Agora-managed STT + LLM + TTS, MCP tools on our backend) = Bobby's voice + brain; RTC = family call into the same device
- [ ] Track: Social Impact

## On hold
**Wi-Fi presence sensing (CSI).** Verified that the ESP32-S31 supports it (`SOC_WIFI_CSI_SUPPORT`, and
`esp_wifi_set_csi_rx_cb` is in the S31 Wi-Fi library). Parked to keep scope. PIR covers presence for now.

## Credits
- [`qiuyanli1990/mosaico-BotStation`](https://github.com/qiuyanli1990/mosaico-BotStation): firmware base (Agora WebRTC on Mosaico)
- [`esp-mosaico/esp-mosaico-bsp`](https://github.com/esp-mosaico/esp-mosaico-bsp): board, interaction and camera drivers, IMU gesture thresholds
- [`AgoraIO/agora-agents-python`](https://github.com/AgoraIO/agora-agents-python): Conversational AI SDK
