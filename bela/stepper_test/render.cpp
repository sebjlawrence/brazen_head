// stepper_test: head-turn test without the homing switch.
// Before starting: turn the head to straight ahead by hand (line up your tape marks).
// Wherever the head is at start-up counts as 0 degrees.
//
// Wiring: ULN2003 IN1-IN4 -> Bela D0-D3, ULN2003 + / - -> power board 5V / GND junctions,
//         motor plug into the ULN2003's white socket. No other ground wire to the Bela.
//
// Sequence (coils switched off between moves, so nothing heats up):
//   1. +5, back to 0        -> direction check (positive should turn the head to ITS LEFT)
//   2. +30, 0, -30, 0       -> small sweep
//   3. +90, 0, -90, 0       -> big sweep at the planned head speed
// After each return to 0, check the tape marks still line up. If they've drifted, the pinion slipped.

#include <Bela.h>
#include <cmath>

const int PINS[4] = {0, 1, 2, 3};                         // D0-D3 -> IN1-IN4
const float HALF_STEPS_PER_DEG = 4076.0f * 4.5f / 360.0f; // 28BYJ-48 half-steps x 72T/16T, about 50.95
const int DIRECTION = 1;          // set to -1 if test 1 turns the head to its RIGHT
const float MAX_DEG_S = 8.0f;     // cruise speed at the head (planned 6-10 deg/s)
const float MIN_DEG_S = 2.0f;     // start/stop speed
const float RAMP_DEG = 4.0f;      // accelerate/decelerate over this many degrees
const float LIMIT_DEG = 115.0f;   // software limit (hard stops at about +/-122)

struct Move { float target; float pauseAfter; const char *label; };
Move moves[] = {
	{  5.0f, 2.0f, "TEST 1: +5 deg (should turn the head to its LEFT)" },
	{  0.0f, 3.0f, "back to 0 - check the tape marks" },
	{ 30.0f, 1.5f, "TEST 2: +30 deg" },
	{  0.0f, 1.5f, "back to 0" },
	{-30.0f, 1.5f, "-30 deg" },
	{  0.0f, 3.0f, "back to 0 - check the tape marks" },
	{ 90.0f, 1.5f, "TEST 3: +90 deg" },
	{  0.0f, 1.5f, "back to 0" },
	{-90.0f, 1.5f, "-90 deg" },
	{  0.0f, 0.0f, "back to 0 - check the tape marks" },
};
const int NUM_MOVES = sizeof(moves) / sizeof(moves[0]);

const int SEQ[8][4] = { {1,0,0,0},{1,1,0,0},{0,1,0,0},{0,1,1,0},
                        {0,0,1,0},{0,0,1,1},{0,0,0,1},{1,0,0,1} };

long position = 0;          // half-steps from start
long startPos = 0, targetPos = 0;
float stepAcc = 0.0f;
int moveIndex = -1;
bool moving = false, coilsOn = false, finished = false;
float waitLeft = 3.0f;      // seconds before the first move
float sr = 44100.0f;

float stepsToDeg(long s) { return s / HALF_STEPS_PER_DEG; }

bool setup(BelaContext *context, void *userData)
{
	sr = context->digitalSampleRate;
	for(int i = 0; i < 4; i++)
		pinMode(context, 0, PINS[i], OUTPUT);
	rt_printf("stepper_test: head should be STRAIGHT AHEAD now. Starting in 3 s.\n");
	rt_printf("%.2f half-steps per head degree, cruise %.1f deg/s\n", HALF_STEPS_PER_DEG, MAX_DEG_S);
	return true;
}

void startNextMove()
{
	moveIndex++;
	if(moveIndex >= NUM_MOVES) {
		finished = true;
		rt_printf("DONE. Final position %.2f deg (should be 0). Coils off.\n", stepsToDeg(position));
		return;
	}
	float t = moves[moveIndex].target;
	if(t > LIMIT_DEG) t = LIMIT_DEG;
	if(t < -LIMIT_DEG) t = -LIMIT_DEG;
	startPos = position;
	targetPos = lroundf(t * HALF_STEPS_PER_DEG);
	stepAcc = 0.0f;
	moving = true;
	coilsOn = true;
	rt_printf("%s  (from %.1f to %.1f deg)\n", moves[moveIndex].label, stepsToDeg(position), t);
}

void render(BelaContext *context, void *userData)
{
	for(unsigned int n = 0; n < context->digitalFrames; n++) {
		if(!finished) {
			if(moving) {
				float done = fabsf(stepsToDeg(position - startPos));
				float toGo = fabsf(stepsToDeg(targetPos - position));
				float v = MAX_DEG_S;
				float up = MIN_DEG_S + (MAX_DEG_S - MIN_DEG_S) * done / RAMP_DEG;
				float down = MIN_DEG_S + (MAX_DEG_S - MIN_DEG_S) * toGo / RAMP_DEG;
				if(up < v) v = up;
				if(down < v) v = down;
				stepAcc += v * HALF_STEPS_PER_DEG / sr;
				while(stepAcc >= 1.0f && position != targetPos) {
					position += (targetPos > position) ? 1 : -1;
					stepAcc -= 1.0f;
				}
				if(position == targetPos) {
					moving = false;
					coilsOn = false;        // release so the motor stays cool
					waitLeft = moves[moveIndex].pauseAfter;
					rt_printf("   reached %.2f deg\n", stepsToDeg(position));
				}
			} else {
				waitLeft -= 1.0f / sr;
				if(waitLeft <= 0.0f)
					startNextMove();
			}
		}

		int phase = (int)(((position * DIRECTION) % 8 + 8) % 8);
		for(int i = 0; i < 4; i++)
			digitalWrite(context, n, PINS[i], coilsOn ? SEQ[phase][i] : 0);
	}
}

void cleanup(BelaContext *context, void *userData)
{
	rt_printf("stepper_test stopped at %.2f deg\n", stepsToDeg(position));
}
