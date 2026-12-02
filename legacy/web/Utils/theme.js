(function(global) {
  'use strict';

  const STORAGE_KEY = 'prestatir_theme';
  
  function applyTheme(theme) {
    document.documentElement.setAttribute('data-theme', theme);
    const toggle = document.getElementById('themeToggle');
    if (toggle) {
      toggle.textContent = theme === 'dark' ? '☀️' : '🌙';
      toggle.title = theme === 'dark' ? 'Passer en mode clair' : 'Passer en mode sombre';
    }
  }
  
  function loadTheme() {
    const saved = localStorage.getItem(STORAGE_KEY);
    const theme = saved || 'dark';
    applyTheme(theme);
    return theme;
  }
  
  function toggleTheme() {
    const current = document.documentElement.getAttribute('data-theme') || 'dark';
    const next = current === 'dark' ? 'light' : 'dark';
    applyTheme(next);
    localStorage.setItem(STORAGE_KEY, next);

    if (typeof wsAPI !== 'undefined' && wsAPI.isConnected && wsAPI.isConnected()) {
      wsAPI.request('theme_set', { theme: next })
        .then(() => console.log('[Theme] Saved to NVS:', next))
        .catch(err => console.warn('[Theme] NVS save failed:', err));
    }
  }
  
  function syncFromNVS() {
    // Si un thème est déjà présent dans le localStorage,
    // on considère qu'il est la source de vérité côté front
    // et on évite une nouvelle lecture NVS pour gagner du temps.
    if (localStorage.getItem(STORAGE_KEY)) {
      return;
    }

    if (typeof wsAPI === 'undefined' || !wsAPI.request) {
      return;
    }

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
  
  function initToggleButton() {
    const toggle = document.getElementById('themeToggle');
    if (toggle) {
      toggle.addEventListener('click', toggleTheme);
    }
  }

  // Expose API
  global.ThemeManager = {
    load: loadTheme,
    apply: applyTheme,
    toggle: toggleTheme,
    syncFromNVS: syncFromNVS,
    initToggle: initToggleButton
  };

  // Initial apply from localStorage
  loadTheme();

  // Si un thème est déjà présent en localStorage, on ne fait plus
  // aucune tentative de lecture NVS pour cette session.
  if (!localStorage.getItem(STORAGE_KEY)) {
    // Try to sync from NVS when WebSocket is ready
    if (typeof wsAPI !== 'undefined') {
      if (wsAPI.isConnected && wsAPI.isConnected()) {
        syncFromNVS();
      } else if (wsAPI.on) {
        wsAPI.on('connect', () => {
          syncFromNVS();
        });
      }
    } else {
      // If wsAPI is not yet defined, wait for DOM and poll a bit
      const tryAttach = () => {
        if (typeof wsAPI !== 'undefined' && wsAPI.on) {
          if (wsAPI.isConnected && wsAPI.isConnected()) {
            syncFromNVS();
          } else {
            wsAPI.on('connect', () => syncFromNVS());
          }
          return;
        }
        setTimeout(tryAttach, 200);
      };
      if (document.readyState === 'complete' || document.readyState === 'interactive') {
        tryAttach();
      } else {
        document.addEventListener('DOMContentLoaded', tryAttach);
      }
    }
  }

})(window);
