// Baked-in configuration — no need to enter these in the web UI.

// OpenWeatherMap API key.
export const OWM_API_KEY = "854f677627921d7e69fa83671c0a285f";

// ESP32 address on your LAN. The firmware advertises itself over mDNS as
// "cyclist.local", so this works without knowing the IP. If your network
// doesn't resolve .local names, replace with the device's IP (e.g. "192.168.1.50").
// Leave "" to disable pushing to the device (preview-only).
export const DEVICE_HOST = "cyclist.local";

// Default location shown on first load (a resolved place with coordinates).
export const DEFAULT_PLACE = {
  lat: 52.374,
  lon: 4.8897,
  name: "Amsterdam",
  country: "NL",
  label: "Amsterdam, NL",
};
