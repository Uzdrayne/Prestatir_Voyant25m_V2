// ============================================================================
// NoSleep - Empêcher la mise en veille de l'écran
// ============================================================================

/**
 * Initialiser NoSleep pour empêcher la mise en veille pendant les parties
 */
class NoSleepManager {
    constructor() {
        this.noSleep = null;
        this.initialized = false;
        this.initAttempts = 0;
        this.maxAttempts = 50; // 5 secondes max
        this._init();
    }
    
    _init() {
        // Attendre que NoSleep soit chargé
        if (typeof NoSleep !== 'undefined') {
            this.noSleep = new NoSleep();
            this.initialized = true;
            console.log('[NoSleep] Initialisé');
            
            // Activer automatiquement au premier clic/touch
            this._enableOnInteraction();
        } else {
            this.initAttempts++;
            if (this.initAttempts < this.maxAttempts) {
                // Réessayer après 100ms
                setTimeout(() => this._init(), 100);
            } else {
                console.warn('[NoSleep] Bibliothèque non chargée après plusieurs tentatives');
            }
        }
    }
    
    _enableOnInteraction() {
        const enableOnce = () => {
            if (this.noSleep && !this.noSleep.isEnabled) {
                this.noSleep.enable()
                    .then(() => {
                        console.log('[NoSleep] Activé automatiquement');
                        // Retirer les listeners après activation
                        document.removeEventListener('click', enableOnce);
                        document.removeEventListener('touchstart', enableOnce);
                    })
                    .catch(err => console.warn('[NoSleep] Erreur activation:', err));
            }
        };
        
        document.addEventListener('click', enableOnce);
        document.addEventListener('touchstart', enableOnce);
    }
    
    /**
     * Activer manuellement NoSleep
     */
    enable() {
        if (this.noSleep && !this.noSleep.isEnabled) {
            return this.noSleep.enable();
        }
        return Promise.resolve();
    }
    
    /**
     * Désactiver manuellement NoSleep
     */
    disable() {
        if (this.noSleep && this.noSleep.isEnabled) {
            return this.noSleep.disable();
        }
        return Promise.resolve();
    }
    
    /**
     * Vérifier si NoSleep est actif
     */
    isEnabled() {
        return this.noSleep ? this.noSleep.isEnabled : false;
    }
}

// Créer une instance globale
window.noSleepManager = new NoSleepManager();