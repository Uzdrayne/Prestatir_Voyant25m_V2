#ifndef WS_MANAGER_H
#define WS_MANAGER_H

#include <Arduino.h>
#include <ArduinoJson.h>

class AsyncWebServer;

/**
 * @brief Façade unifiée pour la gestion WebSocket
 * 
 * Orchestre HTTPWebSocket (serveur HTTP en mode AP) et Centralisateur
 * (client centralisateur en mode STA). Délègue aux modules appropriés selon
 * le mode WiFi actif.
 */
namespace WSManager {

    /**
     * @brief Initialise le gestionnaire WebSocket
     */
    void begin();

    /**
     * @brief Mise à jour périodique (à appeler dans loop)
     */
    void update();

    /**
     * @brief Vérifie si au moins une connexion WebSocket est active
     * @return true si des clients HTTP sont connectés OU si connecté au centralisateur
     */
    bool isConnected();

    /**
     * @brief Envoie l'état du jeu à tous les clients/serveur actifs
     * @param state Objet JSON contenant l'état du jeu
     */
    void sendState(const JsonObject& state);

    /**
     * @brief Connecte au serveur centralisateur (mode STA uniquement)
     * @param url URL WebSocket complète (ex: "ws://192.168.1.1:81/ws")
     */
    void connectToServer(const char* url);

    /**
     * @brief Obtient le nombre de clients HTTP connectés (mode AP uniquement)
     * @return Nombre de clients WebSocket HTTP
     */
    uint8_t getClientCount();

    /**
     * @brief Attache le serveur WebSocket HTTP au serveur web (mode AP uniquement)
     * @param server Pointeur vers AsyncWebServer
     */
    void attachToServer(AsyncWebServer* server);

}  // namespace WSManager

#endif  // WS_MANAGER_H
