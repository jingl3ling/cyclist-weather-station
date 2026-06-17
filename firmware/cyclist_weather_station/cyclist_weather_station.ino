/*
 * Cyclist Weather Station — ESP32 firmware
 * ------------------------------------------------------------
 * Drives one 8x8 WS2812B panel. A single zone map places all four icons on
 * the matrix: sun, cloud, rain, and the riding (green/yellow/red) indicator.
 *
 * The web app can also push state via POST /state (overrides until next boot).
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
 * Wiring:
 *   ESP32 GPIO13 ── DIN (panel)   (LED_PIN below)
 *   5V supply    ── 5V (panel)    (64 LEDs can exceed USB; use external 5V)
 *   GND          ── GND (panel) AND ESP32 GND  (common ground required!)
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
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <ArduinoJson.h>

// Disable interrupts during FastLED.show() so WiFi can't abort/retry the frame.
#define FASTLED_ALLOW_INTERRUPTS 0
#include <FastLED.h>

// ----------------------- USER CONFIG -----------------------
const char* WIFI_SSID     = "MyOptimum 62d365";
const char* WIFI_PASSWORD = "1771-blue-14";

// OpenWeatherMap — same key as webapp/src/config.js
const char* OWM_API_KEY   = "854f677627921d7e69fa83671c0a285f";
// Used only if IP geolocation fails and no location saved from the web app.
const float DEFAULT_LAT   = 52.374f;
const float DEFAULT_LON   = 4.8897f;

#define LED_PIN        13     // data pin to panel DIN
#define PANELS         1      // single 8x8 panel (all four icons share it)
#define PANEL_W        8
#define PANEL_H        8
#define LEDS_PER_PANEL (PANEL_W * PANEL_H)   // 64
#define NUM_LEDS       (PANELS * LEDS_PER_PANEL) // 64

// Most cheap 8x8 panels are wired in a serpentine (zig-zag) pattern.
// If your icons look mirrored on alternate rows, flip this to false.
#define SERPENTINE     true

// Orientation correction for how the panel is physically mounted/wired.
// Applied to logical (x,y) before indexing. Toggle these until icons line up:
//   TRANSPOSE swaps the diagonal, FLIP_X mirrors L<->R, FLIP_Y mirrors top<->bottom.
// Current values fix an anti-diagonal mirror (bottom-right showing as top-left).
#define TRANSPOSE      true
#define FLIP_X         true
#define FLIP_Y         true

#define DEFAULT_BRIGHTNESS 100  // 0..255
// -----------------------------------------------------------

CRGB leds[NUM_LEDS];
WebServer server(80);
Preferences prefs;

float locLat = DEFAULT_LAT;
float locLon = DEFAULT_LON;
char  locLabel[40] = "";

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
  {0, 0, 0, 0, 0, 0, 0, 0},
  {0, 1, 1, 1, 1, 0, 0, 0},
  {0, 1, 1, 1, 0, 0, 0, 0},
  {0, 0, 0, 0, 2, 2, 2, 0},
  {0, 0, 0, 0, 2, 2, 2, 0},
  {0, 4, 0, 0, 0, 0, 0, 0},
  {0, 4, 0, 0, 3, 0, 3, 0},
  {0, 0, 0, 0, 0, 0, 0, 0},
};

#define ICON_PANEL    0      // which panel the matrix maps onto
#define MIRROR_PANELS false  // duplicate onto a 2nd panel (only with PANELS > 1)

// ----------------------- LED HELPERS -----------------------
// Map (panel,x,y) -> linear LED index, accounting for serpentine wiring.
int xy(int panel, int x, int y) {
  if (x < 0 || x >= PANEL_W || y < 0 || y >= PANEL_H) return -1;

  // Orientation correction: transform logical (x,y) to physical grid coords.
  if (TRANSPOSE) { int t = x; x = y; y = t; }
  if (FLIP_X) x = PANEL_W - 1 - x;
  if (FLIP_Y) y = PANEL_H - 1 - y;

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
  return CRGB(0, 210, 0); // green / default (pure green, no blue tint)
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

// ----------------------- WEATHER / LOCATION ------------------
static bool weatherMainIs(const char* main, const char* type) {
  return main && type && strcmp(main, type) == 0;
}

void saveLocation(float lat, float lon, const char* label) {
  prefs.begin("cws", false);
  prefs.putFloat("lat", lat);
  prefs.putFloat("lon", lon);
  if (label && label[0]) prefs.putString("label", label);
  prefs.end();
  locLat = lat;
  locLon = lon;
  if (label && label[0]) {
    strncpy(locLabel, label, sizeof(locLabel) - 1);
    locLabel[sizeof(locLabel) - 1] = '\0';
  }
  Serial.printf("Location saved: %s (%.4f, %.4f)\n", locLabel, locLat, locLon);
}

// Approximate location from the network's public IP (no GPS needed).
bool resolveLocationFromIP() {
  HTTPClient http;
  http.setTimeout(10000);
  http.begin("http://ip-api.com/json/?fields=status,lat,lon,city,regionName,countryCode");
  int code = http.GET();
  if (code != 200) {
    Serial.printf("IP geolocation HTTP %d\n", code);
    http.end();
    return false;
  }

  StaticJsonDocument<384> doc;
  DeserializationError err = deserializeJson(doc, http.getString());
  http.end();
  if (err || !doc["status"].is<const char*>()) return false;
  if (strcmp(doc["status"], "success") != 0) return false;

  locLat = doc["lat"] | DEFAULT_LAT;
  locLon = doc["lon"] | DEFAULT_LON;

  const char* city    = doc["city"]         | "";
  const char* region  = doc["regionName"]   | "";
  const char* country = doc["countryCode"]  | "";
  snprintf(locLabel, sizeof(locLabel), "%s, %s", city, country);
  if (region[0]) {
    snprintf(locLabel, sizeof(locLabel), "%s, %s, %s", city, region, country);
  }

  Serial.printf("IP location: %s (%.4f, %.4f)\n", locLabel, locLat, locLon);
  return true;
}

void weatherToLeds(JsonObject cur, bool& sun, bool& cloud, uint8_t& rain) {
  const char* main = cur["weather"][0]["main"] | "Clear";
  int clouds = cur["clouds"]["all"] | 0;
  float rain1h = cur["rain"]["1h"] | 0.0f;

  sun = weatherMainIs(main, "Clear") || clouds < 35;
  cloud = clouds >= 35
       || weatherMainIs(main, "Clouds")
       || weatherMainIs(main, "Mist")
       || weatherMainIs(main, "Fog")
       || weatherMainIs(main, "Haze");

  rain = 0;
  if (weatherMainIs(main, "Drizzle") || (rain1h > 0 && rain1h < 2.5f)) rain = 1;
  if (weatherMainIs(main, "Rain") || weatherMainIs(main, "Thunderstorm")
      || weatherMainIs(main, "Snow") || rain1h >= 2.5f) rain = 2;
}

const char* cyclingVerdict(JsonObject cur, JsonObject fc) {
  int score = 100;
  const char* main = cur["weather"][0]["main"] | "Clear";

  float temp   = cur["main"]["temp"]       | 15.0f;
  float feels  = cur["main"]["feels_like"] | temp;
  float wind   = cur["wind"]["speed"]      | 0.0f;
  float gust   = cur["wind"]["gust"]       | wind;
  float rain1h = cur["rain"]["1h"]         | 0.0f;
  float snow1h = cur["snow"]["1h"]         | 0.0f;
  int   clouds = cur["clouds"]["all"]        | 0;
  int   vis    = cur["visibility"]         | 10000;

  if (weatherMainIs(main, "Thunderstorm")) score -= 70;
  else if (weatherMainIs(main, "Snow") || snow1h > 0) score -= 55;
  else if (weatherMainIs(main, "Rain") || rain1h >= 2.5f) score -= 45;
  else if (weatherMainIs(main, "Drizzle") || (rain1h > 0 && rain1h < 2.5f)) score -= 20;

  if (!fc.isNull()) {
    const char* fcMain = fc["weather"][0]["main"] | "Clear";
    float fcRain = fc["rain"]["3h"] | 0.0f;
    if (rain1h == 0 && (fcRain > 1.0f
        || weatherMainIs(fcMain, "Rain")
        || weatherMainIs(fcMain, "Thunderstorm")
        || weatherMainIs(fcMain, "Snow"))) score -= 15;
  }

  if (wind >= 12 || gust >= 16) score -= 35;
  else if (wind >= 8) score -= 18;
  else if (wind >= 5) score -= 7;

  if (feels <= 0) score -= 35;
  else if (feels < 5) score -= 20;
  else if (feels < 12) score -= 8;
  else if (feels > 35) score -= 30;
  else if (feels > 30) score -= 15;

  if (vis < 1000) score -= 25;
  else if (vis < 4000) score -= 10;

  (void)clouds;
  score = constrain(score, 0, 100);

  if (score >= 70) return "green";
  if (score >= 40) return "yellow";
  return "red";
}

bool httpsGetJson(const char* url, DynamicJsonDocument& doc) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(15000);
  if (!http.begin(client, url)) {
    Serial.println("https begin failed");
    return false;
  }
  int code = http.GET();
  if (code != 200) {
    Serial.printf("HTTPS GET %d\n", code);
    http.end();
    return false;
  }
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    Serial.printf("JSON parse error: %s\n", err.c_str());
    return false;
  }
  return true;
}

bool fetchWeatherAndApply() {
  char url[256];

  snprintf(url, sizeof(url),
    "https://api.openweathermap.org/data/2.5/weather?lat=%.4f&lon=%.4f&units=metric&appid=%s",
    locLat, locLon, OWM_API_KEY);

  DynamicJsonDocument curDoc(4096);
  Serial.println("Fetching current weather…");
  if (!httpsGetJson(url, curDoc)) return false;

  snprintf(url, sizeof(url),
    "https://api.openweathermap.org/data/2.5/forecast?lat=%.4f&lon=%.4f&units=metric&cnt=1&appid=%s",
    locLat, locLon, OWM_API_KEY);

  DynamicJsonDocument fcDoc(4096);
  JsonObject fcObj;
  Serial.println("Fetching forecast…");
  if (httpsGetJson(url, fcDoc) && fcDoc["list"].is<JsonArray>() && fcDoc["list"].size() > 0) {
    fcObj = fcDoc["list"][0].as<JsonObject>();
  }

  JsonObject curObj = curDoc.as<JsonObject>();
  weatherToLeds(curObj, state.sun, state.cloud, state.rain);
  state.bike = cyclingVerdict(curObj, fcObj);

  render();
  Serial.printf("Weather applied: %s\n", stateJson().c_str());
  return true;
}

bool resolveLocation() {
  // Prefer IP lookup each boot ("current location"); fall back to saved coords.
  if (resolveLocationFromIP()) return true;

  prefs.begin("cws", true);
  bool hasSaved = prefs.isKey("lat");
  if (hasSaved) {
    locLat = prefs.getFloat("lat", DEFAULT_LAT);
    locLon = prefs.getFloat("lon", DEFAULT_LON);
    prefs.getString("label", locLabel, sizeof(locLabel));
    Serial.printf("Saved location (IP geo failed): %s (%.4f, %.4f)\n", locLabel, locLat, locLon);
  }
  prefs.end();
  if (hasSaved) return true;

  locLat = DEFAULT_LAT;
  locLon = DEFAULT_LON;
  strncpy(locLabel, "default", sizeof(locLabel) - 1);
  Serial.printf("Using default location (%.4f, %.4f)\n", locLat, locLon);
  return true;
}

// ----------------------- HTTP HANDLERS ---------------------
void sendCors() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

String stateJson() {
  StaticJsonDocument<384> doc;
  doc["sun"]        = state.sun;
  doc["cloud"]      = state.cloud;
  doc["rain"]       = state.rain;
  doc["bike"]       = state.bike;
  doc["brightness"] = state.brightness;
  doc["lat"]        = locLat;
  doc["lon"]        = locLon;
  if (locLabel[0]) doc["place"] = locLabel;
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
  if (doc.containsKey("lat") && doc.containsKey("lon")) {
    const char* label = doc["place"] | locLabel;
    saveLocation(doc["lat"].as<float>(), doc["lon"].as<float>(), label);
  }

  render();
  server.send(200, "application/json", stateJson());
}

void handleRefresh() {
  sendCors();
  showStatus(CRGB(0, 40, 40)); // dim cyan = fetching
  bool ok = fetchWeatherAndApply();
  if (!ok) {
    server.send(502, "application/json", "{\"error\":\"weather fetch failed\"}");
    return;
  }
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
  html += "<p>POST JSON to <code>/state</code>, read <code>/status</code>, "
          "<code>GET /refresh</code> to re-fetch weather.</p>";
  server.send(200, "text/html", html);
}

// ----------------------- WIFI / SERVICES -------------------
bool online = false;

// Flood the whole panel one color as a status indicator (dim).
void showStatus(CRGB c) {
  fill_solid(leds, NUM_LEDS, c);
  FastLED.setBrightness(40);
  FastLED.show();
}

// Try to connect within timeoutMs. Non-blocking beyond the timeout.
bool connectWiFi(uint32_t timeoutMs) {
  // Mirrors the known-good cardiac sketch: clear stale config before begin.
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);  // erase stored config + radio off (fixes status=6 loops)
  delay(100);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("Connecting to '%s'", WIFI_SSID);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    WiFi.setSleep(WIFI_PS_NONE);
    Serial.printf("Connected. IP: %s\n", WiFi.localIP().toString().c_str());
    return true;
  }
  // status: 1=NO_SSID, 4=CONNECT_FAILED(bad password), 6=DISCONNECTED(auth/security)
  Serial.printf("WiFi FAILED (status=%d). Check password / router security (WPA2 vs WPA3).\n",
                WiFi.status());
  return false;
}

// Register HTTP routes once; (re)advertise mDNS each time we come online.
void startServices() {
  static bool routesRegistered = false;
  if (!routesRegistered) {
    server.on("/",       HTTP_GET,     handleRoot);
    server.on("/status",  HTTP_GET,     handleStatus);
    server.on("/state",   HTTP_POST,    handleState);
    server.on("/state",   HTTP_OPTIONS, handleOptions);
    server.on("/refresh", HTTP_GET,     handleRefresh);
    server.begin();
    routesRegistered = true;
    Serial.println("HTTP server started.");
  }
  MDNS.end();
  if (MDNS.begin("cyclist")) {
    MDNS.addService("http", "tcp", 80);
    Serial.println("mDNS: http://cyclist.local");
  }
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

  showStatus(CRGB(0, 0, 40)); // dim blue = connecting
  state.bike = "yellow";

  if (connectWiFi(30000)) {
    WiFi.setSleep(WIFI_PS_NONE);
    resolveLocation();
    showStatus(CRGB(0, 40, 40)); // dim cyan = fetching weather
    if (!fetchWeatherAndApply()) {
      Serial.println("Boot weather fetch failed — showing yellow until web app pushes.");
      state.bike = "yellow";
      render();
    }
    startServices();
    online = true;
  } else {
    showStatus(CRGB(40, 0, 0)); // red = no WiFi (keeps retrying in loop)
  }
}

void loop() {
  if (online) server.handleClient();

  // If WiFi drops, retry every 10s using the full connect sequence.
  static unsigned long lastRetry = 0;
  if (WiFi.status() != WL_CONNECTED) {
    if (online) {
      Serial.println("WiFi lost.");
      online = false;
    }
    showStatus(CRGB(40, 0, 0)); // red while offline
    if (millis() - lastRetry > 10000) {
      lastRetry = millis();
      if (connectWiFi(15000)) {
        online = true;
        startServices();
        resolveLocation();
        fetchWeatherAndApply();
      }
    }
  }
}
