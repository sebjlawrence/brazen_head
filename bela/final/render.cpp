/*
 * Brazen Head - final Bela code (condensed from the 30 Nov 2026 version in bela/full_test).
 *
 *   token -> the jaw chews -> then the eyelids open and the eyes light -> the visitor asks
 *   -> the question goes to the laptop; during the thinking throb the head turns to face the voice
 *      (the two mics and the speakers are fixed in the plinth, so the head turns TO the angle the mics give)
 *   -> the answer plays, with the jaw following the voice -> eyelids close, eyes fade, jaw eases to
 *   its gape -> the head turns back to centre.
 *
 * Start-up position: with HOMING_ENABLED = false, turn the head to face straight ahead before pressing Run (wherever
 * it is counts as 0 degrees). With HOMING_ENABLED = true, it finds straight ahead itself with the homing switch.
 * One mover at a time: the head never turns while the jaw chews, and the answer waits for a turn to end.
 * The test and calibration version (servo sweeps, no-token mode, level printouts) is bela/full_test.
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

// ------------------------------------------------------------------ settings
static const char*  SERVER          = "192.168.7.1"; // the laptop as seen from the Bela (try 192.168.6.1 if this fails)
static const int    PORT            = 8000;
// token sensor (IR break-beam)
static const unsigned TOKEN_PIN     = 9;      // D9
static const bool   TOKEN_ACTIVE_HIGH = false; // the beam reads LOW while a token blocks it
static const float  TOKEN_ARM_SECONDS = 0.5f; // the pin reads 0 for ~1 s after Run: count nothing until it reads clear this long
static const float  TOKEN_MIN_PULSE_SECONDS = 0.0002f; // a blocked beam this long (0.2 ms) counts as a token
static const float  TOKEN_LOCKOUT_SECONDS = 0.15f;     // then ignore the pin this long (no double counts)
static const float  AWAKE_SECONDS   = 20.0f;  // fed but nobody speaks: the head goes back to sleep (tokens lost)
// ears and voice (both mics and both speakers are in the plinth)
static const unsigned MIC_CHANNELS[] = {0, 1}; // left mic (LINE IN L), right mic (LINE IN R); recorded mixed
static const float  MIC_GAIN_DB     = 36.0f;  // analogue preamp gain; aim for question peaks of 0.3-0.5
static const float  RIGHT_TRIM_DB   = 0.0f;   // matches the right mic to the left: speak from straight in front
                                              // and set it so the console says "in front"
static const float  BALANCE_DEADBAND_DB = 2.0f; // within this, the voice counts as "in front"
static const float  OUTPUT_GAIN     = 0.5f;   // level sent to the amp; set loudness with the amp's knob (~1 W)
static const float  START_FACTOR    = 4.0f;   // speech starts when the level is this many times the background
static const float  MIN_START_LEVEL = 0.005f; // ...and at least this loud (RMS)
static const float  SILENCE_SECONDS = 1.2f;   // stop recording after this long quiet
static const float  MAX_SECONDS     = 8.0f;   // longest question
static const float  MIN_SECONDS     = 0.4f;   // shorter blips are ignored (a cough, a knock)
static const float  PREROLL_SECONDS = 0.3f;   // keep this much audio from before speech started
static const float  MAX_ANSWER_SECONDS = 90.0f;
// thinking sound: a slow brassy throb while the laptop works
static const float  THROB_PITCH_HZ  = 73.4f;  // D2
static const float  THROB_RATE_HZ   = 0.6f;   // swells per second
static const float  THROB_VOLUME    = 0.08f;
// eyes
static const unsigned LED_PINS[]    = {10, 11}; // right, left eye LEDs
static const float  EYES_WAKE_SECONDS = 0.4f;
static const float  EYES_FADE_SECONDS = 2.0f;
// eyelids (FS90, measured 21 Nov)
static const unsigned LID_PIN       = 12;     // D12 (P2.29)
static const float  LID_CLOSED_US   = 900.f;
static const float  LID_OPEN_US     = 1525.f; // 625 us ~ 62 deg
static const float  LID_OPEN_SECONDS  = 0.5f;
static const float  LID_CLOSE_SECONDS = 0.8f;
static const float  LID_LIMIT_MIN_US = 900.f, LID_LIMIT_MAX_US = 2100.f;   // never sent outside these
// jaw (MG90S, 2:1 lever, gravity opens; measured 29 Nov)
static const unsigned JAW_PIN       = 14;     // D14 (P2.33)
static const float  JAW_CLOSED_US   = 1700.f; // held while listening / thinking
static const float  JAW_MOVE_MIN_US = 1800.f; // lowest point while chewing / speaking
static const float  JAW_OPEN_US     = 2100.f; // widest while chewing / speaking (2200 was too wide)
static const float  JAW_GAPE_US     = 1900.f; // asleep: ajar, a slot for the token
static const float  JAW_GAPE_SECONDS = 2.0f;  // slow ease back to the gape after the answer
static const float  JAW_SLEW_US_PER_S = 1500.f; // speed for closing
static const int    CHEW_CYCLES     = 4;      // chews per token
static const float  CHEW_SECONDS    = 1.5f;
static const float  JAW_LIMIT_MIN_US = 1700.f, JAW_LIMIT_MAX_US = 2350.f;  // never sent outside these
// lip-sync: loudness of the voice -> how far the jaw opens
static const float  JAW_ENV_SECONDS = 0.015f; // RMS window
static const float  JAW_ATTACK_SECONDS  = 0.020f; // snaps open on a syllable
static const float  JAW_RELEASE_SECONDS = 0.080f; // settles between words
static const float  JAW_GATE_DB     = -40.f;  // quieter than this: jaw at JAW_MOVE_MIN_US
static const float  JAW_FULL_DB     = -14.f;  // this loud: jaw at JAW_OPEN_US
// head turn (28BYJ-48 + ULN2003, 16T -> 72T gears)
static const unsigned STEP_PINS[4]  = {0, 1, 2, 3}; // D0-D3 -> ULN2003 IN1-IN4
static const int    STEP_DIRECTION  = 1;      // the value that worked in stepper_test (+ = head turns to ITS LEFT)
static const float  HALF_STEPS_PER_DEG = 4076.f * 4.5f / 360.f;   // about 50.95
static const float  TURN_MAX_DEG_S  = 12.f;   // cruise speed (drop to 8 if it skips)
static const float  TURN_MIN_DEG_S  = 2.f;    // start/stop speed
static const float  TURN_RAMP_DEG   = 4.f;    // speeds up / slows down over this many degrees
static const float  TURN_LIMIT_DEG  = 115.f;  // software limit (hard stops at about +/-122)
static const float  TURN_MAX_DEG    = 60.f;   // never faces further round than this
static const float  TURN_DEG_PER_DB = 10.f;   // left/right balance -> angle to face (the mics don't turn, so it's
                                              // the same answer wherever the head is). Tune: ask from ~45 deg to
                                              // one side and adjust until the head ends up facing you
static const float  TURN_HOME_DELAY_SECONDS = 2.5f; // back to centre this long after it falls asleep
// homing switch (microswitch in the neck, pressed by the cam whenever the head is turned to ITS RIGHT)
static const bool   HOMING_ENABLED  = false;  // true: find straight ahead with the switch at start-up
static const unsigned HOME_PIN      = 4;      // D4: COM -> Bela 3.3V, NO -> D4, 10k from D4 to Bela GND
static const float  HOME_OFFSET_DEG = 0.f;    // where the switch clicks, in degrees from straight ahead (+ = head's left).
                                              // Measure once: home with 0 here; if the head then faces X deg to ITS
                                              // left of straight ahead, set this to X (to its right: -X)
static const float  HOME_START_DELAY_SECONDS = 1.5f; // digital pins read 0 for ~1 s after Run: wait before homing
static const float  HOME_FAST_DEG_S = 6.f;    // speed while searching for the switch
static const float  HOME_SLOW_DEG_S = 1.5f;   // speed for the final approach (always from the head's left)
static const float  HOME_BACKOFF_DEG = 5.f;   // move this far clear of the switch before the final approach
static const float  HOME_SEARCH_MAX_DEG = 130.f; // give up if the switch doesn't change within this much turning

// ------------------------------------------------------------------ state
enum State { LISTENING, RECORDING, WAITING, PLAYING, DORMANT };
static std::atomic<int> gState(DORMANT);
static std::atomic<int> gTokens(0);          // fed and not yet spent
static int gQuestionTokens = 0;              // tokens spent on the question being answered
static unsigned gAwakeFrames = 0;            // time awake without hearing a question
static std::atomic<bool> gStop(false);
static std::thread gWorker;

static float gRate = 44100;
static std::vector<float> gPreroll;   static unsigned gPreWrite = 0;
static std::vector<float> gRec;       static unsigned gRecLen = 0;
static std::vector<float> gPlay;      static std::atomic<unsigned> gPlayLen(0); static unsigned gPlayPos = 0;

// level detection (20 ms windows) and voice direction
static unsigned gWin = 882, gWinCount = 0; static float gWinSum = 0;
static float gBackground = 0.002f; static unsigned gSettle = 0;   // frames to ignore before triggering
static unsigned gQuietFrames = 0;
static float gRightGain = 1;                  // RIGHT_TRIM_DB as a multiplier
static float gDcX[2] = {0, 0}, gDcY[2] = {0, 0};   // DC blockers, one per mic
static double gQSumEar[2] = {0, 0};           // each mic's energy over the question
// token sensor
static bool gTokenArmed = false; static unsigned gTokenClearFrames = 0, gTokenPulse = 0, gTokenLock = 0;
// sound, eyes, servos
static float gThrobP1 = 0, gThrobP2 = 0, gThrobLfo = 0, gThrobGain = 0, gSwell = 0;
static float gLedLevel = 0, gPulseDepth = 0;  // eye brightness and throb depth (0..1)
static unsigned gPwmCount = 0;                // software PWM for the LEDs (64 steps)
static float gLidUs = LID_CLOSED_US, gLidPulse = LID_CLOSED_US;
static float gJawUs = JAW_GAPE_US,   gJawPulse = JAW_GAPE_US;
static unsigned gServoPhase = 0, gServoPeriod = 882;
static unsigned gChewFrames = 0;              // >0 while chewing (counts down)
static float gVoiceMeanSq = 0, gVoiceOpen = 0; // lip-sync envelope
static float gVoiceEnvCoef = 0, gJawAttCoef = 0, gJawRelCoef = 0;
static bool gAwakeReady = false;              // the chew after waking has finished: lids and eyes may open
// head turn
static const int SEQ[8][4] = { {1,0,0,0},{1,1,0,0},{0,1,0,0},{0,1,1,0},{0,0,1,0},{0,0,1,1},{0,0,0,1},{1,0,0,1} };
static long gStepPos = 0, gStepStart = 0, gStepTarget = 0;   // half-steps from the start-up position
static float gStepAcc = 0;
static bool gStepCoils = false;               // true while turning (coils off when still)
static bool gTurnPending = false; static float gPendingTurnDeg = 0;
static unsigned gAsleepFrames = 0;
// homing
enum HomePhase { HOME_WAIT, HOME_FIND, HOME_CLEAR, HOME_BACKOFF, HOME_APPROACH };
static bool gHoming = false;                  // true until homing has finished (the ritual waits)
static int gHomePhase = HOME_WAIT;
static long gHomePhaseStart = 0;              // gStepPos when the current phase began
static bool gHomePressed = false; static unsigned gHomeStable = 0, gHomeWaitFrames = 0;
// timing printout: t = 0 when the visitor stops speaking
static std::atomic<unsigned long long> gClock(0);   // audio frames since start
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
		float v = std::min(1.f, std::max(-1.f, x[i]));
		put16(f, (uint16_t)(int16_t)lrintf(v * 32767));
	}
	fclose(f);
	return true;
}

// Reads the 16-bit PCM WAV that /ritual sends into gPlay (mixed to mono). Returns the number of frames.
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
	unsigned channels = 1, bits = 16;
	size_t p = 12;
	while(p + 8 <= b.size()) {
		unsigned size = u32(p + 4);
		if(!memcmp(&b[p], "fmt ", 4)) { channels = u16(p + 10); bits = u16(p + 22); }
		else if(!memcmp(&b[p], "data", 4)) {
			if(bits != 16 || channels < 1) return 0;
			size_t end = std::min(b.size(), p + 8 + (size_t)size);
			unsigned frames = std::min((unsigned)((end - p - 8) / (2 * channels)), (unsigned)gPlay.size());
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

// Reads one response header (URL-decoded), e.g. what the laptop heard.
static std::string headerValue(const char* path, const char* name)
{
	FILE* f = fopen(path, "r");
	if(!f) return "";
	char line[2048]; std::string out; size_t n = strlen(name);
	while(fgets(line, sizeof line, f))
		if(!strncasecmp(line, name, n) && line[n] == ':') {
			const char* v = line + n + 1; while(*v == ' ') v++;
			for(const char* c = v; *c && *c != '\r' && *c != '\n'; c++) {
				if(*c == '%' && c[1] && c[2]) { char h[3] = {c[1], c[2], 0}; out += (char)strtol(h, nullptr, 16); c += 2; }
				else out += *c;
			}
		}
	fclose(f);
	return out;
}

// ------------------------------------------------------------------ worker: sends the question to the laptop
static void worker()
{
	while(!gStop) {
		if(gState != WAITING) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
		auto t0 = std::chrono::steady_clock::now();
		printf("[t=%.2f] Sending the question to the laptop (%d token%s)\n", tSince(),
		       gQuestionTokens, gQuestionTokens == 1 ? "" : "s");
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
			printf("[t=%.2f] Reply received: the laptop took %.2f s, %.1f s of speech\n", tSince(), secs, frames / gRate);
			std::string tm = headerValue("/tmp/bh_headers.txt", "X-Timings");
			if(!tm.empty()) printf("         server timings (listen / think / speak): %s\n", tm.c_str());
			gPlayPos = 0;
			gPlayLen = frames;
			gState = PLAYING;
		} else {
			gTokens += gQuestionTokens;   // failed: give the tokens back
			gAwakeFrames = 0;
			gState = LISTENING;
		}
	}
}

// ------------------------------------------------------------------ Bela
bool setup(BelaContext* context, void*)
{
	if(context->audioInChannels < 2) { printf("Needs two audio inputs (both mics)\n"); return false; }
	gRightGain = powf(10.f, RIGHT_TRIM_DB / 20.f);
	gRate = context->audioSampleRate;
	gWin = (unsigned)(gRate * 0.02f);
	gPreroll.assign((size_t)(gRate * PREROLL_SECONDS), 0.f);
	gRec.assign((size_t)(gRate * (MAX_SECONDS + PREROLL_SECONDS)) + 1, 0.f);
	gPlay.assign((size_t)(gRate * MAX_ANSWER_SECONDS), 0.f);
	gSettle = (unsigned)gRate;   // learn the background level for 1 s before listening

	pinMode(context, 0, TOKEN_PIN, INPUT);
	for(unsigned pin : {LED_PINS[0], LED_PINS[1], LID_PIN, JAW_PIN}) pinMode(context, 0, pin, OUTPUT);
	for(unsigned pin : STEP_PINS) pinMode(context, 0, pin, OUTPUT);
	if(HOMING_ENABLED) { pinMode(context, 0, HOME_PIN, INPUT); gHoming = true; }
	for(unsigned ch : MIC_CHANNELS) Bela_setAudioInputGain(ch, MIC_GAIN_DB);

	gServoPeriod = (unsigned)(gRate * 0.02f);   // one servo pulse every 20 ms
	gVoiceEnvCoef = expf(-1.f / (JAW_ENV_SECONDS * gRate));
	float blockRate = gRate / context->audioFrames;
	gJawAttCoef = expf(-1.f / (JAW_ATTACK_SECONDS * blockRate));
	gJawRelCoef = expf(-1.f / (JAW_RELEASE_SECONDS * blockRate));

	gWorker = std::thread(worker);
	if(HOMING_ENABLED) printf("Brazen Head: homing the head with the switch first. Server http://%s:%d.\n", SERVER, PORT);
	else printf("Brazen Head: the head is assumed to face STRAIGHT AHEAD now. Server http://%s:%d.\n", SERVER, PORT);
	if(!HOMING_ENABLED) printf("The Head sleeps. Feed it a token, then ask.\n");
	return true;
}

// ------------------------------------------------------------------ head turn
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
		if(gState != DORMANT) rt_printf("[t=%.2f] Turning from %.0f to %.0f deg\n", tSince(), stepDeg(gStepPos), deg);
		else rt_printf("Turning from %.0f to %.0f deg\n", stepDeg(gStepPos), deg);
	}
}

// One audio frame of the stepper: ramped half-steps toward gStepTarget, coils off when there.
// Holds still while the jaw chews: one mover at a time.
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
			if(gState != DORMANT) rt_printf("[t=%.2f] Head at %.1f deg (turn took %.2f s)\n", tSince(), stepDeg(gStepPos), took);
			else rt_printf("Head at %.1f deg\n", stepDeg(gStepPos));
		}
	}
	int ph = (int)(((gStepPos * STEP_DIRECTION) % 8 + 8) % 8);
	for(int i = 0; i < 4; i++) digitalWrite(context, d, STEP_PINS[i], (gStepCoils && SEQ[ph][i]) ? HIGH : LOW);
}

// One audio frame of homing at start-up. The switch is pressed whenever the head is turned to its right, so:
//   FIND:     if the switch started released, turn right until it presses
//   CLEAR:    turn left until it releases, then BACKOFF a few degrees further left
//   APPROACH: turn right slowly until it presses: that edge is HOME_OFFSET_DEG; then turn to 0 (straight ahead).
// Always ending with the same slow approach from the same side makes the result repeatable. If the switch doesn't
// change within HOME_SEARCH_MAX_DEG, homing gives up and the head goes back to where it started, which then
// counts as straight ahead (as with HOMING_ENABLED = false).
static void homeTo(int phase) { gHomePhase = phase; gHomePhaseStart = gStepPos; }

static void homingFrame(BelaContext* context, unsigned d)
{
	bool raw = digitalRead(context, d, HOME_PIN) != 0;   // debounced: must hold for 2 ms
	if(raw != gHomePressed) { if(++gHomeStable >= (unsigned)(0.002f * gRate)) { gHomePressed = raw; gHomeStable = 0; } }
	else gHomeStable = 0;

	if(gHomePhase == HOME_WAIT) {                        // let the pin readings settle after Run
		if(++gHomeWaitFrames < (unsigned)(HOME_START_DELAY_SECONDS * gRate)) return;
		gHomePressed = raw; gHomeStable = 0;
		rt_printf("Homing: switch %s\n", raw ? "pressed (head to its right)" : "released (head to its left)");
		homeTo(raw ? HOME_CLEAR : HOME_FIND);
	}
	if(gHomePhase == HOME_FIND && gHomePressed)   homeTo(HOME_CLEAR);
	if(gHomePhase == HOME_CLEAR && !gHomePressed) homeTo(HOME_BACKOFF);
	if(gHomePhase == HOME_BACKOFF && stepDeg(gStepPos - gHomePhaseStart) >= HOME_BACKOFF_DEG) homeTo(HOME_APPROACH);
	if(gHomePhase == HOME_APPROACH && gHomePressed) {    // found the edge
		gHoming = false;
		long edge = lrintf(HOME_OFFSET_DEG * HALF_STEPS_PER_DEG);   // keep the coil phase continuous (within 4 half-steps)
		long diff = ((gStepPos - edge) % 8 + 8) % 8; if(diff > 4) diff -= 8;
		gStepPos = gStepTarget = edge + diff;
		gStepCoils = false;
		rt_printf("Homed: switch edge at %.1f deg. Turning to straight ahead.\n", HOME_OFFSET_DEG);
		turnTo(0.f);
		rt_printf("The Head sleeps. Feed it a token, then ask.\n");
		return;
	}
	if(fabsf(stepDeg(gStepPos - gHomePhaseStart)) > HOME_SEARCH_MAX_DEG) {
		gHoming = false;
		rt_printf("HOMING FAILED: the switch never changed. Check its wiring and the cam. Going back to the start\n"
		          "position, which counts as straight ahead (line the head up by hand next time).\n");
		turnTo(0.f);
		rt_printf("The Head sleeps. Feed it a token, then ask.\n");
		return;
	}
	int dir = (gHomePhase == HOME_CLEAR || gHomePhase == HOME_BACKOFF) ? 1 : -1;   // + = head's left
	float speed = gHomePhase == HOME_APPROACH ? HOME_SLOW_DEG_S : HOME_FAST_DEG_S;
	gStepAcc += speed * HALF_STEPS_PER_DEG / gRate;
	while(gStepAcc >= 1.f) { gStepPos += dir; gStepAcc -= 1.f; }
	int ph = (int)(((gStepPos * STEP_DIRECTION) % 8 + 8) % 8);
	for(int i = 0; i < 4; i++) digitalWrite(context, d, STEP_PINS[i], SEQ[ph][i] ? HIGH : LOW);
}

// ------------------------------------------------------------------ listening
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

// Called every 20 ms window: starts and stops recording by comparing the level with the background.
static void endWindow()
{
	float level = sqrtf(gWinSum / gWin);
	gWinSum = 0; gWinCount = 0;
	int state = gState;
	float threshold = fmaxf(MIN_START_LEVEL, START_FACTOR * gBackground);
	if(state == LISTENING || state == DORMANT) {
		if(state == LISTENING && gSettle == 0 && level > threshold) startRecording();
		else gBackground = 0.98f * gBackground + 0.02f * fminf(level, 4 * gBackground + 1e-4f);
	} else if(state == RECORDING) {
		if(level < 0.5f * threshold) gQuietFrames += gWin; else gQuietFrames = 0;
		bool full = gRecLen >= gRec.size() - gWin;
		if(gQuietFrames >= SILENCE_SECONDS * gRate || full) {
			float speech = (gRecLen - gQuietFrames) / gRate - PREROLL_SECONDS;
			if(speech < MIN_SECONDS) { gAwakeFrames = 0; gState = LISTENING; return; }   // a cough or knock
			// where the voice came from: the louder mic is that side. The mics are fixed in the plinth, so the balance
			// gives the angle to face directly. Queue the turn for the thinking throb.
			float balanceDb = 10.f * log10f((float)((gQSumEar[0] + 1e-9) / (gQSumEar[1] + 1e-9)));
			const char* side = balanceDb > BALANCE_DEADBAND_DB ? "left" : balanceDb < -BALANCE_DEADBAND_DB ? "right" : "in front";
			rt_printf("Voice from the %s (L-R %+.1f dB)\n", side, balanceDb);
			float b = fabsf(balanceDb) < BALANCE_DEADBAND_DB ? 0.f : balanceDb;
			gPendingTurnDeg = fmaxf(-TURN_MAX_DEG, fminf(TURN_MAX_DEG, b * TURN_DEG_PER_DB));
			gTurnPending = true;

			gQuestionTokens = std::max(1, (int)gTokens.exchange(0));   // spend the tokens fed so far
			gQEnd = gClock; gPlayStarted = false; gPlayReadySeen = false;
			rt_printf("[t=0.00] Question finished (%.1f s recorded)\n", gRecLen / gRate);
			gState = WAITING;   // the worker thread takes it from here
		}
	}
}

// ------------------------------------------------------------------ sound and eyes
// The slow swell (0..1) shared by the throb and the eyes. Restarts from the bottom when idle.
static void updateSwell(bool active)
{
	const float twoPi = 2.f * (float)M_PI;
	if(!active) { gThrobLfo = 0; gSwell = 0; return; }
	gThrobLfo += twoPi * THROB_RATE_HZ / gRate; if(gThrobLfo > twoPi) gThrobLfo -= twoPi;
	float s = 0.5f - 0.5f * cosf(gThrobLfo);
	gSwell = s * s;
}

// Thinking throb: two slightly detuned brass-like tones (harmonics 1-8), brighter as they swell.
static float throb(bool on)
{
	const float twoPi = 2.f * (float)M_PI;
	gThrobGain += ((on ? 1.f : 0.f) - gThrobGain) * 0.0005f;   // fades in and out, never clicks
	if(gThrobGain < 1e-4f) return 0;
	gThrobP1 += twoPi * THROB_PITCH_HZ / gRate;          if(gThrobP1 > twoPi) gThrobP1 -= twoPi;
	gThrobP2 += twoPi * THROB_PITCH_HZ * 1.004f / gRate; if(gThrobP2 > twoPi) gThrobP2 -= twoPi;
	float rolloff = 0.35f + 0.45f * gSwell, s = 0, w = 1;
	for(int k = 1; k <= 8; k++) { s += w * (sinf(k * gThrobP1) + sinf(k * gThrobP2)); w *= rolloff; }
	return THROB_VOLUME * gThrobGain * (0.12f + 0.88f * gSwell) * s * 0.3f;
}

// Eyes: light once the chew is done, throb while thinking, glow while answering, fade out when asleep.
static bool eyesOn(int state)
{
	if(state != DORMANT && gAwakeReady) gLedLevel = fminf(1.f, gLedLevel + 1.f / (EYES_WAKE_SECONDS * gRate));
	else                                gLedLevel = fmaxf(0.f, gLedLevel - 1.f / (EYES_FADE_SECONDS * gRate));
	float pulseTarget = state == WAITING ? 1.f : 0.f;   // ease in and out of the throb (~0.3 s)
	gPulseDepth += (pulseTarget > gPulseDepth ? 1.f : -1.f) * fminf(fabsf(pulseTarget - gPulseDepth), 1.f / (0.3f * gRate));
	float b = gLedLevel * (1.f - gPulseDepth * 0.8f * (1.f - gSwell));
	gPwmCount = (gPwmCount + 1) & 63;
	return gPwmCount < (unsigned)(b * b * 64.f);       // squared: looks even to the eye
}

// ------------------------------------------------------------------ token sensor
// After start-up, wait until the beam reads clear steadily. Then a token counts as soon as the beam has been
// blocked for TOKEN_MIN_PULSE_SECONDS (a falling token may block it for only a millisecond or two),
// followed by a lockout so one token counts once. Each token makes the jaw chew and wakes the head.
static void readToken(BelaContext* context, unsigned d)
{
	bool blocked = (digitalRead(context, d, TOKEN_PIN) != 0) == TOKEN_ACTIVE_HIGH;
	if(!gTokenArmed) {
		gTokenClearFrames = blocked ? 0 : gTokenClearFrames + 1;
		if(gTokenClearFrames >= (unsigned)(TOKEN_ARM_SECONDS * gRate)) {
			gTokenArmed = true;
			rt_printf("Token sensor ready.\n");
		}
		return;
	}
	if(gTokenLock) gTokenLock--;
	if(!blocked || gHoming) { gTokenPulse = 0; return; }   // tokens are ignored until homing has finished
	if(++gTokenPulse != (unsigned)(TOKEN_MIN_PULSE_SECONDS * gRate) + 1 || gTokenLock) return;
	gTokenLock = (unsigned)(TOKEN_LOCKOUT_SECONDS * gRate);
	int n = ++gTokens;
	gAwakeFrames = 0;
	gChewFrames = (unsigned)(CHEW_SECONDS * gRate);
	if(gState == DORMANT) {
		gSettle = (unsigned)(0.3f * gRate);   // don't mistake the token's clunk for speech
		gState = LISTENING;
		rt_printf("Token fed. The Head wakes.\n");
	} else rt_printf("Token fed (%d waiting).\n", n);
}

// ------------------------------------------------------------------ servos
static float slewTo(float x, float target, float step)
{
	return x < target ? fminf(target, x + step) : fmaxf(target, x - step);
}

// Eyelids: open once awake and the chew is done, closed while asleep.
static void lidControl(int state)
{
	bool open = state != DORMANT && gAwakeReady;
	float rate = (LID_OPEN_US - LID_CLOSED_US) / ((open ? LID_OPEN_SECONDS : LID_CLOSE_SECONDS) * gRate);
	gLidUs = slewTo(gLidUs, open ? LID_OPEN_US : LID_CLOSED_US, rate);
}

// Jaw: chews on a token, follows the voice while answering, closed while listening / thinking,
// eases back to its gape while asleep. Called once per block.
static void jawControl(int state, unsigned frames)
{
	float voiceDb = 10.f * log10f(gVoiceMeanSq + 1e-12f);
	float want = state == PLAYING ? fminf(1.f, fmaxf(0.f, (voiceDb - JAW_GATE_DB) / (JAW_FULL_DB - JAW_GATE_DB))) : 0.f;
	float c = want > gVoiceOpen ? gJawAttCoef : gJawRelCoef;
	gVoiceOpen = c * gVoiceOpen + (1.f - c) * want;

	float span = JAW_OPEN_US - JAW_MOVE_MIN_US;
	if(gChewFrames) {                      // chewing: starts wide, swings down and back
		float phase = (1.f - gChewFrames / (CHEW_SECONDS * gRate)) * CHEW_CYCLES;
		gJawUs = JAW_MOVE_MIN_US + span * 0.5f * (1.f + cosf(2.f * (float)M_PI * phase));
		gChewFrames = gChewFrames > frames ? gChewFrames - frames : 0;
		return;
	}
	float step = JAW_SLEW_US_PER_S * frames / gRate;
	if(state == PLAYING)      gJawUs = slewTo(gJawUs, JAW_MOVE_MIN_US + span * gVoiceOpen, step * 4.f);
	else if(state == DORMANT) gJawUs = slewTo(gJawUs, JAW_GAPE_US, (JAW_GAPE_US - JAW_CLOSED_US) / JAW_GAPE_SECONDS * frames / gRate);
	else                      gJawUs = slewTo(gJawUs, JAW_CLOSED_US, step);
}

// Both servos get one pulse every 20 ms. The jaw's starts 10 ms after the lids' so their current spikes
// don't land together. Pulse lengths are latched at the start of each pulse so a change never cuts one short.
static void servoPulses(BelaContext* context, unsigned d)
{
	unsigned jawPhase = (gServoPhase + gServoPeriod / 2) % gServoPeriod;
	if(gServoPhase == 0) gLidPulse = fminf(LID_LIMIT_MAX_US, fmaxf(LID_LIMIT_MIN_US, gLidUs));
	if(jawPhase == 0)    gJawPulse = fminf(JAW_LIMIT_MAX_US, fmaxf(JAW_LIMIT_MIN_US, gJawUs));
	float lidT = gServoPhase * 1e6f / gRate, jawT = jawPhase * 1e6f / gRate;
	digitalWrite(context, d, LID_PIN, lidT < gLidPulse ? HIGH : LOW);
	digitalWrite(context, d, JAW_PIN, jawT < gJawPulse ? HIGH : LOW);
	if(++gServoPhase >= gServoPeriod) gServoPhase = 0;
}

// ------------------------------------------------------------------ main loop
void render(BelaContext* context, void*)
{
	jawControl(gState, context->audioFrames);
	for(unsigned n = 0; n < context->audioFrames; n++) {
		// both mics, DC offset (mic bias) removed, mixed for the recording
		float ear[2];
		for(unsigned m = 0; m < 2; m++) {
			float x = audioRead(context, n, MIC_CHANNELS[m]) * (m == 1 ? gRightGain : 1.f);
			ear[m] = x - gDcX[m] + 0.995f * gDcY[m]; gDcX[m] = x; gDcY[m] = ear[m];
		}
		float y = 0.5f * (ear[0] + ear[1]);

		unsigned d = n * context->digitalFrames / context->audioFrames;
		readToken(context, d);

		int state = gState;
		if(state == LISTENING && ++gAwakeFrames > AWAKE_SECONDS * gRate) {
			gTokens = 0; gState = state = DORMANT;
			rt_printf("Time is past. The Head sleeps (tokens lost).\n");
		}
		// order after a token: chew first, then lids and eyes, then the turn
		if(state == DORMANT) gAwakeReady = false;
		else if(gChewFrames == 0 && !gAwakeReady) { gAwakeReady = true; rt_printf("The eyes open.\n"); }
		if(gTurnPending && gAwakeReady && (state == WAITING || state == PLAYING)) { gTurnPending = false; turnTo(gPendingTurnDeg); }
		if(state == DORMANT) {   // back to centre once asleep and settled
			if(++gAsleepFrames > TURN_HOME_DELAY_SECONDS * gRate && !gHoming && !gStepCoils && gStepPos != 0 && gChewFrames == 0) {
				rt_printf("Back to centre.\n"); turnTo(0.f);
			}
		} else gAsleepFrames = 0;

		if(state == LISTENING || state == DORMANT) {
			gPreroll[gPreWrite] = y; gPreWrite = (gPreWrite + 1) % gPreroll.size();
			if(gSettle) gSettle--;
		} else if(state == RECORDING && gRecLen < gRec.size()) {
			gRec[gRecLen++] = y;
			gQSumEar[0] += ear[0] * ear[0]; gQSumEar[1] += ear[1] * ear[1];
		}
		if(state == LISTENING || state == RECORDING || state == DORMANT) {
			gWinSum += y * y;
			if(++gWinCount >= gWin) endWindow();
		}

		// the answer: waits while the head is still turning, then plays; afterwards sleep or keep listening
		float out = 0, voice = 0;
		if(state == PLAYING) {
			if(!gPlayReadySeen) { gPlayReadySeen = true; gPlayReadyClock = gClock; }
			if(gStepCoils) { /* still turning to face them */ }
			else if(gPlayPos < gPlayLen) {
				if(!gPlayStarted) {
					gPlayStarted = true;
					rt_printf("[t=%.2f] Voice starts (held %.2f s waiting for the turn)\n",
					          tSince(), (float)((double)(gClock - gPlayReadyClock) / gRate));
				}
				voice = gPlay[gPlayPos++]; out = voice * OUTPUT_GAIN;
			} else {
				rt_printf("[t=%.2f] Answer finished\n", tSince());
				gSettle = (unsigned)(0.5f * gRate);   // ignore our own tail
				gWinSum = 0; gWinCount = 0; gAwakeFrames = 0;
				if(gTokens == 0) { gState = DORMANT; rt_printf("Done. The Head sleeps until the next token.\n"); }
				else { gState = LISTENING; rt_printf("Done. Ask another question.\n"); }
			}
		}
		updateSwell(state == WAITING || gThrobGain > 1e-4f || gPulseDepth > 1e-3f);
		out += throb(state == WAITING);

		// lip-sync follows the voice only (not the throb)
		gVoiceMeanSq = gVoiceEnvCoef * gVoiceMeanSq + (1.f - gVoiceEnvCoef) * voice * voice;

		lidControl(state);
		servoPulses(context, d);
		if(gHoming) homingFrame(context, d); else stepperFrame(context, d);
		bool eyes = eyesOn(state);
		for(unsigned pin : LED_PINS) digitalWrite(context, d, pin, eyes ? HIGH : LOW);
		for(unsigned ch = 0; ch < context->audioOutChannels; ch++) audioWrite(context, n, ch, out);
		gClock++;
	}
}

void cleanup(BelaContext*, void*)
{
	gStop = true;
	if(gWorker.joinable()) gWorker.join();
}
