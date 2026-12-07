window.SolarCharts = (() => {
  const MAX_SAMPLES = 7200; // ~1h at 2 Hz
  const history = []; // { t, v, i, p, e }
  let windowSec = 60;

  const charts = [
    { id: "chart-voltage", key: "v", color: "#22c55e", decimals: 2, unit: "V" },
    { id: "chart-current", key: "i", color: "#38bdf8", decimals: 3, unit: "A" },
    { id: "chart-power",   key: "p", color: "#eab308", decimals: 2, unit: "W" },
    { id: "chart-energy",  key: "e", color: "#a855f7", decimals: 2, unit: "Wh" }
  ];

  function addSample(data) {
    history.push({
      t: Date.now(),
      v: data.sensor_ok ? data.voltage : null,
      i: data.sensor_ok ? data.current : null,
      p: data.sensor_ok ? data.power : null,
      e: typeof data.energy === "number" ? data.energy : null
    });
    if (history.length > MAX_SAMPLES) {
      history.shift();
    }
    renderAll();
  }

  function setWindowSeconds(sec) {
    windowSec = sec;
    renderAll();
  }

  function getFiltered() {
    if (windowSec <= 0 || history.length === 0) return history;
    const cutoff = Date.now() - windowSec * 1000;
    return history.filter((pt) => pt.t >= cutoff);
  }

  function drawChart(cfg, pts) {
    const canvas = document.getElementById(cfg.id);
    if (!canvas) return;
    const ctx = canvas.getContext("2d");
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth || 300;
    const h = canvas.clientHeight || 150;

    if (canvas.width !== Math.floor(w * dpr) || canvas.height !== Math.floor(h * dpr)) {
      canvas.width = Math.floor(w * dpr);
      canvas.height = Math.floor(h * dpr);
    }

    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    const pad = { top: 10, right: 10, bottom: 20, left: 42 };
    const pw = w - pad.left - pad.right;
    const ph = h - pad.top - pad.bottom;

    const validVals = pts.map((p) => p[cfg.key]).filter((v) => v !== null && Number.isFinite(v));

    // Grid lines
    ctx.strokeStyle = "#252b32";
    ctx.lineWidth = 1;
    for (let g = 0; g <= 3; g++) {
      const y = pad.top + (ph * g) / 3;
      ctx.beginPath();
      ctx.moveTo(pad.left, y);
      ctx.lineTo(w - pad.right, y);
      ctx.stroke();
    }

    if (validVals.length === 0) {
      ctx.fillStyle = "#8b949e";
      ctx.font = "12px system-ui, sans-serif";
      ctx.fillText("No telemetry", pad.left + 8, pad.top + ph / 2);
      return;
    }

    let minV = Math.min(...validVals);
    let maxV = Math.max(...validVals);
    if (minV === maxV) {
      minV = Math.max(0, minV - 0.5);
      maxV = maxV + 0.5;
    } else {
      const margin = (maxV - minV) * 0.12;
      minV = Math.max(0, minV - margin);
      maxV = maxV + margin;
    }

    // Y labels
    ctx.fillStyle = "#8b949e";
    ctx.font = "11px monospace";
    ctx.fillText(maxV.toFixed(cfg.decimals), 4, pad.top + 8);
    ctx.fillText(minV.toFixed(cfg.decimals), 4, pad.top + ph);

    const tMin = pts[0].t;
    const tSpan = Math.max(1, pts[pts.length - 1].t - tMin);

    // Line series (breaks cleanly across null gaps)
    ctx.strokeStyle = cfg.color;
    ctx.lineWidth = 2;
    ctx.beginPath();
    let drawing = false;
    for (const pt of pts) {
      const val = pt[cfg.key];
      if (val === null || !Number.isFinite(val)) {
        drawing = false;
        continue;
      }
      const x = pad.left + ((pt.t - tMin) / tSpan) * pw;
      const y = pad.top + ph - ((val - minV) / (maxV - minV)) * ph;
      if (!drawing) {
        ctx.moveTo(x, y);
        drawing = true;
      } else {
        ctx.lineTo(x, y);
      }
    }
    ctx.stroke();

    // Time axis label
    ctx.fillStyle = "#8b949e";
    const spanSec = Math.round(tSpan / 1000);
    ctx.fillText(`${spanSec}s window`, w - pad.right - 68, h - 4);
  }

  function renderAll() {
    const pts = getFiltered();
    for (const cfg of charts) {
      drawChart(cfg, pts);
    }
  }

  window.addEventListener("resize", renderAll);

  return { addSample, setWindowSeconds, renderAll };
})();
