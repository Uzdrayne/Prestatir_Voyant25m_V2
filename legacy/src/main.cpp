#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <esp_timer.h>

#include "HardwareController/HardwareController.h"
#include "GameEngine/GameEngine.h"
#include "WiFiManager/WiFiManager.h"
#include "Discovery/Discovery.h"
#include "WebSocket/WSManager.h"
#include "ServerWeb/web_server.h"

// Constante pour le logging heap
const uint32_t HEAP_LOG_INTERVAL_MS = 30000;  // Logger heap toutes les 30 secondes
uint32_t lastHeapLogTime = 0;

// Battery monitoring
const float BATTERY_THRESHOLD_V = 3.0f;  // Shutdown if below this voltage
const uint32_t BATTERY_CHECK_INTERVAL_MS = 5000;  // Check every 5 seconds
uint32_t lastBatteryCheckTime = 0;


void setup() {

    // 1. Initialiser le contrôleur de LEDs
  HardwareController::begin();


  Serial.begin(115200);
  delay(2000);
  
  Serial.println("\n\n");
  Serial.println("==========================================");
  Serial.println("=== Voyant25m V2 - ESP32-C3 ===");
  Serial.println("==========================================\n");

   // 2. Check battery on boot 
  float bootVoltage = HardwareController::getBootBatteryVoltage(); 
  Serial.printf("[Main] Boot battery voltage: %.3fV \n", bootVoltage);
  HardwareController::checkBatteryLevelSafe(bootVoltage);

  HardwareController::ShowBatteryLevel(bootVoltage);  // Show battery level on LEDs at boot
  



  // 3. Initialiser le WiFi (lit GPIO 7 pour le mode)
  WiFiManager::begin();
  Serial.printf("[Main] WiFi initialized - Mode: %s, IP: %s\n", 
                    WiFiManager::isAPMode() ? "AP" : "STA",
                    WiFiManager::getIP().toString().c_str());
  
  // 4. Initialiser le moteur de jeu
  GameEngine::begin();
  

  // 5. Setup mDNS (hostname based on device name) - BEFORE starting HTTP server
  if (Discovery::ENABLE_MDNS_DISCOVERY) {
    WiFiManager::setupMDNS();
    Serial.printf("[Main] mDNS setup complete - hostname: %s.local\n", WiFiManager::getName());
  }
  

  // 6. Initialiser la découverte UDP (mode STA uniquement)
  if (!WiFiManager::isAPMode()) {
    Discovery::begin();
  }
  
  // 7. Initialiser le WebSocket manager
  WSManager::begin();
  
  // 8. Configurer le callback pour les changements d'état du jeu
  GameEngine::setOnStateChange([](const JsonObject& state) {
    // Ajouter le nom du voyant à l'état
    JsonDocument doc;
    for (JsonPair p : state) {
      doc[p.key()] = p.value();
    }
    doc["name"] = WiFiManager::getName();
    
    WSManager::sendState(doc.as<JsonObject>());
  });
  
  // 9. Démarrer le serveur web
  setupWebHandlers();
  
  Serial.println("\n==========================================");
  Serial.printf("Mode: %s\n", WiFiManager::isAPMode() ? "AP" : "STA");
  Serial.printf("Nom: %s\n", WiFiManager::getName());
  Serial.printf("IP: %s\n", WiFiManager::getIP().toString().c_str());
  Serial.printf("MAC: %s\n", WiFiManager::getMAC().c_str());
  Serial.printf("Version: %s\n", WiFiManager::getVersion());
  Serial.println("==========================================\n");
  

  HardwareController::enableImmediateInactivityBreathing();

}

void loop() {

  uint32_t now = millis();

  // Mettre à jour le contrôleur de LEDs (gère le clignotement)
  HardwareController::update();
  
  
  // Mettre à jour le moteur de jeu (gère les timers et transitions)
  GameEngine::update();
  
  // Mettre à jour le WiFi manager (détecte les déconnexions)
  WiFiManager::update();
  

  // Mode STA : mettre à jour la découverte UDP
  if (!WiFiManager::isAPMode()) {
    Discovery::update();
  }
  
  // Mettre à jour le WebSocket manager
  WSManager::update();
  
  // Logger heap périodiquement pour détecter les fuites mémoire
  if (now - lastHeapLogTime >= HEAP_LOG_INTERVAL_MS) {
    lastHeapLogTime = now;
    uint32_t freeHeap = ESP.getFreeHeap();
    uint32_t minFreeHeap = ESP.getMinFreeHeap();
    Serial.printf("[Heap] Free: %u bytes, Min: %u bytes\n", freeHeap, minFreeHeap);

    Serial.printf("[Battery] Percentage: %u%% : Voltage: %.3f V\n", HardwareController::getBatteryPercentage(), HardwareController::getBatteryVoltage());
  }
  

  // Gestion de la connexion perdue
  bool connected;
  if (WiFiManager::isAPMode()) {
    // En mode AP, on est toujours "connecté"
    connected = WiFiManager::isConnected();
  } else {
    // En mode STA, vérifier WiFi + WebSocket
    connected = WiFiManager::isConnected() && WSManager::isConnected();
  }
  HardwareController::setConnectionLost(!connected);
  
  // Petit délai pour ne pas surcharger le CPU
  delay(1);
}