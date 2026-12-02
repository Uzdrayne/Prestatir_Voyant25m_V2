#ifndef HTTP_WEBSOCKET_H
#define HTTP_WEBSOCKET_H

#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>

/**
 * @brief Gestionnaire du serveur WebSocket HTTP pour les connexions navigateur
 * 
 * Gère le serveur AsyncWebSocket en mode AP pour la communication avec les navigateurs web.
 * Utilise HTTPMsgSchema pour les messages et CommandProcessor pour les commandes.
 */
namespace HTTPWebSocket {

    /**
     * @brief Initialise le module (réservation des ressources)
     */
    void begin();

    /**
     * @brief Mise à jour périodique (nettoyage des clients, etc.)
     */
    void update();

    /**
     * @brief Attache le WebSocket au serveur web AsyncWebServer
     * @param server Pointeur vers le serveur web
     */
    void attachToServer(AsyncWebServer* server);

    /**
     * @brief Vérifie si des clients sont connectés
     * @return true si au moins un client est connecté
     */
    bool hasClients();

    /**
     * @brief Obtient le nombre de clients connectés
     * @return Nombre de clients WebSocket connectés
     */
    uint8_t getClientCount();

    /**
     * @brief Envoie l'état du jeu à tous les clients connectés
     * @param state Objet JSON contenant l'état du jeu
     */
    void sendState(const JsonObject& state);

    /**
     * @brief Envoie un message JSON à tous les clients web connectés
     * @param message Message JSON à envoyer (String formatée)
     */
    void broadcastToWebClients(const String& message);

}  // namespace HTTPWebSocket

#endif  // HTTP_WEBSOCKET_H
