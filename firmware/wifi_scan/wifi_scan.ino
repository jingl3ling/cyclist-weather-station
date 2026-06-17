/*
 * WiFi scanner — lists every network the ESP32 can see.
 * The ESP32 radio is 2.4 GHz ONLY, so this list = your 2.4 GHz networks.
 *
 * Upload, then open Serial Monitor @ 115200 and press EN.
 * If "MyOptimum 62d365" does NOT appear, that SSID is 5 GHz only — connect the
 * ESP32 to the 2.4 GHz network name instead (often a separate SSID, or enable
 * "split bands" in the router app).
 */
#include <WiFi.h>

void setup() {
  Serial.begin(115200);
  delay(500);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  Serial.println("\nScanning 2.4 GHz networks...");
  int n = WiFi.scanNetworks();
  if (n <= 0) {
    Serial.println("No networks found. (Move closer / check antenna.)");
  } else {
    Serial.printf("Found %d networks:\n", n);
    for (int i = 0; i < n; i++) {
      Serial.printf("%2d) RSSI %4d dBm  ch %2d  %s%s\n",
                    i + 1,
                    WiFi.RSSI(i),
                    WiFi.channel(i),
                    WiFi.SSID(i).c_str(),
                    WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "  [open]" : "");
    }
  }
  Serial.println("\n>> Is 'MyOptimum 62d365' in this list?");
  Serial.println("   YES -> it's a password/auth issue.");
  Serial.println("   NO  -> it's 5 GHz; use the 2.4 GHz SSID instead.");
}

void loop() {}
