/* Browser transport; exported for dependency-free Node tests too. */
(() => {
  'use strict';
  const unsigned = value => Number.isInteger(value) && value >= 0 && value <= 0xffffffff;
  const stateTimeoutMs = 3000;

  class ControlConnection {
    constructor(url, callbacks) {
      this.url = url;
      this.callbacks = callbacks;
      this.socket = null;
      this.ready = false;
      this.started = false;
      this.retryMs = 500;
      this.retryTimer = null;
      this.tickTimer = null;
      this.revision = 0;
      this.boot = null;
      this.ping = 0;
      this.lastPingMs = 0;
      this.lastPongMs = 0;
      this.lastStateMs = 0;
      this.openedMs = 0;
      this.pendingSinceMs = 0;
      this.key = 'prestatir-control:' + new URL(url).host;
      const stored = sessionStorage.getItem(this.key);
      if (stored) {
        this.record = JSON.parse(stored);
        const record = this.record;
        if (!record || !/^[0-9a-f]{16}$/.test(record.client) || !unsigned(record.seq)
            || !(record.boot === null || unsigned(record.boot))
            || !(record.pending === null || (record.pending && unsigned(record.pending.seq)
              && record.pending.seq > 0 && record.pending.seq <= record.seq
              && unsigned(record.pending.bootId) && typeof record.pending.action === 'string'))) {
          throw new Error('invalid-session-storage');
        }
        if (record.report && (!['completed', 'rejected', 'unknown'].includes(record.report.phase)
            || record.report.bootId !== record.boot || record.report.seq !== record.seq
            || typeof record.report.error !== 'string'
            || (record.report.phase === 'completed' && (!record.report.operation
              || record.report.operation.requestId !== record.report.requestId)))) {
          throw new Error('invalid-session-receipt');
        }
      } else {
        const bytes = crypto.getRandomValues(new Uint8Array(8));
        this.record = {
          client: Array.from(bytes, byte => byte.toString(16).padStart(2, '0')).join(''),
          seq: 0, boot: null, pending: null, report: null
        };
        this.save();
      }
    }

    save() { sessionStorage.setItem(this.key, JSON.stringify(this.record)); }
    get pending() { return this.record.pending; }

    start() {
      if (this.started) return;
      if (this.record.report) this.callbacks.onReport(this.record.report);
      this.started = true;
      this.connect();
      this.tickTimer = setTimeout(() => this.tick(), 1000);
    }

    stop() {
      this.started = false;
      clearTimeout(this.retryTimer);
      clearTimeout(this.tickTimer);
      const socket = this.socket;
      this.socket = null;
      this.ready = false;
      if (socket) socket.close();
    }

    connect() {
      if (!this.started) return;
      this.ready = false;
      this.boot = null;
      this.revision = 0;
      this.openedMs = performance.now();
      this.callbacks.onConnection('connecting');
      const socket = new WebSocket(this.url);
      this.socket = socket;
      socket.onopen = () => {
        if (this.socket !== socket) return;
        this.openedMs = performance.now();
        const pending = this.pending;
        this.send({
          v: 1, type: 'hello', client: this.record.client, seq: this.record.seq, stateAck: true,
          pending: pending ? {bootId: pending.bootId, seq: pending.seq} : null
        });
      };
      socket.onmessage = event => {
        if (this.socket !== socket) return;
        try {
          this.receive(JSON.parse(event.data));
        } catch (error) {
          console.error('WebSocket protocol error', error);
          this.callbacks.onWarning('invalid-message');
          this.lose('invalid-message');
        }
      };
      socket.onerror = () => {
        if (this.socket === socket) this.lose('transport-error');
      };
      socket.onclose = event => {
        if (this.socket !== socket) return;
        if (event.reason === 'session-replaced') {
          this.stop();
          this.callbacks.onState(null);
          this.callbacks.onConnection('unavailable');
          this.callbacks.onWarning('session-replaced');
        } else {
          this.lose('disconnected');
        }
      };
    }

    send(frame) {
      try {
        this.socket.send(JSON.stringify(frame));
        return true;
      } catch (error) {
        console.error('WebSocket send failed', error);
        this.lose('transport-error');
        return false;
      }
    }

    lose(reason, immediate = false) {
      const socket = this.socket;
      this.socket = null;
      this.ready = false;
      this.callbacks.onState(null);
      this.callbacks.onConnection('reconnecting', reason);
      if (socket) socket.close();
      clearTimeout(this.retryTimer);
      if (this.started && immediate) {
        this.retryMs = 500;
        this.connect();
      } else if (this.started) {
        this.retryTimer = setTimeout(() => this.connect(), this.retryMs);
        this.retryMs = Math.min(this.retryMs * 2, 8000);
      }
    }

    reconnect() {
      if (this.started) this.lose('resynchronizing', true);
    }

    receive(frame) {
      if (!frame || frame.v !== 1 || typeof frame.type !== 'string') throw new Error('invalid-envelope');
      if (frame.type === 'welcome') {
        if (!unsigned(frame.bootId) || this.boot !== null) throw new Error('invalid-welcome');
        this.boot = frame.bootId;
        this.stateAck = frame.stateAck === true;
        this.lastPongMs = this.lastPingMs = performance.now();
        this.pendingSinceMs = performance.now();
        if (this.record.boot !== null && this.record.boot !== this.boot) {
          this.record.report = null;
          this.callbacks.onWarning('restarted');
        }
        if (this.pending && this.pending.bootId !== this.boot) {
          const seq = this.pending.seq;
          this.record.pending = null;
          this.record.report = {phase: 'unknown', bootId: this.boot, seq, error: 'restarted'};
          this.callbacks.onReport(this.record.report);
        }
        this.record.boot = this.boot;
        this.save();
      } else if (frame.type === 'state') {
        if (this.boot === null || !unsigned(frame.revision) || !frame.revision
            || !frame.status || frame.status.bootId !== this.boot) throw new Error('invalid-state');
        if (this.revision && ((frame.revision - this.revision) >>> 0) >= 0x80000000) return;
        if (frame.revision === this.revision) return;
        const first = !this.ready;
        const received = performance.now();
        if (!first && received - this.lastStateMs >= stateTimeoutMs) {
          this.lose('state-timeout');
          return;
        }
        this.revision = frame.revision;
        this.lastStateMs = received;
        this.ready = true;
        this.callbacks.onState(frame.status);
        if (!this.ready || (this.stateAck && !this.send({v: 1, type: 'state-ack', revision: frame.revision}))) return;
        this.retryMs = 500;
        if (first) this.callbacks.onConnection('online');
      } else if (frame.type === 'settings-result') {
        if (this.boot === null || frame.bootId !== this.boot || !unsigned(frame.seq) || !frame.seq
            || typeof frame.error !== 'string') throw new Error('invalid-settings-result');
        this.callbacks.onSettingsResult(frame);
      } else if (frame.type === 'pong') {
        if (frame.bootId !== this.boot || !unsigned(frame.id)) throw new Error('invalid-pong');
        if (frame.id === this.ping) this.lastPongMs = performance.now();
      } else if (frame.type === 'command') {
        if (frame.bootId !== this.boot || !unsigned(frame.seq) || !unsigned(frame.requestId)
            || !['accepted', 'completed', 'rejected'].includes(frame.phase) || typeof frame.error !== 'string'
            || (frame.phase !== 'rejected' && frame.requestId === 0)
            || (frame.phase === 'completed' && (!frame.operation || frame.operation.running
              || frame.operation.requestId !== frame.requestId))) {
          throw new Error('invalid-command-report');
        }
        if (!this.pending || frame.seq !== this.pending.seq) return;
        this.callbacks.onReport(frame);
        if (frame.phase === 'accepted') {
          this.record.pending.requestId = frame.requestId;
        } else {
          this.record.pending = null;
          this.record.report = frame;
        }
        this.save();
        this.callbacks.onConnection(this.ready ? 'online' : 'connecting');
      } else if (frame.type === 'error') {
        if (!unsigned(frame.seq) || frame.bootId !== this.boot || typeof frame.code !== 'string') throw new Error('invalid-error');
        if (this.pending && this.pending.seq === frame.seq) {
          const report = {
            phase: ['unknown', 'restarted'].includes(frame.code) ? 'unknown' : 'rejected',
            bootId: this.boot, error: frame.code, seq: frame.seq
          };
          this.callbacks.onReport(report);
          this.record.pending = null;
          this.record.report = report;
          this.save();
          this.callbacks.onConnection(this.ready ? 'online' : 'connecting');
        } else {
          this.callbacks.onWarning(frame.code);
        }
      } else {
        throw new Error('unsupported-message');
      }
    }

    requireFreshState() {
      if (this.ready && performance.now() - this.lastStateMs >= stateTimeoutMs) this.lose('state-timeout');
      if (!this.ready || !this.socket || this.socket.readyState !== WebSocket.OPEN) {
        throw new Error('not-ready');
      }
    }

    command(action, mac, config) {
      this.requireFreshState();
      if (this.pending) throw new Error('not-ready');
      if (this.record.seq === 0xffffffff) throw new Error('sequence-exhausted');
      const seq = ++this.record.seq;
      this.record.pending = {seq, bootId: this.boot, action};
      this.record.report = null;
      this.pendingSinceMs = performance.now();
      this.save(); // Persist uncertainty before sending, including across page navigation.
      if (!this.send({v: 1, type: 'command', bootId: this.boot, seq, action,
        ...(mac ? {mac} : {}), ...(config ? {config} : {})})) {
        throw new Error('transport-error');
      }
      this.callbacks.onConnection('online');
    }

    // Les sauvegardes ont leur propre séquence, indépendante du journal des commandes.
    sendSettings(fields) {
      this.requireFreshState();
      if (!this.send({v: 1, type: 'settings', bootId: this.boot, ...fields})) {
        throw new Error('transport-error');
      }
    }

    tick() {
      if (!this.started) return;
      const now = performance.now();
      if (this.socket) {
        if (this.ready && now - this.lastStateMs >= stateTimeoutMs) {
          this.lose('state-timeout');
        } else if ((!this.ready && now - this.openedMs >= 5000) || (this.boot !== null && now - this.lastPongMs >= 9000)) {
          this.lose('heartbeat-timeout');
        } else if (this.boot !== null && this.socket.readyState === WebSocket.OPEN && now - this.lastPingMs >= 3000) {
          this.lastPingMs = now;
          this.ping = (this.ping + 1) >>> 0;
          this.send({v: 1, type: 'ping', id: this.ping});
        }
        if (this.pending && this.ready && now - this.pendingSinceMs >= 12000) {
          this.callbacks.onWarning('confirmation-timeout');
          this.lose('confirmation-timeout'); // Reconnect queries the journal, never repeats the order.
        }
      }
      this.tickTimer = setTimeout(() => this.tick(), 1000);
    }
  }

  if (typeof module !== 'undefined' && module.exports) module.exports = ControlConnection;
  else window.ControlConnection = ControlConnection;
})();
