const META = {
  green: { emoji: "🟢", ring: "#00c828" },
  yellow: { emoji: "🟡", ring: "#e6aa00" },
  red: { emoji: "🔴", ring: "#dc1414" },
};

export default function Verdict({ result }) {
  if (!result) return null;
  const m = META[result.verdict];
  return (
    <div className="card verdict" style={{ "--ring": m.ring, "--ring-pct": result.score }}>
      <div className="verdict-score">
        <div className="score-ring">
          <span className="score-num">{result.score}</span>
          <span className="score-of">/100</span>
        </div>
      </div>
      <div className="verdict-body">
        <h2>
          {m.emoji} {result.label}
        </h2>
        <ul className="reasons">
          {result.reasons.map((r, i) => (
            <li key={i}>{r}</li>
          ))}
        </ul>
      </div>
    </div>
  );
}
