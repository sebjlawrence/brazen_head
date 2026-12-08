/*
 * Brazen Head - stepper test: turns the head to +60 deg, then -60 deg, then back to 0, once.
 * + = the head's LEFT. Start with the head facing straight ahead (that position counts as 0).
 * Stepper: 28BYJ-48 + ULN2003, IN1-IN4 on D0-D3, powered from the 5 V junction. Same speeds as bela/final.
 * Coils switch off between moves and at the end. Put this in its own Bela project as render.cpp.
 */
#include <Bela.h>
#include <cmath>

static const unsigned STEP_PINS[4]  = {0, 1, 2, 3};   // D0-D3 -> IN1-IN4
static const int    STEP_DIRECTION  = -1;             // -1 on the real head (8 Dec); flip if +60 turns the head to its RIGHT
static const float  HALF_STEPS_PER_DEG = 4076.f * 4.5f / 360.f;
static const float  MAX_DEG_S = 12.f, MIN_DEG_S = 2.f, RAMP_DEG = 4.f;   // cruise, start/stop, ramp length
static const float  PAUSE_SECONDS = 1.0f;             // stop between moves
static const float  TARGETS[] = {60.f, -60.f, 0.f};

static const int SEQ[8][4] = { {1,0,0,0},{1,1,0,0},{0,1,0,0},{0,1,1,0},{0,0,1,0},{0,0,1,1},{0,0,0,1},{1,0,0,1} };
static float gRate = 44100, gAcc = 0;
static long gPos = 0, gStart = 0, gTarget = 0;
static unsigned gMove = 0, gPause = 0, gMoveFrames = 0;
static bool gMoving = false, gDone = false;

static float deg(long s) { return s / HALF_STEPS_PER_DEG; }

static void startMove()
{
	gStart = gPos; gTarget = lrintf(TARGETS[gMove] * HALF_STEPS_PER_DEG); gAcc = 0; gMoveFrames = 0;
	gMoving = true;
	rt_printf("Turning from %.0f to %.0f deg\n", deg(gPos), TARGETS[gMove]);
}

bool setup(BelaContext* context, void*)
{
	gRate = context->audioSampleRate;
	rt_printf("Digital pins: %u channels, %u frames per block\n", context->digitalChannels, context->digitalFrames);
	if(context->digitalFrames == 0 || context->digitalChannels < 4) {
		rt_printf("DIGITAL PINS ARE OFF in this project's settings: turn digital on (gear icon) and run again.\n");
		return false;
	}
	for(unsigned pin : STEP_PINS) pinMode(context, 0, pin, OUTPUT);
	gPause = (unsigned)(PAUSE_SECONDS * gRate);   // short wait before the first move
	rt_printf("Stepper test: 0 -> +60 -> -60 -> 0 deg (+ = the head's left)\n");
	return true;
}

void render(BelaContext* context, void*)
{
	for(unsigned n = 0; n < context->audioFrames; n++) {
		unsigned d = n * context->digitalFrames / context->audioFrames;
		if(!gDone) {
			if(gMoving) {
				// speed ramps up from the start and down towards the target
				float done = fabsf(deg(gPos - gStart)), toGo = fabsf(deg(gTarget - gPos));
				float v = fminf(MAX_DEG_S, fminf(MIN_DEG_S + (MAX_DEG_S - MIN_DEG_S) * done / RAMP_DEG,
				                                 MIN_DEG_S + (MAX_DEG_S - MIN_DEG_S) * toGo / RAMP_DEG));
				gAcc += v * HALF_STEPS_PER_DEG / gRate;
				while(gAcc >= 1.f && gPos != gTarget) { gPos += gTarget > gPos ? 1 : -1; gAcc -= 1.f; }
				gMoveFrames++;
				if(gPos == gTarget) {
					gMoving = false;
					rt_printf("At %.1f deg (took %.1f s)\n", deg(gPos), gMoveFrames / gRate);
					if(++gMove >= sizeof(TARGETS) / sizeof(TARGETS[0])) { gDone = true; rt_printf("Done. Coils off.\n"); }
					else gPause = (unsigned)(PAUSE_SECONDS * gRate);
				}
			} else if(gPause && --gPause == 0) startMove();
		}
		int ph = (int)(((gPos * STEP_DIRECTION) % 8 + 8) % 8);
		for(int i = 0; i < 4; i++) digitalWrite(context, d, STEP_PINS[i], (gMoving && SEQ[ph][i]) ? HIGH : LOW);
		for(unsigned ch = 0; ch < context->audioOutChannels; ch++) audioWrite(context, n, ch, 0.f);
	}
}

void cleanup(BelaContext*, void*) {}
