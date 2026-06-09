// Talks to the ESP32 over the local network.
// NOTE: browsers block "mixed content", so an HTTPS page cannot call http://<esp32>.
// Run this web app over http (npm run dev on localhost) for it to reach the device.

export async function pushState(deviceIp, state) {
  const url = `http://${deviceIp}/state`;
  const res = await fetch(url, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(state),
  });
  if (!res.ok) throw new Error(`Device ${res.status}`);
  return res.json();
}

export async function getStatus(deviceIp) {
  const res = await fetch(`http://${deviceIp}/status`);
  if (!res.ok) throw new Error(`Device ${res.status}`);
  return res.json();
}
