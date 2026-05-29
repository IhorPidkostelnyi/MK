function setStatus(id, text, type) {
  const el = document.getElementById(id);
  el.innerText = text;
  el.className = "badge " + type;
}

function humidityStatus(value) {
  if (value >= 40 && value <= 60) return ["Normal", "normal"];
  if (value >= 30 && value <= 70) return ["Acceptable", "warning"];
  return ["Bad", "danger"];
}

function pressureStatus(value) {
  if (value >= 1000 && value <= 1025) return ["Normal", "normal"];
  return ["Unstable", "warning"];
}

function aqiStatus(value) {
  if (value <= 1) return ["Excellent", "normal"];
  if (value <= 2) return ["Good", "normal"];
  if (value <= 3) return ["Moderate", "warning"];
  return ["Bad", "danger"];
}

function tvocStatus(value) {
  if (value <= 250) return ["Normal", "normal"];
  if (value <= 500) return ["Acceptable", "warning"];
  return ["Bad", "danger"];
}

function eco2Status(value) {
  if (value <= 800) return ["Normal", "normal"];
  if (value <= 1200) return ["Ventilate", "warning"];
  return ["Bad", "danger"];
}

async function loadLatest() {
  try {
    const response = await fetch("/api/latest");
    const item = await response.json();

    document.getElementById("temperature").innerText = item.temperature + " °C";
    document.getElementById("humidity").innerText = item.humidity + " %";
    document.getElementById("pressure").innerText = item.pressure + " hPa";
    document.getElementById("aqi").innerText = item.aqi;
    document.getElementById("tvoc").innerText = item.tvoc + " ppb";
    document.getElementById("eco2").innerText = item.eco2 + " ppm";
    document.getElementById("forecast").innerText = item.forecast;

    let hs = humidityStatus(item.humidity);
    let ps = pressureStatus(item.pressure);
    let as = aqiStatus(item.aqi);
    let ts = tvocStatus(item.tvoc);
    let es = eco2Status(item.eco2);

    setStatus("humidityStatus", hs[0], hs[1]);
    setStatus("pressureStatus", ps[0], ps[1]);
    setStatus("aqiStatus", as[0], as[1]);
    setStatus("tvocStatus", ts[0], ts[1]);
    setStatus("eco2Status", es[0], es[1]);

    document.getElementById("statusText").innerText = "Data received";
    document.getElementById("statusDot").classList.add("online");

  } catch (error) {
    document.getElementById("statusText").innerText = "Connection error";
    document.getElementById("statusDot").classList.remove("online");
  }
}

async function loadCsvTable() {
  const response = await fetch("/api/logs");
  const text = await response.text();

  const lines = text.trim().split("\n").slice(1).reverse().slice(0, 20);
  const body = document.getElementById("tableBody");

  body.innerHTML = "";

  lines.forEach(line => {
    const parts = line.split(",");

    if (parts.length >= 8) {
      body.innerHTML += `
        <tr>
          <td>${parts[0]}</td>
          <td>${parts[1]}</td>
          <td>${parts[2]}</td>
          <td>${parts[3]}</td>
          <td>${parts[4]}</td>
          <td>${parts[5]}</td>
          <td>${parts[6]}</td>
          <td>${parts[7]}</td>
        </tr>
      `;
    }
  });
}

async function updateAll() {
  await loadLatest();
  await loadCsvTable();
}

setInterval(updateAll, 3000);
updateAll();