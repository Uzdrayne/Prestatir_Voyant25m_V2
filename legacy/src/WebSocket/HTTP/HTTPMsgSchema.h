#ifndef HTTP_MSG_SCHEMA_H
#define HTTP_MSG_SCHEMA_H

#include <Arduino.h>
#include <ArduinoJson.h>

/**
 * @brief Schémas de messages pour la communication WebSocket HTTP (navigateur web)
 * 
 * Gère la construction et le parsing des messages échangés entre le navigateur
 * et le serveur WebSocket HTTP du voyant.
 */
namespace HTTPMsgSchema {


    enum class MessageType {
    UNKNOWN,
    WEB_HB_ACK,         // Web heartbeat acknowledgment
    // WiFi configuration messages
    WIFI_SCAN_START,    // Start WiFi scan {"type":"wifi_scan_start"}
    WIFI_SCAN_RESULTS,  // Get scan results {"type":"wifi_scan_results"}
    WIFI_GET_CONFIG,    // Get WiFi config {"type":"wifi_get_config"}
    WIFI_SAVE_CONFIG,   // Save WiFi config {"type":"wifi_save_config", "name":X, "ssid":Y, "password":Z}
    // System messages
    SYSTEM_REBOOT,      // Reboot device {"type":"system_reboot"}
    // UI / Theme
    THEME_GET,          // Get UI theme {"type":"theme_get"}
    THEME_SET,          // Set UI theme {"type":"theme_set", "theme":"dark|light"}
    // Game data
    GET_DISCIPLINES,        // Get available disciplines and active discipline {"type":"get_disciplines"}
    SAVE_DISCIPLINE,        // Save discipline to NVS {"type":"save_discipline", "id":X}
    SET_CUSTOM_DISCIPLINE,  // Set custom discipline parameters {"type":"set_custom_discipline", "tempsRouge":X, "tempsVert":Y, "repetitions":Z}
    GET_OPTIONS,            // Get game options {"type":"get_options"}
    SET_OPTIONS,            // Set game options {"type":"set_options", "reloadTime":X, "greenLevel":Y, "redLevel":Z}
    SET_LED                 // Control LEDs {"type":"set_led", "red":X, "green":Y}
    };

    MessageType getMessageType(const char* type);

    /**
     * @brief Types de commandes HTTP WebSocket
     */
    enum class CommandType {
        UNKNOWN,
        RED_LIGHT,
        GREEN_LIGHT,
        START,
        STOP,
        SKIP,
        RESET,
        DISCIPLINE,
        OPTIONS,
        IDENTIFY
    };

    /**
     * @brief Convertit une chaîne de caractères en CommandType
     * @param cmd Nom de la commande (ex: "RedLight", "start")
     * @return CommandType correspondant ou UNKNOWN si non reconnu
     */
    CommandType getCommandType(const char* cmd);



    // Build response message: {"type":"response", "request_id":X, "request_type":Y, "success":bool, "message":Z, "data":{...}}
    String buildResponse(const char* requestType, bool success, const char* message = nullptr, const JsonObject* data = nullptr, int requestId = -1);


    /**
     * @brief Construit un message d'état du jeu pour envoi au navigateur
     * @param state Objet JSON contenant l'état du jeu (depuis GameEngine)
     * @param deviceName Nom du voyant
     * @return String JSON formaté prêt à envoyer
     */
    String buildGameState(const JsonObject& state, const char* deviceName);


    String buildHeartbeat(uint32_t seq, uint32_t ts, const String& name, const String& ip, const String& mac, const String& version, const String& mode, uint32_t uptime, int8_t rssi, uint8_t batpct); ;
    bool parseHeartbeatAck(const JsonVariantConst& docVar, uint32_t& outSeq, uint32_t& outTsClient, uint32_t& outTsServer);

    /**
     * @brief Construit un message avec les disciplines disponibles et la discipline active
     * @return String JSON formaté: {"disciplines": [...], "activeDisciplineId": X}
     */
    String buildDisciplinesData();
    

    

    /**
     * @brief Parse une commande LED (RedLight ou GreenLight)
     * @param obj Objet JSON de la commande
     * @param hasPwm [OUT] true si le paramètre "pwm" est présent
     * @param pwm [OUT] Valeur PWM (0-255) si hasPwm est true
     * @param hasState [OUT] true si le paramètre "state" est présent
     * @param stateOn [OUT] true si state="on", false si state="off"
     * @return true si au moins un paramètre valide a été trouvé
     */
    bool parseLedCommand(const JsonObject& obj, bool& hasPwm, uint8_t& pwm, bool& hasState, bool& stateOn);

    /**
     * @brief Parse une commande discipline
     * @param obj Objet JSON de la commande
     * @param id [OUT] ID de la discipline
     * @return true si le paramètre "id" est présent
     */
    bool parseDisciplineCommand(const JsonObject& obj, uint8_t& id);

    /**
     * @brief Parse une commande options (custom discipline)
     * @param obj Objet JSON de la commande
     * @param tempsRouge [OUT] Durée du rouge en ms
     * @param tempsVert [OUT] Durée du vert en ms
     * @param repetitions [OUT] Nombre de répétitions
     * @return true si tous les paramètres sont présents
     */
    bool parseOptionsCommand(const JsonObject& obj, uint32_t& tempsRouge, uint32_t& tempsVert, uint8_t& repetitions);

    /**
     * @brief Parse une requête save_discipline
     * @param obj Objet JSON de la requête
     * @param id [OUT] ID de la discipline à sauvegarder
     * @return true si le paramètre "id" est présent
     */
    bool parseSaveDiscipline(const JsonObject& obj, uint8_t& id);

    /**
     * @brief Parse une requête set_custom_discipline
     * @param obj Objet JSON de la requête
     * @param tempsRouge [OUT] Durée du rouge en ms
     * @param tempsVert [OUT] Durée du vert en ms
     * @param repetitions [OUT] Nombre de répétitions
     * @return true si tous les paramètres sont présents
     */
    bool parseSetCustomDiscipline(const JsonObject& obj, uint32_t& tempsRouge, uint32_t& tempsVert, uint8_t& repetitions);

    /**
     * @brief Construit un message avec les options du jeu
     * @return String JSON formaté: {"reloadTime": X, "greenLevel": Y, "redLevel": Z}
     */
    String buildOptionsData();

    /**
     * @brief Parse une requête set_options
     * @param obj Objet JSON de la requête
     * @param reloadTime [OUT] Temps de rechargement en secondes
     * @param greenLevel [OUT] Niveau LED verte (0-255)
     * @param redLevel [OUT] Niveau LED rouge (0-255)
     * @return true si au moins un paramètre est présent
     */
    bool parseSetOptions(const JsonObject& obj, uint8_t& reloadTime, uint8_t& greenLevel, uint8_t& redLevel);

    /**
     * @brief Parse une requête set_led
     * @param obj Objet JSON de la requête
     * @param hasRed [OUT] true si red est présent
     * @param red [OUT] Valeur LED rouge (0-255)
     * @param hasGreen [OUT] true si green est présent
     * @param green [OUT] Valeur LED verte (0-255)
     * @return true si au moins une LED est spécifiée
     */
    bool parseSetLed(const JsonObject& obj, bool& hasRed, uint8_t& red, bool& hasGreen, uint8_t& green);

}  // namespace HTTPMsgSchema

#endif  // HTTP_MSG_SCHEMA_H
