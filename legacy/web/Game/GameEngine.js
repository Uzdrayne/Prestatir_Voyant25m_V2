/********************************************************************
 *  GAME ENGINE - Client WebSocket pour Voyant25m V2
 *  
 *  Ce module gere la communication WebSocket avec l'ESP32.
 *  Toute la logique du jeu est maintenant cote serveur (ESP32).
 *  Ce fichier ne fait que :
 *    - Se connecter au WebSocket
 *    - Recevoir l'etat du jeu et notifier l'UI
 *    - Envoyer les commandes (start, stop, discipline)
 ********************************************************************/

// ---------- Configuration ----------
// La connexion WebSocket est gérée par WebSocketAPI.js (window.wsAPI)

// Variables pour l'interpolation locale du chrono
let localChronoStart = 0;      // Timestamp local quand on a reçu le dernier chrono
let localChronoValue = 0;      // Valeur du chrono reçu (temps écoulé)
let localPhaseTime = 0;        // Durée totale de la phase
let chronoAnimationId = null;  // ID de requestAnimationFrame
let isChronoRunning = false;   // Le chrono tourne-t-il ?
let firstMessageReceived = false;  // Premier message reçu ?

// Etat local (copie de l'etat serveur)
let gameState = {
    state: 'WaitStart',
    stateId: 0,
    chrono: 0,
    phaseTime: 0,
    rep: 1,
    totalRep: 1,
    ledR: 0,
    ledG: 0,
    discipline: '',
    disciplineId: 0
};

// Liste des disciplines (chargee depuis l'API)
let disciplines = [];

// ---------- Callbacks UI ----------
let uiCallbacks = {
    onStateChange: (state) => {},
    onChrono: (msLeft) => {},
    onLed: (obj) => {},
    onDisciplineChange: (disc) => {},
    onRepChange: (rep, totalRep) => {},
    onConnectionChange: (connected) => {},
    onCentralModeChange: (isCentral) => {},
    onError: (msg) => {}
};

/**
 * Definit les callbacks pour l'UI
 */
export function GameEngine_setCallbacks(cbs) {
    uiCallbacks = { ...uiCallbacks, ...cbs };
}

// ---------- WebSocket Helpers ----------

/**
 * Vérifie si le WebSocket est connecté
 */
function isConnected() {
    return window.wsAPI && window.wsAPI.isConnected();
}

/**
 * Traite un message du serveur
 */
function handleServerMessage(data) {
    // Filtrer les messages système (heartbeat, réponses)
    if (data.type === 'web_hb' || data.type === 'web_hb_ack' || data.type === 'response') {
        return;
    }
    
    // Mise a jour de l'etat local
    if (data.state !== undefined) {
        const prevStateId = gameState.stateId;
        const prevDisciplineId = gameState.disciplineId;
        const isFirstMessage = !firstMessageReceived;
        firstMessageReceived = true;
        
        gameState = { ...gameState, ...data };
        
        // Notifier le changement de mode centralisateur
        if (data.centralMode !== undefined) {
            uiCallbacks.onCentralModeChange(data.centralMode);
        }
        
        // Notifier l'UI du changement d'etat (ou au premier message)
        if (data.stateId !== prevStateId || isFirstMessage) {
            uiCallbacks.onStateChange(data.stateId);
        }
        
        // Mettre à jour le chrono local avec correction depuis le serveur
        localChronoValue = data.chrono || 0;
        localPhaseTime = data.phaseTime || 0;
        localChronoStart = performance.now();
        
        // Démarrer/arrêter l'animation du chrono selon l'état
        const activeStates = [1, 2, 3, 4]; // ReloadTime, Rouge, Vert, PauseEntreReps
        if (activeStates.includes(data.stateId)) {
            startChronoAnimation();
        } else {
            stopChronoAnimation();
            // Afficher le chrono une dernière fois
            let timeLeft;
            if (data.stateId === 0) {
                // WaitStart : afficher le temps de la phase à venir (phaseTime)
                timeLeft = localPhaseTime;
            } else {
                // Autres états : afficher le temps restant
                timeLeft = localPhaseTime - localChronoValue;
            }
            uiCallbacks.onChrono(timeLeft > 0 ? timeLeft : 0, data.stateId);
        }
        
        // Notifier les répétitions (sauf en état Finish où onStateChange gère l'affichage)
        if (data.rep !== undefined && data.stateId !== 5) {
            uiCallbacks.onRepChange(data.rep, data.totalRep);
        }
        
        // Notifier la discipline (au premier message OU si changement)
        // Au premier message, notifier seulement si la discipline a vraiment changé
        if (data.disciplineId !== undefined) {
            const shouldNotify = !isFirstMessage || (data.disciplineId !== prevDisciplineId);
            if (shouldNotify && data.disciplineId !== prevDisciplineId) {
                const disc = disciplines[data.disciplineId] || { name: data.discipline };
                uiCallbacks.onDisciplineChange(disc);
            }
        }
    }
}

/**
 * Démarre l'animation fluide du chrono (60fps)
 */
function startChronoAnimation() {
    if (isChronoRunning) return;
    isChronoRunning = true;
    
    function animate() {
        if (!isChronoRunning) return;
        
        // Calculer le temps écoulé localement depuis la dernière mise à jour
        const elapsed = performance.now() - localChronoStart;
        const currentChrono = localChronoValue + elapsed;
        const timeLeft = localPhaseTime - currentChrono;
        
        // Notifier l'UI avec l'état actuel
        uiCallbacks.onChrono(timeLeft > 0 ? timeLeft : 0, gameState.stateId);
        
        // Continuer l'animation
        chronoAnimationId = requestAnimationFrame(animate);
    }
    
    chronoAnimationId = requestAnimationFrame(animate);
}

/**
 * Arrête l'animation du chrono
 */
function stopChronoAnimation() {
    isChronoRunning = false;
    if (chronoAnimationId) {
        cancelAnimationFrame(chronoAnimationId);
        chronoAnimationId = null;
    }
}

/**
 * Envoie une commande au serveur
 */
function sendCommand(cmd) {
    if (!isConnected()) {
        console.warn('[GameEngine] Non connecte, commande ignoree:', cmd);
        uiCallbacks.onError('Non connecte au serveur');
        return false;
    }
    
    console.log('[GameEngine] Commande envoyee:', cmd);
    return window.wsAPI.send(cmd);
}

// ---------- API Publique ----------

/**
 * Initialise le GameEngine et charge les disciplines
 * @returns {Promise} Promesse résolue quand le WebSocket est connecté
 */
export async function GameEngine_init() {
    console.log('[GameEngine] Initialisation...');
    
    // Attendre que le WebSocket soit disponible et connecté
    if (!window.wsAPI) {
        console.error('[GameEngine] WebSocketAPI non disponible');
        return;
    }
    
    if (!window.wsAPI.isConnected()) {
        await new Promise(resolve => {
            window.wsAPI.on('connect', resolve);
        });
    }
    
    // Charger les disciplines via WebSocket
    try {
        const response = await window.wsAPI.request('get_disciplines');
        if (response.success && response.data && response.data.disciplines) {
            disciplines = response.data.disciplines;
            console.log('[GameEngine] Disciplines chargees:', disciplines.length);
        } else {
            throw new Error('Invalid response from get_disciplines');
        }
    } catch (e) {
        console.error('[GameEngine] Erreur chargement disciplines:', e);
        // Utiliser des disciplines par defaut
        disciplines = [
            { id: 0, name: "Precision 300s", tempsRouge: 7000, tempsVert: 300000, repetitions: 1 },
            { id: 1, name: "Duel 3/7", tempsRouge: 7000, tempsVert: 3000, repetitions: 5 },
            { id: 2, name: "Standard 150s", tempsRouge: 7000, tempsVert: 150000, repetitions: 1 },
            { id: 3, name: "Standard 20s", tempsRouge: 7000, tempsVert: 20000, repetitions: 1 },
            { id: 4, name: "Standard 10s", tempsRouge: 7000, tempsVert: 10000, repetitions: 1 },
            { id: 5, name: "VO 8s", tempsRouge: 7000, tempsVert: 8000, repetitions: 5 },
            { id: 6, name: "VO 6s", tempsRouge: 7000, tempsVert: 6000, repetitions: 5 },
            { id: 7, name: "VO 4s", tempsRouge: 7000, tempsVert: 4000, repetitions: 5 },
            { id: 8, name: "Partie perso.", tempsRouge: 3000, tempsVert: 3000, repetitions: 3 }
        ];
    }
    
    // S'abonner aux événements WebSocket (géré par WebSocketAPI.js)
    window.wsAPI.on('connect', () => {
        console.log('[GameEngine] WebSocket connecté');
        uiCallbacks.onConnectionChange(true);
    });
    
    window.wsAPI.on('disconnect', () => {
        console.log('[GameEngine] WebSocket déconnecté');
        uiCallbacks.onConnectionChange(false);
    });
    
    window.wsAPI.on('message', (data) => {
        handleServerMessage(data);
    });
    
    // Si pas encore connecté, attendre la connexion
    if (!isConnected()) {
        return new Promise((resolve) => {
            const onConnect = () => {
                window.wsAPI.off('connect', onConnect);
                console.log('[GameEngine] Prêt');
                resolve();
            };
            window.wsAPI.on('connect', onConnect);
            
            // Timeout après 5 secondes (continuer quand même)
            setTimeout(() => {
                window.wsAPI.off('connect', onConnect);
                if (!isConnected()) {
                    console.warn('[GameEngine] Timeout connexion WebSocket');
                }
                resolve();
            }, 5000);
        });
    }
    
    console.log('[GameEngine] Prêt');
}

/**
 * Demarre le jeu
 */
export function GameEngine_start() {
    console.log('[GameEngine] START');
    sendCommand({ cmd: 'start' });
}

/**
 * Arrete le jeu
 */
export function GameEngine_stop() {
    console.log('[GameEngine] STOP');
    sendCommand({ cmd: 'stop' });
}

/**
 * Passe le temps de rechargement (skip)
 */
export function GameEngine_skip() {
    console.log('[GameEngine] SKIP');
    sendCommand({ cmd: 'skip' });
}

/**
 * Remet le jeu en attente (WaitStart)
 */
export function GameEngine_reset() {
    console.log('[GameEngine] RESET');
    sendCommand({ cmd: 'reset' });
}

/**
 * Selectionne une discipline
 * @param {number} id - ID de la discipline
 */
export function GameEngine_setDiscipline(id) {
    console.log('[GameEngine] Discipline:', id);
    sendCommand({ cmd: 'discipline', id: id });
    
    // Ne PAS notifier localement - attendre la réponse du serveur
    // pour avoir un flux cohérent et éviter les doubles notifications
}

/**
 * Retourne la liste des disciplines
 */
export function GameEngine_getDisciplines() {
    return disciplines;
}

/**
 * Retourne l'etat actuel du jeu
 */
export function GameEngine_getState() {
    return gameState;
}

/**
 * Retourne l'ID de l'etat actuel
 */
export function GameEngine_getStateId() {
    return gameState.stateId;
}

/**
 * Verifie si le WebSocket est connecte
 */
export function GameEngine_isConnected() {
    return isConnected();
}

/**
 * Configure les options de la discipline personnalisee
 */
export function GameEngine_setCustomOptions(tempsRouge, tempsVert, repetitions) {
    console.log('[GameEngine] Custom options:', { tempsRouge, tempsVert, repetitions });
    sendCommand({ 
        cmd: 'options', 
        tempsRouge, 
        tempsVert, 
        repetitions 
    });
}

// Etats du jeu (pour compatibilite avec l'ancienne API)
export const GameState = {
    WaitStart: 0,
    ReloadTime: 1,
    Rouge: 2,
    Vert: 3,
    PauseEntreReps: 4,
    Finish: 5
};
