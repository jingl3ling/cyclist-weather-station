// OpenWeatherMap client (free "Current Weather" + "5-day/3-hour Forecast" APIs).
const BASE = "https://api.openweathermap.org/data/2.5";

export async function fetchCurrent({ apiKey, lat, lon }) {
  const url = `${BASE}/weather?lat=${lat}&lon=${lon}&units=metric&appid=${apiKey}`;
  const res = await fetch(url);
  if (!res.ok) throw new Error(`Weather API ${res.status}: ${await res.text()}`);
  return res.json();
}

// Returns the next ~3h forecast block, used to anticipate incoming rain.
export async function fetchNextForecast({ apiKey, lat, lon }) {
  const url = `${BASE}/forecast?lat=${lat}&lon=${lon}&units=metric&cnt=1&appid=${apiKey}`;
  const res = await fetch(url);
  if (!res.ok) return null; // forecast is a bonus; don't fail the whole app
  const data = await res.json();
  return data?.list?.[0] ?? null;
}

// Geocode a free-text city name -> { lat, lon, name, country }.
export async function geocodeCity({ apiKey, query }) {
  const url = `https://api.openweathermap.org/geo/1.0/direct?q=${encodeURIComponent(
    query
  )}&limit=1&appid=${apiKey}`;
  const res = await fetch(url);
  if (!res.ok) throw new Error(`Geocode API ${res.status}`);
  const arr = await res.json();
  if (!arr.length) throw new Error(`No location found for "${query}"`);
  const { lat, lon, name, country } = arr[0];
  return { lat, lon, name, country };
}

// Geocode a ZIP/postal code -> { lat, lon, name, country }.
// Accepts "10001" (assumes US) or "SW1A,GB" style "zip,country".
export async function geocodeZip({ apiKey, query }) {
  const zip = query.includes(",") ? query : `${query},US`;
  const url = `https://api.openweathermap.org/geo/1.0/zip?zip=${encodeURIComponent(
    zip
  )}&appid=${apiKey}`;
  const res = await fetch(url);
  if (!res.ok) throw new Error(`No location found for ZIP "${query}"`);
  const { lat, lon, name, country } = await res.json();
  return { lat, lon, name, country };
}

// Attach a human-readable label to a geocoding result.
function withLabel(p) {
  const { lat, lon, name, country, state } = p;
  const label = [name, state, country].filter(Boolean).join(", ");
  return { lat, lon, name, country, state, label };
}

// Search for matching places (city name, or ZIP if the query starts with a
// digit). Returns up to 5 candidates for the user to pick from.
export async function searchLocations({ apiKey, query }) {
  const q = (query || "").trim();
  if (q.length < 2) return [];

  if (/^\d/.test(q)) {
    try {
      return [withLabel(await geocodeZip({ apiKey, query: q }))];
    } catch {
      return [];
    }
  }

  const url = `https://api.openweathermap.org/geo/1.0/direct?q=${encodeURIComponent(
    q
  )}&limit=5&appid=${apiKey}`;
  const res = await fetch(url);
  if (!res.ok) return [];
  const arr = await res.json();
  return arr.map(withLabel);
}

// Reverse-geocode GPS coordinates to a named place.
export async function reverseGeocode({ apiKey, lat, lon }) {
  const url = `https://api.openweathermap.org/geo/1.0/reverse?lat=${lat}&lon=${lon}&limit=1&appid=${apiKey}`;
  const res = await fetch(url);
  if (!res.ok) throw new Error("Could not look up your location");
  const arr = await res.json();
  if (!arr.length) throw new Error("No place found for your location");
  return withLabel(arr[0]);
}
