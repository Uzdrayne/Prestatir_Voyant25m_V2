#ifndef CENTRAL_WEBSOCKET_H
#define CENTRAL_WEBSOCKET_H

#include <ArduinoJson.h>
#include <WebSocketsClient.h>

/**
 * @brief Client WebSocket pour la communication avec le serveur Centralisateur
 * 
 * Gère la connexion WebSocket client vers le serveur centralisateur en mode STA.
 * Utilise MsgSchema pour les messages et traite directement toutes les commandes.
 */
namespace CentralWebSocket {

    /**
     * @brief Initialise le module
     */
    void begin();

    /**
     * @brief Mise à jour périodique (loop WebSocket, reconnexion auto, etc.)
     */
    void update();

    /**
     * @brief Connecte au serveur centralisateur via URL WebSocket
     * @param url URL complète du WebSocket (ex: "ws://192.168.1.10:81/ws")
     */
    void connectToServer(const char* url);

    /**
     * @brief Vérifie si connecté au serveur centralisateur
     * @return true si la connexion est établie
     */
    bool isConnected();

    /**
     * @brief Vérifie si le voyant est approuvé par le centralisateur
     * @return true si approuvé
     */
    bool isApproved();

    /**
     * @brief Vérifie si le voyant est blacklisté par le centralisateur
     * @return true si blacklisté (aucune reconnexion autorisée)
     */
    bool isBlacklisted();

    /**
     * @brief Envoie l'état du jeu au serveur centralisateur
     * @param state Objet JSON contenant l'état du jeu
     */
    void sendState(const JsonObject& state);

}  // namespace CentralWebSocket

#endif  // CENTRAL_WEBSOCKET_H
