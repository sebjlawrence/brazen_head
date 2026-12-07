/*
 * Brazen Head - eyes open test: the eyelids open slowly, then both eye LEDs turn on and stay on.
 * Eyelid servo on D12 (power from the 5 V junction), eye LEDs on D10 (right) and D11 (left).
 * Put this in its own Bela project as render.cpp. Stop the project to end it.
 */
#include <Bela.h>
#include <cmath>
#include <initializer_list>

static const unsigned LID_PIN     = 12;
static const unsigned LED_PINS[]  = {10, 11};   // right eye, left eye
static const float LID_CLOSED_US  = 900.f;
static const float LID_OPEN_US    = 1525.f;
static const float OPEN_SECONDS   = 1.0f;     // how long the lids take to open
static const float START_DELAY    = 1.0f;     // lids hold shut this long before opening

static float gRate = 44100, gLidUs = LID_CLOSED_US, gLidPulse = LID_CLOSED_US;
static unsigned gPeriod = 882, gPhase = 0, gFrames = 0;
static bool gLedsOn = false;

bool setup(BelaContext* context, void*)
{
	gRate = context->audioSampleRate;
	gPeriod = (unsigned)(gRate * 0.02f);   // one servo pulse every 20 ms
	rt_printf("Digital pins: %u channels, %u frames per block\n", context->digitalChannels, context->digitalFrames);
	if(context->digitalFrames == 0 || context->digitalChannels <= LID_PIN) {
		rt_printf("DIGITAL PINS ARE OFF in this project's settings: turn digital on (gear icon) and run again.\n");
		return false;
	}
	for(unsigned pin : {LID_PIN, LED_PINS[0], LED_PINS[1]}) pinMode(context, 0, pin, OUTPUT);
	rt_printf("Eyelids closed. Opening in %.0f s...\n", START_DELAY);
	return true;
}

void render(BelaContext* context, void*)
{
	for(unsigned n = 0; n < context->audioFrames; n++) {
		unsigned d = n * context->digitalFrames / context->audioFrames;
		gFrames++;

		// eyelids: hold shut, then open slowly and stay open
		if(gFrames > START_DELAY * gRate && gLidUs < LID_OPEN_US) {
			gLidUs = fminf(LID_OPEN_US, gLidUs + (LID_OPEN_US - LID_CLOSED_US) / (OPEN_SECONDS * gRate));
			if(gLidUs >= LID_OPEN_US) { gLedsOn = true; rt_printf("Eyelids open. Eyes on.\n"); }
		}

		// servo pulse every 20 ms (length latched at the start so a change never cuts one short)
		if(gPhase == 0) gLidPulse = gLidUs;
		digitalWrite(context, d, LID_PIN, gPhase * 1e6f / gRate < gLidPulse ? HIGH : LOW);
		if(++gPhase >= gPeriod) gPhase = 0;

		for(unsigned pin : LED_PINS) digitalWrite(context, d, pin, gLedsOn ? HIGH : LOW);
	}
}

void cleanup(BelaContext*, void*) {}
