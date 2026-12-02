// Settings.js - WiFi Configuration via WebSocket
// Uses WebSocketAPI.js for communication

const Settings = {
    // State
    scanInProgress: false,
    sawWaiting: false,  // Track if we saw "waiting" state during scan
    pollInterval: null,
    currentSSID: '', // Stored separately from heartbeat data
    loadedName: '',  // Nom chargé au départ
    defaultName: '', // Nom par défaut basé sur MAC
    
    // DOM Elements (cached on init)
    elements: {},
    
    // Initialize settings page
    init() {
        // Cache DOM elements
        this.elements = {
            mode: document.getElementById('sysMode'),
            ip: document.getElementById('sysIP'),
            ssid: document.getElementById('sysSSID'),
            rssi: document.getElementById('sysRSSI'),
            version: document.getElementById('sysVersion'),
            mac: document.getElementById('sysMAC'),
            deviceName: document.getElementById('deviceName'),
            nameActionBtn: document.getElementById('nameActionBtn'),
            saveNameBtn: document.getElementById('saveNameBtn'),
            ssidList: document.getElementById('ssidList'),
            wifiPass: document.getElementById('wifiPass'),
            scanBtn: document.getElementById('scanBtn'),
            statusMsg: document.getElementById('statusMsg')
        };
        
        // Setup WebSocket event listeners
        this.setupListeners();
        
        // Setup input change listener for deviceName
        if (this.elements.deviceName) {
            this.elements.deviceName.addEventListener('input', () => this.onNameChange());
        }
        
        // Setup nameActionBtn click handler
        if (this.elements.nameActionBtn) {
            this.elements.nameActionBtn.addEventListener('click', () => this.onNameActionClick());
        }
        
        // wsAPI auto-connects, just listen for events
        // If already connected, load config immediately
        if (wsAPI.connected) {
            console.log('[Settings] WebSocket already connected');
            this.loadWifiConfig();
        }
        
        // Listen for future connections (event is 'connect' not 'open')
        wsAPI.on('connect', () => {
            console.log('[Settings] WebSocket connected');
            this.loadWifiConfig();
            
            // If scan was in progress, resume polling
            if (this.scanInProgress && !this.pollInterval) {
                console.log('[Settings] Resuming scan polling after reconnect');
                this.startScanPolling();
            }
        });
        
        wsAPI.on('disconnect', () => {
            console.log('[Settings] WebSocket disconnected');
            this.showStatus('Déconnecté du serveur', 'error');
        });
    },
    
    // Setup WebSocket response listeners
    setupListeners() {
        // Heartbeat contains system info - update display
        wsAPI.on('web_hb', (data) => {
            if (data.sysinfo) {
                this.updateSystemInfo(data.sysinfo);
            }
        });
        
        // WiFi config response (for SSID info)
        wsAPI.on('wifi_get_config', (data) => {
            if (data.success && data.data) {
                this.updateWifiConfig(data.data);
            }
        });
        
        // WiFi scan start response
        wsAPI.on('wifi_scan_start', (data) => {
            if (data.success) {
                console.log('[Settings] Scan started, beginning polling');
                // Start polling for results (scanInProgress already set in startScan)
                this.startScanPolling();
            } else {
                this.scanInProgress = false;
                this.updateScanButton(false);
                this.showStatus('Erreur démarrage scan', 'error');
            }
        });
        
        // WiFi scan results response
        wsAPI.on('wifi_scan_results', (data) => {
            if (data.success && data.data) {
                const status = data.data.status;
                const networks = data.data.networks || [];
                
                console.log('[Settings] Scan status:', status, 'networks:', networks.length);
                
                if (status === 'complete') {
                    this.stopScanPolling();
                    this.populateNetworkList(networks);
                    this.showStatus(`${networks.length} réseaux trouvés`, 'success');
                    this.updateScanButton(false);
                    if (this.elements.ssidList) {
                        this.elements.ssidList.disabled = false;
                    }
                } else if (status === 'waiting') {
                    // Still scanning, continue polling
                    this.sawWaiting = true;
                    this.showStatus('Scan en cours...', 'info');
                } else if (status === 'not_started') {
                    // If we saw waiting before, results were lost
                    if (this.sawWaiting) {
                        this.stopScanPolling();
                        this.showStatus('Résultats perdus - réessayez', 'error');
                        this.updateScanButton(false);
                        if (this.elements.ssidList) {
                            this.elements.ssidList.innerHTML = '<option value="">⚠️ Réessayez</option>';
                            this.elements.ssidList.disabled = false;
                        }
                    }
                    // Otherwise, scan might not have started yet, keep polling
                }
            }
        });
        
        // WiFi save config response
        wsAPI.on('wifi_save_config', (data) => {
            if (data.success) {
                this.showStatus(data.message || 'Configuration sauvegardée', 'success');
            } else {
                this.showStatus(data.message || 'Erreur de sauvegarde', 'error');
            }
        });
    },
    
    // Load WiFi configuration (SSID info)
    loadWifiConfig() {
        wsAPI.send({ type: 'wifi_get_config' });
    },
    
    // Update system info from heartbeat (only updates changed fields)
    updateSystemInfo(sysinfo) {
        if (this.elements.mode) this.elements.mode.textContent = sysinfo.mode || '-';
        if (this.elements.ip) this.elements.ip.textContent = sysinfo.ip || '-';
        if (this.elements.version) this.elements.version.textContent = sysinfo.version || '-';
        if (this.elements.mac) this.elements.mac.textContent = sysinfo.mac || '-';
        
        // Update RSSI live from heartbeat
        if (sysinfo.rssi !== undefined) {
            this.updateRssiDisplay(sysinfo.rssi, sysinfo.mode);
        }
        
        // Update device name if empty
        if (this.elements.deviceName && !this.elements.deviceName.value) {
            this.elements.deviceName.value = sysinfo.name || '';
        }
    },
    
    // Update RSSI display with signal bars
    updateRssiDisplay(rssi, mode) {
        if (!this.elements.rssi) return;
        
        if (mode === 'AP' || rssi === 0) {
            this.elements.rssi.textContent = '-';
        } else {
            const bars = rssi >= -50 ? 4 : rssi >= -60 ? 3 : rssi >= -70 ? 2 : 1;
            const color = rssi >= -60 ? 'var(--color-success-bright)' : rssi >= -70 ? 'var(--color-warning)' : 'var(--color-error)';
            const barChars = ['▂', '▄', '▆', '█'];
            const activeHtml = barChars.slice(0, bars).map(b => `<span style="color:${color}">${b}</span>`).join('');
            const inactiveHtml = barChars.slice(bars).map(b => `<span style="color:var(--color-muted)">${b}</span>`).join('');
            this.elements.rssi.innerHTML = `${rssi} dBm <span style="font-size:0.7em;letter-spacing:-2px">${activeHtml}${inactiveHtml}</span>`;
        }
    },
    
    // Update WiFi config (SSID from wifi_get_config)
    updateWifiConfig(config) {
        this.currentSSID = config.sta_ssid || '';
        
        // Update SSID display
        if (this.elements.ssid) {
            this.elements.ssid.textContent = this.currentSSID || (config.mode === 'AP' ? 'AP Mode' : '-');
        }
        
        // Update RSSI display
        this.updateRssiDisplay(config.rssi || 0, config.mode);
        
        // Store loaded name and default name
        this.loadedName = config.name || '';
        this.defaultName = config.defaultname || '';
        
        // Update device name (always update when explicitly refreshing)
        if (this.elements.deviceName && config.name) {
            this.elements.deviceName.value = config.name;
        }
        
        // Update name action button state
        this.updateNameActionButton();
        
        // Pre-fill SSID dropdown if we have a current SSID
        if (this.currentSSID && this.elements.ssidList) {
            // Clear and add current SSID as first option
            this.elements.ssidList.innerHTML = '';
            const currentOpt = document.createElement('option');
            currentOpt.value = this.currentSSID;
            currentOpt.textContent = `${this.currentSSID} (actuel)`;
            currentOpt.selected = true;
            this.elements.ssidList.appendChild(currentOpt);
            
            // Add placeholder for scan
            const scanOpt = document.createElement('option');
            scanOpt.value = '';
            scanOpt.textContent = '— Scanner pour plus —';
            this.elements.ssidList.appendChild(scanOpt);
        }
    },
    
    // Start WiFi scan
    startScan() {
        if (this.scanInProgress) return;
        
        this.scanInProgress = true;
        this.sawWaiting = false; // Track if we saw "waiting" state
        
        // Clear current list and show scanning
        if (this.elements.ssidList) {
            this.elements.ssidList.innerHTML = '<option value="">⏳ Scan en cours...</option>';
            this.elements.ssidList.disabled = true;
        }
        
        this.updateScanButton(true);
        this.showStatus('Démarrage du scan WiFi...', 'info');
        
        wsAPI.send({ type: 'wifi_scan_start' });
    },
    
    // Poll for scan results
    startScanPolling() {
        this.stopScanPolling(); // Clear any existing interval
        
        let attempts = 0;
        const maxAttempts = 30; // 30 * 500ms = 15s max (scan can take time)
        
        this.pollInterval = setInterval(() => {
            attempts++;
            
            // Only poll if connected
            if (!wsAPI.connected) {
                console.log('[Settings] Waiting for reconnection to poll scan results...');
                return; // Don't count this attempt, wait for reconnection
            }
            
            if (attempts >= maxAttempts) {
                this.stopScanPolling();
                this.showStatus('Timeout du scan - réessayez', 'error');
                this.updateScanButton(false);
                return;
            }
            
            console.log('[Settings] Polling attempt', attempts, '- sending wifi_scan_results');
            wsAPI.send({ type: 'wifi_scan_results' });
        }, 500);
    },
    
    // Stop polling (called when scan complete or error)
    stopScanPolling() {
        console.log('[Settings] Stopping scan polling');
        if (this.pollInterval) {
            clearInterval(this.pollInterval);
            this.pollInterval = null;
        }
        this.scanInProgress = false;
        this.sawWaiting = false;
    },
    
    // Populate network dropdown with scan results
    populateNetworkList(networks) {
        if (!this.elements.ssidList) return;
        
        this.elements.ssidList.innerHTML = '';
        this.elements.ssidList.disabled = false;
        
        if (networks.length === 0) {
            this.elements.ssidList.innerHTML = '<option value="">Aucun réseau trouvé</option>';
            return;
        }
        
        // Add placeholder
        const placeholder = document.createElement('option');
        placeholder.value = '';
        placeholder.textContent = 'Choisir un réseau...';
        this.elements.ssidList.appendChild(placeholder);
        
        // Sort by signal strength (RSSI, higher is better)
        networks.sort((a, b) => (b.rssi || -100) - (a.rssi || -100));
        
        // Add networks
        networks.forEach(net => {
            const opt = document.createElement('option');
            opt.value = net.ssid;
            const signal = this.rssiToSignal(net.rssi);
            const security = net.secure ? '🔒' : '🔓';
            opt.textContent = `${net.ssid} ${security} (${signal})`;
            this.elements.ssidList.appendChild(opt);
        });
    },
    
    // Convert RSSI to signal strength text
    rssiToSignal(rssi) {
        if (rssi >= -50) return 'Excellent';
        if (rssi >= -60) return 'Bon';
        if (rssi >= -70) return 'Moyen';
        if (rssi >= -80) return 'Faible';
        return 'Très faible';
    },
    
    // Update scan button state
    updateScanButton(scanning) {
        if (!this.elements.scanBtn) return;
        
        this.elements.scanBtn.disabled = scanning;
        this.elements.scanBtn.textContent = scanning ? 'Scan...' : 'Scan';
    },
    
    // Update name action button based on current state
    updateNameActionButton() {
        if (!this.elements.nameActionBtn || !this.elements.deviceName || !this.elements.saveNameBtn) return;
        
        const currentValue = this.elements.deviceName.value.trim();
        
        // Si la valeur actuelle est différente du nom chargé → bouton "Annuler"
        if (currentValue !== this.loadedName) {
            this.elements.nameActionBtn.textContent = 'Annuler';
            this.elements.nameActionBtn.style.display = 'inline-block';
            this.elements.saveNameBtn.style.display = 'inline-block';
        }
        // Si nom chargé != nom par défaut → bouton "Nom par défaut"
        else if (this.loadedName !== this.defaultName) {
            this.elements.nameActionBtn.textContent = 'Nom par défaut';
            this.elements.nameActionBtn.style.display = 'inline-block';
            this.elements.saveNameBtn.style.display = 'none';
        }
        // Sinon, aucun bouton
        else {
            this.elements.nameActionBtn.style.display = 'none';
            this.elements.saveNameBtn.style.display = 'none';
        }
    },
    
    // Handle deviceName input change
    onNameChange() {
        this.updateNameActionButton();
    },
    
    // Handle nameActionBtn click (Annuler ou Nom par défaut)
    onNameActionClick() {
        if (!this.elements.nameActionBtn || !this.elements.deviceName) return;
        
        const buttonText = this.elements.nameActionBtn.textContent;
        
        if (buttonText === 'Annuler') {
            // Remettre le nom chargé
            this.elements.deviceName.value = this.loadedName;
            this.updateNameActionButton();
        } else if (buttonText === 'Nom par défaut') {
            // Mettre le nom par défaut
            this.elements.deviceName.value = this.defaultName;
            this.updateNameActionButton();
        }
    },
    
    // Save device name
    saveName() {
        const name = this.elements.deviceName?.value?.trim();
        
        if (!name) {
            this.showStatus('Veuillez entrer un nom', 'error');
            return;
        }
        
        wsAPI.send({
            type: 'wifi_save_config',
            name: name
        });
        
        // Après sauvegarde, mettre à jour le nom chargé
        this.loadedName = name;
        this.updateNameActionButton();
    },
    
    // Save WiFi credentials
    saveWifi() {
        const ssid = this.elements.ssidList?.value;
        const password = this.elements.wifiPass?.value || '';
        
        if (!ssid) {
            this.showStatus('Veuillez sélectionner un réseau', 'error');
            return;
        }
        
        wsAPI.send({
            type: 'wifi_save_config',
            ssid: ssid,
            password: password
        });
    },
    
    // Reboot device
    reboot() {
        if (!confirm('Voulez-vous vraiment redémarrer le module ?')) return;
        
        this.showStatus('Redémarrage en cours...', 'info');
        wsAPI.send({ type: 'system_reboot' });
    },
    
    // Show status message
    showStatus(message, type = 'info') {
        if (this.elements.statusMsg) {
            this.elements.statusMsg.textContent = message;
            this.elements.statusMsg.className = `status-message status-${type}`;
            this.elements.statusMsg.style.display = 'block';
            
            // Auto-hide after 5 seconds for success/info
            if (type === 'success' || type === 'info') {
                setTimeout(() => {
                    if (this.elements.statusMsg) {
                        this.elements.statusMsg.style.display = 'none';
                    }
                }, 5000);
            }
        } else {
            console.log(`[Settings] ${type}: ${message}`);
        }
    }
};

// Initialize on page load
document.addEventListener('DOMContentLoaded', () => Settings.init());
