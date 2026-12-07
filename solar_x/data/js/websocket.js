window.SolarWs = (() => {
  let ws = null;
  let retryMs = 1000;
  let lastRxMs = 0;
  let connected = false;
  let handlers = { onMessage: () => {}, onStatus: () => {} };

  function getWsUrl() {
    const proto = location.protocol === "https:" ? "wss:" : "ws:";
    return `${proto}//${location.host}/ws`;
  }

  function setStatus(isOnline) {
    if (connected !== isOnline) {
      connected = isOnline;
      handlers.onStatus(isOnline);
    }
  }

  function connect() {
    if (ws && (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING)) {
      return;
    }

    try {
      ws = new WebSocket(getWsUrl());
    } catch (_) {
      scheduleReconnect();
      return;
    }

    ws.onopen = () => {
      retryMs = 1000;
      lastRxMs = Date.now();
      setStatus(true);
    };

    ws.onmessage = (evt) => {
      lastRxMs = Date.now();
      setStatus(true);
      try {
        const msg = JSON.parse(evt.data);
        handlers.onMessage(msg);
      } catch (_) {
        // Ignore malformed frame
      }
    };

    ws.onclose = () => {
      setStatus(false);
      scheduleReconnect();
    };

    ws.onerror = () => {
      try { ws.close(); } catch (_) {}
    };
  }

  function scheduleReconnect() {
    setTimeout(connect, retryMs);
    retryMs = Math.min(retryMs * 2, 8000);
  }

  // Watchdog: flag offline if ESP32 stops sending updates
  setInterval(() => {
    if (connected && Date.now() - lastRxMs > 3500) {
      setStatus(false);
      try { ws.close(); } catch (_) {}
    }
  }, 1000);

  function send(payload) {
    if (!ws || ws.readyState !== WebSocket.OPEN) {
      return false;
    }
    ws.send(JSON.stringify(payload));
    return true;
  }

  function init(opts) {
    handlers = { ...handlers, ...opts };
    connect();
  }

  return { init, send, isOnline: () => connected };
})();
