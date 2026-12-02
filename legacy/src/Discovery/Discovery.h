#ifndef DISCOVERY_H
#define DISCOVERY_H

#include <Arduino.h>
#include <WiFiUdp.h>

// Forward declaration
class AsyncWebServer;

namespace Discovery {

// Configuration - Méthodes de découverte
constexpr bool ENABLE_UDP_DISCOVERY = true;   // Broadcast UDP pour découverte par le centralisateur
constexpr bool ENABLE_MDNS_DISCOVERY = true;  // mDNS + HTTP API pour découverte alternative

// Configuration UDP
constexpr uint16_t UDP_PORT = 5000;
constexpr uint32_t BROADCAST_INTERVAL = 5000;  // 5 secondes (base) - recherche serveur
constexpr uint32_t BROADCAST_INTERVAL_CONNECTED = 10000;  // 10 secondes - déjà connecté
constexpr uint32_t REDISCOVER_DELAY = 30000;   // 30 secondes avant redécouverte

// Jitter asymétrique optimisé pour 50+ devices: -1s / +2s (ratio 1:2)
constexpr uint32_t JITTER_NEG = 1000;          // Jitter négatif: -1s
constexpr uint32_t JITTER_POS = 2000;          // Jitter positif: +2s
constexpr uint32_t JITTER_RANGE = JITTER_NEG + JITTER_POS;  // Range totale: 3s

// États de découverte
enum class State {
    WAITING_FOR_SERVER,   // Broadcast UDP actif (5s+jitter), attend ACK
    SERVER_DISCOVERED,    // ACK reçu, URL connue, prêt à connecter
    CONNECTED_APPROVED    // WS connecté et approuvé, broadcast lent (10s+jitter)
};

/**
 * Initialise le module de découverte (mode STA uniquement)
 */
void begin();

/**
 * À appeler dans loop() pour envoyer les broadcasts
 */
void update();

/**
 * Retourne true si un serveur a été découvert (State >= SERVER_DISCOVERED)
 */
bool hasServer();

/**
 * Retourne l'URL WebSocket reçue dans l'ACK
 */
const char* getWSUrl();

/**
 * Marque la connexion comme approuvée (State = CONNECTED_APPROVED)
 * Arrête les broadcasts
 */
void markApproved();

/**
 * Repasse en mode recherche (State = WAITING_FOR_SERVER)
 * Appelé lors de toute déconnexion (manual, not_approved, blacklisted, revoked)
 * Reprend les broadcasts en respectant le délai
 */
void resetToWaiting();

/**
 * Configure le handler HTTP pour la route /api/connect
 * Permet au centralisateur de se connecter via HTTP au lieu d'UDP
 */
void setupHTTPHandler(AsyncWebServer* server);

/**
 * Définit manuellement l'URL du serveur (utilisé par l'API HTTP)
 * Alternative au système UDP ACK
 */
void setServerUrl(const char* wsUrl);

}  // namespace Discovery

#endif  // DISCOVERY_H
