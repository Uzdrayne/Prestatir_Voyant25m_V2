#include "WiFiManager.h"
#include "debug.h"
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <DNSServer.h> 

namespace WiFiManager {

// Version du firmware (définie dans platformio.ini)
#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "unknown"
#endif

// Serveur DNS pour portail captif  
static DNSServer dns;

// mDNS
static bool mdnsStarted = false;
static String _mdnsStatus = "available";
static String _mdnsServerIP = "";

// Variables internes
static bool _apMode = true;
static bool _connected = false;
static String _voyantName;
static Preferences _prefs;
static uint32_t _lastCheckTime = 0;
static bool _wasConnected = false;

// Génère un nom par défaut basé sur la MAC
static String _generateDefaultName() {
    const char* prefix = "Voyant_";
    String mac = WiFi.macAddress();
    String suffix = mac.substring(9, 11) + mac.substring(12, 14) + mac.substring(15, 17);
    return prefix + suffix;
}

// Nettoie le SSID : max 30 caractères, compatible DNS (a-z, 0-9, tiret)
static String sanitizeSSID(const String& name) {
    String ssid = name;
    ssid.toLowerCase();
    
    // Remplacer caractères non-DNS par des tirets
    for (size_t i = 0; i < ssid.length(); ++i) {
        char c = ssid[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) {
            ssid.setCharAt(i, '-');
        }
    }
    
    // Supprimer tirets au début
    while (ssid.length() > 0 && ssid[0] == '-') {
        ssid.remove(0, 1);
    }
    
    // Tronquer à 30 caractères
    if (ssid.length() > 30) {
        ssid = ssid.substring(0, 30);
    }
    
    // Supprimer tirets à la fin
    while (ssid.length() > 0 && ssid[ssid.length()-1] == '-') {
        ssid.remove(ssid.length()-1);
    }
    
    return ssid;
}

bool begin() {
    // Configurer le pin du switch
    pinMode(PIN_MODE_SWITCH, INPUT_PULLUP);
    delay(10);  // Stabilisation
    
    // Lire le mode
    _apMode = digitalRead(PIN_MODE_SWITCH) == HIGH;
    
    // Ouvrir les préférences
    _prefs.begin("wifi", false);
    
    // Charger le nom du voyant
    _voyantName = _prefs.getString("name", "");
    if (_voyantName.isEmpty()) {
        _voyantName = _generateDefaultName();
        _prefs.putString("name", _voyantName);
    }
    
    DEBUG_WIFI_PRINTF("[WiFiManager] Mode: %s\n", _apMode ? "AP" : "STA");
    DEBUG_WIFI_PRINTF("[WiFiManager] Nom: %s\n", _voyantName.c_str());
    
    if (_apMode) {
        // Mode Access Point + Station (permet le scan WiFi sans changer de mode)
        WiFi.mode(WIFI_AP_STA);
        WiFi.setSleep(false);  // Désactiver power save pour latence minimale
        WiFi.setTxPower(WIFI_POWER_15dBm);  // Puissance max
        WiFi.softAP(sanitizeSSID(_voyantName), AP_PASSWORD);
        _connected = true;
        
        // Démarrer le serveur DNS pour portail captif
        dns.setErrorReplyCode(DNSReplyCode::NoError);
        dns.start(53, "*", WiFi.softAPIP());

        DEBUG_WIFI_PRINTF("[WiFiManager] AP créé (mode AP_STA) - SSID: %s\n", sanitizeSSID(_voyantName).c_str());
        DEBUG_WIFI_PRINTF("[WiFiManager] IP: %s\n", WiFi.softAPIP().toString().c_str());
    } else {
        // Mode Station
        String ssid = _prefs.getString("sta_ssid", "");
        String pass = _prefs.getString("sta_pass", "");
        
        if (ssid.isEmpty()) {
            DEBUG_WIFI_PRINTLN("[WiFiManager] Aucun SSID configuré - Basculement en AP_STA");
            _apMode = true;
            WiFi.mode(WIFI_AP_STA);
            WiFi.setSleep(false);  // Désactiver power save
            WiFi.setTxPower(WIFI_POWER_15dBm);
            WiFi.softAP(sanitizeSSID(_voyantName), AP_PASSWORD);
            _connected = true;
            // Démarrer le serveur DNS pour portail captif
            dns.setErrorReplyCode(DNSReplyCode::NoError);
            dns.start(53, "*", WiFi.softAPIP());
            return true;
        }
        
        WiFi.mode(WIFI_AP_STA);
        WiFi.setSleep(false);  // Désactiver power save pour latence minimale
        WiFi.setAutoReconnect(true);  // Reconnexion hardware automatique
        WiFi.setTxPower(WIFI_POWER_15dBm);  // Puissance max
        WiFi.begin(ssid.c_str(), pass.c_str());
        
        DEBUG_WIFI_PRINTF("[WiFiManager] Connexion à: %s\n", ssid.c_str());
        
        // Attendre la connexion
        uint32_t startTime = millis();
        while (WiFi.status() != WL_CONNECTED && 
               millis() - startTime < STA_CONNECT_TIMEOUT) {
            delay(500);
            DEBUG_WIFI_PRINT(".");
        }
        DEBUG_WIFI_PRINTLN();
        
        if (WiFi.status() == WL_CONNECTED) {
            _connected = true;
            DEBUG_WIFI_PRINTF("[WiFiManager] Connecté! IP: %s\n", 
                          WiFi.localIP().toString().c_str());
        } else {
            _connected = false;
            DEBUG_WIFI_PRINTLN("[WiFiManager] Échec connexion initiale - Réessai automatique dans 10s");
        }
    }
    
    _wasConnected = _connected;
    return true;  // Retourner true pour continuer, les reconnexions se feront via update()
}

void update() {

    // Traiter les requêtes DNS en mode AP  
    if (_apMode) {
        dns.processNextRequest();
    }

    // Vérifier la connexion périodiquement (toutes les secondes)
    uint32_t now = millis();
    if (now - _lastCheckTime < 1000) {
        return;
    }
    _lastCheckTime = now;
    
    if (_apMode) {
        _connected = true;  // AP toujours "connecté"
    } else {
        _connected = (WiFi.status() == WL_CONNECTED);
        
        // Détecter changement d'état
        if (_wasConnected && !_connected) {
            DEBUG_WIFI_PRINTLN("[WiFiManager] Connexion WiFi perdue!");
        } else if (!_wasConnected && _connected) {
            DEBUG_WIFI_PRINTF("[WiFiManager] Reconnecté! IP: %s\n", 
                          WiFi.localIP().toString().c_str());
        }
        _wasConnected = _connected;
        
        // Tenter reconnexion si déconnecté
        if (!_connected && WiFi.status() != WL_CONNECTED) {
            static uint32_t lastReconnect = 0;
            if (now - lastReconnect > 10000) {  // Toutes les 10s
                lastReconnect = now;
                DEBUG_WIFI_PRINTLN("[WiFiManager] Tentative de reconnexion...");
                WiFi.reconnect();
            }
        }
    }
}

bool isAPMode() {
    return _apMode;
}

bool isConnected() {
    return _connected;
}

IPAddress getIP() {
    if (_apMode) {
        return WiFi.softAPIP();
    }
    return WiFi.localIP();
}

const char* getName() {
    return _voyantName.c_str();
}

String generateDefaultName() {
    return _generateDefaultName();
}

int8_t getRSSI() {
    if (_apMode || !_connected) return 0;
    return WiFi.RSSI();
}

String getMAC() {
    return WiFi.macAddress();
}

const char* getVersion() {
    return FIRMWARE_VERSION;
}

const char* getHardwareType() {
#ifndef HARDWARE_TYPE
#define HARDWARE_TYPE "EspLed25m"
#endif
    return HARDWARE_TYPE;
}


void saveSTACredentials(const String& ssid, const String& password) {
    _prefs.putString("sta_ssid", ssid);
    _prefs.putString("sta_pass", password);
    DEBUG_WIFI_PRINTF("[WiFiManager] Credentials sauvegardés pour: %s\n", ssid.c_str());
}

void saveName(const String& name) {
    _voyantName = name;
    _prefs.putString("name", name);
    DEBUG_WIFI_PRINTF("[WiFiManager] Nom sauvegardé: %s\n", name.c_str());
}



String getSTASSID() {
    return _prefs.getString("sta_ssid", "");
}

size_t getSTAPasswordLength() {
    return _prefs.getString("sta_pass", "").length();
}

void clearCredentials() {
    _prefs.remove("sta_ssid");
    _prefs.remove("sta_pass");
    DEBUG_WIFI_PRINTLN("[WiFiManager] Credentials effacés");
}

// Cache des résultats du scan (pour éviter de les perdre si le client rate une réponse)
static String _cachedScanResults = "";

void startScan() {
    // Vider le cache des résultats précédents
    _cachedScanResults = "";
    
    // Si pas de scan en cours (-2 = WIFI_SCAN_FAILED = pas de scan)
    if (WiFi.scanComplete() == -2) {
        DEBUG_WIFI_PRINTF("[WiFiManager] Démarrage scan (mode: %d)\n", WiFi.getMode());
        // Lancer le scan en mode asynchrone (true = async)
        // Pas besoin de changer de mode car on démarre déjà en AP_STA
        WiFi.scanNetworks(true);
    }
}

String getScanResults() {
    int n = WiFi.scanComplete();
    
    if (n == -1) {
        // Scan toujours en cours
        return "WAITING";
    }
    else if (n == -2) {
        // Pas encore lancé ou déjà consommé
        // Si on a des résultats en cache, les retourner
        if (_cachedScanResults.length() > 0) {
            return _cachedScanResults;
        }
        return "NOT_STARTED";
    }
    else {
        // Scan terminé - construire le JSON
        DEBUG_WIFI_PRINTF("[WiFiManager] Scan terminé: %d réseaux\n", n);
        
        JsonDocument doc;
        JsonArray networks = doc.to<JsonArray>();
        
        for (int i = 0; i < n; i++) {
            JsonObject net = networks.add<JsonObject>();
            net["ssid"] = WiFi.SSID(i);
            net["rssi"] = WiFi.RSSI(i);
            net["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
        }
        
        // Libérer la mémoire du scan
        WiFi.scanDelete();
        
        // Cacher les résultats
        serializeJson(doc, _cachedScanResults);
        return _cachedScanResults;
    }
}


// ==================== mDNS ====================

void startMDNS() {
    if (mdnsStarted) return;
    String host = sanitizeSSID(_voyantName);
    if (MDNS.begin(host.c_str())) {

        // Métadonnées pour découverte enrichie        
        MDNS.addService("http", "tcp", 80);
        MDNS.addServiceTxt("http", "tcp", "version", getVersion());
        MDNS.addServiceTxt("http", "tcp", "hardware", getHardwareType());
        MDNS.addServiceTxt("http", "tcp", "mac", getMAC().c_str());
        MDNS.addServiceTxt("http", "tcp", "name", getName());
        
        // Status dynamique (available / not_available)
        MDNS.addServiceTxt("http", "tcp", "status", _mdnsStatus.c_str());
        if (_mdnsServerIP.length() > 0) {
            MDNS.addServiceTxt("http", "tcp", "server", _mdnsServerIP.c_str());
        }

        mdnsStarted = true;
        DEBUG_WIFI_PRINTF("[WiFiManager] mDNS started: %s.local\n", host.c_str());
    } else {
        DEBUG_WIFI_PRINTLN("[WiFiManager] mDNS start failed");
    }
}

void stopMDNS() {
    if (!mdnsStarted) return;
    MDNS.end();
    mdnsStarted = false;
    DEBUG_WIFI_PRINTLN("[WiFiManager] mDNS stopped");
}

void setupMDNS() {
    // React to WiFi events and ensure mDNS state follows connectivity
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info){
        if (WiFi.isConnected() || WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) {
            startMDNS();
        } else {
            stopMDNS();
        }
    });

    // Set initial state
    if (WiFi.isConnected() || WiFi.getMode() == WIFI_MODE_AP || WiFi.getMode() == WIFI_MODE_APSTA) {
        startMDNS();
    } else {
        stopMDNS();
    }
}

void updateMDNS(const char* status, const char* serverIP) {
    _mdnsStatus = status;
    _mdnsServerIP = serverIP;
    
    // Redémarrer mDNS pour mettre à jour les TXT records
    if (mdnsStarted) {
        stopMDNS();
    }
    startMDNS();
    
    DEBUG_WIFI_PRINTF("[WiFiManager] mDNS updated: status=%s, server=%s\n", status, serverIP);
}

}  // namespace WiFiManager
