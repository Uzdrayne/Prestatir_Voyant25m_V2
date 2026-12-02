// --- ÉLÉMENTS DU DOM ---
const reloadTime      = document.getElementById("reloadTime");
const reloadTimeValue = document.getElementById("reloadTimeValue");

const greenLevel      = document.getElementById("greenLevel");
const greenLevelValue = document.getElementById("greenLevelValue");
const greenEnabled    = document.getElementById("greenEnabled");

const redLevel        = document.getElementById("redLevel");
const redLevelValue   = document.getElementById("redLevelValue");
const redEnabled      = document.getElementById("redEnabled");

const validateBtn     = document.getElementById("opt-validate");

// --- HELPERS D'AFFICHAGE & CONVERSION ---
function render() {
  reloadTimeValue.textContent = reloadTime.value + 's';
  greenLevelValue.textContent = greenLevel.value + '%';
  redLevelValue.textContent   = redLevel.value + '%';
}

function pwmToPercent(pwm) { return Math.round(pwm / 2.55); }
function percentToPwm(pct) { return Math.round(pct * 2.55); }

// Fonction pour les boutons + et - (Appelée depuis le HTML)
window.stepSlider = function(id, step) {
  const el = document.getElementById(id);
  const newVal = parseInt(el.value) + step;
  
  // Bornage des valeurs
  if (newVal >= el.min && newVal <= el.max) {
    el.value = newVal;
    // On déclenche manuellement l'événement 'input' pour mettre à jour les LEDs et le texte
    el.dispatchEvent(new Event('input'));
  }
};

// --- LOGIQUE LED (Live Update) ---
let redUpdateTimeout = null;
let greenUpdateTimeout = null;

function updateRedLed() {
  if (redUpdateTimeout) clearTimeout(redUpdateTimeout);
  
  redUpdateTimeout = setTimeout(() => {
    if (redEnabled.checked) {
      // Switch ON : envoyer la valeur du slider
      const red = percentToPwm(Number(redLevel.value));
      console.log(`[LED] Envoi Rouge via WebSocket: ${red}`);
      
      if (window.wsAPI && window.wsAPI.isConnected()) {
        window.wsAPI.send({ type: 'set_led', red: red });
      } else {
        console.warn('[LED] WebSocket non connecté');
      }
    } else {
      // Switch OFF : éteindre la LED (envoyer 0)
      console.log('[LED] Rouge désactivé, extinction LED');
      if (window.wsAPI && window.wsAPI.isConnected()) {
        window.wsAPI.send({ type: 'set_led', red: 0 });
      } else {
        console.warn('[LED] WebSocket non connecté');
      }
    }
  }, 50);
}

function updateGreenLed() {
  if (greenUpdateTimeout) clearTimeout(greenUpdateTimeout);
  
  greenUpdateTimeout = setTimeout(() => {
    if (greenEnabled.checked) {
      // Switch ON : envoyer la valeur du slider
      const green = percentToPwm(Number(greenLevel.value));
      console.log(`[LED] Envoi Vert via WebSocket: ${green}`);
      
      if (window.wsAPI && window.wsAPI.isConnected()) {
        window.wsAPI.send({ type: 'set_led', green: green });
      } else {
        console.warn('[LED] WebSocket non connecté');
      }
    } else {
      // Switch OFF : éteindre la LED (envoyer 0)
      console.log('[LED] Vert désactivé, extinction LED');
      if (window.wsAPI && window.wsAPI.isConnected()) {
        window.wsAPI.send({ type: 'set_led', green: 0 });
      } else {
        console.warn('[LED] WebSocket non connecté');
      }
    }
  }, 50);
}

// --- INITIALISATION DES ÉCOUTEURS ---
// Slider reloadTime met seulement à jour l'affichage
reloadTime.addEventListener("input", render);

// Slider rouge + switch rouge
redLevel.addEventListener("input", () => {
  render();
  updateRedLed();
});

redEnabled.addEventListener("change", updateRedLed);

// Slider vert + switch vert
greenLevel.addEventListener("input", () => {
  render();
  updateGreenLed();
});

greenEnabled.addEventListener("change", updateGreenLed);

// --- CHARGEMENT & SAUVEGARDE ---
async function loadOptions() {
  // Attendre que le WebSocket soit disponible
  if (!window.wsAPI) {
    console.error('[Options] WebSocketAPI non disponible');
    loadFromLocalStorage();
    return;
  }
  
  // Attendre la connexion WebSocket
  if (!window.wsAPI.isConnected()) {
    await new Promise(resolve => {
      window.wsAPI.on('connect', resolve);
    });
  }
  
  try {
    const response = await window.wsAPI.request('get_options');
    
    if (response.success && response.data) {
      const saved = response.data;
      if (saved.reloadTime != null) reloadTime.value = saved.reloadTime;
      if (saved.greenLevel != null) greenLevel.value = pwmToPercent(saved.greenLevel);
      if (saved.redLevel != null) redLevel.value = pwmToPercent(saved.redLevel);
      
      render();
      console.log('[Options] Configuration charg\u00e9e via WebSocket:', saved);
    } else {
      console.error('[Options] Erreur chargement:', response.message);
      loadFromLocalStorage();
    }
  } catch (error) {
    console.error('[Options] Erreur WebSocket:', error);
    loadFromLocalStorage();
  }
}

function loadFromLocalStorage() {
  console.warn('[Options] Utilisation localStorage (Fallback)');
  const saved = JSON.parse(localStorage.getItem("options.v1") || "{}");
  if (saved.reloadTime != null) reloadTime.value = saved.reloadTime;
  if (saved.greenLevel != null) greenLevel.value = saved.greenLevel;
  if (saved.redLevel != null) redLevel.value = saved.redLevel;
  render();
}

// Action finale (Bouton Valider)
validateBtn.addEventListener("click", async () => {
  const optionsLocal = {
    reloadTime: Number(reloadTime.value),
    greenLevel: Number(greenLevel.value),
    redLevel:   Number(redLevel.value),
  };

  const optionsApi = {
    reloadTime: Number(reloadTime.value),
    greenLevel: percentToPwm(Number(greenLevel.value)),
    redLevel:   percentToPwm(Number(redLevel.value)),
  };

  localStorage.setItem("options.v1", JSON.stringify(optionsLocal));

  try {
    // Sauvegarder les options via WebSocket
    const response = await window.wsAPI.request('set_options', optionsApi);
    if (response.success) {
      console.log('[Options] Configuration sauvegardée via WebSocket');
    } else {
      console.error('[Options] Erreur sauvegarde:', response.message);
    }
    
    // Éteindre les LEDs avant de partir
    await window.wsAPI.request('set_led', { red: 0, green: 0 });

    window.location.href = 'Dashboard.html'; // Retour au dashboard
  } catch (e) {
    alert("Erreur lors de la sauvegarde.");
    console.error(e);
  }
});

// Initialisation au chargement
document.addEventListener('DOMContentLoaded', async () => {
  // Attendre que le WebSocket soit disponible
  if (!window.wsAPI) {
    console.error('[Options] WebSocketAPI non disponible');
    return;
  }
  
  // Attendre la connexion WebSocket
  if (!window.wsAPI.isConnected()) {
    await new Promise(resolve => {
      window.wsAPI.on('connect', resolve);
    });
  }
  
  // Éteindre les LEDs par sécurité au début
  try {
    await window.wsAPI.request('set_led', { red: 0, green: 0 });
  } catch (error) {
    console.warn('[Options] Erreur extinction LED initiale:', error);
  }
  
  loadOptions();
});