// disciplines.js - Sélection de la discipline optimisée pour le thème Prestatir
// Utilise directement WebSocketAPI (window.wsAPI) pour charger les disciplines

let disciplines = [];
let currentDisciplineId = 0;
let connectedDevicesCount = 0;

document.addEventListener('DOMContentLoaded', async () => {
    // Charger la discipline depuis localStorage
    const savedDisc = localStorage.getItem("discipline_id");
    if (savedDisc !== null) {
        currentDisciplineId = parseInt(savedDisc);
        console.log('[Disciplines] Discipline depuis localStorage:', currentDisciplineId);
    }
    
    // Attendre que WebSocketAPI soit disponible
    let attempts = 0;
    while (!window.wsAPI && attempts < 50) {
        await new Promise(resolve => setTimeout(resolve, 100));
        attempts++;
    }
    
    if (!window.wsAPI) {
        console.error('[Disciplines] WebSocketAPI non disponible après 5 secondes');
        return;
    }
    
    // Écouter les messages dashboard_state pour suivre les devices connectés
    window.wsAPI.on('dashboard_state', (data) => {
        if (data.counts && data.counts.connected !== undefined) {
            connectedDevicesCount = data.counts.connected;
            updateDevicesStatusBadge();
            updateLaunchButtonState();
        }
    });
    
    // Écouter aussi le heartbeat web (envoyé toutes les 2s) pour récupérer le count initial
    window.wsAPI.on('web_hb', (data) => {
        if (data.connectedDevices !== undefined) {
            connectedDevicesCount = data.connectedDevices;
            updateDevicesStatusBadge();
            updateLaunchButtonState();
        }
    });
    
    // Pas de callback sur cette page - on gère tout localement
    
    // Charger les disciplines via WebSocket
    await loadDisciplines();
    
    // Mettre à jour l'affichage
    updateCurrentDisciplineDisplay();
    
    // Initialiser les badges visuels
    updateDevicesStatusBadge();
    
    // Initialiser le bouton "Lancer la séance"
    setupLaunchButton();
});

async function loadDisciplines() {
    // Attendre que le WebSocket soit disponible et connecté
    if (!window.wsAPI) {
        console.error('[Disciplines] WebSocketAPI non disponible');
        return;
    }

    if (!window.wsAPI.isConnected()) {
        await new Promise(resolve => {
            window.wsAPI.on('connect', resolve);
        });
    }

    // Charger les disciplines via WebSocket
    try {
        const response = await window.wsAPI.request('get_disciplines_vl25m');
        if (response.success && response.data) {
            disciplines = response.data.disciplines || [];
            currentDisciplineId = response.data.activeDisciplineId ?? currentDisciplineId;
            console.log('[Disciplines] Disciplines chargées via WebSocket:', disciplines.length);
            console.log('[Disciplines] Discipline active:', currentDisciplineId);
        } else {
            console.error('[Disciplines] Erreur lors du chargement:', response.message);
        }
    } catch (error) {
        console.error('[Disciplines] Erreur WebSocket:', error);
    }
    
    renderDisciplines();
    updateCurrentDisciplineDisplay();
}

function renderDisciplines() {
    const list = document.getElementById('disciplines-list');
    list.innerHTML = '';
    
    if (disciplines.length === 0) {
        list.innerHTML = '<div style="color:var(--color-text-muted)">Aucune discipline disponible</div>';
        return;
    }
    
    disciplines.forEach((disc, index) => {
        const isActive = disc.id === currentDisciplineId;
        const isCustom = (index === disciplines.length - 1); // Dernière = discipline perso
        
        const card = document.createElement('div');
        card.className = `discipline-card ${isActive ? 'active' : ''}`;
        
        // Afficher la description ou les paramètres pour la discipline perso
        let description = '';
        if (isCustom) {
            description = `Personnalisé : ${disc.tempsRouge/1000}s Rouge, ${disc.tempsVert/1000}s Vert, ${disc.repetitions} rep`;
        } else {
            description = disc.description || `${disc.tempsRouge/1000}s Rouge, ${disc.tempsVert/1000}s Vert, ${disc.repetitions} répétition(s)`;
        }
        
        card.innerHTML = `
        <h3>${disc.name}${isCustom ? ' ⚙️' : ''}</h3>
        <p class="discipline-description">${description}</p>
        ${isCustom ? '<button class="btn btn-secondary" style="margin-top:8px" onclick="event.stopPropagation(); window.location.href=\'ConfigPerso_VL25m.html\'">Configurer</button>' : ''}
        `;

        card.onclick = () => selectDiscipline(disc.id, index);
        list.appendChild(card);
    });
}

async function selectDiscipline(id, index) {
    if (id === currentDisciplineId) return; // Déjà actif
    
    // Sélection de la discipline (standard ou perso) - pas de redirection automatique
    try {
        // Envoyer la commande via WebSocket directement
        //window.wsAPI.send({ cmd: 'discipline', id: id });
        
        // Sauvegarder dans localStorage pour l'UI
        localStorage.setItem("discipline_id", id);
        
        currentDisciplineId = id;
        renderDisciplines();
        updateCurrentDisciplineDisplay();
        
    } catch (error) {
        console.error('[Disciplines] Erreur:', error);
    }
}

function updateCurrentDisciplineDisplay() {
    const el = document.getElementById('currentDiscipline');
    const current = disciplines.find(d => d.id === currentDisciplineId);
    el.textContent = current ? current.name : "Non définie";
}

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

// Mettre à jour l'état visuel du bouton "Lancer la séance"
function updateLaunchButtonState() {
    const button = document.getElementById('launchButton');
    if (!button) return;
    
    if (connectedDevicesCount === 0) {
        button.disabled = true;
        button.style.opacity = '0.5';
        button.style.cursor = 'not-allowed';
        button.title = 'Aucun périphérique connecté';
    } else {
        button.disabled = false;
        button.style.opacity = '1';
        button.style.cursor = 'pointer';
        button.title = `Lancer avec ${connectedDevicesCount} périphérique(s)`;
    }
}

// Gestion du bouton "Lancer la séance"
function setupLaunchButton() {
    const button = document.getElementById('launchButton');
    if (!button) return;
    
    // Initialiser l'état visuel
    updateLaunchButtonState();
    
    button.addEventListener('click', async () => {
        // Vérifier qu'au moins un device est connecté
        if (connectedDevicesCount === 0) {
            alert('Veuillez connecter au moins un périphérique avant de lancer une partie.');
            return;
        }
        
        // Vérifier si c'est une discipline personnalisée
        const currentIndex = disciplines.findIndex(d => d.id === currentDisciplineId);
        const isCustom = (currentIndex === disciplines.length - 1);
        
        // Sauvegarder la discipline dans la NVS avant de lancer
        try {
            const response = await window.wsAPI.request('save_discipline_vl25m', { id: currentDisciplineId });
            if (response.success) {
                console.log('[Disciplines] Discipline sauvegardée dans NVS:', currentDisciplineId);
            } else {
                console.error('[Disciplines] Erreur sauvegarde NVS:', response.message);
            }
        } catch (error) {
            console.error('[Disciplines] Erreur sauvegarde NVS:', error);
            // Continuer quand même, l'état est déjà dans GameEngine
        }
        
        // Lancer  le jeu 
        window.location.href = 'Game_VL25m.html';

    });
}