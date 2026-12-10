# Brazen Head: Ghost in the Machine

The code for **the Brazen Head**, a talking brass oracle built for the Physical Computing module (Design Engineering, Imperial College London). Group 5: Sebastian Lawrence and Uthman Zakiuddin.

**Result:** 12/12 test questions answered from 158 notes, with a median of 1.5 s per answer, on about £45 of a £50 budget.

<p align="center"><img src="images/mimir.jpg" alt="The finished brass head on its wooden plinth, mouth open, with the laptop server behind" width="420"></p>

You feed the head a token and ask it a question out loud. It chews the token, opens its eyes, turns to face you and answers in a deep, metallic voice. Then it gives away its secret: the answer was never oracular wisdom, just **your own course notes**. A small local LLM answers only from an Obsidian vault of Design Engineering notes, and the head tells you which note the answer came from.

> *Mystify, then demystify.* The head plays on the mystique around LLMs, then reveals that your own past work did the thinking.

Everything runs **locally**: no cloud, no API keys. A **Bela Gem Stereo** in the plinth runs the ritual (mics, token sensor, servos, stepper, eyes, speakers). A **laptop** connected over USB does the listening, thinking and speaking.

> **AI disclosure:** the code in this repository was written primarily with Anthropic's Claude, with human oversight, checking, and digital and physical testing.

**Contents:** [The ritual](#the-ritual) · [How it works](#how-it-works) · [Repository](#repository) · [Hardware](#hardware) · [Laptop setup](#laptop-setup) · [Bela setup](#bela-setup) · [Running a demo](#running-a-demo) · [Bela behaviour and settings](#bela-behaviour-and-settings) · [Server](#server) · [Testing and calibration](#testing-and-calibration) · [Troubleshooting](#troubleshooting) · [Credits](#credits)

---

## The ritual

| Step | What happens | How |
|---|---|---|
| **1 Feed** | Drop a token into the mouth | 3D-printed 22 × 3 mm token breaks an IR beam in the throat |
| **2 Chew** | The jaw chews the token | MG90S servo, 2:1 lever, 4 chews in 1.5 s |
| **3 Wake** | Eyelids open, eyes light | FS90 servo drives both lids; amber LEDs fade up |
| **4 React** | The head turns to face your voice | 28BYJ-48 stepper, 16T → 72T gears (4.5:1); direction from the left/right mic loudness |
| **5 Speak** | It answers, with the jaw following the voice | Answer length = **1 sentence per token** (1–6) |
| **6 Reveal** | It names the note the answer came from, then sleeps | Lids close, eyes fade, jaw eases back to its gape, head returns to centre |

While the laptop thinks, the head plays a slow brassy throb and its eyes pulse in time with it. If nobody asks a question within 20 s, it goes back to sleep and the tokens are lost. If the question isn't covered by the notes, it refuses ("The Head knows not…") and may point to the nearest note you did write. If it hears nothing, it says "Speak up, mortal".

---

## How it works

```
 visitor ──voice──► 2 mics ─┐
 token ──IR beam───────────►│ Bela Gem Stereo                    laptop (this repo, server.py)
                            │  records the question  ──WAV──►   /ritual
                            │                                     1 Whisper: speech → text
                            │  throb + pulsing eyes while waiting 2 hybrid search over the vault
                            │                                     3 qwen3.5:4b: answer or refuse
                            │  plays the answer      ◄──WAV──     4 Piper voice + brass effect
                            │  jaw lip-syncs to it
                            └► servos (jaw, lids), stepper (head turn), eye LEDs, amp + 2 speakers
```

1. **Listen:** faster-whisper (`small.en`, on the CPU) turns the question into text. The Bela's 44.1 kHz audio is low-pass filtered before it's resampled to 16 kHz, so mic hiss doesn't fold into the speech band. Whisper is given the note titles and a list of course jargon, so words like "Chvorinov" and "martensite" are spelled correctly, and its voice-activity filter stops it "hearing" words in noise.
2. **Search:** the question is matched against ~750 chunks of the vault in two ways, by meaning (`nomic-embed-text` embeddings) and by exact keywords (BM25). The rankings are merged with reciprocal rank fusion, and the top 3 passages go to the model.
3. **Think:** `qwen3.5:4b` (via Ollama, on the GPU) first decides whether the passages actually answer the question. If they do, it answers in character, in plain spoken sentences with equations said in words. A similarity score alone couldn't make this call: "How does a jet engine work?" scored higher than real questions, because a note mentions turbine blades.
4. **Reveal:** the code, not the model, names the note(s) the answer came from, so the source can't be made up.
5. **Speak:** Piper (`en_GB-alan-medium`) speaks the answer about two semitones deeper, through a comb-filter "inside a brass head" effect, then pauses and speaks the reveal.

**Timing:** about **4–5 s** from the end of the question to the reply (listen ~1.7 s, think ~2 s, speak ~0.3 s). Test set: 12/12, with 6 answered from the right note and 6 off-topic questions refused.

---

## Repository

| Path | What it is |
|---|---|
| **`bela/final/`** | **The final Bela code**: the full ritual with the head turn, condensed from `full_test` (same behaviour and tuned values, without the test setups). Copy its `render.cpp` into a Bela project to run the head. |
| `bela/full_test/` | The testing and calibration version of the ritual (30 Nov), as a Bela project: the full ritual plus servo calibration modes, a no-token mode, the old button option and tuning printouts |
| `bela/brazen_head_turn/` | The same 30 Nov code, under its original project name |
| `bela/hardware_test/` | Checks the eye LEDs, eyelids, jaw and break-beam on their own: steps through each in a loop and prints every token. No laptop needed |
| `bela/stepper_test/` | Stepper check: direction, then ±30° and ±90° sweeps |
| `bela/beam_test/` | Break-beam check: prints the token pin and how long each token blocked it |
| `bela/brazen_head/` | The first Bela ritual (9 Nov): one mic, token button and eyes only |
| **`server/`** | **The laptop server and its tools** (run everything from inside this folder): |
| `server/server.py` | The server the Bela talks to |
| `server/head.py` | The head's "mind": prompt, verdict, refusals, reveal, speech-safe text |
| `server/vault_index.py` | Reading notes, chunking at bold headers, embeddings, hybrid search |
| `server/indexer.py`, `server/search.py` | Build the index; test retrieval |
| `server/listen.py` | Speech-to-text (faster-whisper), WAV decoding, resampling, laptop-mic recording |
| `server/voice.py`, `server/try_voices.py` | Piper voice, pitch and brass effect; voice audition |
| `server/ask.py`, `server/talk.py` | Text and spoken testers that run on the laptop alone |
| `server/config.py` | All server settings |
| `server/questions.txt` | Test set |
| `server/requirements.txt` | Python packages |

Not committed (see `.gitignore`): `.venv/` (at the top of the folder), and inside `server/`: `index/` (rebuilt by `indexer.py`), `voices/` (downloaded), `samples/`, `heard/` (the newest 30 questions as WAVs), `ritual_log.jsonl` (every exchange: what was heard, the answer, the notes used, timings).

---

## Hardware

| Part | Bela pin | Notes |
|---|---|---|
| Stepper (28BYJ-48 + ULN2003) | D0–D3 → IN1–IN4 | Head turn; faces at most 60° to either side, software limit ±115° (hard stops ~±122°) |
| IR break-beam receiver | D9 | Token sensor, 10 kΩ pull-up to 3.3 V; reads 1 with the chute clear, 0 while a token blocks it |
| Eye LEDs | D10 (right), D11 (left) | Through 440 Ω (2 × 220 Ω) each |
| Eyelid servo (FS90) | D12 (P2.29) | 860 µs closed, 1525 µs open |
| Jaw servo (MG90S) | D14 (P2.33) | 1700 µs closed, 1800–2100 µs moving, 1950 µs gape |
| Homing microswitch (optional) | D4 | COM → Bela 3.3 V, NO → D4, 10 kΩ from D4 to Bela GND. Pressed by the cam under the big gear whenever the head is turned to its right |
| Two capsule mics (in the plinth) | LINE IN L / R | Bias from the Bela's 3.3 V; mixed for the question. They don't turn, so their left/right loudness difference gives the angle the head turns to |
| PAM8403 amp + two 40 mm speakers (in the plinth) | PHONES L | One mono voice; amp L in jumpered to R in so both speakers play |

**Power:** the Bela runs from the laptop's USB. The servos, stepper and amp run from a separate 5 V board on **its own wall charger** (never the laptop), with a 1000 µF capacitor across its 5 V and GND. Exactly **one ground wire** joins the Bela to the power board: more than one, or both on the laptop's USB, makes the speakers crackle. Only one motor moves at a time to stay within the board's 2 A.

**Pin gotchas on the Gem Stereo:** the pins aren't in number order. D9 sits next to 5 V and D10 next to 3.3 V, and D13 is not next to D12 (it's the last pin of P2), so always check the printed labels. The full labelled circuit diagram is in the portfolio.

---

## Laptop setup

**Needs:** Windows, Python 3.10+, [Ollama](https://ollama.com), an Obsidian vault of notes, and an NVIDIA GPU with 6 GB or more (tested on an RTX PRO 500).

```powershell
# 1. Models for Ollama
ollama pull qwen3.5:4b
ollama pull nomic-embed-text

# 2. Python environment (made at the top of the repo, then work inside server/)
py -m venv .venv
.venv\Scripts\Activate.ps1          # if blocked: Set-ExecutionPolicy -Scope CurrentUser RemoteSigned
cd server
pip install -r requirements.txt

# 3. Build the search index (the vault is DesEng_Vault in your home folder; set BRAZEN_VAULT for another)
python indexer.py

# 4. Download the voice
python -m piper.download_voices en_GB-alan-medium --download-dir voices

# 5. Let the Bela, and only the Bela, reach the server (PowerShell as Administrator, once)
New-NetFirewallRule -DisplayName "Brazen Head 8000" -Direction Inbound -Protocol TCP -LocalPort 8000 -RemoteAddress 192.168.7.2 -Action Allow
```

Run all the Python commands from inside `server/`, with the virtual environment active: the index, voice, `heard/` folder and log all live there. The Whisper model downloads automatically the first time it listens. Re-run `python indexer.py` after editing notes; only changed chunks are re-embedded.

---

## Bela setup

1. Connect the Bela to the laptop over USB and open its IDE at http://bela.local (or http://192.168.7.2).
2. Make a new project (e.g. `brazen_head`) and replace its `render.cpp` with **`bela/final/render.cpp`** (drag the file into the IDE's file list, or paste it in). For testing and calibration, use `bela/full_test/render.cpp` the same way. The Bela only builds a file called `render.cpp`.
3. Check the Bela can reach the laptop. With the server running, type this in the IDE's console:
   `curl http://192.168.7.1:8000/health`
   It should print `{"ok": true, ...}`. If it doesn't, try `192.168.6.1`, and put the address that works in `SERVER` at the top of `render.cpp`.

Edits made in the Bela IDE are saved on the Bela, not on the laptop: copy any changes back into this folder.

---

## Running a demo

1. Plug the laptop into **mains power** and set Windows to "Best performance". On battery the LLM can slow from ~2 s to ~25 s per answer.
2. Start Ollama, then the server **inside its virtual environment** (otherwise Whisper and Piper don't load):
   ```powershell
   cd brazen_head_server
   .\.venv\Scripts\Activate.ps1
   cd server
   python server.py
   ```
   Wait until it has loaded the models and prints the address it's listening on.
3. Switch on the power board (on its own wall charger).
4. Turn the head by hand to face **straight ahead**: it treats its start-up position as 0°. (With `HOMING_ENABLED = true` it finds straight ahead itself with the switch, which takes up to about 25 s after Run.)
5. Run the project in the Bela IDE and wait a moment before feeding the first token, while the token sensor settles and the head learns the room's background noise.
6. Feed a token and ask a question. Ctrl+C on the laptop stops the server and frees the GPU.

---

## Bela behaviour and settings

**What the Bela does, state by state:**

| State | Head | Moves on when |
|---|---|---|
| **Asleep** | Eyes dark, lids shut, jaw ajar (a slot for the token), head facing forward | A token breaks the beam |
| **Awake** | Jaw chews, then lids open and eyes light; jaw closed | Speech is heard (or 20 s pass: back to sleep, tokens lost) |
| **Recording** | Records both mics mixed, plus 0.3 s from before speech started | 1.2 s of quiet, or 8 s in total. Blips under 0.4 s are ignored |
| **Thinking** | Sends the question and the token count to `/ritual`; throb plays, eyes pulse, **head turns to the voice** | The answer arrives (if the request fails, the tokens are given back) |
| **Answering** | Plays the answer and reveal; jaw follows the loudness of the voice | The answer ends: back to sleep, or keep listening if tokens are left |

**Rules that keep it safe and reliable:** the head never turns while the jaw chews, the answer waits until a turn has finished, the stepper's coils switch off when it's still, the two servo pulses are offset by 10 ms, and every servo pulse is clamped to safe limits.

**Settings** (at the top of `bela/final/render.cpp`):

| Setting | Value | Meaning |
|---|---|---|
| `SERVER`, `PORT` | `192.168.7.1`, 8000 | The laptop as the Bela sees it |
| `MIC_GAIN_DB` | 36 | Analogue mic gain; aim for question peaks of 0.3–0.5 |
| `START_FACTOR`, `MIN_START_LEVEL` | 4, 0.005 | Speech starts when the level is 4× the background and above this |
| `SILENCE_SECONDS`, `MAX_SECONDS` | 1.2, 8 | When recording stops |
| `AWAKE_SECONDS` | 20 | How long it waits for a question after a token |
| `OUTPUT_GAIN` | 0.5 | Level sent to the amp; set loudness with the amp's knob (keep it near 1 W) |
| `TOKEN_ACTIVE_HIGH` | false | The break-beam reads LOW while a token blocks it |
| `JAW_*_US`, `LID_*_US` | see Hardware | Servo positions, measured on the real head |
| `JAW_GATE_DB`, `JAW_FULL_DB` | −40, −14 | How loud the voice must be for the jaw to start moving and to open fully |
| `STEP_DIRECTION` | -1 | Flip if the head turns the wrong way |
| `TURN_DEG_PER_DB` | 14 | How far the head turns per dB of left/right loudness difference |
| `BALANCE_DEADBAND_DB` | 0.3 | Left/right differences smaller than this count as "in front" (no turn) |
| `TURN_MAX_DEG`, `TURN_MAX_DEG_S` | 60, 12 | Furthest it faces round; turning speed |
| `RIGHT_TRIM_DB` | 1.7 | Balances the two mics |
| `HOMING_ENABLED` | false | true: find straight ahead with the homing switch at start-up. Tokens are ignored until it's done; if the switch never changes, it gives up and uses the start position |
| `HOME_OFFSET_DEG` | 0 | Where the switch clicks, in degrees from straight ahead (+ = the head's left). Measure once: home with 0, then set it to how far the head ends up to its left of straight ahead |

---

## Server

`python server.py` loads the models, warms them up and listens on port 8000. Questions are handled one at a time. The models stay loaded only while the server runs: each request asks Ollama to keep them loaded, and Ctrl+C unloads them (don't set `OLLAMA_KEEP_ALIVE` globally).

| Endpoint | Send | Get back |
|---|---|---|
| `POST /ritual?tokens=2&rate=44100` | WAV of the spoken question (any format) | WAV of the answer, a 0.7 s pause and the reveal, in the head's voice, mono 16-bit at `rate`. Headers: `X-Heard`, `X-Notes`, `X-Answerable`, `X-Timings` (listen / think / speak) |
| `GET /health` | | `{"ok": true, "notes": 158, "chunks": 745, ...}` |
| `POST /listen` | WAV (any sample rate, mono or stereo) | `{"text": "...", "audio_seconds": 2.3, "transcribe_s": 0.6}` |
| `POST /ask` | `{"question": "...", "tokens": 3}` | `{"answerable": true, "answer": "...", "reveal": "...", "sources": [...], "timings": {...}}` |
| `POST /speak` | `{"text": "..."}` | WAV |

The Bela only uses `/ritual`; the others are for testing. PowerShell examples:

```powershell
Invoke-RestMethod http://localhost:8000/ask -Method Post -ContentType "application/json" `
    -Body '{"question": "what is chvorinov''s rule", "tokens": 2}'
Invoke-RestMethod http://localhost:8000/listen -Method Post -ContentType "audio/wav" -InFile q.wav
Invoke-WebRequest http://localhost:8000/speak -Method Post -ContentType "application/json" `
    -Body '{"text": "The Head knows not."}' -OutFile reply.wav
```

### Settings (`server/config.py`)

| Setting | Value | Meaning |
|---|---|---|
| `VAULT` | `DesEng_Vault` in your home folder | The Obsidian vault (read only; only `Modules/` is indexed). Set the `BRAZEN_VAULT` environment variable to use another folder |
| `ALLOWED_CLIENTS` | `192.168.7.2`, this laptop | The only addresses the server answers (see Security) |
| `CHAT_MODEL` / `EMBED_MODEL` | `qwen3.5:4b` / `nomic-embed-text` | Ollama models (`phi4-mini` also works as a backup) |
| `OLLAMA_URL` | `http://127.0.0.1:11434` | Not `localhost`, which adds about 2 s per request on Windows (IPv6 first) |
| `TOP_K`, `PASSAGE_MAX_WORDS` | 3, 250 | How much of the notes the model reads per question |
| `TEMPERATURE` | 0.2 | Kept low so formulas stay close to the notes |
| `SIMILARITY_FLOOR` | 0.40 | Below this, a question is refused without asking the model |
| `HINT_MIN_SIMILARITY` | 0.55 | A refusal only suggests a related note above this |
| `SENTENCES_PER_TOKEN`, `MIN_/MAX_SENTENCES` | 1, 1, 6 | Answer length per token |
| `DEFAULT_TOKENS` | 2 | Used only when no token count is sent |
| `VOICE_MODEL` | `voices/en_GB-alan-medium.onnx` | Piper voice |
| `VOICE_PITCH` | 0.9 | About 2 semitones deeper; the pace is kept the same |
| `VOICE_LENGTH_SCALE`, `VOICE_SENTENCE_PAUSE` | 1.0, 0.3 s | Speaking pace |
| `VOICE_BRASS` | 0.6 | Metallic effect strength (0 = off) |
| `WHISPER_MODEL` | `small.en` | `tiny.en` / `base.en` are faster but mishear more from the Bela's mics |
| `WHISPER_EXTRA_WORDS` | course jargon | Add any word Whisper keeps mishearing |
| `SAVE_QUESTIONS` | 30 | How many recent questions are kept in `heard/` |
| `SERVER_PORT` | 8000 | |

### Security

The server has no password, so it only answers the Bela and the laptop itself:

- **In the code:** `ALLOWED_CLIENTS` in `server/config.py` lists the addresses it answers: the Bela over its USB cable (`192.168.7.2`) and the laptop (`127.0.0.1`). Anything else gets "403 forbidden", and the server window prints `refused` with the address.
- **In Windows:** the firewall rule only lets `192.168.7.2` reach port 8000.

So nobody else on the same Wi-Fi (a university or café network) can make the head speak or keep it busy. The USB addresses (`192.168.7.x`) only exist on the cable between the laptop and the Bela, so they're safe to publish here.

---

## Testing and calibration

### On the laptop alone

From inside `server/`, with the virtual environment active:

| Command | What it does |
|---|---|
| `python indexer.py` | Build or update the index. `--dry-run` shows the chunking; `--rebuild` re-embeds everything |
| `python search.py "what is chvorinov's rule"` | Test retrieval. `--eval questions.txt` scores the test set |
| `python ask.py "question" -t 3` | Ask in text, as if 3 tokens were fed. `--debug` shows the passages and raw reply; `--speak` says it aloud; `--eval questions.txt` runs the test set with timings |
| `python talk.py` | The whole ritual with the laptop mic: press Enter, ask aloud, hear the answer and reveal |
| `python listen.py` | Say a question and see what Whisper heard. `--devices` lists microphones; `--file q.wav` transcribes a file |
| `python try_voices.py` | Hear candidate voices. `--pitch 1.0 0.9 0.85` compares depths; `--no-brass` removes the effect |

**Test set:** `server/questions.txt` holds `question | expected note` lines, with `-` for questions that aren't in the notes and should be refused.

### On the Bela

- **`bela/full_test`** is the full ritual with its calibration and tuning setups, all set near the top of its `render.cpp`. The main ones:
  - `CAL_MODE` 1 (slow sweep) or 2 (one step per token) with `CAL_SERVO` 0 (lids) or 1 (jaw), to find servo positions
  - `REQUIRE_TOKEN = false` to test the mics and server without tokens
  - `PRINT_LEVELS`, `JAW_PRINT` and `TIMING_DEBUG` printouts, for the speech thresholds, the lip-sync and the listen / think / speak / turn timeline
- **`bela/hardware_test`** checks the eye LEDs, eyelids, jaw and break-beam without the laptop: it loops through each (printing the step) and prints every token with how long it blocked the beam.
- **`bela/stepper_test`** checks the stepper's direction and range; use the value that works for `STEP_DIRECTION`.
- **`bela/beam_test`** checks the break-beam (its "clear"/"BROKEN" labels are backwards for this receiver; the numbers are right).

**Tuning the head turn:** speak from straight in front and set `RIGHT_TRIM_DB` until the console says "in front". Then ask from about 45° to one side and adjust `TURN_DEG_PER_DB` until the head faces you.

---

## Troubleshooting

| Symptom | Check |
|---|---|
| "Request failed" on the Bela | Server running inside its virtual environment? Firewall rule added? `curl http://192.168.7.1:8000/health` from the Bela |
| The server prints "refused …" for the Bela | The Bela is at a different address: add it to `ALLOWED_CLIENTS` in `server/config.py` and to the firewall rule |
| "No speech-to-text yet" / "No voice yet" | The server was started outside its virtual environment |
| Answers take 20 s or more | Laptop on battery: plug it in and set "Best performance" |
| The first answer is slow | A model is loading; the server warms both up at start, so wait for it to finish |
| `ollama ps` doesn't show 100% GPU | Close other GPU-heavy apps; don't raise the context above 4096 on a 6 GB card |
| The head never starts recording | Mic level too low: check the mic leads and bias, raise `MIC_GAIN_DB` or lower `MIN_START_LEVEL` |
| It records for the full 8 s every time | Background noise too close to speech: raise `START_FACTOR` or lower the gain; route the mic wires away from the motor wires |
| Whisper hears nonsense | Listen to the question it got: `heard/` on the laptop, or `/tmp/bh_question.wav` on the Bela |
| A token counts at start-up or not at all | Wait a moment after Run; check the beam lenses line up through the chute holes; `bela/beam_test` should read 1 when clear and 0 when blocked |
| Crackle or squeal from the speakers | More than one ground link between the Bela and the power board, or both on the laptop's USB |
| Servos twitch or the Bela resets | The 5 V rail is sagging: check the 1000 µF capacitor; stall a servo with the amp loud and the rail should stay above 4.7 V |
| Head turns the wrong way | Flip `STEP_DIRECTION` |
| Head slips or doesn't reach its angle | Check the pinion mesh; lower `TURN_MAX_DEG_S` to 8 |
| Answer too loud or quiet | The amp's knob first, then `OUTPUT_GAIN` |
| A formula comes out garbled | Lower `TEMPERATURE`, or make that note's wording clearer |

---

## Credits

Built with [Ollama](https://ollama.com), [Qwen3.5](https://ollama.com/library/qwen3.5), [nomic-embed-text](https://ollama.com/library/nomic-embed-text), [Piper](https://github.com/OHF-Voice/piper1-gpl), [faster-whisper](https://github.com/SYSTRAN/faster-whisper) and [Bela](https://bela.io). The knowledge base comes from [deseng-brain-public](https://github.com/sebjlawrence/deseng-brain-public).

**AI use:** the code was written primarily with [Claude](https://www.anthropic.com/claude) (Anthropic), with human oversight, checking, and digital and physical testing.
