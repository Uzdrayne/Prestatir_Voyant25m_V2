// Dashboard system info updater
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
});
