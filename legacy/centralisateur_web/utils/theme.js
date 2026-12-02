/**
 * Theme Manager - Gestion du thème light/dark
 * Utilise localStorage pour chargement instantané + sync NVS pour persistance serveur
 */
(function(global) {
  'use strict';

  const STORAGE_KEY = 'prestatir_theme';
  
  // Appliquer le thème immédiatement (appelé au chargement de chaque page)
  function applyTheme(theme) {
    document.documentElement.setAttribute('data-theme', theme);
    // Mettre à jour l'icône du toggle si présent
    const toggle = document.getElementById('themeToggle');
    if (toggle) {
      toggle.textContent = theme === 'dark' ? '☀️' : '🌙';
      toggle.title = theme === 'dark' ? 'Passer en mode clair' : 'Passer en mode sombre';
    }
  }
  
  // Charger le thème depuis localStorage (instantané)
  function loadTheme() {
    const saved = localStorage.getItem(STORAGE_KEY);
    const theme = saved || 'dark';  // Dark par défaut
    applyTheme(theme);
    return theme;
  }
  
  // Toggle le thème et sauvegarder
  function toggleTheme() {
    const current = document.documentElement.getAttribute('data-theme') || 'dark';
    const next = current === 'dark' ? 'light' : 'dark';
    
    // Appliquer immédiatement
    applyTheme(next);
    
    // Sauvegarder en localStorage
    localStorage.setItem(STORAGE_KEY, next);
    
    // Sauvegarder sur le serveur (NVS) si WebSocket connecté
    if (typeof wsAPI !== 'undefined' && wsAPI.isConnected && wsAPI.isConnected()) {
      wsAPI.request('theme_set', { theme: next })
        .then(() => console.log('[Theme] Saved to NVS:', next))
        .catch(err => console.warn('[Theme] NVS save failed:', err));
    }
  }
  
  // Sync depuis NVS au premier chargement (si pas de localStorage)
  function syncFromNVS() {
    // Si déjà un thème en localStorage, pas besoin de sync
    if (localStorage.getItem(STORAGE_KEY)) {
      return;
    }
    
    // Sinon, récupérer depuis le serveur
    if (typeof wsAPI !== 'undefined' && wsAPI.request) {
      wsAPI.request('theme_get', {})
        .then(response => {
          if (response && response.data && response.data.theme) {
            const serverTheme = response.data.theme;
            localStorage.setItem(STORAGE_KEY, serverTheme);
            applyTheme(serverTheme);
            console.log('[Theme] Synced from NVS:', serverTheme);
          }
        })
        .catch(err => console.warn('[Theme] NVS sync failed:', err));
    }
  }
  
  // Initialiser le bouton toggle (uniquement sur index.html)
  function initToggleButton() {
    const toggle = document.getElementById('themeToggle');
    if (toggle) {
      toggle.addEventListener('click', toggleTheme);
    }
  }
  
  // Exposer les fonctions
  global.ThemeManager = {
    load: loadTheme,
    apply: applyTheme,
    toggle: toggleTheme,
    syncFromNVS: syncFromNVS,
    initToggle: initToggleButton
  };
  
  // Auto-load au chargement du script
  loadTheme();
  
})(window);
