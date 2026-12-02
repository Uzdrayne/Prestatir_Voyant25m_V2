// ConfigPersoGame.js - Configuration de la partie personnalisée
// Utilise WebSocket pour charger et sauvegarder la configuration

// --- ÉLÉMENTS DU DOM ---
const tempsRouge = document.getElementById("tempsRouge");
const tempsRougeValue = document.getElementById("tempsRougeValue");
const tempsVert = document.getElementById("tempsVert");
const tempsVertValue = document.getElementById("tempsVertValue");
const repetitions = document.getElementById("repetitions");
const repetitionsValue = document.getElementById("repetitionsValue");
const validateBtn = document.getElementById("perso-validate");

// --- AFFICHAGE DES VALEURS ---
function render() {
    tempsRougeValue.textContent = tempsRouge.value + 's';
    tempsVertValue.textContent = tempsVert.value + 's';
    repetitionsValue.textContent = repetitions.value;
}

// Fonction pour les boutons + et - (appelée depuis le HTML)
window.stepSlider = function(id, step) {
    const el = document.getElementById(id);
    const newVal = parseInt(el.value) + step;
    
    // Bornage des valeurs
    if (newVal >= parseInt(el.min) && newVal <= parseInt(el.max)) {
        el.value = newVal;
        render();
    }
};

// --- INITIALISATION DES ÉCOUTEURS ---
[tempsRouge, tempsVert, repetitions].forEach(el => {
    el.addEventListener("input", render);
});

// --- CHARGEMENT DE LA CONFIGURATION ---
async function loadConfig() {
    // Attendre que le WebSocket soit disponible
    if (!window.wsAPI) {
        console.error('[ConfigPerso] WebSocketAPI non disponible');
        return;
    }
    
    // Attendre la connexion WebSocket
    if (!window.wsAPI.isConnected()) {
        await new Promise(resolve => {
            window.wsAPI.on('connect', resolve);
        });
    }
    
    try {
        // Charger toutes les disciplines via WebSocket
        const response = await window.wsAPI.request('get_disciplines_vl25m');
        
        if (response.success && response.data && response.data.disciplines) {
            const disciplines = response.data.disciplines;
            // La discipline custom est la dernière
            const customDisc = disciplines[disciplines.length - 1];
            
            if (customDisc) {
                // Les temps sont en ms côté serveur, on les convertit en secondes
                tempsRouge.value = Math.round(customDisc.tempsRouge / 1000);
                tempsVert.value = Math.round(customDisc.tempsVert / 1000);
                repetitions.value = customDisc.repetitions;
                
                render();
                console.log('[ConfigPerso] Configuration chargée via WebSocket:', customDisc);
            }
        } else {
            console.error('[ConfigPerso] Erreur chargement:', response.message);
            loadFromLocalStorage();
        }
    } catch (error) {
        console.error('[ConfigPerso] Erreur WebSocket:', error);
        loadFromLocalStorage();
    }
}

// Fallback localStorage
function loadFromLocalStorage() {
    console.warn('[ConfigPerso] Fallback localStorage');
    const saved = JSON.parse(localStorage.getItem("customDiscipline") || "{}");
    if (saved.tempsRouge != null) tempsRouge.value = saved.tempsRouge;
    if (saved.tempsVert != null) tempsVert.value = saved.tempsVert;
    if (saved.repetitions != null) repetitions.value = saved.repetitions;
    render();
}

// --- VALIDATION ET SAUVEGARDE ---
validateBtn.addEventListener("click", async () => {
    const config = {
        tempsRouge: Number(tempsRouge.value),     // En secondes pour localStorage
        tempsVert: Number(tempsVert.value),
        repetitions: Number(repetitions.value)
    };

    // Sauvegarde locale (en secondes)
    localStorage.setItem("customDiscipline", JSON.stringify(config));

    // Envoyer au serveur via WebSocket (convertir en ms)
    const configApi = {
        tempsRouge: config.tempsRouge * 1000,
        tempsVert: config.tempsVert * 1000,
        repetitions: config.repetitions
    };

    try {
        const response = await window.wsAPI.request('set_custom_discipline_vl25m', configApi);
        if (response.success) {
            console.log('[ConfigPerso] Configuration sauvegardée via WebSocket');
        } else {
            console.error('[ConfigPerso] Erreur sauvegarde:', response.message);
        }
    } catch (error) {
        console.error('[ConfigPerso] Erreur WebSocket:', error);
    }

    // Redirection vers la page des disciplines pour voir la config mise à jour
    window.location.href = "disciplines.html";
});

// Charger la configuration au démarrage
render();
loadConfig();
