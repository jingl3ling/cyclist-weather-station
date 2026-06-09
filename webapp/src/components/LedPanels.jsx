import { ZONE_MAP, codeColor } from "../lib/ledModel.js";

export default function LedPanels({ deviceState }) {
  const cells = [];
  for (let y = 0; y < 8; y++) {
    for (let x = 0; x < 8; x++) cells.push(codeColor(ZONE_MAP[y][x], deviceState));
  }

  return (
    <div className="panels card">
      <h3>LED preview</h3>
      <div className="panels-row">
        <div className="panel">
          <div className="panel-grid">
            {cells.map((c, i) => (
              <div
                key={i}
                className="px"
                style={{ background: c ?? "#0a0c12", boxShadow: c ? `0 0 7px ${c}` : "none" }}
              />
            ))}
          </div>
          <span className="panel-title">8×8 matrix</span>
        </div>
      </div>
      <p className="muted small">
        Live mirror of the matrix · sun (top-left), cloud (middle), riding (bottom-left),
        rain (bottom-right).
      </p>
    </div>
  );
}
