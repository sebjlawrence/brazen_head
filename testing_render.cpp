/*
 * ==================================================================================================
 * testing_render.cpp: TESTING AND CALIBRATION VERSION of the Brazen Head ritual (30 Nov 2026)
 *
 * TO RUN IT: copy this file into a Bela project and RENAME IT render.cpp (Bela only builds render.cpp).
 * (The same file is also kept as bela/brazen_head_turn/render.cpp.)
 *
 * This is the full working ritual (token -> chew -> wake -> head turns to the voice -> answer with
 * lip-sync -> reveal -> sleep) plus the setups used to calibrate and test it. All of them are settings
 * near the top of the file: change one, rebuild, and watch the Bela console.
 *
 *   Servo calibration
 *     CAL_MODE      0 = full ritual (normal use), 1 = slow sweep, 2 = one step per button press / token
 *     CAL_SERVO     which servo modes 1 and 2 move: 0 = eyelids, 1 = jaw (no ritual, no laptop needed)
 *     LID_/JAW_SWEEP_MIN_US, _MAX_US, SWEEP_SECONDS, STEP_US   the calibration ranges and speeds
 *   Token sensor
 *     REQUIRE_TOKEN       false = always listening, no token needed (for testing the mics and server)
 *     TOKEN_ACTIVE_HIGH   false = IR break-beam, true = the old push-button stand-in
 *     TOKEN_ARM_SECONDS, TOKEN_MIN_PULSE_SECONDS, TOKEN_LOCKOUT_SECONDS   token detection timing
 *   Head turn
 *     STEP_DIRECTION, TURN_DEG_PER_DB, TURN_MAX_DEG, TURN_MAX_DEG_S, MICS_TURN_WITH_HEAD
 *     RIGHT_TRIM_DB   balances the two mics (speak from straight in front; the console should say "in front")
 *   Console printouts (for tuning)
 *     PRINT_LEVELS   mic levels and the token pin twice a second (to set the speech thresholds)
 *     JAW_PRINT      voice loudness and jaw pulse while answering (to tune JAW_GATE_DB / JAW_FULL_DB)
 *     TIMING_DEBUG   a [t=...] timeline for each question: listen / think / speak and the head turn
 *   Other switches: MIX_MICS, BOTH_SPEAKERS, THINKING_HUM, LEDS_PULSE, LID_RELAX_CLOSED, INPUT_BOOST
 * ==================================================================================================
 */
/*
 * Brazen Head - FULL RITUAL with eyelids, jaw and HEAD TURN (30 Nov 2026).
 *   token -> jaw chews -> THEN eyelids open and eyes light -> visitor asks
 *   -> the head turns to face the voice (left/right loudness of the two mics), during the thinking throb
 *   -> answer (jaw follows the voice) -> eyelids close, jaw eases to its gape -> head turns back to centre.
 *
 * Head turn (28BYJ-48 + ULN2003): IN1-IN4 -> D0-D3, ULN2003 + / - -> power board 5V / GND.
 *   NO HOMING SWITCH YET: turn the head to straight ahead by hand before starting the project.
 *   Wherever it is at start-up counts as 0 degrees. Positive = the head turns to ITS LEFT
 *   (set STEP_DIRECTION to the value that worked in stepper_test).
 *   One mover at a time: the head never turns while the jaw chews, and the answer waits until a turn ends.
 *
 * (previous version: 29 Nov, eyelids and jaw only)
 *   token -> jaw chews, eyelids open, eyes light -> mics -> laptop/LLM -> answer (jaw follows the voice)
 *   -> eyelids close, jaw eases back to its gape.
 *
 * Servos (signal only from the Bela; red -> power board 5V, brown -> power board GND, 1000 uF across 5V/GND):
 *   Eyelids, FS90: orange -> D12 (P2.29).   Jaw, MG90S: orange -> D14 (P2.33).
 *   (D13 is NOT next to D12 on the Gem Stereo: it's the last pin of P2. D13 is unused.)
 *
 * Jaw behaviour:
 *   asleep      -> eases to the gape (JAW_GAPE_US), a slot for the token
 *   token fed   -> chews CHEW_CYCLES times over CHEW_SECONDS (between JAW_MOVE_MIN_US and JAW_OPEN_US)
 *   listening / thinking -> closed (JAW_CLOSED_US)
 *   answering   -> follows the loudness of the voice going to the speakers (not the throb, not the mics)
 *
 * CALIBRATION (set CAL_MODE and CAL_SERVO below, rebuild, watch the console):
 *   CAL_MODE 1 = SWEEP: the chosen servo moves slowly across its sweep range and back, printing the pulse.
 *   CAL_MODE 2 = STEP: each button press moves it by STEP_US and prints it (wraps at the end).
 *   CAL_SERVO 0 = eyelids, 1 = jaw. The other servo holds its rest position. No ritual, no laptop.
 *   CAL_MODE 0 = the full ritual.
 *
 * --- original header ---
 * Brazen Head - Bela side of the ritual (two ears, two speakers).
 *
 *   mic -> wait for speech -> record the question -> POST it to the laptop's /ritual
 *       -> receive the spoken answer + reveal (WAV) -> play it on the headphones -> listen again
 *
 * The laptop does speech-to-text, the LLM and the voice (python server.py).
 * HTTP for now; this will move to OSC (control) once that's covered in class.
 *
 * Wiring (Bela Gem Stereo; rebuilt 17 Nov 2026):
 *   Ears (two capsule mic leads, bias resistor built into each lead):
 *     left mic:  signal -> LINE IN L (channel 0), 3.3V -> Bela 3.3V, GND -> Bela GND
 *     right mic: signal -> LINE IN R (channel 1), 3.3V -> Bela 3.3V, GND -> Bela GND
 *     (bias from the BELA's 3.3V only, never the power board's; leave the IN jack empty)
 *   Voice (PAM8403 amp + two speakers):
 *     Bela PHONES L -> amp L, PHONES R -> amp B (right input)
 *     amp G -> an ordinary Bela GND pin (NOT PHONES G: wiring PHONES G to the amp crackles)
 *     amp + / - -> power board 5V / GND rails; speaker 1 on Lout+/Lout-, speaker 2 on Rout+/Rout-
 *     (never ground a speaker terminal; unplug headphones from the OUT jack while the amp is used)
 *   Power: Bela on the laptop's USB; power board on a SEPARATE 5V 2A+ wall charger, never the laptop
 *     (both on the laptop made a ground loop through it: crackle with amp G connected, squeak without).
 *     Amp G is the ONE ground link between the Bela and the power board: servos and stepper share
 *     the power board's GND rail; no second ground wire to the Bela.
 *   Eye LEDs (x2): D10 / D11 -> 440 ohm (2 x 220 in series, in the lead) -> LED long leg; short leg -> GND.
 *   Token: IR break-beam across the chute. Emitter + and receiver + -> Bela 3.3V, both - -> Bela GND,
 *     receiver signal -> TOKEN_PIN (D9) with a 10k pull-up from D9 to Bela 3.3V. Reads HIGH with the beam
 *     clear, LOW while a token blocks it (TOKEN_ACTIVE_HIGH = false).
 *     (Old button stand-in: button D9 -> 3.3V, 10k D9 -> GND, TOKEN_ACTIVE_HIGH = true.)
 * Mic gain is set at startup by MIC_GAIN_DB on both inputs; the IDE's Audio tab can still change it live.
 *
 * Two mics: the question is recorded from both ears mixed together (less hiss than one capsule),
 * and the left/right loudness is measured while the visitor speaks. That balance is printed now and
 * is what the head-turn code will steer by later.
 */
#include <Bela.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

// ------------------------------------------------------------------ settings (edit these)
static const char*  SERVER          = "192.168.7.1"; // the laptop as seen from the Bela. Over USB this is
                                                     // usually 192.168.7.1 or 192.168.6.1 (ping it first)
static const int    PORT            = 8000;
// Tokens: the head sleeps until a token is fed. A push button stands in for the IR break-beam for now
// (same kind of digital signal, so nothing changes when the break-beam replaces it).
static const bool   REQUIRE_TOKEN   = true;   // false = always listening, eyes light when you start speaking
static const unsigned TOKEN_PIN     = 9;      // digital input for the token button / break-beam (D9)
static const bool   TOKEN_ACTIVE_HIGH = false; // false: break-beam (LOW while a token blocks it). true: the old button
static const float  TOKEN_ARM_SECONDS = 0.5f; // after start-up, no tokens until the pin has read "clear" this long.
                                              // (The Bela reads D9 as 0 for about the first second after Run, which
                                              // looked like a token to the old code.)
static const float  TOKEN_MIN_PULSE_SECONDS = 0.0002f; // a blocked beam this short (0.2 ms, ~9 samples) counts as a token
static const float  TOKEN_LOCKOUT_SECONDS = 0.15f;     // after a token, ignore the pin this long (no double counts) // a falling token blocks the beam for only ~20-50 ms (button: 0.02)
static const float  AWAKE_SECONDS   = 20.0f;  // fed but nobody speaks: the head goes back to sleep (tokens lost)
static const int    DEFAULT_TOKENS  = 2;      // tokens sent when REQUIRE_TOKEN is false
static const unsigned MIC_CHANNELS[] = {0, 1}; // audio inputs: left ear (LINE IN L), right ear (LINE IN R)
static const bool   MIX_MICS        = true;   // record the question from both ears mixed (false = left ear only)
static const float  MIC_GAIN_DB     = 36.0f;  // analogue preamp gain for BOTH mics, set at startup (0 to ~59.5 dB).
                                              // Aim for question peaks of 0.3-0.5 (the server saves them in heard/).
                                              // With a 5k bias resistor the capsules are louder: try 30 if it clips
static const float  RIGHT_TRIM_DB   = 0.0f;   // matches the right ear to the left: if the balance reads off-centre
                                              // when you speak from straight in front, set it to that reading
static const float  BALANCE_DEADBAND_DB = 2.0f; // within this, the voice counts as "in front" (for the printout)
static const float  INPUT_BOOST     = 1.0f;   // extra DIGITAL gain (also boosts noise): only if MIC_GAIN_DB is maxed
static const float  OUTPUT_GAIN     = 0.5f;   // level sent to the amp (0..1). Set loudness with the amp's knob,
                                              // kept low (about 1 W) to stay inside the power board's budget
static const bool   BOTH_SPEAKERS   = true;   // the same mono voice on both speakers (false = left speaker only)
static const float  START_FACTOR    = 4.0f;   // speech starts when the level is this many times the background
static const float  MIN_START_LEVEL = 0.005f; // ...and at least this loud (RMS, 0..1)
static const float  SILENCE_SECONDS = 1.2f;   // stop recording after this long quiet
static const float  MAX_SECONDS     = 8.0f;   // longest question
static const float  MIN_SECONDS     = 0.4f;   // shorter blips are ignored (a cough, a knock)
static const float  PREROLL_SECONDS = 0.3f;   // keep this much audio from before speech started
static const bool   THINKING_HUM    = true;   // slow brassy throb while the laptop thinks
static const float  THROB_PITCH_HZ  = 73.4f;  // fundamental (D2): lower = darker, more ominous
static const float  THROB_RATE_HZ   = 0.6f;   // swells per second (0.6 = one every ~1.7 s)
static const float  THROB_VOLUME    = 0.08f;  // loudness at the top of each swell
static const unsigned LED_PINS[]    = {10, 11}; // digital pins for the two eye LEDs (D10, D11): check the IDE pin diagram
static const bool   LEDS_PULSE      = true;   // eyes throb with the sound while thinking (false = steady glow)
static const float  EYES_WAKE_SECONDS = 0.4f; // fade up when a token is fed
static const float  EYES_FADE_SECONDS = 2.0f; // fade out after the answer (or when the head falls asleep)
static const bool   PRINT_LEVELS    = true;   // print mic level twice a second (to set the thresholds)
static const float  MAX_ANSWER_SECONDS = 90.0f;
// --- calibration ---
static const int    CAL_MODE        = 0;      // 0 = full ritual, 1 = slow sweep, 2 = button steps
static const int    CAL_SERVO       = 0;      // which servo modes 1/2 move: 0 = eyelids, 1 = jaw
static const float  SWEEP_SECONDS   = 4.0f;   // one way, mode 1
static const float  STEP_US         = 25.f;   // per button press, mode 2
// --- eyelids (FS90 positional, rated 900-2100 us; measured 21 Nov) ---
static const unsigned LID_PIN       = 12;     // D12 (P2.29)
static const float  LID_CLOSED_US   = 900.f;  // lids shut
static const float  LID_OPEN_US     = 1525.f; // lids open (625 us ~ 62 deg)
static const float  LID_OPEN_SECONDS  = 0.5f; // time to open (slower = more dramatic, less jolt)
static const float  LID_CLOSE_SECONDS = 0.8f; // time to close
static const bool   LID_RELAX_CLOSED  = false;// true: stop pulsing 1 s after closing (quiet, but the lids may sag)
static const float  LID_SWEEP_MIN_US = 900.f, LID_SWEEP_MAX_US = 1600.f;   // calibration range
static const float  LID_LIMIT_MIN_US = 900.f, LID_LIMIT_MAX_US = 2100.f;   // never sent outside these
// --- jaw (MG90S, 2:1 lever, gravity opens; measured 29 Nov) ---
static const unsigned JAW_PIN       = 14;     // D14 (P2.33)
static const float  JAW_CLOSED_US   = 1700.f; // jaw shut (held while listening / thinking)
static const float  JAW_MOVE_MIN_US = 1800.f; // lowest point while chewing / speaking
static const float  JAW_OPEN_US     = 2100.f; // widest while chewing / speaking (2200 was too wide)
static const float  JAW_GAPE_US     = 1900.f; // asleep: ajar, a slot for the token (keep <= JAW_OPEN_US)
static const float  JAW_GAPE_SECONDS = 2.0f;  // slow ease back to the gape after the answer
static const float  JAW_SLEW_US_PER_S = 1500.f; // speed for closing / other moves (not chew or speech)
static const int    CHEW_CYCLES     = 4;      // chews per token
static const float  CHEW_SECONDS    = 1.5f;
// lip-sync: loudness of the voice (before OUTPUT_GAIN) -> how far the jaw opens
static const float  JAW_ENV_SECONDS = 0.015f; // RMS window
static const float  JAW_ATTACK_SECONDS  = 0.020f; // snaps open on a syllable
static const float  JAW_RELEASE_SECONDS = 0.080f; // settles between words
static const float  JAW_GATE_DB     = -40.f;  // voice quieter than this: jaw at JAW_MOVE_MIN_US
static const float  JAW_FULL_DB     = -14.f;  // voice this loud: jaw at JAW_OPEN_US
static const bool   JAW_PRINT       = true;   // print voice dB + jaw pulse twice a second while answering
static const float  JAW_SWEEP_MIN_US = 1700.f, JAW_SWEEP_MAX_US = 2350.f;  // calibration range
// --- head turn (28BYJ-48 + ULN2003, 16T -> 72T; no homing switch yet) ---
static const bool   HEAD_TURN       = true;   // false = the head stays still (everything else unchanged)
static const unsigned STEP_PINS[4]  = {0, 1, 2, 3}; // D0-D3 -> ULN2003 IN1-IN4
static const int    STEP_DIRECTION  = 1;      // the value that worked in stepper_test (+ = head turns to ITS LEFT)
static const float  HALF_STEPS_PER_DEG = 4076.f * 4.5f / 360.f;   // about 50.95
static const float  TURN_MAX_DEG_S  = 12.f;   // cruise speed at the head (stepper_test used 8: drop to that if it skips)
static const float  TURN_MIN_DEG_S  = 2.f;    // start/stop speed
static const float  TURN_RAMP_DEG   = 4.f;    // speeds up / slows down over this many degrees
static const float  TURN_LIMIT_DEG  = 115.f;  // software limit (hard stops at about +/-122)
static const float  TURN_MAX_DEG    = 60.f;   // never faces further round than this
static const float  TURN_DEG_PER_DB = 10.f;   // L-R balance -> degrees. Tune: ask from ~45 deg to one side and
                                              // adjust until the head ends up facing you
static const bool   MICS_TURN_WITH_HEAD = true; // true: mics are in the head (it turns BY the balance, so a second
                                              // question corrects the first). false: mics fixed in the plinth
                                              // (it turns TO the angle the balance gives)
static const bool   TIMING_DEBUG    = true;   // print a timeline for each question: [t=...] seconds after the question ended
static const bool   TURN_HOME_WHEN_ASLEEP = true;  // back to straight ahead after the ritual
static const float  TURN_HOME_DELAY_SECONDS = 2.5f; // ...once the lids and jaw have settled
static const float  JAW_LIMIT_MIN_US = 1700.f, JAW_LIMIT_MAX_US = 2350.f;  // never sent outside these

// ------------------------------------------------------------------ state
enum State { LISTENING, RECORDING, WAITING, PLAYING, DORMANT };
static std::atomic<int> gState(LISTENING);   // set to DORMANT in setup() when REQUIRE_TOKEN
static std::atomic<int> gTokens(0);          // fed and not yet spent
static int gQuestionTokens = 0;              // tokens spent on the question being answered
static unsigned gAwakeFrames = 0;            // how long the head has been awake without hearing a question
// (old debounce state removed: see readToken)
static std::atomic<bool> gStop(false);
static std::thread gWorker;

static float gRate = 44100;
static std::vector<float> gPreroll;   static unsigned gPreWrite = 0;
static std::vector<float> gRec;       static unsigned gRecLen = 0;
static std::vector<float> gPlay;      static std::atomic<unsigned> gPlayLen(0); static unsigned gPlayPos = 0;

// level detection (20 ms windows)
static unsigned gWin = 882, gWinCount = 0; static float gWinSum = 0, gLevel = 0;
static float gBackground = 0.002f; static unsigned gSettle = 0;   // frames to ignore before triggering
static unsigned gQuietFrames = 0, gPrintCount = 0;
static unsigned gNumMics = 1;         // mics actually available (set in setup)
static float gRightGain = 1;          // RIGHT_TRIM_DB as a multiplier
static float gDcX[2] = {0, 0}, gDcY[2] = {0, 0};   // DC blockers, one per ear
static float gWinSumEar[2] = {0, 0}, gLevelEar[2] = {0, 0};   // per-ear level, same 20 ms windows
static double gQSumEar[2] = {0, 0};   // per-ear energy over the whole question (for the voice direction)
static float gBalanceDb = 0;          // last question's left/right balance: + = voice on the left
static float gThrobP1 = 0, gThrobP2 = 0, gThrobLfo = 0, gThrobGain = 0;   // thinking sound
static float gSwell = 0;                  // 0..1, the slow swell shared by the throb and the eye LEDs
static int gTokenRaw = -1;                // last raw reading of the token pin (for the debug print)
static bool gTokenArmed = false; static unsigned gTokenClearFrames = 0;   // start-up arming
static unsigned gTokenPulse = 0, gTokenLock = 0;   // current blocked-beam length, lockout after a token
static float gLedLevel = 0;               // 0..1, eye brightness (linear fades)
static float gPulseDepth = 0;             // 0..1, how much the eyes throb (only while thinking)
static unsigned gPwmCount = 0;            // software PWM so the LEDs can fade (64 steps, ~690 Hz: no flicker)
static float gLidUs = LID_CLOSED_US;      // current lid pulse (slews toward the target)
static float gLidPulse = LID_CLOSED_US;   // pulse latched for this 20 ms frame (0 = no pulse)
static float gJawUs = JAW_GAPE_US;        // current jaw pulse
static float gJawPulse = JAW_GAPE_US;     // jaw pulse latched for this 20 ms frame
static unsigned gServoPhase = 0, gServoPeriod = 882, gLidRestFrames = 0, gCalPrint = 0;
static float gSweepPos = 0; static int gSweepDir = 1, gLastTokens = 0;
static float gCalUs = 0;                  // calibration pulse for the chosen servo
static unsigned gChewFrames = 0;          // >0 while chewing (counts down)
static float gVoiceMeanSq = 0, gVoiceOpen = 0;   // lip-sync envelope (0..1 open)
static float gVoiceEnvCoef = 0, gJawAttCoef = 0, gJawRelCoef = 0;
static float gVoiceDb = -100;             // for the debug print
static unsigned gJawPrintFrames = 0;
// head turn
static const int SEQ[8][4] = { {1,0,0,0},{1,1,0,0},{0,1,0,0},{0,1,1,0},{0,0,1,0},{0,0,1,1},{0,0,0,1},{1,0,0,1} };
static long gStepPos = 0, gStepStart = 0, gStepTarget = 0;   // half-steps from the start-up position
static float gStepAcc = 0;
static bool gStepCoils = false;           // true while turning (coils off when still, so the motor stays cool)
static bool gTurnPending = false; static float gPendingTurnDeg = 0;
static bool gAwakeReady = false;          // the chew after waking has finished: lids and eyes may open
static unsigned gAsleepFrames = 0;
// timing debug (audio frames since start; t = 0 when the visitor stops speaking)
static std::atomic<unsigned long long> gClock(0);
static unsigned long long gQEnd = 0, gTurnStartClock = 0, gPlayReadyClock = 0;
static bool gPlayStarted = false, gPlayReadySeen = false;
static float tSince() { return (float)((double)(gClock - gQEnd) / gRate); }

// ------------------------------------------------------------------ WAV helpers (worker thread)
static void put16(FILE* f, uint16_t v) { fputc(v & 255, f); fputc(v >> 8, f); }
static void put32(FILE* f, uint32_t v) { put16(f, v & 0xffff); put16(f, v >> 16); }

static bool writeWav(const char* path, const float* x, unsigned n, unsigned rate)
{
	FILE* f = fopen(path, "wb");
	if(!f) return false;
	fwrite("RIFF", 1, 4, f); put32(f, 36 + n * 2); fwrite("WAVEfmt ", 1, 8, f);
	put32(f, 16); put16(f, 1); put16(f, 1); put32(f, rate); put32(f, rate * 2); put16(f, 2); put16(f, 16);
	fwrite("data", 1, 4, f); put32(f, n * 2);
	for(unsigned i = 0; i < n; i++) {
		float v = x[i] * INPUT_BOOST;
		v = v > 1 ? 1 : (v < -1 ? -1 : v);
		put16(f, (uint16_t)(int16_t)lrintf(v * 32767));
	}
	fclose(f);
	return true;
}

// Reads a 16-bit PCM WAV (as /ritual sends) into gPlay. Returns the number of frames (mixes to mono).
static unsigned readWav(const char* path)
{
	FILE* f = fopen(path, "rb");
	if(!f) return 0;
	std::vector<unsigned char> b;
	unsigned char buf[65536]; size_t r;
	while((r = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + r);
	fclose(f);
	if(b.size() < 12 || memcmp(&b[0], "RIFF", 4) || memcmp(&b[8], "WAVE", 4)) return 0;
	auto u16 = [&](size_t i) { return (unsigned)(b[i] | b[i + 1] << 8); };
	auto u32 = [&](size_t i) { return (unsigned)(b[i] | b[i + 1] << 8 | b[i + 2] << 16 | (unsigned)b[i + 3] << 24); };
	unsigned channels = 1, bits = 16, rate = 0;
	size_t p = 12;
	while(p + 8 <= b.size()) {
		unsigned size = u32(p + 4);
		if(!memcmp(&b[p], "fmt ", 4)) { channels = u16(p + 10); rate = u32(p + 12); bits = u16(p + 22); }
		else if(!memcmp(&b[p], "data", 4)) {
			if(bits != 16 || channels < 1) { printf("Answer WAV is %u-bit, expected 16\n", bits); return 0; }
			if(rate && fabsf((float)rate - gRate) > 1) printf("Warning: answer is %u Hz, Bela runs at %.0f Hz\n", rate, gRate);
			size_t end = std::min(b.size(), p + 8 + (size_t)size);
			unsigned frames = (unsigned)((end - p - 8) / (2 * channels));
			if(frames > gPlay.size()) frames = gPlay.size();
			for(unsigned i = 0; i < frames; i++) {
				float s = 0;
				for(unsigned c = 0; c < channels; c++)
					s += (int16_t)u16(p + 8 + (i * channels + c) * 2) / 32768.f;
				gPlay[i] = s / channels;
			}
			return frames;
		}
		p += 8 + size + (size & 1);
	}
	return 0;
}

static std::string headerValue(const char* path, const char* name)
{
	FILE* f = fopen(path, "r");
	if(!f) return "";
	char line[2048]; std::string out; size_t n = strlen(name);
	while(fgets(line, sizeof line, f))
		if(!strncasecmp(line, name, n) && line[n] == ':') {
			const char* v = line + n + 1; while(*v == ' ') v++;
			for(const char* c = v; *c && *c != '\r' && *c != '\n'; c++) {   // URL-decode
				if(*c == '%' && c[1] && c[2]) { char h[3] = {c[1], c[2], 0}; out += (char)strtol(h, nullptr, 16); c += 2; }
				else out += *c;
			}
		}
	fclose(f);
	return out;
}

// ------------------------------------------------------------------ worker: talks to the laptop
static void worker()
{
	while(!gStop) {
		if(gState != WAITING) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
		printf("Asking the laptop (%.1f s of audio, %d token%s)...\n", gRecLen / gRate,
		       gQuestionTokens, gQuestionTokens == 1 ? "" : "s");
		auto t0 = std::chrono::steady_clock::now();
		if(TIMING_DEBUG) printf("[t=%.2f] Sending the question to the laptop\n", tSince());
		bool ok = writeWav("/tmp/bh_question.wav", gRec.data(), gRecLen, (unsigned)gRate);
		if(ok) {
			char cmd[512];
			snprintf(cmd, sizeof cmd,
				"curl -sS -f -m 120 -D /tmp/bh_headers.txt -o /tmp/bh_answer.wav "
				"-H 'Content-Type: audio/wav' --data-binary @/tmp/bh_question.wav "
				"'http://%s:%d/ritual?tokens=%d&rate=%d'", SERVER, PORT, gQuestionTokens, (int)gRate);
			ok = system(cmd) == 0;
			if(!ok) printf("Request failed. Is server.py running, and can the Bela reach http://%s:%d/health ?\n", SERVER, PORT);
		}
		unsigned frames = ok ? readWav("/tmp/bh_answer.wav") : 0;
		double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		if(frames) {
			printf("Heard:  \"%s\"\n", headerValue("/tmp/bh_headers.txt", "X-Heard").c_str());
			printf("Notes:  %s\n", headerValue("/tmp/bh_headers.txt", "X-Notes").c_str());
			printf("Reply after %.2f s, %.1f s of speech. Speaking...\n", secs, frames / gRate);
			if(TIMING_DEBUG) {
				printf("[t=%.2f] Reply received: the laptop took %.2f s\n", tSince(), secs);
				std::string tm = headerValue("/tmp/bh_headers.txt", "X-Timings");
				if(!tm.empty()) printf("         server timings (listen / think / speak): %s\n", tm.c_str());
			}
			gPlayPos = 0;
			gPlayLen = frames;
			gState = PLAYING;
		} else {
			if(ok) printf("Got a reply, but it wasn't a WAV the Bela could read.\n");
			if(REQUIRE_TOKEN) gTokens += gQuestionTokens;   // failed: give the tokens back
			gAwakeFrames = 0;
			gState = LISTENING;
		}
	}
}

// ------------------------------------------------------------------ Bela
bool setup(BelaContext* context, void*)
{
	if(context->audioInChannels <= MIC_CHANNELS[0]) { printf("No audio input %u\n", MIC_CHANNELS[0]); return false; }
	gNumMics = context->audioInChannels > MIC_CHANNELS[1] ? 2 : 1;
	if(gNumMics < 2) printf("Only one audio input: running with the left ear only\n");
	gRightGain = powf(10.f, RIGHT_TRIM_DB / 20.f);
	gRate = context->audioSampleRate;
	gWin = (unsigned)(gRate * 0.02f);
	gPreroll.assign((size_t)(gRate * PREROLL_SECONDS), 0.f);
	gRec.assign((size_t)(gRate * (MAX_SECONDS + PREROLL_SECONDS)) + 1, 0.f);
	gPlay.assign((size_t)(gRate * MAX_ANSWER_SECONDS), 0.f);
	gSettle = (unsigned)gRate;   // learn the background level for 1 s before listening
	printf("Digital: %u pins, %u frames per block (audio %u)\n",
	       context->digitalChannels, context->digitalFrames, context->audioFrames);
	if(REQUIRE_TOKEN) {
		if(TOKEN_PIN >= context->digitalChannels) { printf("Token pin %u doesn't exist\n", TOKEN_PIN); return false; }
		pinMode(context, 0, TOKEN_PIN, INPUT);
		gState = DORMANT;
	}
	for(unsigned pin : LED_PINS) {
		if(pin >= context->digitalChannels) { printf("LED pin %u doesn't exist (%u digital pins)\n", pin, context->digitalChannels); return false; }
		pinMode(context, 0, pin, OUTPUT);
	}
	for(unsigned m = 0; m < gNumMics; m++) {
		if(Bela_setAudioInputGain(MIC_CHANNELS[m], MIC_GAIN_DB))
			printf("Couldn't set the gain on input %u to %.1f dB: set it in the IDE's Audio tab instead\n", MIC_CHANNELS[m], MIC_GAIN_DB);
		else
			printf("Mic gain on input %u set to %.1f dB\n", MIC_CHANNELS[m], MIC_GAIN_DB);
	}
	for(unsigned pin : {LID_PIN, JAW_PIN}) {
		if(pin >= context->digitalChannels) { printf("Servo pin %u doesn't exist\n", pin); return false; }
		pinMode(context, 0, pin, OUTPUT);
	}
	if(HEAD_TURN) {
		for(unsigned pin : STEP_PINS) {
			if(pin >= context->digitalChannels) { printf("Stepper pin %u doesn't exist\n", pin); return false; }
			pinMode(context, 0, pin, OUTPUT);
		}
	}
	gServoPeriod = (unsigned)(gRate * 0.02f);
	gVoiceEnvCoef = expf(-1.f / (JAW_ENV_SECONDS * gRate));
	float blockRate = gRate / context->audioFrames;
	gJawAttCoef = expf(-1.f / (JAW_ATTACK_SECONDS * blockRate));
	gJawRelCoef = expf(-1.f / (JAW_RELEASE_SECONDS * blockRate));
	if(CAL_MODE) {
		const char* name = CAL_SERVO ? "JAW" : "LID";
		gCalUs = CAL_SERVO ? JAW_SWEEP_MIN_US : LID_SWEEP_MIN_US;
		if(CAL_MODE == 1) printf("%s SWEEP: %.0f-%.0f us, %.0f s each way.\n", name,
			CAL_SERVO ? JAW_SWEEP_MIN_US : LID_SWEEP_MIN_US, CAL_SERVO ? JAW_SWEEP_MAX_US : LID_SWEEP_MAX_US, SWEEP_SECONDS);
		else printf("%s STEP: press the button to move %.0f us. Now at %.0f us.\n", name, STEP_US, gCalUs);
		return true;   // calibration only: no ritual, no laptop
	}
	printf("Lids: closed %.0f us, open %.0f us (pin D%u)\n", LID_CLOSED_US, LID_OPEN_US, LID_PIN);
	printf("Jaw: closed %.0f us, moves %.0f-%.0f us, gape %.0f us (pin D%u)\n",
	       JAW_CLOSED_US, JAW_MOVE_MIN_US, JAW_OPEN_US, JAW_GAPE_US, JAW_PIN);
	if(HEAD_TURN) printf("Head turn ON: it assumes the head is STRAIGHT AHEAD now. Up to %.0f deg each way, %.0f deg per dB, mics %s.\n",
	                     TURN_MAX_DEG, TURN_DEG_PER_DB, MICS_TURN_WITH_HEAD ? "in the head" : "in the plinth");
	gWorker = std::thread(worker);
	printf("Brazen Head: %.0f Hz, %u ear%s (%s), %u output%s, server http://%s:%d.\n", gRate, gNumMics,
	       gNumMics == 1 ? "" : "s", gNumMics == 2 && MIX_MICS ? "mixed" : "left only",
	       context->audioOutChannels, context->audioOutChannels == 1 ? "" : "s", SERVER, PORT);
	printf(REQUIRE_TOKEN ? "The Head sleeps. Feed it a token (pin %u), then ask.\n" : "Speak after 1 s.\n", TOKEN_PIN);
	return true;
}

static float stepDeg(long s) { return s / HALF_STEPS_PER_DEG; }

static void turnTo(float deg)
{
	deg = fmaxf(-TURN_LIMIT_DEG, fminf(TURN_LIMIT_DEG, deg));
	long t = lrintf(deg * HALF_STEPS_PER_DEG);
	if(t == gStepPos && !gStepCoils) return;
	gStepStart = gStepPos; gStepTarget = t; gStepAcc = 0;
	gStepCoils = t != gStepPos;
	if(gStepCoils) {
		gTurnStartClock = gClock;
		if(TIMING_DEBUG && gState != DORMANT) rt_printf("[t=%.2f] Turning from %.0f to %.0f deg (%.0f deg to go, about %.1f s)\n",
		    tSince(), stepDeg(gStepPos), deg, fabsf(deg - stepDeg(gStepPos)), fabsf(deg - stepDeg(gStepPos)) / TURN_MAX_DEG_S + 0.6f);
		else rt_printf("Turning from %.0f to %.0f deg\n", stepDeg(gStepPos), deg);
	}
}

// One audio frame of the stepper: ramped half-steps toward gStepTarget, coils off when there.
// Holds still (coils on) while the jaw chews: one mover at a time.
static void stepperFrame(BelaContext* context, unsigned d)
{
	if(gStepCoils && gChewFrames == 0) {
		float done = fabsf(stepDeg(gStepPos - gStepStart)), toGo = fabsf(stepDeg(gStepTarget - gStepPos));
		float span = TURN_MAX_DEG_S - TURN_MIN_DEG_S;
		float v = fminf(TURN_MAX_DEG_S, fminf(TURN_MIN_DEG_S + span * done / TURN_RAMP_DEG,
		                                      TURN_MIN_DEG_S + span * toGo / TURN_RAMP_DEG));
		gStepAcc += v * HALF_STEPS_PER_DEG / gRate;
		while(gStepAcc >= 1.f && gStepPos != gStepTarget) { gStepPos += gStepTarget > gStepPos ? 1 : -1; gStepAcc -= 1.f; }
		if(gStepPos == gStepTarget) {
			gStepCoils = false;
			float took = (float)((double)(gClock - gTurnStartClock) / gRate);
			if(TIMING_DEBUG && gState != DORMANT) rt_printf("[t=%.2f] Head at %.1f deg (turn took %.2f s)\n", tSince(), stepDeg(gStepPos), took);
			else rt_printf("Head at %.1f deg (turn took %.2f s)\n", stepDeg(gStepPos), took);
		}
	}
	if(context->digitalFrames) {
		int ph = (int)(((gStepPos * STEP_DIRECTION) % 8 + 8) % 8);
		for(int i = 0; i < 4; i++) digitalWrite(context, d, STEP_PINS[i], (gStepCoils && SEQ[ph][i]) ? HIGH : LOW);
	}
}

static void startRecording()
{
	unsigned n = gPreroll.size();
	for(unsigned i = 0; i < n; i++) gRec[i] = gPreroll[(gPreWrite + i) % n];   // oldest first
	gRecLen = n;
	gQuietFrames = 0;
	gQSumEar[0] = gQSumEar[1] = 0;
	gState = RECORDING;
	rt_printf("Listening to the question...\n");
}

static void endWindow()
{
	gLevel = sqrtf(gWinSum / gWin);
	for(unsigned m = 0; m < 2; m++) { gLevelEar[m] = sqrtf(gWinSumEar[m] / gWin); gWinSumEar[m] = 0; }
	gWinSum = 0; gWinCount = 0;
	int state = gState;
	float threshold = fmaxf(MIN_START_LEVEL, START_FACTOR * gBackground);
	if(state == LISTENING || state == DORMANT) {
		if(state == LISTENING && gSettle == 0 && gLevel > threshold) startRecording();
		else gBackground = 0.98f * gBackground + 0.02f * fminf(gLevel, 4 * gBackground + 1e-4f);
		if(PRINT_LEVELS && ++gPrintCount >= 25) {
			gPrintCount = 0;
			rt_printf("%s  level %.4f (L %.4f R %.4f)  background %.4f  start above %.4f  token pin D%u = %d  tokens %d\n",
			          state == DORMANT ? "asleep" : "awake ", gLevel, gLevelEar[0], gLevelEar[1], gBackground, threshold,
			          TOKEN_PIN, gTokenRaw, (int)gTokens);
		}
	} else if(state == RECORDING) {
		if(gLevel < 0.5f * threshold) gQuietFrames += gWin; else gQuietFrames = 0;
		bool full = gRecLen >= gRec.size() - gWin;
		if(gQuietFrames >= SILENCE_SECONDS * gRate || full) {
			float speech = (gRecLen - gQuietFrames) / gRate - PREROLL_SECONDS;
			if(speech < MIN_SECONDS) { rt_printf("(too short, ignored)\n"); gAwakeFrames = 0; gState = LISTENING; }
			else {
				if(gNumMics == 2) {   // where the voice came from: louder ear = that side
					gBalanceDb = 10.f * log10f((float)((gQSumEar[0] + 1e-9) / (gQSumEar[1] + 1e-9)));
					const char* side = gBalanceDb > BALANCE_DEADBAND_DB ? "left" :
					                   gBalanceDb < -BALANCE_DEADBAND_DB ? "right" : "in front";
					rt_printf("Voice from the %s (L-R %+.1f dB)\n", side, gBalanceDb);
					if(HEAD_TURN) {   // queue the turn: it runs once the question is sent (during the throb)
						float b = fabsf(gBalanceDb) < BALANCE_DEADBAND_DB ? 0.f : gBalanceDb;
						float base = MICS_TURN_WITH_HEAD ? stepDeg(gStepTarget) : 0.f;
						gPendingTurnDeg = fmaxf(-TURN_MAX_DEG, fminf(TURN_MAX_DEG, base + b * TURN_DEG_PER_DB));
						gTurnPending = true;
					}
				}
				// spend the tokens fed so far on this question (at least 1 when tokens are required)
				gQuestionTokens = REQUIRE_TOKEN ? (int)gTokens.exchange(0) : DEFAULT_TOKENS;
				if(gQuestionTokens < 1) gQuestionTokens = 1;
				gQEnd = gClock; gPlayStarted = false; gPlayReadySeen = false;
				if(TIMING_DEBUG) rt_printf("[t=0.00] Question finished (%.1f s recorded)\n", gRecLen / gRate);
				gState = WAITING;   // the worker thread takes it from here
			}
		}
	}
}

// Slow brassy throb: two slightly detuned brass-like tones (harmonics 1-8) that swell and fade.
// Louder = brighter, like a real brass instrument. Fades in/out over ~50 ms so it never clicks.
static float throb(bool on)
{
	const float twoPi = 2.f * (float)M_PI;
	gThrobGain += ((on ? 1.f : 0.f) - gThrobGain) * 0.0005f;
	if(gThrobGain < 1e-4f) return 0;
	gThrobP1  += twoPi * THROB_PITCH_HZ / gRate; if(gThrobP1 > twoPi) gThrobP1 -= twoPi;
	gThrobP2  += twoPi * THROB_PITCH_HZ * 1.004f / gRate; if(gThrobP2 > twoPi) gThrobP2 -= twoPi;
	float swell = gSwell;
	float rolloff = 0.35f + 0.45f * swell;                // more upper harmonics when louder
	float s = 0, w = 1;
	for(int k = 1; k <= 8; k++) {
		s += w * (sinf(k * gThrobP1) + sinf(k * gThrobP2));
		w *= rolloff;
	}
	return THROB_VOLUME * gThrobGain * (0.12f + 0.88f * swell) * s * 0.3f;
}

// The slow swell (0..1) that drives both the throb and the eyes. Restarts from the bottom when idle.
static void updateSwell(bool active)
{
	const float twoPi = 2.f * (float)M_PI;
	if(!active) { gThrobLfo = 0; gSwell = 0; return; }
	gThrobLfo += twoPi * THROB_RATE_HZ / gRate; if(gThrobLfo > twoPi) gThrobLfo -= twoPi;
	float s = 0.5f - 0.5f * cosf(gThrobLfo);
	gSwell = s * s;                                       // long quiet gap, rounded swell
}

// Eyes: wake when a token is fed, throb while thinking, glow while answering, then fade out.
static bool eyesOn(int state)
{
	bool awake = REQUIRE_TOKEN ? (state != DORMANT && gAwakeReady) : (state == RECORDING || state == WAITING || state == PLAYING);
	if(awake) gLedLevel = fminf(1.f, gLedLevel + 1.f / (EYES_WAKE_SECONDS * gRate));
	else      gLedLevel = fmaxf(0.f, gLedLevel - 1.f / (EYES_FADE_SECONDS * gRate));
	float pulseTarget = (state == WAITING && LEDS_PULSE) ? 1.f : 0.f;   // ease in/out of the throb (~0.3 s)
	gPulseDepth += (pulseTarget > gPulseDepth ? 1.f : -1.f) * fminf(fabsf(pulseTarget - gPulseDepth), 1.f / (0.3f * gRate));
	float b = gLedLevel * (1.f - gPulseDepth * 0.8f * (1.f - gSwell));
	gPwmCount = (gPwmCount + 1) & 63;
	return gPwmCount < (unsigned)(b * b * 64.f);          // squared: looks even to the eye
}

// Token sensor: a debounced rising edge (20 ms stable) counts one token and wakes the head.
static void readToken(BelaContext* context, unsigned d)
{
	gTokenRaw = digitalRead(context, d, TOKEN_PIN);
	bool active = (gTokenRaw != 0) == TOKEN_ACTIVE_HIGH;   // true = beam blocked
	if(!gTokenArmed) {   // start-up: wait until the pin has read "clear" steadily, then start counting
		gTokenClearFrames = active ? 0 : gTokenClearFrames + 1;
		if(gTokenClearFrames >= (unsigned)(TOKEN_ARM_SECONDS * gRate)) {
			gTokenArmed = true;
			rt_printf("Token sensor ready: beam clear (D%u = %d). Tokens count when it reads %d.\n",
			          TOKEN_PIN, gTokenRaw, TOKEN_ACTIVE_HIGH ? 1 : 0);
		}
		return;
	}
	// A falling token can block the beam for only a millisecond or two, so: count it as soon as the pin has
	// been "blocked" for TOKEN_MIN_PULSE_SECONDS, then ignore the pin for TOKEN_LOCKOUT_SECONDS (one token = one count).
	if(gTokenLock) gTokenLock--;
	if(!active) {
		if(gTokenPulse) {
			float ms = 1000.f * gTokenPulse / gRate;
			if(gTokenPulse >= (unsigned)(TOKEN_MIN_PULSE_SECONDS * gRate) || ms > 0.05f)
				rt_printf("  beam blocked for %.2f ms%s\n", ms, gTokenPulse >= (unsigned)(TOKEN_MIN_PULSE_SECONDS * gRate) ? "" : " (too short, ignored)");
		}
		gTokenPulse = 0;
		return;
	}
	if(++gTokenPulse != (unsigned)(TOKEN_MIN_PULSE_SECONDS * gRate) + 1 || gTokenLock) return;
	gTokenLock = (unsigned)(TOKEN_LOCKOUT_SECONDS * gRate);
	int n = ++gTokens;
	gAwakeFrames = 0;
	if(CAL_MODE == 0) gChewFrames = (unsigned)(CHEW_SECONDS * gRate);   // the jaw chews the token
	if(gState == DORMANT) {
		gSettle = (unsigned)(0.3f * gRate);   // don't mistake the token's clunk for speech
		gState = LISTENING;
		rt_printf("Token fed. The Head wakes... ask your question.\n");
	} else rt_printf("Token fed (%d waiting).\n", n);
}

static float slewTo(float x, float target, float step)
{
	return x < target ? fminf(target, x + step) : fmaxf(target, x - step);
}

// Calibration: moves gCalUs for the chosen servo (sweep or button steps). Call once per audio frame.
static void calibrate()
{
	float lo = CAL_SERVO ? JAW_SWEEP_MIN_US : LID_SWEEP_MIN_US;
	float hi = CAL_SERVO ? JAW_SWEEP_MAX_US : LID_SWEEP_MAX_US;
	if(CAL_MODE == 1) {                    // slow sweep, back and forth
		gSweepPos += gSweepDir / (SWEEP_SECONDS * gRate);
		if(gSweepPos >= 1) { gSweepPos = 1; gSweepDir = -1; }
		if(gSweepPos <= 0) { gSweepPos = 0; gSweepDir = 1; }
		gCalUs = lo + gSweepPos * (hi - lo);
	} else {                               // each button press = one step
		int t = gTokens;
		if(t != gLastTokens) {
			gLastTokens = t;
			gCalUs += STEP_US; if(gCalUs > hi + 0.5f) gCalUs = lo;
			rt_printf("%s %.0f us\n", CAL_SERVO ? "jaw" : "lid", gCalUs);
		}
	}
	if(CAL_SERVO) { gJawUs = gCalUs; gLidUs = LID_CLOSED_US; }
	else          { gLidUs = gCalUs; gJawUs = JAW_GAPE_US; }
}

// Eyelids in the ritual: open while awake, closed while asleep. Call once per audio frame.
static void lidControl(int state)
{
	bool open = state != DORMANT && gAwakeReady;   // only after the chew
	float target = open ? LID_OPEN_US : LID_CLOSED_US;
	float rate = fabsf(LID_OPEN_US - LID_CLOSED_US) / ((open ? LID_OPEN_SECONDS : LID_CLOSE_SECONDS) * gRate);
	gLidUs = slewTo(gLidUs, target, rate);
	if(!open && gLidUs == LID_CLOSED_US) gLidRestFrames++; else gLidRestFrames = 0;
}

// Jaw in the ritual. Called once per block (before the frame loop) with the state at that moment.
static void jawControl(int state, unsigned frames)
{
	// lip-sync envelope: the voice's loudness (gVoiceMeanSq is filled per frame while answering)
	gVoiceDb = 10.f * log10f(gVoiceMeanSq + 1e-12f);
	float want = (state == PLAYING) ? fminf(1.f, fmaxf(0.f, (gVoiceDb - JAW_GATE_DB) / (JAW_FULL_DB - JAW_GATE_DB))) : 0.f;
	float c = want > gVoiceOpen ? gJawAttCoef : gJawRelCoef;
	gVoiceOpen = c * gVoiceOpen + (1.f - c) * want;

	float span = JAW_OPEN_US - JAW_MOVE_MIN_US;
	if(gChewFrames) {                      // chewing a token: starts wide, swings down and back
		float t = 1.f - gChewFrames / (CHEW_SECONDS * gRate);
		float phase = t * CHEW_CYCLES;
		gJawUs = JAW_MOVE_MIN_US + span * 0.5f * (1.f + cosf(2.f * (float)M_PI * phase));
		gChewFrames = gChewFrames > frames ? gChewFrames - frames : 0;
		return;
	}
	float step = JAW_SLEW_US_PER_S * frames / gRate;
	if(state == PLAYING) {
		gJawUs = slewTo(gJawUs, JAW_MOVE_MIN_US + span * gVoiceOpen, step * 4.f);   // fast, but no jolt on the first syllable
	} else if(state == DORMANT) {
		gJawUs = slewTo(gJawUs, JAW_GAPE_US, fabsf(JAW_GAPE_US - JAW_CLOSED_US) / JAW_GAPE_SECONDS * frames / gRate);
	} else {                               // listening, recording, thinking
		gJawUs = slewTo(gJawUs, JAW_CLOSED_US, step);
	}
	if(JAW_PRINT && state == PLAYING) {
		gJawPrintFrames += frames;
		if(gJawPrintFrames >= gRate / 2) { gJawPrintFrames = 0; rt_printf("speaking: voice %.0f dB  jaw %.0f us\n", gVoiceDb, gJawUs); }
	}
}

// Both servos: one pulse every 20 ms each. The jaw's pulse starts 10 ms after the lid's, so their
// current spikes don't land together. Pulse lengths are latched at the start of each pulse so a change
// never cuts one short. Call once per audio frame.
static void servoPulses(BelaContext* context, unsigned d)
{
	unsigned jawPhase = (gServoPhase + gServoPeriod / 2) % gServoPeriod;
	if(gServoPhase == 0) {
		gLidPulse = fminf(LID_LIMIT_MAX_US, fmaxf(LID_LIMIT_MIN_US, gLidUs));
		if(CAL_MODE == 0 && LID_RELAX_CLOSED && gLidRestFrames > gRate) gLidPulse = 0;
		if(CAL_MODE == 1 && ++gCalPrint >= 12) { gCalPrint = 0; rt_printf("%s %.0f us\n", CAL_SERVO ? "jaw" : "lid", gCalUs); }
	}
	if(jawPhase == 0) gJawPulse = fminf(JAW_LIMIT_MAX_US, fmaxf(JAW_LIMIT_MIN_US, gJawUs));
	if(context->digitalFrames) {
		float lidT = gServoPhase * 1e6f / gRate, jawT = jawPhase * 1e6f / gRate;
		digitalWrite(context, d, LID_PIN, (gLidPulse > 0 && lidT < gLidPulse) ? HIGH : LOW);
		digitalWrite(context, d, JAW_PIN, jawT < gJawPulse ? HIGH : LOW);
	}
	if(++gServoPhase >= gServoPeriod) gServoPhase = 0;
}

void render(BelaContext* context, void*)
{
	if(CAL_MODE) {   // calibration: just the button and the servos
		for(unsigned n = 0; n < context->audioFrames; n++) {
			unsigned d = context->digitalFrames ? n * context->digitalFrames / context->audioFrames : 0;
			if(CAL_MODE == 2 && context->digitalFrames) readToken(context, d);
			calibrate();
			servoPulses(context, d);
			for(unsigned ch = 0; ch < context->audioOutChannels; ch++) audioWrite(context, n, ch, 0.f);
		}
		return;
	}
	jawControl(gState, context->audioFrames);
	for(unsigned n = 0; n < context->audioFrames; n++) {
		// ears, each with its DC offset removed (the bias voltage)
		float ear[2] = {0, 0};
		for(unsigned m = 0; m < gNumMics; m++) {
			float x = audioRead(context, n, MIC_CHANNELS[m]) * (m == 1 ? gRightGain : 1.f);
			ear[m] = x - gDcX[m] + 0.995f * gDcY[m]; gDcX[m] = x; gDcY[m] = ear[m];
		}
		float y = (gNumMics == 2 && MIX_MICS) ? 0.5f * (ear[0] + ear[1]) : ear[0];   // what gets recorded

		unsigned d = context->digitalFrames ? n * context->digitalFrames / context->audioFrames : 0;
		if(REQUIRE_TOKEN && context->digitalFrames) readToken(context, d);

		int state = gState;
		if(state == LISTENING && REQUIRE_TOKEN && ++gAwakeFrames > AWAKE_SECONDS * gRate) {
			gTokens = 0; gState = state = DORMANT;
			rt_printf("Time is past. The Head sleeps (tokens lost).\n");
		}
		// order after a token: chew first, then lids + eyes (gAwakeReady), then the turn
		if(state == DORMANT) gAwakeReady = false;
		else if(gChewFrames == 0 && !gAwakeReady) { gAwakeReady = true; if(REQUIRE_TOKEN) rt_printf("The eyes open.\n"); }
		if(HEAD_TURN) {
			if(gTurnPending && gAwakeReady && (state == WAITING || state == PLAYING)) { gTurnPending = false; turnTo(gPendingTurnDeg); }
			if(state == DORMANT) {
				if(++gAsleepFrames > TURN_HOME_DELAY_SECONDS * gRate && TURN_HOME_WHEN_ASLEEP && !gStepCoils && gStepPos != 0 && gChewFrames == 0) {
					rt_printf("Back to centre.\n"); turnTo(0.f);
				}
			} else gAsleepFrames = 0;
		}
		if(state == LISTENING || state == DORMANT) {
			gPreroll[gPreWrite] = y; gPreWrite = (gPreWrite + 1) % gPreroll.size();
			if(gSettle) gSettle--;
		} else if(state == RECORDING && gRecLen < gRec.size()) {
			gRec[gRecLen++] = y;
			gQSumEar[0] += ear[0] * ear[0]; gQSumEar[1] += ear[1] * ear[1];
		}
		if(state == LISTENING || state == RECORDING || state == DORMANT) {
			gWinSum += y * y;
			gWinSumEar[0] += ear[0] * ear[0]; gWinSumEar[1] += ear[1] * ear[1];
			if(++gWinCount >= gWin) endWindow();
		}

		// output
		float out = 0, voice = 0;
		if(state == PLAYING) {
			if(!gPlayReadySeen) { gPlayReadySeen = true; gPlayReadyClock = gClock; }
			if(gStepCoils) { /* still turning to face them: the answer waits */ }
			else if(gPlayPos < gPlayLen) {
				if(!gPlayStarted) {
					gPlayStarted = true;
					if(TIMING_DEBUG) rt_printf("[t=%.2f] Voice starts (held %.2f s waiting for the turn)\n",
					                           tSince(), (float)((double)(gClock - gPlayReadyClock) / gRate));
				}
				voice = gPlay[gPlayPos++]; out = voice * OUTPUT_GAIN;
			}
			else {
				if(TIMING_DEBUG) rt_printf("[t=%.2f] Answer finished\n", tSince());
				gSettle = (unsigned)(0.5f * gRate);   // ignore our own tail
				gWinSum = 0; gWinCount = 0; gAwakeFrames = 0;
				if(REQUIRE_TOKEN && gTokens == 0) { gState = DORMANT; rt_printf("Done. The Head sleeps until the next token.\n"); }
				else { gState = LISTENING; rt_printf("Done. Ask another question.\n"); }
			}
		}
		updateSwell(state == WAITING || gThrobGain > 1e-4f || gPulseDepth > 1e-3f);
		out += throb(state == WAITING && THINKING_HUM);

		// jaw lip-sync envelope: the voice only (not the throb), before OUTPUT_GAIN
		gVoiceMeanSq = gVoiceEnvCoef * gVoiceMeanSq + (1.f - gVoiceEnvCoef) * voice * voice;

		// servos (eyelids + jaw), then the eye LEDs (digital pins run at the audio rate on the Gem)
		lidControl(state);
		servoPulses(context, d);
		if(HEAD_TURN) stepperFrame(context, d);
		bool eyes = eyesOn(state);
		if(context->digitalFrames) {
			for(unsigned pin : LED_PINS) digitalWrite(context, d, pin, eyes ? HIGH : LOW);   // holds to the end of the block
		}
		// voice to the amp: PHONES L -> speaker 1, PHONES R -> speaker 2 (same mono signal on both)
		for(unsigned ch = 0; ch < context->audioOutChannels; ch++)
			audioWrite(context, n, ch, (ch == 0 || BOTH_SPEAKERS) ? out : 0.f);
		gClock++;
	}
}

void cleanup(BelaContext*, void*)
{
	gStop = true;
	if(gWorker.joinable()) gWorker.join();
}