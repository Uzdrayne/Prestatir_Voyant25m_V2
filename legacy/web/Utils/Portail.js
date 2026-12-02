// ============================================================
// PORTAIL.JS - Page d'accueil du portail captif
// ============================================================

// Détection du navigateur captif Android
function isCaptivePortalBrowser() {
    const ua = navigator.userAgent.toLowerCase();
    
    // Détection Android sans Chrome standard
    const isAndroid = ua.includes('android');
    const hasChrome = ua.includes('chrome') && !ua.includes('wv'); // wv = WebView
    const hasSafari = ua.includes('safari') && !ua.includes('chrome');
    
    // Détecteurs spécifiques
    const isCaptiveNetworkSupport = ua.includes('captivenetworksupport');
    const isCaptivePortal = ua.includes('captiveportal');
    
    // Si c'est Android sans navigateur complet, ou avec détecteurs spécifiques
    if (isCaptiveNetworkSupport || isCaptivePortal) {
        return true;
    }
    
    // Android sans Chrome ni Safari = probablement portail captif
    if (isAndroid && !hasChrome && !hasSafari) {
        return true;
    }
    
    return false;
}

// Fonction pour obtenir l'IP réelle du serveur
function getServerIP() {
    // En mode AP, l'ESP32 a toujours l'IP 192.168.4.1
    // En mode STA, on la récupère depuis l'API
    
    // D'abord essayer de la récupérer depuis le DOM si déjà chargée
    const ipElement = document.getElementById('deviceIP');
    if (ipElement && ipElement.textContent && ipElement.textContent.match(/^\d+\.\d+\.\d+\.\d+$/)) {
        return ipElement.textContent;
    }
    
    // Sinon, par défaut en mode AP
    return '192.168.4.1';
}


// Continuer dans ce navigateur (naviguer vers index via IP)
function ContinueInThisBrowser() {
    const ip = getServerIP();
    const url = `http://${ip}/index.html`;
    window.location.href = url;
}

// Copier du texte dans le presse-papiers (compatible HTTP + Android)
function copyToClipboard(text) {
    // Méthode 1 : API Clipboard (HTTPS uniquement)
    if (navigator.clipboard && window.isSecureContext) {
        return navigator.clipboard.writeText(text).then(() => true).catch(() => false);
    }
    
    // Méthode 2 : Fallback execCommand (fonctionne en HTTP + Android)
    try {
        const textarea = document.createElement('textarea');
        textarea.value = text;
        textarea.style.position = 'fixed';
        textarea.style.left = '-9999px';
        textarea.style.top = '-9999px';
        textarea.style.opacity = '0';
        document.body.appendChild(textarea);
        textarea.focus();
        textarea.select();
        const ok = document.execCommand('copy');
        document.body.removeChild(textarea);
        return Promise.resolve(ok);
    } catch (e) {
        return Promise.resolve(false);
    }
}

// Ouvrir l'application dans un vrai navigateur
function openInBrowser() {
    const ip = getServerIP();
    const url = `http://${ip}/index.html`;
    
    // Copier l'URL dans le presse-papiers
    copyToClipboard(url);
    
    // Sur desktop, tenter window.open
    const ua = navigator.userAgent.toLowerCase();
    if (!ua.includes('android') && !/iphone|ipad|ipod/.test(ua)) {
        const opened = window.open(url, '_blank');
        if (opened) return;
    }
    
    // Mobile (Android/iOS) : le WebView captif bloque les navigations
    // -> Afficher les instructions avec l'URL copiée
    showInstructions(ip);
}

// Copier l'URL dans le presse-papiers
function copyURL() {
    const ip = getServerIP();
    const url = `http://${ip}/index.html`;
    
    copyToClipboard(url).then((ok) => {
        if (ok) {
            showMessage('✅ Adresse copiée !', 'Fermez cette fenêtre et ouvrez Chrome pour coller l\'adresse.');
        } else {
            prompt('Copiez cette adresse dans votre navigateur :', url);
        }
    });
}

// Afficher des instructions détaillées
function showInstructions(ip) {
    const url = `http://${ip}/index.html`;
    
    const instructionsDiv = document.createElement('div');
    instructionsDiv.style.cssText = `
        position: fixed;
        top: 0;
        left: 0;
        right: 0;
        bottom: 0;
        background: var(--color-bg-page);
        color: var(--color-text);
        padding: 20px;
        z-index: 10000;
        display: flex;
        flex-direction: column;
        justify-content: center;
        align-items: center;
        text-align: center;
        overflow-y: auto;
    `;
    
    instructionsDiv.innerHTML = `
        <div style="max-width: 400px; width: 100%;">
            <h2 style="margin-bottom: 20px; font-size: 24px;">📱 Ouvrir dans Chrome</h2>
            
            <div style="background: var(--color-surface-alt); padding: 20px; border-radius: 10px; margin-bottom: 20px;">
                <p style="font-size: 16px; margin-bottom: 15px;"><strong>Étapes à suivre :</strong></p>
                <ol style="text-align: left; line-height: 2; font-size: 15px; padding-left: 20px;">
                    <li>Fermez cette fenêtre</li>
                    <li>Ouvrez <strong>Chrome</strong> ou <strong>Firefox</strong></li>
                    <li>Tapez cette adresse :</li>
                </ol>
                <div style="background: #fff; color: #000; padding: 15px; border-radius: 8px; margin: 15px 0; font-family: monospace; font-size: 18px; font-weight: bold; word-break: break-all;">
                    ${url}
                </div>
                <p style="font-size: 13px; color: var(--color-muted); margin-top: 10px;">
                    ✅ Adresse copiée dans le presse-papiers
                </p>
            </div>
            
            <button onclick="this.parentElement.parentElement.remove()" 
                    style="background: var(--color-primary); color: var(--color-text); border: none; padding: 15px 40px; border-radius: 8px; font-size: 16px; cursor: pointer; box-shadow: 0 4px 15px var(--color-primary-light-border);">
                ✓ J'ai compris
            </button>
        </div>
    `;
    
    document.body.appendChild(instructionsDiv);
}

// Afficher un message temporaire
function showMessage(title, message) {
    const alertDiv = document.createElement('div');
    alertDiv.style.cssText = `
        position: fixed;
        top: 50%;
        left: 50%;
        transform: translate(-50%, -50%);
        background: var(--color-bg-app);
        color: var(--color-text);
        padding: 20px 30px;
        border-radius: 10px;
        z-index: 9999;
        text-align: center;
        box-shadow: 0 10px 40px var(--overlay-bg);
    `;
    alertDiv.innerHTML = `<strong>${title}</strong><br><span style="font-size: 14px;">${message}</span>`;
    
    document.body.appendChild(alertDiv);
    
    setTimeout(() => {
        alertDiv.remove();
    }, 3000);
}

// Charger les informations du système depuis le heartbeat WebSocket
async function loadDeviceInfo() {
    // Attendre que le WebSocket soit disponible
    if (!window.wsAPI) {
        console.warn('[Portail] WebSocketAPI non disponible, fallback valeurs par défaut');
        setDefaultDeviceInfo();
        return;
    }
    
    // Attendre la connexion WebSocket
    if (!window.wsAPI.isConnected()) {
        await new Promise((resolve) => {
            const timeout = setTimeout(() => {
                console.warn('[Portail] Timeout connexion WebSocket');
                resolve();
            }, 3000);
            
            window.wsAPI.on('connect', () => {
                clearTimeout(timeout);
                resolve();
            });
        });
    }
    
    // S'abonner au heartbeat pour recevoir les infos système
    window.wsAPI.on('web_hb', (data) => {
        if (data.sysinfo) {
            const info = data.sysinfo;
            
            // Mettre à jour les informations affichées
            document.getElementById('deviceName').textContent = info.name || 'Voyant_XXXX';
            document.getElementById('deviceVersion').textContent = info.version || '1.0';
            document.getElementById('versionFooter').textContent = 'v' + (info.version || '1.0');
            
            // IMPORTANT : Afficher l'IP réelle du serveur
            if (info.ip) {
                document.getElementById('deviceIP').textContent = info.ip;
            } else {
                // Fallback en mode AP
                document.getElementById('deviceIP').textContent = '192.168.4.1';
            }
            
            console.log('[Portail] Infos système chargées depuis heartbeat:', info);
        }
    });
    
    // Si pas de heartbeat reçu après 2 secondes, utiliser les valeurs par défaut
    setTimeout(() => {
        const deviceName = document.getElementById('deviceName').textContent;
        if (!deviceName || deviceName === '') {
            console.warn('[Portail] Aucun heartbeat reçu, fallback valeurs par défaut');
            setDefaultDeviceInfo();
        }
    }, 2000);
}

function setDefaultDeviceInfo() {
    document.getElementById('deviceName').textContent = 'Voyant_XXXX';
    document.getElementById('deviceVersion').textContent = '1.0';
    document.getElementById('versionFooter').textContent = 'v1.0';
    document.getElementById('deviceIP').textContent = '192.168.4.1';
}

// Initialisation au chargement de la page
document.addEventListener('DOMContentLoaded', function() {
    // Détecter si on est dans un navigateur captif
    const isCaptive = isCaptivePortalBrowser();
    
    console.log('Navigateur captif détecté:', isCaptive);
    console.log('User-Agent:', navigator.userAgent);
    
    if (isCaptive) {
        // Afficher l'avertissement et les options
        document.getElementById('captiveWarning').classList.remove('hidden');
        document.getElementById('browserOptions').classList.remove('hidden');
    }
    
    // Charger les infos du système
    loadDeviceInfo();
});