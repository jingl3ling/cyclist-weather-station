export default function WeatherCard({ current, place }) {
  if (!current) return null;
  const w = current.weather?.[0] ?? {};
  const icon = w.icon ? `https://openweathermap.org/img/wn/${w.icon}@2x.png` : null;

  const stats = [
    { label: "Feels like", value: `${Math.round(current.main?.feels_like)}°C` },
    { label: "Wind", value: `${Math.round(current.wind?.speed ?? 0)} m/s` },
    { label: "Humidity", value: `${current.main?.humidity ?? "–"}%` },
    { label: "Clouds", value: `${current.clouds?.all ?? 0}%` },
  ];

  return (
    <div className="card weather">
      <div className="weather-head">
        <div>
          <p className="muted small">{place || current.name}</p>
          <h1 className="temp">{Math.round(current.main?.temp)}°C</h1>
          <p className="cond">{w.description}</p>
        </div>
        {icon && <img className="wicon" src={icon} alt={w.description} />}
      </div>
      <div className="stats">
        {stats.map((s) => (
          <div key={s.label} className="stat">
            <span className="stat-val">{s.value}</span>
            <span className="stat-lbl">{s.label}</span>
          </div>
        ))}
      </div>
    </div>
  );
}
