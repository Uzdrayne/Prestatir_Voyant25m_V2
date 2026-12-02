#include "ServerWeb/web_Server.h"

#include "debug.h"
#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <ArduinoJson.h>

#include "ServerWeb/web_assets.h"
#include "../GameEngine/GameEngine.h"
#include "../GameEngine/Disciplines.h"
#include "../WiFiManager/WiFiManager.h"
#include "../HardwareController/HardwareController.h"
#include "../Discovery/Discovery.h"

// Déclaration externe pour attacher le WebSocket
extern void WSManager_attachToServer(AsyncWebServer* server);

// Créer le serveur web asynchrone sur le port 80
AsyncWebServer server(80);


const char*  DefaultPage =  "/index.html";
const char* PortailPage = "/Portail.html";


void setupWebHandlers() {

  // 1. On arrête le serveur s'il tournait déjà
  server.end(); 
  
  // 2. Cela force la libération de la RAM dès que le fichier est envoyé
  DefaultHeaders::Instance().addHeader("Connection", "close");
  DefaultHeaders::Instance().addHeader("Cache-Control", "no-cache");

  // 3. On vide toutes les routes précédemment enregistrées
  server.reset(); // Attention : reset() supprime TOUT, y compris les routes de AddRoutesToServer

  // 4. Configurer la route de connexion Discovery (mode STA uniquement)
  if (!WiFiManager::isAPMode()) {
    Discovery::setupHTTPHandler(&server);
  }

  // 5. Attacher le WebSocket
  WSManager_attachToServer(&server);

  // 6. Ajouter les routes statiques (pages web)
  AddRoutesToServer(server,PortailPage, DefaultPage);

  server.begin();

  DEBUG_WEB_PRINTLN("Server started");
}

