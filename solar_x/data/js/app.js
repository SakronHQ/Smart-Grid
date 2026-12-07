(() => {
  const el = (id) => document.getElementById(id);
  let toastTimer = null;

  function showToast(ok, message) {
    const t = el("toast");
    t.textContent = message;
    t.className = `toast show ${ok ? "ok" : "err"}`;
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => { t.classList.remove("show"); }, 3000);
  }

  function setMetric(id, chartId, value, decimals, unit) {
    const node = el(id);
    const chNode = el(chartId);
    if (value === null || value === undefined || !Number.isFinite(value)) {
      node.textContent = "Unavailable";
      node.classList.add("unavailable");
      chNode.textContent = "Unavailable";
    } else {
      const formatted = `${value.toFixed(decimals)} ${unit}`;
      node.textContent = formatted;
      node.classList.remove("unavailable");
      chNode.textContent = formatted;
    }
  }

  function setUnavailableState() {
    ["val-voltage", "val-current", "val-power", "val-energy"].forEach((id) => {
      el(id).textContent = "Unavailable";
      el(id).classList.add("unavailable");
    });
    ["ch-val-v", "ch-val-i", "ch-val-p", "ch-val-e"].forEach((id) => {
      el(id).textContent = "--";
    });
    el("sensor-health").textContent = "ESP32 disconnected";
  }

  function setIfUnfocused(inputId, val) {
    const input = el(inputId);
    if (document.activeElement !== input && val !== undefined) {
      if (input.type === "checkbox") {
        input.checked = Boolean(val);
      } else {
        input.value = val;
      }
    }
  }

  function updateLdrBar(barId, textId, raw) {
    const pct = Math.max(0, Math.min(100, (raw / 4095) * 100));
    el(barId).style.width = `${pct.toFixed(1)}%`;
    el(textId).textContent = raw;
  }

  function renderTelemetry(d) {
    // Status pills
    el("pill-mode").textContent = `MODE: ${d.mode}`;
    el("pill-track").textContent = `TRACK: ${d.tracking ? "ACTIVE" : d.direction}`;
    el("pill-track").className = `pill ${d.tracking ? "pill-on" : ""}`;
    el("pill-motor").textContent = `MOTOR: ${d.motor_state}`;
    el("pill-motor").className = `pill ${d.e_stop ? "pill-off" : ""}`;

    const wifi = d.wifi || {};
    el("pill-wifi").textContent = `WIFI: ${wifi.mode || "--"} (${wifi.ip || "--"})`;
    el("wifi-info").textContent = `Mode: ${wifi.mode || "--"} | SSID: ${wifi.ssid || "--"} | IP: ${wifi.ip || "--"}${wifi.sta_connected ? ` | RSSI: ${wifi.rssi} dBm` : ""}`;

    // E-Stop button toggle
    const estopBtn = el("btn-estop");
    estopBtn.dataset.estop = d.e_stop ? "1" : "0";
    estopBtn.textContent = d.e_stop ? "CLEAR E-STOP" : "E-STOP";

    // Power cards
    if (d.sensor_ok) {
      setMetric("val-voltage", "ch-val-v", d.voltage, 2, "V");
      setMetric("val-current", "ch-val-i", d.current, 3, "A");
      setMetric("val-power", "ch-val-p", d.power, 2, "W");
      el("sensor-health").textContent = d.over_voltage
        ? "WARNING: Voltage near 26V INA219 limit"
        : "INA219 sensor healthy";
    } else {
      setMetric("val-voltage", "ch-val-v", null, 2, "V");
      setMetric("val-current", "ch-val-i", null, 3, "A");
      setMetric("val-power", "ch-val-p", null, 2, "W");
      el("sensor-health").textContent = "Power sensor disconnected / unavailable";
    }
    setMetric("val-energy", "ch-val-e", d.energy, 2, "Wh");

    // Tracking visual
    const angleText = d.supports_angle ? `${Number(d.angle).toFixed(1)}°` : "N/A";
    el("val-angle").textContent = angleText;
    el("val-direction").textContent = `DIR: ${d.direction}`;
    if (d.supports_angle) {
      el("dial-needle").setAttribute("transform", `rotate(${Number(d.angle)} 80 80)`);
    }

    if (d.ldr) {
      updateLdrBar("bar-tl", "ldr-tl", d.ldr.top_left);
      updateLdrBar("bar-tr", "ldr-tr", d.ldr.top_right);
      updateLdrBar("bar-bl", "ldr-bl", d.ldr.bottom_left);
      updateLdrBar("bar-br", "ldr-br", d.ldr.bottom_right);
      const lAvg = Math.round((d.ldr.top_left + d.ldr.bottom_left) / 2);
      const rAvg = Math.round((d.ldr.top_right + d.ldr.bottom_right) / 2);
      const diff = rAvg - lAvg;
      el("ldr-summary").textContent = `Left: ${lAvg} | Right: ${rAvg} | Delta (R-L): ${diff >= 0 ? "+" : ""}${diff}${d.ldr.fault ? " | SENSOR FAULT" : ""}`;
    }

    // Mode buttons & manual safety locks
    const isManual = d.mode === "MANUAL";
    el("btn-mode-auto").classList.toggle("active", !isManual);
    el("btn-mode-manual").classList.toggle("active", isManual);

    const canManualMove = isManual && !d.e_stop;
    el("btn-left").disabled = !canManualMove;
    el("btn-right").disabled = !canManualMove;
    el("btn-home").disabled = !canManualMove || !d.supports_angle;
    el("btn-go-angle").disabled = !canManualMove || !d.supports_angle;
    el("input-angle").disabled = !canManualMove || !d.supports_angle;
    el("angle-control-group").style.display = d.supports_angle ? "grid" : "none";
    el("manual-lock-hint").textContent = d.e_stop
      ? "Emergency Stop active"
      : (isManual ? "Manual control unlocked" : "Switch to MANUAL to move");
    el("motor-pos-info").textContent = `Homed: ${d.homed ? "YES" : "NO"} | Angle: ${angleText}`;

    // Sync sliders/settings only when user is not editing them
    if (document.activeElement !== el("input-speed")) {
      el("input-speed").value = d.motor_speed;
      el("lbl-speed").textContent = `${d.motor_speed}%`;
    }
    if (d.settings) {
      setIfUnfocused("cfg-auto-en", d.auto_enabled);
      setIfUnfocused("cfg-thr", d.settings.ldr_threshold);
      setIfUnfocused("cfg-int", d.settings.tracking_interval);
      setIfUnfocused("cfg-vcal", d.settings.v_cal);
      setIfUnfocused("cfg-ical", d.settings.i_cal);
    }

    window.SolarCharts.addSample(d);
  }

  window.SolarControls.bind(showToast);

  window.SolarWs.init({
    onStatus: (online) => {
      const pill = el("pill-conn");
      pill.textContent = online ? "ONLINE" : "OFFLINE";
      pill.className = `pill ${online ? "pill-on" : "pill-off"}`;
      if (!online) {
        setUnavailableState();
      }
    },
    onMessage: (msg) => {
      if (msg.type === "sensor_update") {
        renderTelemetry(msg);
      } else if (msg.type === "cmd_ack") {
        showToast(Boolean(msg.ok), msg.message || msg.action || "Updated");
      }
    }
  });
})();
