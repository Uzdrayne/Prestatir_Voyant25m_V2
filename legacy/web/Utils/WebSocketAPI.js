/**
 * WebSocketAPI.js
 * Gestion centralisée de la connexion WebSocket avec le serveur ESP32
 * Inclut l'indicateur visuel de statut de connexion
 */

class WebSocketAPI {
    constructor() {
        this.ws = null;
        this.connected = false;
        this.reconnectTimer = null;
        this.reconnectDelay = 1000;
        this.maxReconnectDelay = 30000;
        
        // Heartbeat
        this.heartbeatInterval = null;
        this.heartbeatSeq = 0;
        this.heartbeatTimeout = 10000;
        this.lastHeartbeatTime = 0;
        
        // Requêtes en attente
        this.requestId = 0;
        this.pendingRequests = new Map();
        
        // Event listeners
        this.eventListeners = new Map();
        
        // UI Elements
        this.badgeEl = null;
        this.overlayEl = null;
        
        // Initialiser l'UI
        this._initUI();
        
        // Auto-connect
        this.connect();
    }
    
    /**
     * Initialiser l'UI du statut de connexion
     */
    _initUI() {
        if (document.readyState === 'loading') {
            document.addEventListener('DOMContentLoaded', () => this._createUI());
        } else {
            this._createUI();
        }
    }
    
    /**
     * Créer les éléments UI
     */
    _createUI() {
        // Badge de statut
        this.badgeEl = document.createElement('div');
        this.badgeEl.id = 'connectionStatusBadge';
        this.badgeEl.textContent = 'Connexion...';
        this.badgeEl.className = 'status-offline';
        document.body.appendChild(this.badgeEl);
        
        // Overlay de déconnexion
        this.overlayEl = document.createElement('div');
        this.overlayEl.id = 'connectionStatusOverlay';
        this.overlayEl.style.display = 'block';
        document.body.appendChild(this.overlayEl);

        // Badge batterie
        this.batteryEl = document.createElement('div');
        this.batteryEl.id = 'batteryStatusBadge';
        this.batteryEl.textContent = '🔋 --';
        this.batteryEl.className = 'status-battery';
        document.body.appendChild(this.batteryEl);

        // Mettre à jour l'UI immédiatement après création pour refléter l'état actuel
        this._updateUI();
    }
    
    /**
     * Mettre à jour l'UI
     */
    _updateUI() {
        if (!this.badgeEl) return;
        
        if (this.connected) {
            this.badgeEl.textContent = 'Connexion OK';
            this.badgeEl.className = 'status-online';
            this.overlayEl.style.display = 'none';
            this.badgeEl.style.opacity = '1';
        } else {
            this.badgeEl.textContent = 'Lien Perdu';
            this.badgeEl.className = 'status-offline';
            this.overlayEl.style.display = 'block';
        }
    }
    
    /**
     * Établir la connexion WebSocket
     */
    connect() {
        if (this.ws) {
            this.ws.close();
        }
        
        const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
        const wsUrl = `${protocol}//${window.location.host}/ws`;
        
        console.log('[WebSocketAPI] Connecting to:', wsUrl);
        
        this.ws = new WebSocket(wsUrl);
        
        this.ws.onopen = () => {
            console.log('[WebSocketAPI] Connected');
            this.connected = true;
            this.reconnectDelay = 2000;
            this._startHeartbeat();
            this._updateUI();
            this._emit('connect');
        };
        
        this.ws.onclose = () => {
            console.log('[WebSocketAPI] Disconnected');
            this.connected = false;
            this._stopHeartbeat();
            this._updateUI();
            this._emit('disconnect');
            this._scheduleReconnect();
        };
        
        this.ws.onerror = (error) => {
            console.error('[WebSocketAPI] Error:', error);
            this._emit('error', error);
        };
        
        this.ws.onmessage = (event) => {
            try {
                const data = JSON.parse(event.data);
                this._handleMessage(data);
            } catch (error) {
                console.error('[WebSocketAPI] Parse error:', error);
            }
        };
    }
    
    /**
     * Planifier une reconnexion
     */
    _scheduleReconnect() {
        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
        }
        
        console.log(`[WebSocketAPI] Reconnecting in ${this.reconnectDelay}ms`);
        
        this.reconnectTimer = setTimeout(() => {
            this.connect();
            this.reconnectDelay = Math.min(this.reconnectDelay * 1.5, this.maxReconnectDelay);
        }, this.reconnectDelay);
    }
    
    /**
     * Démarrer le heartbeat
     */
    _startHeartbeat() {
        this._stopHeartbeat();
        this.heartbeatInterval = setInterval(() => {
            this._sendHeartbeat();
        }, 2000);
    }
    
    /**
     * Arrêter le heartbeat
     */
    _stopHeartbeat() {
        if (this.heartbeatInterval) {
            clearInterval(this.heartbeatInterval);
            this.heartbeatInterval = null;
        }
    }
    
    /**
     * Envoyer un heartbeat
     */
    _sendHeartbeat() {
        // Le serveur envoie web_hb, on répond avec web_hb_ack
        // Pas besoin d'envoyer nous-même le heartbeat initial
    }
    
    /**
     * Traiter les messages reçus
     */
    _handleMessage(data) {
        const { type } = data;
        
        // Navigation forcée depuis le serveur (fonctionne sur toutes les pages)
        if (type === 'navigate' && data.url) {
            console.log('[WebSocketAPI] Navigation forcée vers:', data.url);
            window.location.href = data.url;
            return;
        }
        
        // Heartbeat du serveur
        if (type === 'web_hb') {
            this._handleHeartbeat(data);
            return;
        }
        
        // Réponse à une requête
        if (type === 'response') {
            // Check for pending request with matching request_id
            if (data.request_id !== undefined && data.request_id >= 0) {
                const pending = this.pendingRequests.get(data.request_id);
                if (pending) {
                    clearTimeout(pending.timeout);
                    this.pendingRequests.delete(data.request_id);
                    
                    if (data.success) {
                        pending.resolve(data);
                    } else {
                        pending.reject(new Error(data.message || 'Request failed'));
                    }
                    return;
                }
            }
            
            // No pending request - emit the request_type as event
            // This allows send() without request() to receive responses
            if (data.request_type) {
                this._emit(data.request_type, data);
            }
            this._emit('response', data);
            this._emit('message', data);
            return;
        }
        
        // Événements broadcast
        // Pour les messages de type "event", on émet aussi le nom de l'événement
        if (type === 'event' && data.event) {
            this._emit(data.event, data);
        }
        this._emit(type, data);
        this._emit('message', data);
    }
    
    /**
     * Traiter le heartbeat serveur
     */
    _handleHeartbeat(data) {
        const { seq, ts, sysinfo } = data;
        this.lastHeartbeatTime = Date.now();
        
        //console.log('[WebSocketAPI] Heartbeat received:', data);
        
        // Récupérer et afficher le pourcentage batterie
        if (sysinfo && sysinfo.batpct !== undefined) {
            this._updateBatteryBadge(sysinfo.batpct);
        }
        
        // Répondre au heartbeat
        const ack = {
            type: 'web_hb_ack',
            seq: seq,
            ts_client: Math.floor(performance.now()),
            ts_server: ts
        };
        
        this.send(ack);
        this._emit('web_hb', data);
    }
    
    /**
     * Mettre à jour le badge batterie
     */
    _updateBatteryBadge(percent) {
        if (!this.batteryEl) return;
        
        this.batteryEl.textContent = `🔋 ${percent}%`;
        
        // Couleurs selon le niveau
        if (percent >= 50) {
            this.batteryEl.className = 'status-battery status-battery-good';
        } else if (percent >= 20) {
            this.batteryEl.className = 'status-battery status-battery-warning';
        } else {
            this.batteryEl.className = 'status-battery status-battery-critical';
        }
    }
    
    /**
     * Envoyer un message
     */
    send(message) {
        if (!this.connected || !this.ws || this.ws.readyState !== WebSocket.OPEN) {
            console.warn('[WebSocketAPI] Cannot send, not connected');
            return false;
        }
        
        this.ws.send(JSON.stringify(message));
        return true;
    }
    
    /**
     * Envoyer une requête avec attente de réponse
     */
    request(type, data = {}, timeout = 5000) {
        return new Promise((resolve, reject) => {
            if (!this.connected) {
                reject(new Error('WebSocket not connected'));
                return;
            }
            
            const reqId = this.requestId++;
            const message = { type, request_id: reqId, ...data };
            
            // Timer de timeout
            const timeoutTimer = setTimeout(() => {
                this.pendingRequests.delete(reqId);
                reject(new Error(`Request timeout: ${type}`));
            }, timeout);
            
            // Enregistrer la requête en attente
            this.pendingRequests.set(reqId, { resolve, reject, timeout: timeoutTimer });
            
            // Envoyer la requête
            this.ws.send(JSON.stringify(message));
        });
    }
    
    /**
     * Enregistrer un listener pour un événement
     */
    on(eventType, callback) {
        if (!this.eventListeners.has(eventType)) {
            this.eventListeners.set(eventType, []);
        }
        this.eventListeners.get(eventType).push(callback);
    }
    
    /**
     * Supprimer un listener
     */
    off(eventType, callback) {
        if (!this.eventListeners.has(eventType)) return;
        
        const listeners = this.eventListeners.get(eventType);
        const index = listeners.indexOf(callback);
        if (index !== -1) {
            listeners.splice(index, 1);
        }
    }
    
    /**
     * Émettre un événement aux listeners
     */
    _emit(eventType, data = null) {
        if (!this.eventListeners.has(eventType)) return;
        
        this.eventListeners.get(eventType).forEach(callback => {
            try {
                callback(data);
            } catch (error) {
                console.error(`[WebSocketAPI] Error in ${eventType} listener:`, error);
            }
        });
    }
    
    /**
     * Fermer la connexion
     */
    close() {
        if (this.reconnectTimer) {
            clearTimeout(this.reconnectTimer);
            this.reconnectTimer = null;
        }
        
        this._stopHeartbeat();
        
        if (this.ws) {
            this.ws.close();
            this.ws = null;
        }
        
        this.connected = false;
    }
    
    /**
     * Vérifier si le WebSocket est connecté
     */
    isConnected() {
        return this.connected;
    }
}

// Créer une instance globale
window.wsAPI = new WebSocketAPI();


