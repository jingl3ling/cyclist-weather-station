import { useCallback, useEffect, useRef, useState } from "react";
import WeatherCard from "./components/WeatherCard.jsx";
import Verdict from "./components/Verdict.jsx";
import Settings from "./components/Settings.jsx";
import LedPanels from "./components/LedPanels.jsx";
import { fetchCurrent, fetchNextForecast } from "./lib/weather.js";
import { cyclingScore } from "./lib/cyclingScore.js";
import { buildDeviceState } from "./lib/ledModel.js";
import { pushState, getStatus } from "./lib/device.js";
import { OWM_API_KEY, DEVICE_HOST, DEFAULT_PLACE } from "./config.js";

const REFRESH_MS = 10 * 60 * 1000; // 10 minutes

const DEFAULT_CONFIG = {
  place: DEFAULT_PLACE,
  brightness: 120,
};

function loadConfig() {
  try {
    return { ...DEFAULT_CONFIG, ...JSON.parse(localStorage.getItem("cws-config") || "{}") };
  } catch {
    return DEFAULT_CONFIG;
  }
}

export default function App() {
  const [config, setConfig] = useState(loadConfig);
  const [current, setCurrent] = useState(null);
  const [place, setPlace] = useState("");
  const [result, setResult] = useState(null);
  const [deviceState, setDeviceState] = useState({ sun: false, cloud: false, rain: 0, bike: "yellow" });
  const [deviceOnline, setDeviceOnline] = useState(false);
  const [status, setStatus] = useState("");
  const [error, setError] = useState("");
  const timer = useRef(null);

  const refresh = useCallback(async () => {
    const loc = config.place;
    if (!loc) {
      setError("Pick a location in Settings.");
      return;
    }
    setError("");
    setStatus("Fetching weather…");
    try {
      const coords = { lat: loc.lat, lon: loc.lon };
      setPlace(loc.label);

      const [cur, fc] = await Promise.all([
        fetchCurrent({ apiKey: OWM_API_KEY, ...coords }),
        fetchNextForecast({ apiKey: OWM_API_KEY, ...coords }),
      ]);
      setCurrent(cur);

      const res = cyclingScore(cur, fc);
      setResult(res);

      const state = buildDeviceState(cur, res.verdict, config.brightness);
      setDeviceState(state);

      // Push to the device (host baked into config.js).
      if (DEVICE_HOST) {
        setStatus("Updating LED panels…");
        try {
          await pushState(DEVICE_HOST, state, loc);
          setDeviceOnline(true);
          setStatus(`Synced to device · ${new Date().toLocaleTimeString()}`);
        } catch {
          setDeviceOnline(false);
          setStatus("Weather updated · device unreachable");
        }
      } else {
        setStatus(`Updated · ${new Date().toLocaleTimeString()}`);
      }
    } catch (e) {
      setError(e.message || String(e));
      setStatus("");
    }
  }, [config]);

  // Refresh on mount + whenever config changes, and on an interval.
  useEffect(() => {
    refresh();
    timer.current && clearInterval(timer.current);
    timer.current = setInterval(refresh, REFRESH_MS);
    return () => clearInterval(timer.current);
  }, [refresh]);

  // Check device reachability on mount.
  useEffect(() => {
    if (!DEVICE_HOST) return;
    let alive = true;
    getStatus(DEVICE_HOST)
      .then(() => alive && setDeviceOnline(true))
      .catch(() => alive && setDeviceOnline(false));
    return () => {
      alive = false;
    };
  }, []);

  function saveConfig(next) {
    const merged = { ...config, ...next };
    localStorage.setItem("cws-config", JSON.stringify(merged));
    setConfig(merged);
  }

  return (
    <div className="app">
      <header className="app-head">
        <h1>🚲 Cyclist Weather Station</h1>
        <p className="muted">{status}</p>
      </header>

      {error && <div className="card error">⚠️ {error}</div>}

      <div className="grid">
        <div className="col-main">
          <WeatherCard current={current} place={place} />
          <Verdict result={result} />
        </div>
        <div className="col-side">
          <LedPanels deviceState={deviceState} />
          <Settings config={config} onSave={saveConfig} deviceOnline={deviceOnline} />
        </div>
      </div>

      <footer className="muted small">
        Auto-refreshes every 10 min · data from OpenWeatherMap
      </footer>
    </div>
  );
}
