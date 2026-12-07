window.SolarControls = (() => {
  let notifyFn = () => {};

  function sendOrWarn(payload) {
    if (!window.SolarWs.send(payload)) {
      notifyFn(false, "ESP32 is offline");
    }
  }

  function bind(onNotify) {
    notifyFn = onNotify || notifyFn;

    const el = (id) => document.getElementById(id);

    el("btn-mode-auto").addEventListener("click", () => {
      sendOrWarn({ type: "mode_change", mode: "AUTO" });
    });
    el("btn-mode-manual").addEventListener("click", () => {
      sendOrWarn({ type: "mode_change", mode: "MANUAL" });
    });

    el("btn-left").addEventListener("click", () => {
      sendOrWarn({ type: "motor_command", action: "rotate_left" });
    });
    el("btn-right").addEventListener("click", () => {
      sendOrWarn({ type: "motor_command", action: "rotate_right" });
    });
    el("btn-stop").addEventListener("click", () => {
      sendOrWarn({ type: "motor_command", action: "stop" });
    });
    el("btn-home").addEventListener("click", () => {
      sendOrWarn({ type: "motor_command", action: "home" });
    });

    const angleSlider = el("input-angle");
    angleSlider.addEventListener("input", () => {
      el("lbl-target-angle").textContent = `${angleSlider.value}°`;
    });
    el("btn-go-angle").addEventListener("click", () => {
      sendOrWarn({ type: "motor_command", action: "set_angle", angle: Number(angleSlider.value) });
    });

    const speedSlider = el("input-speed");
    speedSlider.addEventListener("input", () => {
      el("lbl-speed").textContent = `${speedSlider.value}%`;
    });
    el("btn-set-speed").addEventListener("click", () => {
      sendOrWarn({ type: "motor_command", action: "set_speed", speed: Number(speedSlider.value) });
    });

    el("btn-estop").addEventListener("click", (e) => {
      const isClear = e.currentTarget.dataset.estop === "1";
      sendOrWarn({ type: "motor_command", action: isClear ? "clear_estop" : "estop" });
    });

    el("btn-reset-energy").addEventListener("click", () => {
      if (window.confirm("Reset accumulated energy counter (Wh) to 0?")) {
        sendOrWarn({ type: "energy_reset", confirm: true });
      }
    });

    el("form-tracking-settings").addEventListener("submit", (e) => {
      e.preventDefault();
      sendOrWarn({
        type: "settings_update",
        auto_enabled: el("cfg-auto-en").checked,
        ldr_threshold: Number(el("cfg-thr").value),
        tracking_interval: Number(el("cfg-int").value),
        v_cal: Number(el("cfg-vcal").value),
        i_cal: Number(el("cfg-ical").value)
      });
    });

    el("form-wifi-settings").addEventListener("submit", (e) => {
      e.preventDefault();
      const ssid = el("cfg-ssid").value.trim();
      if (!ssid) {
        notifyFn(false, "Enter a valid Wi-Fi SSID");
        return;
      }
      sendOrWarn({
        type: "wifi_config",
        mode: "STA",
        ssid,
        password: el("cfg-pass").value
      });
    });

    el("btn-wifi-ap").addEventListener("click", () => {
      if (window.confirm("Switch ESP32 back to Access Point mode?")) {
        sendOrWarn({ type: "wifi_config", mode: "AP" });
      }
    });

    document.querySelectorAll("[data-window]").forEach((btn) => {
      btn.addEventListener("click", () => {
        document.querySelectorAll("[data-window]").forEach((b) => b.classList.remove("active"));
        btn.classList.add("active");
        window.SolarCharts.setWindowSeconds(Number(btn.dataset.window));
      });
    });
  }

  return { bind };
})();
