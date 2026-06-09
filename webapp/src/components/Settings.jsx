import { useEffect, useState } from "react";
import { DEVICE_HOST, OWM_API_KEY } from "../config.js";
import { searchLocations, reverseGeocode } from "../lib/weather.js";

export default function Settings({ config, onSave, deviceOnline }) {
  const [query, setQuery] = useState(config.place?.label ?? "");
  const [results, setResults] = useState([]);
  const [searching, setSearching] = useState(false);
  const [selected, setSelected] = useState(config.place ?? null);
  const [brightness, setBrightness] = useState(config.brightness);
  const [locating, setLocating] = useState(false);
  const [locError, setLocError] = useState("");

  // Debounced city/ZIP search as the user types.
  useEffect(() => {
    const q = query.trim();
    if (q.length < 2 || q === selected?.label) {
      setResults([]);
      return;
    }
    setSearching(true);
    const t = setTimeout(async () => {
      const r = await searchLocations({ apiKey: OWM_API_KEY, query: q });
      setResults(r);
      setSearching(false);
    }, 350);
    return () => clearTimeout(t);
  }, [query, selected]);

  function pick(place) {
    setSelected(place);
    setQuery(place.label);
    setResults([]);
    setLocError("");
  }

  function submit(e) {
    e.preventDefault();
    onSave({ place: selected ?? config.place, brightness: Number(brightness) });
  }

  function useCurrentLocation() {
    setLocError("");
    if (!navigator.geolocation) {
      setLocError("Geolocation not supported by this browser.");
      return;
    }
    setLocating(true);
    navigator.geolocation.getCurrentPosition(
      async (pos) => {
        try {
          const place = await reverseGeocode({
            apiKey: OWM_API_KEY,
            lat: pos.coords.latitude,
            lon: pos.coords.longitude,
          });
          setSelected(place);
          setQuery(place.label);
          setResults([]);
          onSave({ place, brightness: Number(brightness) });
        } catch (err) {
          setLocError(err.message);
        } finally {
          setLocating(false);
        }
      },
      () => {
        setLocError("Location permission denied or unavailable.");
        setLocating(false);
      },
      { timeout: 8000 }
    );
  }

  return (
    <form className="card settings" onSubmit={submit}>
      <h3>Settings</h3>

      <button type="button" className="locbtn" onClick={useCurrentLocation} disabled={locating}>
        📍 {locating ? "Locating…" : "Use current location"}
      </button>
      {locError && <p className="muted small loc-error">{locError}</p>}

      <label className="search-wrap">
        City or ZIP code
        <input
          type="text"
          value={query}
          autoComplete="off"
          placeholder="Type a city, e.g. Amsterdam"
          onChange={(e) => {
            setQuery(e.target.value);
            setSelected(null);
          }}
        />
        {(results.length > 0 || searching) && (
          <ul className="results">
            {searching && results.length === 0 && <li className="result-empty">Searching…</li>}
            {results.map((r, i) => (
              <li key={`${r.lat},${r.lon},${i}`}>
                <button type="button" onClick={() => pick(r)}>
                  {r.label}
                </button>
              </li>
            ))}
          </ul>
        )}
      </label>

      <label>
        LED brightness: {brightness}
        <input
          type="range"
          min="10"
          max="255"
          value={brightness}
          onChange={(e) => setBrightness(e.target.value)}
        />
      </label>

      <button type="submit" disabled={!selected && !config.place}>
        Save &amp; refresh
      </button>

      <p className="muted small device-line">
        Device <code>{DEVICE_HOST || "—"}</code>
        <span className={`dot ${deviceOnline ? "ok" : "off"}`} />
        {deviceOnline ? "online" : "offline"}
      </p>
    </form>
  );
}
