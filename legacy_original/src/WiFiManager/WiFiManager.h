#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>

namespace WiFiManager {

// Configuration
constexpr uint8_t PIN_MODE_SWITCH = 7;  // HIGH = AP, LOW = STA
constexpr const char* AP_SSID = "ESP32-S3";
constexpr const char* AP_PASSWORD = "123456789";
constexpr uint32_t STA_CONNECT_TIMEOUT = 15000;  // 15 secondes

/**
 * Initialise le WiFi selon le switch GPIO 7
 * @return true si connexion réussie (AP ou STA)
 */
bool begin();

/**
 * À appeler dans loop() pour surveiller la connexion
 */
void update();

/**
 * Retourne true si en mode AP
 */
bool isAPMode();

/**
 * Retourne true si connecté (WiFi up)
 */
bool isConnected();

/**
 * Retourne l'adresse IP actuelle
 */
IPAddress getIP();

/**
 * Retourne le nom du voyant
 */
const char* getName();


String generateDefaultName();

int8_t getRSSI();
/**
 * Retourne l'adresse MAC
 */
String getMAC();

/**
 * Retourne la version du firmware
 */
const char* getVersion();

/**
 * Retourne le type de hardware
 */
const char* getHardwareType();

/**
 * Sauvegarde les credentials STA dans NVS
 */
void saveSTACredentials(const String& ssid, const String& password) ;

/**
 * Sauvegarde le nom du voyant dans NVS
 */
void saveName(const String& name) ;

/**
 * Retourne le SSID STA configuré
 */
String getSTASSID();

/**
 * Retourne la longueur du mot de passe STA sauvegardé
 */
size_t getSTAPasswordLength();

/**
 * Efface les credentials sauvegardés
 */
void clearCredentials();

/**
 * Lance un scan WiFi asynchrone
 */
void startScan();

/**
 * Vérifie l'état du scan et retourne les résultats
 * @return "WAITING" si en cours, "NOT_STARTED" si pas lancé, ou HTML options si terminé
 */
String getScanResults();


// mDNS helpers
void setupMDNS();
void startMDNS();
void stopMDNS();

/**
 * Met à jour mDNS avec le status de connexion
 * @param status "available" ou "not_available"
 * @param serverIP IP du serveur connecté (optionnel, vide si available)
 */
void updateMDNS(const char* status, const char* serverIP = "");

}  // namespace WiFiManager

#endif  // WIFI_MANAGER_H
