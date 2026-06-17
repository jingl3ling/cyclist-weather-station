// Translates weather + cycling verdict into the exact state pushed to the ESP32,
// and describes the LED zone layout so the web app can preview the panels.
//
// A single 8x8 matrix holds all four icons; each cell is tagged with a zone
// code (0=off, 1=sun, 2=cloud, 3=rain, 4=riding). Keep in sync with the
// ZONE_MAP in firmware/.../cyclist_weather_station.ino
export const Z = { OFF: 0, SUN: 1, CLOUD: 2, RAIN: 3, RIDE: 4 };

// Row 0 = top, column 0 = left.
export const ZONE_MAP = [
  [0, 0, 0, 0, 0, 0, 0, 0],
  [0, 1, 1, 1, 1, 0, 0, 0],
  [0, 1, 1, 1, 0, 0, 0, 0],
  [0, 0, 0, 0, 2, 2, 2, 0],
  [0, 0, 0, 0, 2, 2, 2, 0],
  [0, 4, 4, 0, 0, 0, 0, 0],
  [0, 4, 4, 0, 3, 0, 3, 0],
  [0, 0, 0, 0, 0, 0, 0, 0],
];

export const COLORS = {
  sun: "#ffaa00",
  cloud: "#aab9d2",
  rain: "#2878ff",
  rainDim: "#14469f",
  bikeGreen: "#00d200",
  bikeYellow: "#e6aa00",
  bikeRed: "#dc1414",
};

// Color a zone code should show given the current device state (null = off).
export function codeColor(code, state) {
  switch (code) {
    case Z.SUN:
      return state.sun ? COLORS.sun : null;
    case Z.CLOUD:
      return state.cloud ? COLORS.cloud : null;
    case Z.RAIN:
      return state.rain >= 2 ? COLORS.rain : state.rain === 1 ? COLORS.rainDim : null;
    case Z.RIDE:
      return state.bike === "red"
        ? COLORS.bikeRed
        : state.bike === "yellow"
        ? COLORS.bikeYellow
        : COLORS.bikeGreen;
    default:
      return null;
  }
}

// Map raw OpenWeatherMap "current" data -> { sun, cloud, rain } levels.
export function weatherToLeds(current) {
  const main = current?.weather?.[0]?.main ?? "Clear";
  const clouds = current?.clouds?.all ?? 0; // %
  const rain1h = current?.rain?.["1h"] ?? 0; // mm

  const sun = main === "Clear" || clouds < 35;
  const cloud = clouds >= 35 || ["Clouds", "Mist", "Fog", "Haze"].includes(main);

  let rain = 0;
  if (["Drizzle"].includes(main) || (rain1h > 0 && rain1h < 2.5)) rain = 1;
  if (["Rain", "Thunderstorm", "Snow"].includes(main) || rain1h >= 2.5) rain = 2;

  return { sun, cloud, rain };
}

// Full device command from weather + verdict.
export function buildDeviceState(current, verdict, brightness = 120) {
  const { sun, cloud, rain } = weatherToLeds(current);
  return { sun, cloud, rain, bike: verdict, brightness };
}
