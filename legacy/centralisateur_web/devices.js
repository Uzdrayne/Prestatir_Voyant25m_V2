(function(global){
  'use strict';

  // === HELPERS ===
  const $  = (sel, el=document)=>el.querySelector(sel);
  const $$ = (sel, el=document)=>Array.from(el.querySelectorAll(sel));
  const escapeHtml = (s)=>s==null ? '' : String(s).replace(/[&<>"']/g, m=>({ '&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#039;' }[m]));
  // Map hardware id to friendly label
  function formatHardware(hw) {
    const v = (hw || 'Unknown').toString().toLowerCase();
    if (v === 'voyantled25m') return 'Voyant Led';
    if (v === 'ciblevitesse10m') return 'Cible 10m';
    if (v === 'default') return 'Default';
    if (v === 'unknown') return 'Unknown';
    return hw || 'Unknown';
  }
  
  // Toast notification helper
  function showToast(message, type = 'error', duration = 4000) {
    const container = $('#toastContainer');
    if (!container) return;
    
    const toast = document.createElement('div');
    toast.className = `toast toast-${type}`;
    toast.textContent = message;
    container.appendChild(toast);
    
    setTimeout(() => {
      toast.classList.add('toast-fade-out');
      setTimeout(() => toast.remove(), 300);
    }, duration);
  }

  // === STATUS CONFIG ===
  const STATUS = {
    online:        { label:'En ligne',      pill:'var(--color-primary)', bg:'var(--status-online-bg)' },
    connected:     { label:'Connecté',      pill:'var(--color-success)', bg:'var(--status-connected-bg)' },
    flashing:      { label:'Flash…',        pill:'var(--color-warning)', bg:'var(--status-connected-bg)' },
    pending:       { label:'Connexion…',    pill:'var(--color-warning)', bg:'var(--status-online-bg)' },
    rejected:      { label:'Rejeté',        pill:'var(--color-error)', bg:'var(--status-rejected-bg)' },
    unavailable:   { label:'Indisponible',  pill:'var(--color-text-muted)', bg:'var(--status-unavailable-bg)' }
  };

  // Helper pour déterminer le status à afficher
  function getDeviceStatus(device) {
    // Indisponible : utilisé par un autre serveur
    if (device.status === 'not_available') return 'unavailable';
    
    // Rejeté : explicitement rejeté
    if (device.rejected) return 'rejected';
    
    // Connected : approuvé ET connecté
    if (device.approved && device.connected) return 'connected';
    
    // Pending : approuvé mais pas encore connecté
    if (device.approved && !device.connected) return 'pending';
    
    // Online : en ligne mais pas approuvé ni connecté
    return 'online';
  }

  // === DEVICE UI MANAGER ===
  const DeviceUI = {
    _state: { devices: new Map(), query: '' },
    _flashingDevices: new Set(),
    _els: {},

    init(options) {
      const s = options.selectors || {};
      this._els = {
        statTotal: $(s.statTotal), 
        statOnline: $(s.statOnline),
        statConnected: $(s.statConnected),
        statPending: $(s.statPending), 
        statPendingCard: $(s.statPendingCard),
        statRejected: $(s.statRejected),
        listInner: $(s.listInner), 
        emptyState: $(s.emptyState), 
        searchInput: $(s.searchInput),
        activeModeBadge: $('#activeModeBadge')
      };

      if (this._els.searchInput) {
        this._els.searchInput.addEventListener('input', () => {
          this._state.query = this._els.searchInput.value.toLowerCase();
          this.render();
        });
      }

      // Event delegation for device actions
      if (this._els.listInner) {
        this._els.listInner.addEventListener('click', (e) => this._handleAction(e));
      }
      
      // Listen for web_hb to update active mode badge (fallback)
      wsAPI.on('web_hb', (data) => this._updateActiveModeBadge(data.activeMode));
      
      // Listen for dashboard_state for instant active mode update
      wsAPI.on('dashboard_state', (data) => {
          if (data.activeHardwareType !== undefined) {
              this._updateActiveModeBadge(data.activeHardwareType);
          }
      });

      return this;
    },
    
    // Update active mode badge from heartbeat
    _updateActiveModeBadge(activeMode) {
      const badge = this._els.activeModeBadge;
      if (!badge) return;
      
      if (activeMode && activeMode.length > 0) {
        badge.textContent = '🎯 ' + activeMode;
        badge.style.background = 'var(--color-primary-light-bg)';
        badge.style.color = 'var(--color-primary)';
        badge.style.borderColor = 'var(--color-primary-light-border)';
      } else {
        badge.textContent = '🎯 None';
        badge.style.background = 'var(--color-surface-alt)';
        badge.style.color = 'var(--color-text-muted)';
        badge.style.borderColor = 'var(--color-border)';
      }
    },

    // === DATA MANAGEMENT ===
    setDevices(list) {
      this._state.devices.clear();
      list.forEach(device => {
        this._state.devices.set(device.mac, device);
      });
      this.render();
    },

    updateDevice(device) {
      const existing = this._state.devices.get(device.mac);
      // Calculer l'ancien status AVANT de mettre à jour les données
      const oldStatus = existing ? getDeviceStatus(existing) : null;
      
      if (existing) {
        // Merge updates
        Object.assign(existing, device);
        // Utiliser l'objet mergé (complet) pour le re-render
        this._updateDeviceCard(existing, oldStatus);
      } else {
        this._state.devices.set(device.mac, device);
        this._updateDeviceCard(device, oldStatus);
      }
      this._updateStats();
    },

    removeDevice(mac) {
      const card = $(`[data-mac="${mac}"]`, this._els.listInner);
      if (card) {
        card.remove();
      }
      this._state.devices.delete(mac);
      this._updateStats();
    },

    // === RENDERING ===
    render() {
      this._updateStats();
      this._renderList();
    },

    _updateStats() {
      const devices = Array.from(this._state.devices.values());
      const total = devices.length;
      
      let online = 0, pending = 0, connected = 0, rejected = 0;
      devices.forEach(d => {
        const status = getDeviceStatus(d);
        if (status === 'online') online++;
        else if (status === 'pending') pending++;
        else if (status === 'connected') connected++;
        else if (status === 'rejected') rejected++;
      });

      if (this._els.statTotal) this._els.statTotal.textContent = total;
      if (this._els.statOnline) this._els.statOnline.textContent = online;
      if (this._els.statConnected) this._els.statConnected.textContent = connected;
      if (this._els.statPending) this._els.statPending.textContent = pending;
      if (this._els.statPendingCard) this._els.statPendingCard.style.display = pending > 0 ? '' : 'none';
      if (this._els.statRejected) this._els.statRejected.textContent = rejected;
    },

    _renderList() {
      const devices = Array.from(this._state.devices.values());
      const filtered = devices.filter(d => 
        !this._state.query || 
        d.name.toLowerCase().includes(this._state.query) || 
        d.ip.includes(this._state.query)
      );

      if (!filtered.length) {
        this._els.emptyState.style.display = 'block';
        this._els.listInner.innerHTML = '';
        return;
      }

      this._els.emptyState.style.display = 'none';
      this._els.listInner.innerHTML = filtered.map(d => this._createCardHTML(d)).join('');
    },

    _updateDeviceCard(device, oldStatus = null) {
      const card = $(`[data-mac="${device.mac}"]`, this._els.listInner);
      if (!card) {
        this.render();
        return;
      }

      // Get new status to check if we need full re-render
      const newStatus = getDeviceStatus(device);
      const isFlashing = this._flashingDevices.has(device.mac);
      
      // If status changed, re-render the whole card (buttons may have changed)
      if (oldStatus !== null && oldStatus !== newStatus) {
        console.log(`Device ${device.mac} status changed: ${oldStatus} -> ${newStatus}`);
        const newCard = document.createElement('div');
        newCard.innerHTML = this._createCardHTML(device);
        card.replaceWith(newCard.firstElementChild);
        return;
      }

      // Otherwise just update the fields
      const statusEl = $('.device-status-badge', card);
      const ipEl = $('.device-ip', card);
      const latencyEl = $('.device-latency', card);
      const versionEl = $('.device-version', card);
      const hwBadgeEl = $('.device-hw-badge', card);

      if (statusEl) {
        const s = STATUS[newStatus];
        statusEl.style.background = s.bg;
        statusEl.style.color = s.pill;
        statusEl.style.borderColor = s.pill;
        statusEl.textContent = `● ${s.label}`;
      }

      if (ipEl) ipEl.textContent = device.ip || '';
      if (latencyEl) latencyEl.textContent = `${device.rtt || 0}ms`;
      if (versionEl) versionEl.textContent = device.version || '';
      if (hwBadgeEl) hwBadgeEl.textContent = `🛠️ ${escapeHtml(formatHardware(device.hardware))}`;
    },

    _createCardHTML(d) {
      const status = getDeviceStatus(d);
      const s = STATUS[status];
      const isFlashing = this._flashingDevices.has(d.mac);
      const flashBadge = STATUS.flashing;
      const hwLabel = formatHardware(d.hardware);
      
      // Déterminer les boutons à afficher
      let buttons = '';
      if (status === 'online') {
        // Device en ligne mais pas approuvé → Approve / Reject
        buttons = `
          <button class="btn btn-connect js-approve" data-mac="${d.mac}">Approve</button>
          <button class="btn btn-reject js-reject" data-mac="${d.mac}">Reject</button>
        `;
      } else if (status === 'connected') {
        // Device connecté → Déconnecter / Flash
        buttons = `
          <button class="btn btn-danger js-disconnect" data-mac="${d.mac}">Déconnecter</button>
          <button class="btn btn-flash js-flash ${isFlashing ? 'flashing' : ''}" data-mac="${d.mac}" ${isFlashing ? 'disabled' : ''}>${isFlashing ? '⚡ Flash...' : '⚡Flash'}</button>
        `;
      } else if (status === 'rejected') {
        // Device rejeté → Réactiver
        buttons = `
          <button class="btn btn-connect js-reactivate" data-mac="${d.mac}">Réactiver</button>
        `;
      }
      // pending et unavailable : pas de boutons

      return `
        <article class="device-card" data-mac="${d.mac}">
          <div class="card-main-layout">
            <div class="card-info-section">
              <div class="card-header-row">
                <strong style="font-size:1.1rem">${escapeHtml(d.name)}</strong>
                <div style="display:flex; gap:10px;">
                  <span class="device-hw-badge" style="background:transparent; color:var(--color-text-muted); border:1px solid var(--color-text-muted); padding:2px 4px; border-radius:10px; font-size:0.75rem; font-weight:700;">
                    🛠️ ${escapeHtml(hwLabel)}
                  </span>
                  <span class="device-status-badge" style="background:${s.bg}; color:${s.pill}; border:1px solid ${s.pill}; padding:2px 8px; border-radius:10px; font-size:0.75rem; font-weight:700;">
                    ● ${s.label}
                  </span>
                  ${isFlashing ? `<span class="device-flash-badge" style="--pulse-color:${flashBadge.pill}; background:${flashBadge.bg}; color:${flashBadge.pill}; border:1px solid ${flashBadge.pill}; padding:2px 8px; border-radius:10px; font-size:0.75rem; font-weight:700; animation: pulse-glow 1s infinite;">
                    ⚡ ${flashBadge.label}
                  </span>` : ''}
                </div>
              </div>
              <div class="device-infos">
                <span>🌐 <span class="device-ip">${d.ip}</span></span>
                <span>⚡ <span class="device-latency">${d.rtt || 0}ms</span></span>
                <span>📦 <span class="device-version">${d.version}</span></span>
              </div>
            </div>
            <div class="card-actions-section">
              ${buttons}
            </div>
          </div>
        </article>`;
    },

    // === ACTION HANDLERS ===
    _handleAction(e) {
      const target = e.target.closest('[class*="js-"]');
      if (!target) return;

      const mac = target.dataset.mac;
      if (!mac) return;

      e.preventDefault();

      if (target.classList.contains('js-approve')) {
        this._approveDevice(mac);
      } else if (target.classList.contains('js-reject')) {
        this._rejectDevice(mac);
      } else if (target.classList.contains('js-disconnect')) {
        this._disconnectDevice(mac);
      } else if (target.classList.contains('js-flash')) {
        this._flashDevice(mac, target);
      } else if (target.classList.contains('js-reactivate')) {
        this._reactivateDevice(mac);
      }
    },

    _approveDevice(mac) {
      wsAPI.request('device_approve', { mac })
        .then(() => console.log('Device approved:', mac))
        .catch(err => {
          console.error('Approve failed:', err);
          // Afficher le message d'erreur (contient le type actif si incompatible)
          const msg = err.message || err.toString() || 'Erreur approbation';
          showToast(msg, 'error');
        });
    },

    _rejectDevice(mac) {
      wsAPI.request('device_reject', { mac })
        .then(() => console.log('Device rejected:', mac))
        .catch(err => console.error('Reject failed:', err));
    },

    _disconnectDevice(mac) {
      wsAPI.request('device_disconnect', { mac })
        .then(() => console.log('Device disconnected:', mac))
        .catch(err => console.error('Disconnect failed:', err));
    },

    _flashDevice(mac, buttonElement) {
      // Ajouter au Set pour persister l'état pendant le polling
      this._flashingDevices.add(mac);
      
      // Re-render la carte pour afficher le status "Flash…"
      const device = this._state.devices.get(mac);
      if (device) {
        this._updateDeviceCard(device, 'connected'); // Force re-render car status change
      }

      wsAPI.request('identify_device', { mac })
        .then(() => console.log('Device flash:', mac))
        .catch(err => console.error('Flash failed:', err));

      // Retirer du Set après 5 secondes
      setTimeout(() => {
        this._flashingDevices.delete(mac);
        // Re-render la carte pour restaurer le status "Connecté"
        const device = this._state.devices.get(mac);
        if (device) this._updateDeviceCard(device, 'flashing'); // Force re-render
      }, 5000);
    },

    _reactivateDevice(mac) {
      wsAPI.request('device_unblacklist', { mac })
        .then(() => console.log('Device reactivated:', mac))
        .catch(err => console.error('Reactivate failed:', err));
    },

    // === AUTO-INIT ===
    start() {
      const ui = this.init({
        selectors: {
          statTotal:'#statTotal', statOnline:'#statOnline', statConnected:'#statConnected',
          statPending:'#statPending', statPendingCard:'#statPendingCard',
          statRejected:'#statRejected', listInner:'#listInner', 
          emptyState:'#emptyState', searchInput:'#searchInput'
        }
      });

      // Load devices from server
      function loadDevices() {
        wsAPI.request('get_devices')
          .then(response => {
            if (response.success && response.data && response.data.devices) {
              ui.setDevices(response.data.devices);
              console.log('Devices loaded:', response.data.devices.length);
            }
          })
          .catch(err => {
            console.error('Failed to load devices:', err);
          });
      }

      // WebSocket event listeners for real-time updates
      wsAPI.on('approved', (data) => {
        console.log('Device approved event:', data);
        if (data.mac) {
          ui.updateDevice({ mac: data.mac, approved: true, rejected: false });
        }
      });

      wsAPI.on('rejected', (data) => {
        console.log('Device rejected event:', data);
        if (data.mac) {
          ui.updateDevice({ mac: data.mac, rejected: true, approved: false });
        }
      });

      wsAPI.on('revoked', (data) => {
        console.log('Device revoked event:', data);
        if (data.mac) {
          ui.updateDevice({ mac: data.mac, approved: false, rejected: false });
        }
      });

      wsAPI.on('connected', (data) => {
        console.log('Device connected event:', data);
        if (data.mac) {
          ui.updateDevice({ mac: data.mac, connected: true });
        }
      });

      wsAPI.on('disconnected', (data) => {
        console.log('Device disconnected event:', data);
        if (data.mac) {
          ui.updateDevice({ mac: data.mac, connected: false });
        }
      });

      wsAPI.on('removed', (data) => {
        console.log('Device removed event:', data);
        if (data.mac) {
          ui.removeDevice(data.mac);
        }
      });

      wsAPI.on('pending', (data) => {
        console.log('Device pending event:', data);
        if (data.mac) {
          ui.updateDevice(data);
        }
      });

      wsAPI.on('dashboard_state', (data) => {
        console.log('Dashboard state update:', data);
      });

      // Reload devices on (re)connection
      wsAPI.on('connect', () => {
        console.log('WebSocket connected, loading devices...');
        loadDevices();
      });

      // Initial load if already connected
      if (wsAPI.isConnected()) {
        loadDevices();
      }

      // Polling pour refresh RTT et uptime (toutes les 2 secondes)
      setInterval(() => {
        if (wsAPI.isConnected()) {
          loadDevices();
        }
      }, 2000);
    }
  };

  global.DeviceUI = DeviceUI;

  // Auto-init on DOM ready
  document.addEventListener('DOMContentLoaded', () => DeviceUI.start());
})(window);