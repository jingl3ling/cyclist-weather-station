// Compute a 0..100 "is it a good day to cycle" score from weather data.
// Each rule subtracts points and records a human-readable reason.
//
// Verdict mapping:
//   >= 70  -> green  ("perfect")
//   40..69 -> yellow ("in between")
//   <  40  -> red    ("don't")

export function cyclingScore(current, forecast) {
  const reasons = [];
  let score = 100;

  const temp = current?.main?.temp ?? 15;
  const feels = current?.main?.feels_like ?? temp;
  const wind = current?.wind?.speed ?? 0; // m/s
  const gust = current?.wind?.gust ?? wind; // m/s
  const main = current?.weather?.[0]?.main ?? "Clear";
  const rain1h = current?.rain?.["1h"] ?? 0; // mm
  const snow1h = current?.snow?.["1h"] ?? 0; // mm
  const clouds = current?.clouds?.all ?? 0; // %
  const vis = current?.visibility ?? 10000; // m

  // --- Precipitation now ---
  if (["Thunderstorm"].includes(main)) {
    score -= 70;
    reasons.push("Thunderstorm — stay home");
  } else if (["Snow"].includes(main) || snow1h > 0) {
    score -= 55;
    reasons.push("Snow / icy roads");
  } else if (["Rain"].includes(main) || rain1h >= 2.5) {
    score -= 45;
    reasons.push(`Rain (${rain1h.toFixed(1)} mm/h)`);
  } else if (["Drizzle"].includes(main) || (rain1h > 0 && rain1h < 2.5)) {
    score -= 20;
    reasons.push("Light drizzle");
  }

  // --- Incoming rain in the next ~3h ---
  const fcRain = forecast?.rain?.["3h"] ?? 0;
  const fcMain = forecast?.weather?.[0]?.main;
  if (rain1h === 0 && (fcRain > 1 || ["Rain", "Thunderstorm", "Snow"].includes(fcMain))) {
    score -= 15;
    reasons.push("Rain expected within ~3h");
  }

  // --- Wind ---
  if (wind >= 12 || gust >= 16) {
    score -= 35;
    reasons.push(`Strong wind (${Math.round(wind)} m/s)`);
  } else if (wind >= 8) {
    score -= 18;
    reasons.push(`Windy (${Math.round(wind)} m/s)`);
  } else if (wind >= 5) {
    score -= 7;
    reasons.push("Breezy");
  }

  // --- Temperature (use feels-like; ideal band 12..24°C) ---
  if (feels <= 0) {
    score -= 35;
    reasons.push(`Freezing (feels ${Math.round(feels)}°C)`);
  } else if (feels < 5) {
    score -= 20;
    reasons.push(`Cold (feels ${Math.round(feels)}°C)`);
  } else if (feels < 12) {
    score -= 8;
    reasons.push(`Chilly (feels ${Math.round(feels)}°C)`);
  } else if (feels > 35) {
    score -= 30;
    reasons.push(`Very hot (feels ${Math.round(feels)}°C)`);
  } else if (feels > 30) {
    score -= 15;
    reasons.push(`Hot (feels ${Math.round(feels)}°C)`);
  }

  // --- Visibility / fog ---
  if (vis < 1000) {
    score -= 25;
    reasons.push("Poor visibility / fog");
  } else if (vis < 4000) {
    score -= 10;
    reasons.push("Reduced visibility");
  }

  score = Math.max(0, Math.min(100, Math.round(score)));

  let verdict, label;
  if (score >= 70) {
    verdict = "green";
    label = "Perfect for cycling";
  } else if (score >= 40) {
    verdict = "yellow";
    label = "Cycle with caution";
  } else {
    verdict = "red";
    label = "Not a good day to ride";
  }

  if (reasons.length === 0) reasons.push("Clear, calm and mild — enjoy the ride!");

  return { score, verdict, label, reasons };
}
