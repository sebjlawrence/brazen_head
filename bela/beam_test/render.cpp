// beam_test: prints what the IR break-beam on D9 is doing.
// Wiring: receiver signal -> D9, 10k pull-up D9 -> Bela 3.3V,
//         emitter and receiver red -> Bela 3.3V, black -> Bela GND.
// Right eye LED on D10 lights while the beam is broken (handy without a screen).

#include <Bela.h>

const int BEAM_PIN = 9;
const int LED_PIN = 10;          // set to -1 to turn the LED feedback off
const float DEBOUNCE_S = 0.005f; // ignore blips shorter than 5 ms
const float STATUS_EVERY_S = 1.0f;

int stableState = -1;   // last debounced reading
int lastRaw = -1;
unsigned int sameCount = 0;
unsigned int debounceFrames;
unsigned int statusFrames;
unsigned long long frameCounter = 0;
unsigned long long brokeAt = 0;
unsigned int tokens = 0;

bool setup(BelaContext *context, void *userData)
{
	pinMode(context, 0, BEAM_PIN, INPUT);
	if(LED_PIN >= 0)
		pinMode(context, 0, LED_PIN, OUTPUT);
	debounceFrames = (unsigned int)(DEBOUNCE_S * context->digitalSampleRate);
	statusFrames = (unsigned int)(STATUS_EVERY_S * context->digitalSampleRate);
	rt_printf("beam_test: reading D%d. Clear beam should read 0 (LOW), broken 1 (HIGH).\n", BEAM_PIN);
	return true;
}

void render(BelaContext *context, void *userData)
{
	for(unsigned int n = 0; n < context->digitalFrames; n++) {
		int raw = digitalRead(context, n, BEAM_PIN);

		// debounce: accept a new state only once it has been steady for DEBOUNCE_S
		if(raw == lastRaw) {
			if(sameCount < debounceFrames) sameCount++;
		} else {
			sameCount = 0;
			lastRaw = raw;
		}
		if(sameCount >= debounceFrames && raw != stableState) {
			float t = frameCounter / context->digitalSampleRate;
			if(stableState == -1) {
				rt_printf("[%7.2f s] start: %s (raw %d)\n", t, raw ? "BROKEN / HIGH" : "clear / LOW", raw);
			} else if(raw == 1) {
				brokeAt = frameCounter;
				rt_printf("[%7.2f s] beam BROKEN (D9 HIGH)\n", t);
			} else {
				float ms = 1000.0f * (frameCounter - brokeAt) / context->digitalSampleRate;
				tokens++;
				rt_printf("[%7.2f s] beam clear again after %.1f ms  -> token #%u\n", t, ms, tokens);
			}
			stableState = raw;
		}

		if(LED_PIN >= 0)
			digitalWrite(context, n, LED_PIN, stableState == 1 ? 1 : 0);

		if(frameCounter % statusFrames == 0)
			rt_printf("status: D9 = %d (%s), tokens so far %u\n", stableState,
				stableState == 1 ? "BROKEN" : "clear", tokens);

		frameCounter++;
	}
}

void cleanup(BelaContext *context, void *userData)
{
	rt_printf("beam_test: %u tokens counted\n", tokens);
}
