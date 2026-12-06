/*
 * Brazen Head - full ritual with eyelids and jaw (final, condensed from the 29 Nov 2026 version).
 *   token -> jaw chews, eyelids open, eyes light -> question recorded from both mics
 *   -> laptop (speech-to-text, LLM, voice) -> answer, with the jaw following the voice
 *   -> eyelids close, eyes fade, jaw eases back to its gape.
 *
 * The test and calibration version of this file is testing_render.cpp.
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
static const char*  SERVER          = "192.168.7.1"; // the laptop as seen from the Bela (ping it if this fails)
static const int    PORT            = 8000;
static const unsigned TOKEN_PIN     = 9;      // IR break-beam receiver
static const bool   TOKEN_ACTIVE_HIGH = false; // the beam reads LOW while a token blocks it
static const float  TOKEN_DEBOUNCE_SECONDS = 0.003f; // a falling token blocks the beam for only ~20-50 ms
static const float  AWAKE_SECONDS   = 20.0f;  // fed but nobody speaks: the head goes back to sleep (tokens lost)
static const unsigned MIC_CHANNELS[] = {0, 1}; // left ear (LINE IN L), right ear (LINE IN R), mixed together
static const float  MIC_GAIN_DB     = 36.0f;  // analogue preamp gain; aim for question peaks of 0.3-0.5
static const float  OUTPUT_GAIN     = 0.5f;   // level sent to the amp; set loudness with the amp's knob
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

// ------------------------------------------------------------------ state
enum State { LISTENING, RECORDING, WAITING, PLAYING, DORMANT };
static std::atomic<int> gState(DORMANT);
static std::atomic<int> gTokens(0);          // fed and not yet spent
static int gQuestionTokens = 0;              // tokens spent on the question being answered
static unsigned gAwakeFrames = 0;            // time awake without hearing a question
static bool gTokenHigh = false; static unsigned gTokenStable = 0;   // debounce
static std::atomic<bool> gStop(false);
static std::thread gWorker;

static float gRate = 44100;
static std::vector<float> gPreroll;   static unsigned gPreWrite = 0;
static std::vector<float> gRec;       static unsigned gRecLen = 0;
static std::vector<float> gPlay;      static std::atomic<unsigned> gPlayLen(0); static unsigned gPlayPos = 0;

// level detection (20 ms windows)
static unsigned gWin = 882, gWinCount = 0; static float gWinSum = 0;
static float gBackground = 0.002f; static unsigned gSettle = 0;   // frames to ignore before triggering
static unsigned gQuietFrames = 0;
static float gDcX[2] = {0, 0}, gDcY[2] = {0, 0};   // DC blockers, one per ear
static float gThrobP1 = 0, gThrobP2 = 0, gThrobLfo = 0, gThrobGain = 0, gSwell = 0;
static float gLedLevel = 0, gPulseDepth = 0;  // eye brightness and throb depth (0..1)
static unsigned gPwmCount = 0;                // software PWM for the LEDs (64 steps)
static float gLidUs = LID_CLOSED_US, gLidPulse = LID_CLOSED_US;
static float gJawUs = JAW_GAPE_US,   gJawPulse = JAW_GAPE_US;
static unsigned gServoPhase = 0, gServoPeriod = 882;
static unsigned gChewFrames = 0;              // >0 while chewing (counts down)
static float gVoiceMeanSq = 0, gVoiceOpen = 0; // lip-sync envelope
static float gVoiceEnvCoef = 0, gJawAttCoef = 0, gJawRelCoef = 0;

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
		printf("Asking the laptop (%d token%s)...\n", gQuestionTokens, gQuestionTokens == 1 ? "" : "s");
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
		if(frames) {
			printf("Heard:  \"%s\"\n", headerValue("/tmp/bh_headers.txt", "X-Heard").c_str());
			printf("Notes:  %s\n", headerValue("/tmp/bh_headers.txt", "X-Notes").c_str());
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
	gRate = context->audioSampleRate;
	gWin = (unsigned)(gRate * 0.02f);
	gPreroll.assign((size_t)(gRate * PREROLL_SECONDS), 0.f);
	gRec.assign((size_t)(gRate * (MAX_SECONDS + PREROLL_SECONDS)) + 1, 0.f);
	gPlay.assign((size_t)(gRate * MAX_ANSWER_SECONDS), 0.f);
	gSettle = (unsigned)gRate;   // learn the background level for 1 s before listening

	pinMode(context, 0, TOKEN_PIN, INPUT);
	for(unsigned pin : {LED_PINS[0], LED_PINS[1], LID_PIN, JAW_PIN}) pinMode(context, 0, pin, OUTPUT);
	for(unsigned ch : MIC_CHANNELS) Bela_setAudioInputGain(ch, MIC_GAIN_DB);

	gServoPeriod = (unsigned)(gRate * 0.02f);   // one servo pulse every 20 ms
	gVoiceEnvCoef = expf(-1.f / (JAW_ENV_SECONDS * gRate));
	float blockRate = gRate / context->audioFrames;
	gJawAttCoef = expf(-1.f / (JAW_ATTACK_SECONDS * blockRate));
	gJawRelCoef = expf(-1.f / (JAW_RELEASE_SECONDS * blockRate));

	gWorker = std::thread(worker);
	printf("The Head sleeps. Feed it a token, then ask.\n");
	return true;
}

static void startRecording()
{
	unsigned n = gPreroll.size();
	for(unsigned i = 0; i < n; i++) gRec[i] = gPreroll[(gPreWrite + i) % n];   // oldest first
	gRecLen = n;
	gQuietFrames = 0;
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
			if(speech < MIN_SECONDS) { gAwakeFrames = 0; gState = LISTENING; }   // a cough or knock
			else {
				gQuestionTokens = std::max(1, (int)gTokens.exchange(0));   // spend the tokens fed so far
				gState = WAITING;   // the worker thread takes it from here
			}
		}
	}
}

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

// Eyes: wake when a token is fed, throb while thinking, glow while answering, then fade out.
static bool eyesOn(int state)
{
	if(state != DORMANT) gLedLevel = fminf(1.f, gLedLevel + 1.f / (EYES_WAKE_SECONDS * gRate));
	else                 gLedLevel = fmaxf(0.f, gLedLevel - 1.f / (EYES_FADE_SECONDS * gRate));
	float pulseTarget = state == WAITING ? 1.f : 0.f;   // ease in and out of the throb (~0.3 s)
	gPulseDepth += (pulseTarget > gPulseDepth ? 1.f : -1.f) * fminf(fabsf(pulseTarget - gPulseDepth), 1.f / (0.3f * gRate));
	float b = gLedLevel * (1.f - gPulseDepth * 0.8f * (1.f - gSwell));
	gPwmCount = (gPwmCount + 1) & 63;
	return gPwmCount < (unsigned)(b * b * 64.f);       // squared: looks even to the eye
}

// Token sensor: each debounced block of the beam is one token. It makes the jaw chew and wakes the head.
static void readToken(BelaContext* context, unsigned d)
{
	bool blocked = (digitalRead(context, d, TOKEN_PIN) != 0) == TOKEN_ACTIVE_HIGH;
	if(blocked == gTokenHigh) { gTokenStable = 0; return; }
	if(++gTokenStable < (unsigned)(TOKEN_DEBOUNCE_SECONDS * gRate)) return;
	gTokenHigh = blocked; gTokenStable = 0;
	if(!blocked) return;
	gTokens++;
	gAwakeFrames = 0;
	gChewFrames = (unsigned)(CHEW_SECONDS * gRate);
	if(gState == DORMANT) {
		gSettle = (unsigned)(0.3f * gRate);   // don't mistake the token's clunk for speech
		gState = LISTENING;
		rt_printf("Token fed. The Head wakes.\n");
	}
}

static float slewTo(float x, float target, float step)
{
	return x < target ? fminf(target, x + step) : fmaxf(target, x - step);
}

// Eyelids: open while awake, closed while asleep.
static void lidControl(int state)
{
	bool open = state != DORMANT;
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

void render(BelaContext* context, void*)
{
	jawControl(gState, context->audioFrames);
	for(unsigned n = 0; n < context->audioFrames; n++) {
		// both ears, DC offset (mic bias) removed, mixed together
		float ear[2];
		for(unsigned m = 0; m < 2; m++) {
			float x = audioRead(context, n, MIC_CHANNELS[m]);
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
		if(state == LISTENING || state == DORMANT) {
			gPreroll[gPreWrite] = y; gPreWrite = (gPreWrite + 1) % gPreroll.size();
			if(gSettle) gSettle--;
		} else if(state == RECORDING && gRecLen < gRec.size()) {
			gRec[gRecLen++] = y;
		}
		if(state == LISTENING || state == RECORDING || state == DORMANT) {
			gWinSum += y * y;
			if(++gWinCount >= gWin) endWindow();
		}

		// output: the answer, then sleep (or listen again if tokens are left)
		float out = 0, voice = 0;
		if(state == PLAYING) {
			if(gPlayPos < gPlayLen) { voice = gPlay[gPlayPos++]; out = voice * OUTPUT_GAIN; }
			else {
				gSettle = (unsigned)(0.5f * gRate);   // ignore our own tail
				gWinSum = 0; gWinCount = 0; gAwakeFrames = 0;
				gState = gTokens == 0 ? DORMANT : LISTENING;
			}
		}
		updateSwell(state == WAITING || gThrobGain > 1e-4f || gPulseDepth > 1e-3f);
		out += throb(state == WAITING);

		// lip-sync follows the voice only (not the throb)
		gVoiceMeanSq = gVoiceEnvCoef * gVoiceMeanSq + (1.f - gVoiceEnvCoef) * voice * voice;

		lidControl(state);
		servoPulses(context, d);
		bool eyes = eyesOn(state);
		for(unsigned pin : LED_PINS) digitalWrite(context, d, pin, eyes ? HIGH : LOW);
		for(unsigned ch = 0; ch < context->audioOutChannels; ch++) audioWrite(context, n, ch, out);
	}
}

void cleanup(BelaContext*, void*)
{
	gStop = true;
	if(gWorker.joinable()) gWorker.join();
}
