
// -------------------------------------------------------------
//  Game_VL25m.js — liaison UI ↔ GameEngine (client WebSocket vers ESP32)
// -------------------------------------------------------------

import {
    GameEngine_init,
    GameEngine_start,
    GameEngine_stop,
    GameEngine_skip,
    GameEngine_reset,
    GameEngine_launch,
    GameEngine_setDiscipline,
    GameEngine_getDisciplines,
    GameEngine_getState,
    GameEngine_setCallbacks,
    GameEngine_isConnected,
    GameState
} from "./GameEngine_VL25m.js";


//  UTIL : formatage du chrono restant
function formatTime(ms) {
    if (ms < 0) ms = 0;

    const totalSeconds = Math.floor(ms / 1000);
    const centi = Math.floor((ms % 1000) / 10); // 0–99

    const sStr = String(totalSeconds).padStart(2, "0");
    const cStr = String(centi).padStart(2, "0");

    return `${sStr}:${cStr}`;
}




//  RÉFÉRENCES UI
const timerEl = document.getElementById("timer");
const TitreDiscipline = document.getElementById("TitreDiscipline");
const startBtn = document.getElementById("mainButton");
const roundHeader = document.getElementById("roundHeader");
const statusBox = document.getElementById("statusBox");

// Indicateur de connexion (optionnel)
let connectionStatus = document.getElementById("connectionStatus");

// État actuel du bouton
let currentButtonMode = "start"; // "start", "stop", "newgame"

// Compteur de devices connectés
let connectedDevicesCount = 0;

// Stockage des valeurs rep pour affichage dans onStateChange
let currentRep = 0;
let currentTotalRep = 1;

// NoSleep pour empêcher la veille de l'écran
let noSleep = null;

// Mettre à jour visuellement le badge de devices connectés
function updateDevicesStatusBadge() {
    const badge = document.getElementById('devicesStatusBadge');
    const countEl = document.getElementById('devicesCount');
    
    if (!badge || !countEl) return;
    
    countEl.textContent = connectedDevicesCount;
    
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

// Mettre à jour l'état visuel du bouton Start (sauf si en mode stop/skip/newgame)
function updateStartButtonState() {
    if (currentButtonMode !== 'start') return; // Ne modifier que si en mode START
    
    if (connectedDevicesCount === 0) {
        startBtn.style.opacity = '0.5';
        startBtn.style.cursor = 'not-allowed';
        startBtn.title = 'Aucun périphérique connecté';
    } else {
        startBtn.style.opacity = '1';
        startBtn.style.cursor = 'pointer';
        startBtn.title = `Lancer avec ${connectedDevicesCount} périphérique(s)`;
    }
}


// -------------------------------------------------------------
//  CALLBACKS venant du moteur de jeu
// -------------------------------------------------------------

GameEngine_setCallbacks({

    onStateChange: (state) => {
        console.log("[UI] Nouvel état :", state);

        // Changer les couleurs du timer/statusBox selon l'état
        switch (state) {
            case GameState.ReloadTime: // Temps de rechargement
                timerEl.className = "timer-display timer-active color-brand";
                statusBox.className = "status-indicator status-active color-brand";
                statusBox.textContent = "Temps de chargement";
                updateButton("skip");
                break;

            case GameState.Rouge: // Rouge
                timerEl.className = "timer-display timer-active color-error";
                statusBox.className = "status-indicator status-active color-error";
                statusBox.textContent = "Attention";
                updateButton("stop");
                break;

            case GameState.Vert: // Vert
                timerEl.className = "timer-display timer-active color-success";
                statusBox.className = "status-indicator status-active color-success";
                statusBox.textContent = "Tirer";
                updateButton("stop");
                break;

            case GameState.PauseEntreReps: // Pause entre répétitions
                timerEl.className = "timer-display color-muted";
                statusBox.className = "status-indicator color-muted";
                statusBox.textContent = "Pause...";
                updateButton("stop");
                break;

            case GameState.Finish: // Fini
                timerEl.className = "timer-display color-muted";
                statusBox.className = "status-indicator color-muted";
                statusBox.textContent = "Fin du tir";
                roundHeader.textContent = `Fin : ${currentRep}/${currentTotalRep}`;
                updateButton("newgame");
                break;

            default:
                // État d'attente (IDLE) - afficher le temps de rechargement
                timerEl.className = "timer-display color-brand";
                statusBox.className = "status-indicator color-brand";
                statusBox.textContent = "Prêt pour le signal ?";
                updateButton("start");
                break;
        }
    },

    onWaitingSync: (waiting) => {
        // Afficher en jaune quand on attend le point de sync (surcharge onStateChange)
        if (waiting) {
            timerEl.className = "timer-display timer-active color-warning";
            statusBox.className = "status-indicator status-active color-warning";
            statusBox.textContent = "Synchronisation...";
        }
        // Si waiting = false, on laisse la couleur définie par onStateChange
    },


    onChrono: (msLeft, state) => {
        // Afficher le chrono dans tous les états (y compris WaitStart)
        timerEl.textContent = formatTime(msLeft);
    },


    onLed: (ledState) => {
        // ledState = { green:{on,pwm}, red:{on,pwm} }
        console.log("[LED UI]", ledState);
        // Ici tu peux afficher une icône LED verte/rouge dans l'UI si tu veux
    },

    onRepChange: (rep, totalRep) => {
        // Stocker les valeurs pour utilisation dans onStateChange
        currentRep = rep;
        currentTotalRep = totalRep;
        // Afficher "Rep X/Y" - toujours afficher même si 0 ou 1 répétition
        roundHeader.textContent = `Rep ${rep}/${totalRep}`;
    },

    onConnectionChange: (connected) => {
        console.log("[UI] Connexion:", connected);
        // Note: le statut de connexion est géré par connectionStatus.js
        // Ne pas modifier connectionStatus ici car ça écrase le DOM
        startBtn.disabled = !connected;
    },

    onError: (msg) => {
        console.error("[UI] Erreur:", msg);
    }
});


// -------------------------------------------------------------
//  GESTION DU BOUTON START/STOP/NOUVELLE PARTIE
// -------------------------------------------------------------
function updateButton(mode) {
    currentButtonMode = mode;
    startBtn.className = "btn btn-main"; // Reset aux classes de base
    
    switch (mode) {
        case "skip":
            startBtn.textContent = "⏭️ Passer";
            startBtn.classList.add("color-warning");
            startBtn.style.opacity = '1';
            startBtn.style.cursor = 'pointer';
            startBtn.title = 'Passer cette phase';
            break;
        case "stop":
            startBtn.textContent = "⏹️ Stop";
            startBtn.classList.add("color-error");
            startBtn.style.opacity = '1';
            startBtn.style.cursor = 'pointer';
            startBtn.title = 'Arrêter la partie';
            break;
        case "newgame":
            startBtn.textContent = "🔄 Recommencer";
            startBtn.classList.add("color-brand");
            startBtn.style.opacity = '1';
            startBtn.style.cursor = 'pointer';
            startBtn.title = 'Commencer une nouvelle partie';
            break;
        default: // "start"
            startBtn.textContent = "▶️ Start";
            startBtn.classList.add("color-brand");
            updateStartButtonState(); // Appliquer l'état selon devices connectés
            break;
    }
}

startBtn.onclick = async () => {
    switch (currentButtonMode) {
        case "skip":
            console.log("[UI] SKIP demandé");
            GameEngine_skip();
            break;
        case "stop":
            console.log("[UI] STOP demandé");
            GameEngine_stop();
            break;
        case "newgame":
            console.log("[UI] NOUVELLE PARTIE demandée");
            GameEngine_reset();
            break;
        default:
            // Vérifier qu'au moins un device est connecté avant de lancer
            if (connectedDevicesCount === 0) {
                alert('Impossible de lancer la partie : aucun périphérique connecté.\nVeuillez connecter au moins un périphérique.');
                return;
            }
            console.log("[UI] LAUNCH demandé (synchronisation voyants)");
            const success = await GameEngine_launch(500);  // Délai 500ms pour synchronisation
            if (!success) {
                alert('Échec du lancement de la partie.\nVérifiez que des périphériques sont connectés.');
            }
            break;
    }
};


// -------------------------------------------------------------
//  Fonction exportée pour arrêter le jeu
export function stopGame() {
    console.log("[UI] STOP demandé");
    GameEngine_stop();
}


// -------------------------------------------------------------
//  INITIALISATION AU DEMARRAGE
// -------------------------------------------------------------
async function init() {
    // Attendre que WebSocketAPI soit disponible (peut prendre un moment au chargement)
    let attempts = 0;
    while (!window.wsAPI && attempts < 50) {
        await new Promise(resolve => setTimeout(resolve, 100));
        attempts++;
    }
    
    if (!window.wsAPI) {
        console.error('[UI] WebSocketAPI non disponible après 5 secondes');
        return;
    }
    
    // Écouter les messages dashboard_state pour suivre les devices connectés
    window.wsAPI.on('dashboard_state', (data) => {
        if (data.counts && data.counts.connected !== undefined) {
            connectedDevicesCount = data.counts.connected;
            updateDevicesStatusBadge();
            updateStartButtonState();
        }
    });
    
    // Écouter aussi le heartbeat web (envoyé toutes les 2s) pour récupérer le count initial
    window.wsAPI.on('web_hb', (data) => {
        if (data.connectedDevices !== undefined) {
            connectedDevicesCount = data.connectedDevices;
            updateDevicesStatusBadge();
            updateStartButtonState();
        }
    });
    
    // Initialiser les badges visuels
    updateDevicesStatusBadge();
    updateStartButtonState();
    
    // Initialiser le GameEngine (charge disciplines + connecte WebSocket)
    await GameEngine_init();
    
    // IMPORTANT : Reset systématique au chargement de la page pour s'assurer
    // qu'on démarre toujours à l'état 0 (WaitStart)
    console.log('[UI] Reset automatique au chargement de la page Game');
    GameEngine_reset();
    
    // Attendre un peu pour recevoir l'état initial du serveur
    setTimeout(() => {
        const state = GameEngine_getState();
        if (state.discipline) {
            TitreDiscipline.textContent = state.discipline;
            console.log('[UI] Discipline chargée depuis serveur:', state.discipline);
        }
    }, 100);
}

// Démarrer l'initialisation
init();

// -------------------------------------------------------------
//  GESTION DE LA SORTIE DE PAGE
// -------------------------------------------------------------
// Lorsqu'on quitte la page Game, on envoie un RESET pour arrêter toute partie en cours
window.addEventListener('beforeunload', () => {
    console.log('[UI] Page Game en cours de fermeture - envoi RESET');
    GameEngine_reset();
});

// Alternative pour détecter les changements de visibilité (changement d'onglet, etc.)
document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
        console.log('[UI] Page Game cachée - envoi RESET');
        GameEngine_reset();
    }
});


// -------------------------------------------------------------
//  EXEMPLE : récupération des disciplines + menu auto (facultatif)
// -------------------------------------------------------------
export function initDisciplineSelector() {

    const disc = GameEngine_getDisciplines();

    const menu = document.getElementById("discipline-select");
    if (!menu) return;

    menu.innerHTML = "";

    disc.forEach((d, id) => {
        const opt = document.createElement("option");
        opt.value = id;
        opt.textContent = d.name;
        menu.appendChild(opt);
    });

    menu.onchange = () => {
        const id = parseInt(menu.value);
        GameEngine_setDiscipline(id);
    };
}
