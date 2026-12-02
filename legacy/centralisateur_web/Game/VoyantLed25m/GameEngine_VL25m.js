// -------------------------------------------------------------
//  GameEngine_VL25m.js — Module de communication WebSocket
//  pour le mode centralisateur (VoyantLed 25m)
// -------------------------------------------------------------

/**
 * États possibles du jeu (synchronisés avec GameEngine_VL25m.cpp)
 */
export const GameState = {
    WaitStart: 0,      // Attente du START
    ReloadTime: 1,     // Temps de rechargement (préparation)
    Rouge: 2,          // Phase rouge (attention)
    Vert: 3,           // Phase verte (tirer)
    PauseEntreReps: 4, // Pause entre répétitions  
    Finish: 5          // Fin du tir
};

// Callbacks enregistrés par l'UI
let _callbacks = {
    onStateChange: null,
    onChrono: null,
    onLed: null,
    onRepChange: null,
    onConnectionChange: null,
    onError: null,
    onLaunchStatus: null,      // Pour le statut PREPARING/READY/FAILED
    onSyncStatus: null,         // Pour les badges de synchronisation
    onWaitingSync: null         // Pour afficher le timer en jaune avant le sync
};

// État interne
let _state = {
    gameState: GameState.WaitStart,
    discipline: null,
    disciplines: [],
    phaseTime: 0,           // Durée totale de la phase actuelle (ms)
    phaseStartTime: 0,      // Timestamp local quand la phase a commencé (Date.now())
    rep: 0,
    totalRep: 1,
    connected: false,
    launchState: 'idle'        // idle, preparing, ready, starting, failed
};

// Timer pour le chrono fluide (30fps = 33ms)
let _chronoTimer = null;

/**
 * Démarre le timer du chrono côté client pour un affichage fluide
 */
function _startChronoTimer() {
    _stopChronoTimer();
    _chronoTimer = setInterval(() => {
        const elapsed = Date.now() - _state.phaseStartTime;
        const remaining = Math.max(0, _state.phaseTime - elapsed);
        _notify('onChrono', remaining, _state.gameState);
    }, 33); // 30fps
}

/**
 * Arrête le timer du chrono
 */
function _stopChronoTimer() {
    if (_chronoTimer) {
        clearInterval(_chronoTimer);
        _chronoTimer = null;
    }
}

// Référence au WebSocket API
let _wsAPI = null;

/**
 * Définir les callbacks de l'UI
 */
export function GameEngine_setCallbacks(callbacks) {
    _callbacks = { ..._callbacks, ...callbacks };
}

/**
 * Initialiser le GameEngine (connexion WebSocket + chargement disciplines)
 */
export async function GameEngine_init() {
    console.log('[GameEngine_VL25m] Initialisation...');
    
    // Attendre que wsAPI soit disponible
    let attempts = 0;
    while (!window.wsAPI && attempts < 50) {
        await new Promise(resolve => setTimeout(resolve, 100));
        attempts++;
    }
    
    if (!window.wsAPI) {
        console.error('[GameEngine_VL25m] WebSocketAPI non disponible');
        _notify('onError', 'WebSocket non disponible');
        return false;
    }
    
    _wsAPI = window.wsAPI;
    
    // Enregistrer les handlers pour les messages du serveur
    _registerMessageHandlers();
    
    // Attendre la connexion si pas encore connecté
    if (!_wsAPI.isConnected()) {
        await new Promise(resolve => {
            _wsAPI.on('connect', () => {
                _state.connected = true;
                _notify('onConnectionChange', true);
                resolve();
            });
        });
    } else {
        _state.connected = true;
        _notify('onConnectionChange', true);
    }
    
    // Charger les disciplines
    await _loadDisciplines();
    
    console.log('[GameEngine_VL25m] Initialisé avec', _state.disciplines.length, 'disciplines');
    return true;
}

/**
 * Enregistrer les handlers pour les messages reçus du serveur
 */
function _registerMessageHandlers() {
    // Statut complet du jeu (message groupé optimisé)
    _wsAPI.on('game_status_vl25m', (data) => {
        // Met à jour tous les états en un seul message
        _state.gameState = data.state;
        _state.discipline = data.discipline;
        _state.phaseTime = data.phaseTime;
        _state.phaseStartTime = Date.now() - data.phaseElapsed; // Recalculer le début de phase
        _state.rep = data.rep;
        _state.totalRep = data.totalRep;
        
        // Notifier l'état en premier (définir couleur de base)
        _notify('onStateChange', data.state);
        _notify('onRepChange', data.rep, data.totalRep);
        _notify('onLed', { ledR: data.ledR, ledG: data.ledG });
        
        // PUIS notifier l'attente du sync (surcharge la couleur si nécessaire)
        _notify('onWaitingSync', data.waitingSync || false);
        
        // Gérer le chrono après avoir défini les couleurs
        if (data.state !== 0 && data.state !== 5) { // pas IDLE ni FINISH
            _startChronoTimer();
        } else {
            _stopChronoTimer();
            // En IDLE ou FINISH, afficher la valeur reçue du serveur
            _notify('onChrono', data.phaseTime || 0, data.state);
        }
    });
    
    // État du jeu (messages individuels - rétrocompatibilité)
    _wsAPI.on('game_state_vl25m', (data) => {
        console.log('[GameEngine_VL25m] État reçu:', data);
        _state.gameState = data.state;
        _state.discipline = data.discipline;
        _notify('onStateChange', data.state);
    });
    
    // Mise à jour du chrono
    _wsAPI.on('game_chrono_vl25m', (data) => {
        _state.chrono = data.ms;
        _notify('onChrono', data.ms, _state.gameState);
    });
    
    // Commande LED (pour rétroaction visuelle)
    _wsAPI.on('game_led_vl25m', (data) => {
        _notify('onLed', data);
    });
    
    // Changement de répétition
    _wsAPI.on('game_rep_vl25m', (data) => {
        _state.rep = data.rep;
        _state.totalRep = data.total;
        _notify('onRepChange', data.rep, data.total);
    });
    
    // Statut du lancement (PREPARING, READY, FAILED)
    _wsAPI.on('launch_status_vl25m', (data) => {
        console.log('[GameEngine_VL25m] Launch status:', data);
        _state.launchState = data.state;
        _notify('onLaunchStatus', data);
        
        // Si tous les devices sont synchronisés et prêts
        if (data.state === 'ready') {
            console.log('[GameEngine_VL25m] Tous les devices sont prêts');
        } else if (data.state === 'failed') {
            _notify('onError', data.message || 'Échec de synchronisation');
        }
    });
    
    // Status de synchronisation (pour badges UI)
    _wsAPI.on('sync_status_vl25m', (data) => {
        _notify('onSyncStatus', data);
    });
    
    // Gestion de la déconnexion
    _wsAPI.on('disconnect', () => {
        _state.connected = false;
        _stopChronoTimer(); // Arrêter le timer du chrono
        _notify('onConnectionChange', false);
    });
    
    _wsAPI.on('connect', () => {
        _state.connected = true;
        _notify('onConnectionChange', true);
    });
}

/**
 * Charger les disciplines depuis le serveur
 */
async function _loadDisciplines() {
    try {
        const response = await _wsAPI.request('get_disciplines_vl25m');
        if (response.success && response.data) {
            _state.disciplines = response.data.disciplines || [];
            const activeId = response.data.activeDisciplineId;
            const disc = _state.disciplines.find(d => d.id === activeId);
            if (disc) {
                _state.discipline = disc.name;
            }
        }
    } catch (error) {
        console.error('[GameEngine_VL25m] Erreur chargement disciplines:', error);
    }
}

/**
 * Démarrer le jeu
 */
export function GameEngine_start() {
    if (!_state.connected) {
        _notify('onError', 'Non connecté');
        return;
    }
    console.log('[GameEngine_VL25m] START');
    _wsAPI.send({ type: 'game_start_vl25m' });
}

/**
 * Arrêter le jeu
 */
export function GameEngine_stop() {
    if (!_state.connected) return;
    console.log('[GameEngine_VL25m] STOP');
    _wsAPI.send({ type: 'game_stop_vl25m' });
}

/**
 * Passer la phase actuelle (skip)
 */
export function GameEngine_skip() {
    if (!_state.connected) return;
    console.log('[GameEngine_VL25m] SKIP');
    _wsAPI.send({ type: 'game_skip_vl25m' });
}

/**
 * Réinitialiser le jeu
 */
export function GameEngine_reset() {
    if (!_state.connected) return;
    console.log('[GameEngine_VL25m] RESET');
    _wsAPI.send({ type: 'game_reset_vl25m' });
}

/**
 * Lancer la partie (déclenche la synchronisation des devices)
 * @param {number} delayMs - Délai avant démarrage effectif (ms)
 */
export async function GameEngine_launch(delayMs = 500) {
    if (!_state.connected) {
        _notify('onError', 'Non connecté');
        return false;
    }
    
    console.log('[GameEngine_VL25m] LAUNCH avec délai:', delayMs);
    
    try {
        const response = await _wsAPI.request('game_launch_vl25m', { delay: delayMs });
        return response.success;
    } catch (error) {
        console.error('[GameEngine_VL25m] Erreur launch:', error);
        _notify('onError', error.message);
        return false;
    }
}

/**
 * Définir la discipline active
 * @param {number} id - ID de la discipline
 */
export function GameEngine_setDiscipline(id) {
    if (!_state.connected) return;
    console.log('[GameEngine_VL25m] Set discipline:', id);
    _wsAPI.send({ type: 'set_discipline_vl25m', id: id });
    
    const disc = _state.disciplines.find(d => d.id === id);
    if (disc) {
        _state.discipline = disc.name;
    }
}

/**
 * Obtenir la liste des disciplines
 */
export function GameEngine_getDisciplines() {
    return _state.disciplines;
}

/**
 * Obtenir l'état actuel
 */
export function GameEngine_getState() {
    return {
        gameState: _state.gameState,
        discipline: _state.discipline,
        chrono: _state.chrono,
        rep: _state.rep,
        totalRep: _state.totalRep,
        connected: _state.connected,
        launchState: _state.launchState
    };
}

/**
 * Vérifier si connecté
 */
export function GameEngine_isConnected() {
    return _state.connected;
}

// -------------------------------------------------------------
//  HELPERS INTERNES
// -------------------------------------------------------------

/**
 * Notifier l'UI via les callbacks
 */
function _notify(callbackName, ...args) {
    if (_callbacks[callbackName]) {
        try {
            _callbacks[callbackName](...args);
        } catch (error) {
            console.error(`[GameEngine_VL25m] Erreur callback ${callbackName}:`, error);
        }
    }
}
