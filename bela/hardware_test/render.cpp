/*
 * Brazen Head - hardware test: eye LEDs, eyelid servo, jaw servo and the break-beam token sensor.
 * No laptop, mics, speakers or stepper needed.
 *
 * It loops through these steps, printing each one as it starts:
 *   1 right eye on        2 left eye on         3 both eyes blinking
 *   4 eyelids open slowly 5 eyelids held open   6 eyelids close slowly
 *   7 jaw closed          8 jaw at its gape     9 jaw open wide   10 jaw chews   11 jaw back to its gape
 * All the time, it watches the break-beam (D9): it prints the reading once a second, and every token with how
 * long it blocked the beam. While the beam is blocked, both eyes light (except during steps 1-3, the eye tests).
 *
 * Pins and servo values are the same as bela/final. The stepper pins (D0-D3) are held off.
 * Put this in its own Bela project as render.cpp.
 */
#include <Bela.h>
#include <cmath>
#include <initializer_list>

// ------------------------------------------------------------------ settings (same as bela/final)
static const unsigned TOKEN_PIN     = 9;      // break-beam receiver: 1 = clear, 0 = blocked
static const bool   TOKEN_ACTIVE_HIGH = false;
static const unsigned LED_PINS[]    = {10, 11}; // right eye, left eye
static const unsigned LID_PIN       = 12;
static const float  LID_CLOSED_US   = 900.f;
static const float  LID_OPEN_US     = 1525.f;
static const unsigned JAW_PIN       = 14;
static const float  JAW_CLOSED_US   = 1700.f;
static const float  JAW_MOVE_MIN_US = 1800.f;
static const float  JAW_OPEN_US     = 2100.f;
static const float  JAW_GAPE_US     = 1900.f;
static const float  LID_LIMIT_MIN_US = 900.f, LID_LIMIT_MAX_US = 2100.f;
static const float  JAW_LIMIT_MIN_US = 1700.f, JAW_LIMIT_MAX_US = 2350.f;
static const unsigned STEP_PINS[4]  = {0, 1, 2, 3};
static const float  STEP_SECONDS    = 2.0f;   // how long each test step lasts

// ------------------------------------------------------------------ state
static float gRate = 44100;
static unsigned gFrame = 0, gStep = 0, gStepFrames = 0, gPeriod = 882, gServoPhase = 0;
static float gLidUs = LID_CLOSED_US, gJawUs = JAW_GAPE_US, gLidPulse = LID_CLOSED_US, gJawPulse = JAW_GAPE_US;
static bool gArmed = false, gBlocked = false;
static unsigned gClearFrames = 0, gBlockFrames = 0, gTokens = 0, gPrintFrames = 0;

static const char* STEP_NAMES[] = {
	"1  Eyes: RIGHT eye on (D10)", "2  Eyes: LEFT eye on (D11)", "3  Eyes: both blinking",
	"4  Eyelids: opening slowly (900 -> 1525 us)", "5  Eyelids: holding open", "6  Eyelids: closing slowly",
	"7  Jaw: closed (1700 us)", "8  Jaw: gape (1900 us)", "9  Jaw: open wide (2100 us)",
	"10 Jaw: chewing (4 chews)", "11 Jaw: back to gape" };
static const unsigned NUM_STEPS = sizeof(STEP_NAMES) / sizeof(STEP_NAMES[0]);

static float slewTo(float x, float target, float step)
{
	return x < target ? fminf(target, x + step) : fmaxf(target, x - step);
}

bool setup(BelaContext* context, void*)
{
	gRate = context->audioSampleRate;
	gPeriod = (unsigned)(gRate * 0.02f);   // one servo pulse every 20 ms
	rt_printf("Digital pins: %u channels, %u frames per block (audio %u)\n",
	          context->digitalChannels, context->digitalFrames, context->audioFrames);
	if(context->digitalFrames == 0 || context->digitalChannels <= JAW_PIN) {
		rt_printf("DIGITAL PINS ARE OFF in this project's settings: turn digital on (gear icon) and run again.\n");
		return false;
	}
	pinMode(context, 0, TOKEN_PIN, INPUT);
	for(unsigned pin : {LED_PINS[0], LED_PINS[1], LID_PIN, JAW_PIN}) pinMode(context, 0, pin, OUTPUT);
	for(unsigned pin : STEP_PINS) pinMode(context, 0, pin, OUTPUT);
	rt_printf("Hardware test: eyes, eyelids, jaw and break-beam. Steps of %.0f s, looping.\n", STEP_SECONDS);
	rt_printf("%s\n", STEP_NAMES[0]);
	return true;
}

// Break-beam: wait for a steady clear reading after Run (the pin reads 0 for ~1 s), then print every block.
static void beam(BelaContext* context, unsigned d)
{
	int raw = digitalRead(context, d, TOKEN_PIN);
	bool blocked = (raw != 0) == TOKEN_ACTIVE_HIGH;
	if(++gPrintFrames >= (unsigned)gRate) {
		gPrintFrames = 0;
		rt_printf("   beam: D9 = %d (%s)%s   tokens so far: %u\n", raw, blocked ? "BLOCKED" : "clear",
		          gArmed ? "" : "  [waiting for a steady clear reading]", gTokens);
	}
	if(!gArmed) {
		gClearFrames = blocked ? 0 : gClearFrames + 1;
		if(gClearFrames >= (unsigned)(0.5f * gRate)) { gArmed = true; rt_printf("   beam: ready\n"); }
		return;
	}
	if(blocked) { if(!gBlocked) { gBlocked = true; gBlockFrames = 0; } gBlockFrames++; }
	else if(gBlocked) {
		gBlocked = false;
		gTokens++;
		rt_printf("   TOKEN %u: beam blocked for %.1f ms\n", gTokens, gBlockFrames * 1000.f / gRate);
	}
}

void render(BelaContext* context, void*)
{
	for(unsigned n = 0; n < context->audioFrames; n++) {
		unsigned d = n * context->digitalFrames / context->audioFrames;
		beam(context, d);

		// which test step, and how far through it
		if(++gStepFrames >= (unsigned)(STEP_SECONDS * gRate)) {
			gStepFrames = 0;
			gStep = (gStep + 1) % NUM_STEPS;
			rt_printf("%s\n", STEP_NAMES[gStep]);
		}
		float t = gStepFrames / (STEP_SECONDS * gRate);   // 0..1 through the step

		// eyes
		bool right = false, left = false;
		if(gStep == 0) right = true;
		else if(gStep == 1) left = true;
		else if(gStep == 2) right = left = (gStepFrames / (unsigned)(0.25f * gRate)) % 2 == 0;
		else right = left = gBlocked;                     // later steps: eyes show the beam

		// eyelids: closed except steps 4-6
		float lidTarget = (gStep == 3 || gStep == 4) ? LID_OPEN_US : LID_CLOSED_US;
		gLidUs = slewTo(gLidUs, lidTarget, (LID_OPEN_US - LID_CLOSED_US) / (1.0f * gRate));   // 1 s each way

		// jaw: gape except steps 7-11
		if(gStep == 9) {                                   // 4 chews, like the ritual
			float phase = t * 4.f;
			gJawUs = JAW_MOVE_MIN_US + (JAW_OPEN_US - JAW_MOVE_MIN_US) * 0.5f * (1.f + cosf(2.f * (float)M_PI * phase));
		} else {
			float jawTarget = gStep == 6 ? JAW_CLOSED_US : gStep == 8 ? JAW_OPEN_US : JAW_GAPE_US;
			gJawUs = slewTo(gJawUs, jawTarget, 1500.f / gRate);
		}

		// servo pulses: one each every 20 ms, the jaw's 10 ms after the lids', latched so none is cut short
		unsigned jawPhase = (gServoPhase + gPeriod / 2) % gPeriod;
		if(gServoPhase == 0) gLidPulse = fminf(LID_LIMIT_MAX_US, fmaxf(LID_LIMIT_MIN_US, gLidUs));
		if(jawPhase == 0)    gJawPulse = fminf(JAW_LIMIT_MAX_US, fmaxf(JAW_LIMIT_MIN_US, gJawUs));
		digitalWrite(context, d, LID_PIN, gServoPhase * 1e6f / gRate < gLidPulse ? HIGH : LOW);
		digitalWrite(context, d, JAW_PIN, jawPhase * 1e6f / gRate < gJawPulse ? HIGH : LOW);
		if(++gServoPhase >= gPeriod) gServoPhase = 0;

		digitalWrite(context, d, LED_PINS[0], right ? HIGH : LOW);
		digitalWrite(context, d, LED_PINS[1], left ? HIGH : LOW);
		for(unsigned pin : STEP_PINS) digitalWrite(context, d, pin, LOW);   // stepper off
		for(unsigned ch = 0; ch < context->audioOutChannels; ch++) audioWrite(context, n, ch, 0.f);
		gFrame++;
	}
}

void cleanup(BelaContext*, void*) {}
