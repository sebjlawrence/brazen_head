# Brazen Head: Ghost in the Machine

The code for **the Brazen Head**, a talking brass oracle built for the Physical Computing module (Design Engineering, Imperial College London). Group 5: Sebastian Lawrence and Uthman Zakiuddin.

You feed the head a token and ask it a question out loud. It chews the token, opens its eyes, turns to face you and answers in a deep, metallic voice. Then it gives away its secret: the answer was never oracular wisdom, just **your own course notes**. A small local LLM answers only from an Obsidian vault of Design Engineering notes, and the head tells you which note the answer came from.

> *Mystify, then demystify.* The head plays on the mystique around LLMs, then reveals that your own past work did the thinking.

Everything runs **locally**: no cloud, no API keys. A **Bela Gem Stereo** in the plinth runs the ritual (mics, token sensor, servos, stepper, eyes, speakers). A **laptop** connected over USB does the listening, thinking and speaking.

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

While the laptop thinks, the head plays a slow brassy throb and its eyes pulse in time with it. If nobody asks a question within 20 s, it goes back to sleep and the tokens are lost. If the question isn't covered by the notes, it refuses and may point to the nearest note you did write.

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

1. **Listen:** faster-whisper (`small.en`, on the CPU) turns the question into text. It's given the note titles and a list of course jargon, so words like "Chvorinov" and "martensite" are spelled correctly.
2. **Search:** the question is matched against ~750 chunks of the vault in two ways, by meaning (`nomic-embed-text` embeddings) and by exact keywords (BM25). The rankings are merged with reciprocal rank fusion, and the top 3 passages go to the model.
3. **Think:** `qwen3.5:4b` (via Ollama, on the GPU) first decides whether the passages actually answer the question. If they do, it answers in character, in plain spoken sentences with equations said in words. A similarity score alone couldn't make this call: "How does a jet engine work?" scored higher than real questions, because a note mentions turbine blades.
4. **Reveal:** the code, not the model, names the note(s) the answer came from, so the source can't be made up.
5. **Speak:** Piper (`en_GB-alan-medium`) speaks the answer about two semitones deeper, through a comb-filter "inside a brass head" effect.

**Timing:** about **4–5 s** from the end of the question to the reply (listen ~1.7 s, think ~2 s, speak ~0.3 s). Test set: 12/12, with 6 answered from the right note and 6 off-topic questions refused.

---

## Repository

| Path | What it is |
|---|---|
| **`render.cpp`** | **The final Bela code**: the full ritual, condensed. Copy it into a Bela project to run the head. |
| `testing_render.cpp` | The testing and calibration version of the same ritual (30 Nov), with servo calibration modes, a no-token mode, the old button option and tuning printouts. **Rename it `render.cpp`** when putting it on the Bela. |
| `bela/brazen_head_turn/` | The 30 Nov ritual as a Bela project (same code as `testing_render.cpp`) |
| `bela/stepper_test/` | Stepper check: direction, then ±30° and ±90° sweeps |
| `bela/beam_test/` | Break-beam check: prints the token pin and how long each token blocked it |
| `bela/brazen_head/` | The first Bela ritual (9 Nov): one mic, token button and eyes only |
| `server.py` | The laptop server the Bela talks to |
| `head.py` | The head's "mind": prompt, verdict, refusals, reveal, speech-safe text |
| `vault_index.py`, `indexer.py`, `search.py` | Reading and chunking the vault, building the index, testing retrieval |
| `listen.py` | Speech-to-text (faster-whisper), WAV decoding, resampling |
| `voice.py`, `try_voices.py` | Piper voice, pitch and brass effect; voice audition |
| `ask.py`, `talk.py` | Text and spoken testers that run on the laptop alone |
| `config.py` | All server settings |
| `questions.txt` | Test set: `question \| expected note` (`-` = should be refused) |

Not committed (see `.gitignore`): `.venv/`, `index/` (rebuilt by `indexer.py`), `voices/` (downloaded), `samples/`, `heard/` (recent questions), `ritual_log.jsonl` (a log of every exchange).

---

## Hardware

| Part | Bela pin | Notes |
|---|---|---|
| Stepper (28BYJ-48 + ULN2003) | D0–D3 | Head turn, limited to ±60° in code |
| IR break-beam receiver | D9 | Token sensor; reads LOW while a token blocks the beam |
| Eye LEDs | D10, D11 | Through 440 Ω each |
| Eyelid servo (FS90) | D12 | 900 µs closed, 1525 µs open |
| Jaw servo (MG90S) | D14 | 1700 µs closed, 1800–2100 µs moving, 1900 µs gape |
| Two capsule mics | LINE IN L / R | Mixed for the question; their loudness difference steers the head |
| PAM8403 amp + two 40 mm speakers | PHONES L | Same mono voice on both speakers |

Power: the Bela runs from the laptop's USB. The servos, stepper and amp run from a separate 5 V board on its own wall charger, with a single ground link to the Bela. The full labelled circuit diagram is in the portfolio.

---

## Running it

**Laptop (once):**

```powershell
ollama pull qwen3.5:4b
ollama pull nomic-embed-text
py -m venv .venv
.venv\Scripts\Activate.ps1
pip install -r requirements.txt
python indexer.py                      # after setting VAULT in config.py
python -m piper.download_voices en_GB-alan-medium --download-dir voices
New-NetFirewallRule -DisplayName "Brazen Head 8000" -Direction Inbound -Protocol TCP -LocalPort 8000 -Action Allow   # as Administrator
```

**Each time:**

1. Plug the laptop into **mains power** (on battery the LLM can slow from ~2 s to ~25 s per answer).
2. Start Ollama, then the server **inside its virtual environment**:
   ```powershell
   cd brazen_head_server
   .\.venv\Scripts\Activate.ps1
   python server.py
   ```
3. Connect the Bela over USB and open its IDE (http://bela.local). Check it can reach the laptop: `curl http://192.168.7.1:8000/health`.
4. Turn the head to face straight ahead (it treats its start-up position as 0°).
5. Run the project containing `render.cpp`, and wait a moment after it starts before feeding a token.

---

## Server API

| Endpoint | Send | Get back |
|---|---|---|
| `POST /ritual?tokens=2&rate=44100` | WAV of the spoken question | WAV of the answer and reveal, in the head's voice. Headers: `X-Heard`, `X-Notes`, `X-Answerable`, `X-Timings` |
| `GET /health` | | `{"ok": true, "notes": 158, "chunks": 745, ...}` |
| `POST /listen` | WAV | `{"text": "...", "audio_seconds": 2.3, "transcribe_s": 0.6}` |
| `POST /ask` | `{"question": "...", "tokens": 3}` | `{"answerable": true, "answer": "...", "reveal": "...", "sources": [...], "timings": {...}}` |
| `POST /speak` | `{"text": "..."}` | WAV |

The Bela only uses `/ritual`; the others are for testing. If nothing was heard, `/ritual` replies with a spoken "Speak up, mortal". Questions are handled one at a time, and the models stay loaded until the server is stopped with Ctrl+C.

### Main settings (`config.py`)

| Setting | Value | Meaning |
|---|---|---|
| `CHAT_MODEL` / `EMBED_MODEL` | `qwen3.5:4b` / `nomic-embed-text` | Ollama models |
| `TOP_K`, `PASSAGE_MAX_WORDS` | 3, 250 | How much of the notes the model reads per question |
| `TEMPERATURE` | 0.2 | Kept low so formulas stay close to the notes |
| `SIMILARITY_FLOOR` | 0.40 | Below this, a question is refused without asking the model |
| `HINT_MIN_SIMILARITY` | 0.55 | A refusal only suggests a related note above this |
| `SENTENCES_PER_TOKEN`, `MAX_SENTENCES` | 1, 6 | Answer length per token |
| `VOICE_PITCH`, `VOICE_BRASS` | 0.9, 0.6 | Deeper voice; strength of the metallic effect |
| `WHISPER_MODEL` | `small.en` | Speech-to-text model |
| `OLLAMA_URL` | `http://127.0.0.1:11434` | `localhost` adds about 2 s per request on Windows (IPv6 first) |

---

## Testing and calibration

- **Laptop only:** `python ask.py "question" -t 3` (text), `python talk.py` (spoken, with the laptop mic), `python ask.py --eval questions.txt` (whole test set with timings).
- **Bela:** `testing_render.cpp` has the calibration and tuning setups, listed at the top of the file: servo sweep and step modes, a no-token mode, mic level, lip-sync and timing printouts, and the head-turn settings. `bela/stepper_test` and `bela/beam_test` check the stepper and break-beam on their own.

## Troubleshooting

| Symptom | Check |
|---|---|
| "Request failed" on the Bela | Server running in its virtual environment? Firewall rule added? `curl http://192.168.7.1:8000/health` from the Bela |
| Answers take 20 s or more | Laptop on battery: plug it in and set Windows to "Best performance" |
| No token detected | Beam lenses lined up through the chute holes? `bela/beam_test` should read 1 with the chute empty and 0 while a token blocks it |
| Crackle or squeal from the speakers | More than one ground link between the Bela and the power board, or both on the laptop's USB |
| Head turns the wrong way | Flip `STEP_DIRECTION` |
| Head turns too far or not enough | Tune `TURN_DEG_PER_DB` (and `RIGHT_TRIM_DB` so a voice from straight ahead reads "in front") |

---

## Credits

Built with [Ollama](https://ollama.com), [Qwen3.5](https://ollama.com/library/qwen3.5), [nomic-embed-text](https://ollama.com/library/nomic-embed-text), [Piper](https://github.com/OHF-Voice/piper1-gpl), [faster-whisper](https://github.com/SYSTRAN/faster-whisper) and [Bela](https://bela.io). The knowledge base comes from [deseng-brain-public](https://github.com/sebjlawrence/deseng-brain-public). Code written with help from Claude (Anthropic).
