/*
 * Minimal WS2812B test — no WiFi, no logic.
 * If this lights the panels, your wiring/power is good and the issue is
 * elsewhere. If it stays dark, the problem is data pin / power / ground.
 *
 * Try changing LED_PIN if nothing happens (some boards label pins differently).
 */
#include <FastLED.h>

#define LED_PIN   13    // <-- must match the data wire going to DIN
#define NUM_LEDS  64    // single 8x8 panel

CRGB leds[NUM_LEDS];

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("LED test starting...");
  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(60);  // keep low so USB power can cope during testing
}

void loop() {
  // Cycle all LEDs red, then green, then blue.
  CRGB colors[] = {CRGB::Red, CRGB::Green, CRGB::Blue};
  for (CRGB c : colors) {
    fill_solid(leds, NUM_LEDS, c);
    FastLED.show();
    Serial.println("show");
    delay(800);
  }
}
