// Dashboard system info updater
let activeMode = '';
let connectedDevicesCount = 0;

wsAPI.on('web_hb', (data) => {
    if (data.sysinfo) {
        document.getElementById('serverName').textContent = data.sysinfo.name;
        document.getElementById('ipAddr').textContent = data.sysinfo.ip;
        document.getElementById('macAddr').textContent = data.sysinfo.mac;
        document.getElementById('verNum').textContent = data.sysinfo.version;
        document.getElementById('wifiMode').textContent = data.sysinfo.mode;
        
        // Format uptime as 00h:00m:00s
        const uptimeSec = data.sysinfo.uptime;
        const hours = Math.floor(uptimeSec / 3600);
        const minutes = Math.floor((uptimeSec % 3600) / 60);
        const seconds = uptimeSec % 60;
        const h = String(hours).padStart(2, '0');
        const m = String(minutes).padStart(2, '0');
        const s = String(seconds).padStart(2, '0');
        document.getElementById('uptime').textContent = `${h}h:${m}m:${s}s`;
    }
    
    // Store activeMode from heartbeat (fallback)
    if (data.activeMode !== undefined) {
        activeMode = data.activeMode;
        updateHardwareTypeBadge();
    }
    
    // Update connected devices count from heartbeat
    if (data.connectedDevices !== undefined) {
        connectedDevicesCount = data.connectedDevices;
        updateDevicesBadgeStyle();
    }
});

// Listen for dashboard_state to track connected devices and active hardware type
wsAPI.on('dashboard_state', (data) => {
    if (data.counts && data.counts.connected !== undefined) {
        connectedDevicesCount = data.counts.connected;
        updateDevicesBadgeStyle();
    }
    if (data.activeHardwareType !== undefined) {
        activeMode = data.activeHardwareType;
        updateHardwareTypeBadge();
    }
});

function updateDevicesBadgeStyle() {
    const devEl = document.getElementById('devicesCount');
    const badge = document.getElementById('devicesStatusBadge');
    if (devEl) devEl.textContent = connectedDevicesCount;
    if (badge) {
        if (connectedDevicesCount > 0) {
            badge.style.background = 'var(--color-success-bg)';
            badge.style.color = 'var(--color-success-bright)';
            badge.style.borderColor = 'var(--color-success-border)';
        } else {
            badge.style.background = 'var(--color-surface-alt)';
            badge.style.color = 'var(--color-text-muted)';
            badge.style.borderColor = 'var(--color-border)';
        }
    }
}

function updateHardwareTypeBadge() {
    const hwEl = document.getElementById('hardwareType');
    const hwBadge = document.getElementById('hardwareTypeBadge');
    if (hwEl) hwEl.textContent = activeMode || 'None';
    if (hwBadge) {
        if (activeMode && activeMode.length > 0) {
            hwBadge.style.background = 'var(--color-primary-light-bg)';
            hwBadge.style.color = 'var(--color-primary)';
            hwBadge.style.borderColor = 'var(--color-primary-light-border)';
        } else {
            hwBadge.style.background = 'var(--color-surface-alt)';
            hwBadge.style.color = 'var(--color-text-muted)';
            hwBadge.style.borderColor = 'var(--color-border)';
        }
    }
}

// Add click handler for Game button
document.addEventListener('DOMContentLoaded', () => {
    //const gameBtn = document.querySelector('a[href="Game.html"]');
    const gameBtn = document.getElementById('gameBtn'); 
    if (gameBtn) {
        gameBtn.addEventListener('click', (e) => {
            e.preventDefault();
            
            // Check if at least 1 device is connected
            if (connectedDevicesCount === 0) {
                alert('Veuillez vous connecter à au moins un périphérique avant d\'accéder au jeu.');
                return;
            }
            
            // Check activeMode and redirect to appropriate page
            if (!activeMode || activeMode === '') {
                alert('Aucun type de matériel actif détecté. Veuillez approuver un périphérique d\'abord.');
                return;
            }
            
            // Redirect based on hardware type
            switch (activeMode) {
                case 'VoyantLed25m':
                    window.location.href = 'disciplines_VL25m.html';
                    break;
                case 'CibleVitesse10m':
                    window.location.href = 'GameCibleVitesse10m.html';
                    break;
                case 'Default':
                    alert('Le type de matériel "Default" ne supporte pas le mode jeu.');
                    break;
                default:
                    alert(`Type de matériel inconnu: ${activeMode}`);
                    break;
            }
        });
    }
});