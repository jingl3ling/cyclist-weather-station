// Talks to the ESP32 over the local network.
// NOTE: browsers block "mixed content", so an HTTPS page cannot call http://<esp32>.
// Run this web app over http (npm run dev on localhost) for it to reach the device.

export async function pushState(deviceIp, state, place) {
  const url = `http://${deviceIp}/state`;
  const body = { ...state };
  if (place?.lat != null && place?.lon != null) {
    body.lat = place.lat;
    body.lon = place.lon;
    if (place.label) body.place = place.label;
  }
  const res = await fetch(url, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(body),
  });
  if (!res.ok) throw new Error(`Device ${res.status}`);
  return res.json();
}

export async function getStatus(deviceIp) {
  const res = await fetch(`http://${deviceIp}/status`);
  if (!res.ok) throw new Error(`Device ${res.status}`);
  return res.json();
}
