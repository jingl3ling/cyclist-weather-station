/*
 * Cyclist Weather Station — ESP32 firmware
 * ------------------------------------------------------------
 * Drives two 8x8 WS2812B panels:
 *   Panel 0 (LEDs   0..63 ) = WEATHER scene  (sun / cloud / rain drops)
 *   Panel 1 (LEDs  64..127) = CYCLING status (bike icon, green/yellow/red)
 *
 * The web app does the weather fetching + scoring and pushes a compact
 * JSON command to this device:
 *
 *   POST /state
 *   { "sun": true, "cloud": true, "rain": 1,
 *     "bike": "green", "brightness": 120 }
 *
 *   rain : 0 = none, 1 = light (one drop), 2 = heavy (two drops)
 *   bike : "green" | "yellow" | "red"
 *
 *   GET /status   -> returns the last applied state (JSON)
 *   GET /          -> simple human-readable status page
 *
 * Wiring (single data chain):
 *   ESP32 GPIO5 ── DIN(Panel0)   DOUT(Panel0) ── DIN(Panel1)
 *   5V supply  ── 5V of both panels   (do NOT power 128 LEDs from USB)
 *   GND        ── GND of both panels AND ESP32 GND (common ground)
 *   Add a ~330Ω resistor on the data line and a 1000µF cap across 5V/GND.
 *
 * Libraries (install via Arduino Library Manager):
 *   - FastLED
 *   - ArduinoJson  (v6.x)
 * Board: "ESP32 Dev Module" (esp32 by Espressif)
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>
#include <FastLED.h>

// ----------------------- USER CONFIG -----------------------
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

#define LED_PIN        5      // data pin to Panel0 DIN
#define PANELS         2
#define PANEL_W        8
#define PANEL_H        8
#define LEDS_PER_PANEL (PANEL_W * PANEL_H)   // 64
#define NUM_LEDS       (PANELS * LEDS_PER_PANEL) // 128

// Most cheap 8x8 panels are wired in a serpentine (zig-zag) pattern.
// If your icons look mirrored on alternate rows, flip this to false.
#define SERPENTINE     true

#define DEFAULT_BRIGHTNESS 100  // 0..255
// -----------------------------------------------------------

CRGB leds[NUM_LEDS];
WebServer server(80);

// Last applied state (also reported by /status)
struct State {
  bool   sun        = false;
  bool   cloud      = false;
  uint8_t rain      = 0;      // 0,1,2
  String bike       = "green";
  uint8_t brightness = DEFAULT_BRIGHTNESS;
} state;

// ----------------------- ZONE MAP --------------------------
// A single 8x8 matrix holds all four icons. Each cell is tagged with a zone
// code; at render time the pixel lights the color for that zone when active.
// Edit the map to reshape icons. Keep in sync with webapp/src/lib/ledModel.js.
#define Z_OFF   0
#define Z_SUN   1   // yellow when sunny
#define Z_CLOUD 2   // white when cloudy
#define Z_RAIN  3   // blue when raining
#define Z_RIDE  4   // green / yellow / red verdict

// Row 0 = top, column 0 = left.
const uint8_t ZONE_MAP[PANEL_H][PANEL_W] = {
  {0, 1, 1, 1, 1, 0, 0, 0},
  {0, 1, 1, 1, 1, 0, 0, 0},
  {0, 1, 1, 1, 1, 0, 0, 0},
  {0, 0, 0, 2, 2, 2, 2, 0},
  {0, 0, 0, 2, 2, 2, 2, 0},
  {0, 0, 0, 2, 2, 2, 2, 0},
  {0, 4, 4, 0, 3, 3, 3, 0},
  {0, 4, 4, 0, 3, 3, 3, 0},
};

#define ICON_PANEL    0      // which panel the matrix maps onto
#define MIRROR_PANELS true   // also show the same icons on panel 1 (if present)

// ----------------------- LED HELPERS -----------------------
// Map (panel,x,y) -> linear LED index, accounting for serpentine wiring.
int xy(int panel, int x, int y) {
  if (x < 0 || x >= PANEL_W || y < 0 || y >= PANEL_H) return -1;
  int idx;
  if (SERPENTINE && (y & 1)) {
    idx = y * PANEL_W + (PANEL_W - 1 - x);
  } else {
    idx = y * PANEL_W + x;
  }
  return panel * LEDS_PER_PANEL + idx;
}

// Color a zone code should show given the current state (Black = off).
CRGB zoneColor(uint8_t code) {
  switch (code) {
    case Z_SUN:   return state.sun   ? CRGB(255, 170, 0)   : CRGB::Black;
    case Z_CLOUD: return state.cloud ? CRGB(180, 190, 210) : CRGB::Black;
    case Z_RAIN:  return state.rain >= 2 ? CRGB(40, 120, 255)
                       : state.rain == 1 ? CRGB(20, 70, 160) : CRGB::Black;
    case Z_RIDE:  return bikeColor(state.bike);
    default:      return CRGB::Black;
  }
}

void clearPanel(int panel) {
  for (int i = 0; i < LEDS_PER_PANEL; i++) leds[panel * LEDS_PER_PANEL + i] = CRGB::Black;
}

CRGB bikeColor(const String& s) {
  if (s == "red")    return CRGB(220, 20, 20);
  if (s == "yellow") return CRGB(230, 170, 0);
  return CRGB(0, 200, 40); // green / default
}

// Render the current state by coloring each pixel per the zone map.
void render() {
  FastLED.clear();

  for (int y = 0; y < PANEL_H; y++) {
    for (int x = 0; x < PANEL_W; x++) {
      CRGB c = zoneColor(ZONE_MAP[y][x]);
      int i = xy(ICON_PANEL, x, y);
      if (i >= 0) leds[i] = c;
      if (MIRROR_PANELS && PANELS > 1) {
        int j = xy(1, x, y);
        if (j >= 0) leds[j] = c;
      }
    }
  }

  FastLED.setBrightness(state.brightness);
  FastLED.show();
}

// A short startup animation so you know it's alive.
void bootAnimation() {
  for (int i = 0; i < NUM_LEDS; i++) {
    leds[i] = CHSV((i * 4) & 0xFF, 200, 120);
    FastLED.show();
    delay(4);
  }
  FastLED.clear();
  FastLED.show();
}

// ----------------------- HTTP HANDLERS ---------------------
void sendCors() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

String stateJson() {
  StaticJsonDocument<256> doc;
  doc["sun"]        = state.sun;
  doc["cloud"]      = state.cloud;
  doc["rain"]       = state.rain;
  doc["bike"]       = state.bike;
  doc["brightness"] = state.brightness;
  String out;
  serializeJson(doc, out);
  return out;
}

void handleOptions() {
  sendCors();
  server.send(204);
}

void handleStatus() {
  sendCors();
  server.send(200, "application/json", stateJson());
}

void handleState() {
  sendCors();
  if (server.method() == HTTP_OPTIONS) { server.send(204); return; }

  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"missing body\"}");
    return;
  }

  StaticJsonDocument<256> doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"error\":\"bad json\"}");
    return;
  }

  if (doc.containsKey("sun"))        state.sun        = doc["sun"].as<bool>();
  if (doc.containsKey("cloud"))      state.cloud      = doc["cloud"].as<bool>();
  if (doc.containsKey("rain"))       state.rain       = constrain((int)doc["rain"].as<int>(), 0, 2);
  if (doc.containsKey("bike"))       state.bike       = doc["bike"].as<String>();
  if (doc.containsKey("brightness")) state.brightness = constrain((int)doc["brightness"].as<int>(), 0, 255);

  render();
  server.send(200, "application/json", stateJson());
}

void handleRoot() {
  sendCors();
  String html = "<!doctype html><meta charset=utf-8><title>Cyclist Weather Station</title>";
  html += "<style>body{font-family:system-ui;background:#0f1116;color:#e8eaed;padding:2rem}"
          "code{background:#1c2030;padding:.2rem .4rem;border-radius:4px}</style>";
  html += "<h1>🚲 Cyclist Weather Station</h1>";
  html += "<p>Online. IP: <code>" + WiFi.localIP().toString() + "</code></p>";
  html += "<p>Current state: <code>" + stateJson() + "</code></p>";
  html += "<p>POST JSON to <code>/state</code>, read <code>/status</code>.</p>";
  server.send(200, "text/html", html);
}

// ----------------------- SETUP / LOOP ----------------------
void setup() {
  Serial.begin(115200);
  delay(200);

  FastLED.addLeds<WS2812B, LED_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(DEFAULT_BRIGHTNESS);
  FastLED.clear();
  FastLED.show();
  bootAnimation();

  Serial.printf("Connecting to %s", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }
  Serial.printf("\nConnected. IP: %s\n", WiFi.localIP().toString().c_str());

  // Advertise as cyclist.local so the web app can reach us without an IP.
  if (MDNS.begin("cyclist")) {
    MDNS.addService("http", "tcp", 80);
    Serial.println("mDNS: http://cyclist.local");
  }

  server.on("/",       HTTP_GET,  handleRoot);
  server.on("/status", HTTP_GET,  handleStatus);
  server.on("/state",  HTTP_POST, handleState);
  server.on("/state",  HTTP_OPTIONS, handleOptions);
  server.begin();
  Serial.println("HTTP server started.");

  // Show a default "unknown" state until the app pushes real data.
  state.bike = "yellow";
  render();
}

void loop() {
  server.handleClient();

  // Auto-reconnect WiFi if it drops.
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > 10000) {
    lastCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi lost, reconnecting...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }
  }
}
