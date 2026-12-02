# 📘 Documentation Voyant 25m V2

[![PlatformIO](https://img.shields.io/badge/PlatformIO-Ready-orange.svg)](https://platformio.org/)
[![ESP32](https://img.shields.io/badge/ESP32-C3%20%7C%20S3-blue.svg)](https://www.espressif.com/)
[![License](https://img.shields.io/badge/License-Personal-green.svg)](LICENSE)

## Table des matières

1. [Présentation du projet](#1-présentation-du-projet)
2. [Architecture matérielle](#2-architecture-matérielle)
3. [Architecture logicielle](#3-architecture-logicielle)
4. [Modules C++ (ESP32)](#4-modules-c-esp32)
5. [API REST](#5-api-rest)
6. [Communication WebSocket](#6-communication-websocket)
7. [Pages Web](#7-pages-web)
8. [Protocole de découverte UDP](#8-protocole-de-découverte-udp)
9. [Configuration et paramètres](#9-configuration-et-paramètres)
10. [Compilation et déploiement](#10-compilation-et-déploiement)
11. [Dépannage](#11-dépannage)
12. [Système Centralisateur](#12-système-centralisateur)

---

## 1. Présentation du projet

### 1.1 Description

**Voyant 25m V2** est un système de feux de stand de tir basé sur ESP32 (ESP32-S3 ou ESP32-C3). Il gère les signaux lumineux (rouge/vert) pour les différentes disciplines de tir sportif à 25 mètres. Le système peut fonctionner en mode autonome ou être contrôlé par un serveur centralisateur pour la synchronisation multi-cibles.

### 1.2 Fonctionnalités principales

#### Mode Voyant Autonome (EspLed25m)
- ✅ **9 disciplines prédéfinies** (Précision, Duel, Standard, Vitesse Olympique, etc.)
- ✅ **Discipline personnalisable** avec paramètres ajustables (sauvegardés en NVS)
- ✅ **Interface web responsive** accessible depuis smartphone/tablette
- ✅ **Animations visuelles** (pulse, glow, transitions) selon l'état du jeu
- ✅ **Mode Point d'Accès (AP)** - L'ESP32 crée son propre réseau WiFi
- ✅ **Mode Station (STA)** - L'ESP32 se connecte à un réseau existant
- ✅ **Communication temps réel** via WebSocket (état initial envoyé à la connexion)
- ✅ **Découverte automatique** des devices via UDP (pour mode multi-cibles)
- ✅ **LEDs PWM** avec intensité réglable
- ✅ **Temps de rechargement** configurable et skippable

#### Mode Centralisateur (EspCentralisateur)
- ✅ **Contrôle multi-cibles** - Piloter plusieurs voyants simultanément
- ✅ **Synchronisation parfaite** - Démarrage/arrêt coordonné de tous les voyants
- ✅ **Découverte automatique** - Détection des voyants disponibles sur le réseau
- ✅ **Supervision en temps réel** - État de chaque voyant affiché
- ✅ **Interface web centralisée** - Contrôle groupé ou individuel
- ✅ **Gestion des connexions** - Reconnexion automatique des voyants

### 1.3 Cas d'utilisation

#### Configuration Autonome (1 cible)
```
┌─────────────────┐        WiFi AP         ┌─────────────────┐
│   Smartphone    │◄─────────────────────►│    ESP32-C3/S3  │
│  (Interface)    │    "ESP32-S3"          │  (Voyant 25m)   │
└─────────────────┘                        └────────┬────────┘
                                                    │
                                           ┌────────┴────────┐
                                           │   LEDs Rouge    │
                                           │   LEDs Verte    │
                                           └─────────────────┘
```

#### Configuration Multi-Cibles (avec Centralisateur)
```
┌─────────────────┐                        ┌──────────────────┐
│   Smartphone    │◄────── WiFi STA ──────►│ Centralisateur   │
│  (Interface)    │                        │   ESP32-C3/S3    │
└─────────────────┘                        └────────┬─────────┘
                                                    │
                                    ┌───────────────┴───────────────┐
                                    │        UDP Discovery +        │
                                    │      WebSocket Commands       │
                                    │                               │
                        ┌───────────┴────────┐         ┌───────────┴────────┐
                        │   Voyant 1 ESP32   │         │   Voyant 2 ESP32   │
                        │   + LEDs R/V       │   ...   │   + LEDs R/V       │
                        └────────────────────┘         └────────────────────┘
```

---

## 2. Architecture matérielle

### 2.1 Cartes cibles supportées

Le projet supporte deux configurations ESP32 :

#### ESP32-S3 N16R8 (Configuration par défaut)

| Paramètre | Valeur |
|-----------|--------|
| **Microcontrôleur** | ESP32-S3 N16R8 |
| **Flash** | 16 MB (QIO) |
| **PSRAM** | 8 MB (OPI) |
| **Fréquence CPU** | 240 MHz |
| **Board** | esp32-s3-devkitc-1 |

#### ESP32-C3 DevKitC-02 (Configuration actuelle)

| Paramètre | Valeur |
|-----------|--------|
| **Microcontrôleur** | ESP32-C3 RISC-V |
| **Flash** | 4 MB |
| **Fréquence CPU** | 160 MHz |
| **Board** | esp32-c3-devkitc-02 |
| **USB** | USB CDC On Boot activé |

> **Note** : La configuration active est définie dans [platformio.ini](platformio.ini#L3) via `default_envs`

### 2.2 Brochage (GPIO)

#### Pour mode Voyant (EspLed25m)

| GPIO | Fonction | Description |
|------|----------|-------------|
| **GPIO 4** | LED Rouge | Sortie PWM (0-255) |
| **GPIO 5** | LED Verte | Sortie PWM (0-255) |
| **GPIO 7** | Switch Mode WiFi | INPUT_PULLUP : HIGH = AP, LOW = STA |

#### Pour mode Centralisateur (EspCentralisateur)

| GPIO | Fonction | Description |
|------|----------|-------------|
| **GPIO 7** | Switch Mode WiFi | INPUT_PULLUP : HIGH = AP, LOW = STA |

> **Note** : Le centralisateur n'a pas de LEDs physiques, il contrôle les voyants distants via WebSocket

### 2.3 Schéma de connexion

#### Mode Voyant
```
                    ESP32-C3/S3
                 ┌────────────┐
                 │            │
    LED Rouge ◄──┤ GPIO 4     │
                 │            │
    LED Verte ◄──┤ GPIO 5     │
                 │            │
    Switch    ──►│ GPIO 7     │──► GND (pour mode STA)
                 │            │
                 └────────────┘
```

#### Mode Centralisateur
```
                    ESP32-C3/S3
                 ┌────────────┐
                 │            │
    Switch    ──►│ GPIO 7     │──► GND (pour mode STA)
                 │            │
                 │   WiFi     │◄───► Réseau (STA/AP)
                 │            │
                 └────────────┘
                       │
                  WebSocket
                       │
            ┌──────────┴──────────┐
            │                     │
        Voyant 1              Voyant 2
```

---

## 3. Architecture logicielle

### 3.1 Vue d'ensemble

Le système utilise une architecture modulaire avec communication inter-modules par callbacks et WebSocket.

```
┌─────────────────────────────────────────────────────────────────┐
│                         main.cpp                                 │
│  - Initialisation de tous les modules                           │
│  - Boucle principale (loop)                                     │
│  - Callbacks WebSocket                                          │
│  - Sélection du type de hardware (HARDWARE_TYPE)                │
└─────────────────────────────────────────────────────────────────┘
         │           │            │            │           │
         ▼           ▼            ▼            ▼           ▼
┌─────────────┐ ┌──────────┐ ┌──────────┐ ┌─────────┐ ┌──────────┐
│ WiFiManager │ │GameEngine│ │  HW      │ │WSManager│ │ Discovery│
│             │ │          │ │Controller│ │         │ │          │
│ - AP/STA    │ │ - States │ │ - PWM    │ │ - HTTP  │ │ - UDP    │
│ - Prefs     │ │ - Timer  │ │ - Blink  │ │ - WS    │ │ - Beacon │
│             │ │ - Disc.  │ │          │ │ - Central│ │          │
└─────────────┘ └──────────┘ └──────────┘ └─────────┘ └──────────┘
                                                │
                                                ▼
                                      ┌─────────────────┐
                                      │   web_server    │
                                      │   - API REST    │
                                      │   - Pages HTML  │
                                      └─────────────────┘
```

### 3.2 Sélection du type de Hardware

Le comportement du système est déterminé par le flag de compilation `HARDWARE_TYPE` :

- **`EspLed25m`** : Mode voyant autonome avec LEDs physiques (défaut)
- **`EspCentralisateur`** : Mode centralisateur sans LEDs, contrôle des voyants distants

Défini dans [platformio.ini](platformio.ini#L23) :
```ini
-D HARDWARE_TYPE=\"EspLed25m\"
```

### 3.3 Flux de données

#### Mode Voyant (EspLed25m)
```
┌──────────┐   HTTP/WS    ┌──────────┐   Callback   ┌──────────┐
│  Client  │◄───────────►│ WSManager │◄────────────►│GameEngine│
│  (Web)   │              │  (HTTP)  │              │          │
└──────────┘              └──────────┘              └────┬─────┘
                                                        │
                                                        ▼
                                                  ┌──────────┐
                                                  │HardwareC.│
                                                  │  (PWM)   │
                                                  └──────────┘
```

#### Mode Centralisateur (EspCentralisateur)
```
┌──────────┐   HTTP/WS    ┌──────────┐   WS Client  ┌──────────┐
│  Client  │◄───────────►│ WSManager │◄────────────►│ Voyant 1 │
│  (Web)   │              │ (Central)│              │  ESP32   │
└──────────┘              └────┬─────┘              └──────────┘
                               │                    ┌──────────┐
                               ├───────────────────►│ Voyant 2 │
                               │                    │  ESP32   │
                               │                    └──────────┘
                               │
                               ▼
                          ┌─────────┐
                          │Discovery│
                          │  (UDP)  │
                          └─────────┘
```

---

## 4. Modules C++ (ESP32)

### 4.1 HardwareController

**Fichiers** : [src/HardwareController/HardwareController.h](src/HardwareController/HardwareController.h), [HardwareController.cpp](src/HardwareController/HardwareController.cpp)

#### Description
Gère les LEDs rouge et verte via PWM. Supporte le clignotement pour indiquer une perte de connexion. Ce module est uniquement actif en mode **EspLed25m**.

#### Constantes
```cpp
#define LED_RED_PIN     4       // GPIO LED rouge
#define LED_GREEN_PIN   5       // GPIO LED verte
#define PWM_FREQ        5000    // Fréquence PWM (Hz)
#define PWM_RESOLUTION  8       // Résolution 8 bits (0-255)
```

#### API Publique

| Fonction | Description |
|----------|-------------|
| `HardwareController::begin()` | Initialise les canaux PWM |
| `HardwareController::setRed(uint8_t pwm)` | Définit l'intensité rouge (0-255) |
| `HardwareController::setGreen(uint8_t pwm)` | Définit l'intensité verte (0-255) |
| `HardwareController::update()` | À appeler dans loop() pour les animations |
| `HardwareController::allOff()` | Éteint toutes les LEDs |

#### Exemple d'utilisation
```cpp
HardwareController::begin();
HardwareController::setRed(255);    // Rouge à fond
HardwareController::setGreen(0);    // Vert éteint
```

---

### 4.2 GameEngine

**Fichiers** : [src/GameEngine/GameEngine.h](src/GameEngine/GameEngine.h), [GameEngine.cpp](src/GameEngine/GameEngine.cpp), [Disciplines.h](src/GameEngine/Disciplines.h)

#### Description
Moteur de jeu qui gère la machine à états du tir sportif. Contrôle les phases rouge/vert, les répétitions et les séries. Fonctionne en mode **EspLed25m** et peut être piloté à distance par le **centralisateur**.

#### États du jeu (GameState)
```cpp
enum GameState {
    WaitStart = 0,      // En attente de démarrage
    ReloadTime = 1,     // Temps de rechargement (skippable)
    Rouge = 2,          // Phase rouge (préparation)
    Vert = 3,           // Phase verte (tir autorisé)
    PauseEntreReps = 4, // Pause entre répétitions
    Finish = 5          // Partie terminée
};
```

#### Structure Discipline
```cpp
struct Discipline {
    const char* name;       // Nom affiché
    uint32_t tempsRouge;    // Durée phase rouge (ms)
    uint32_t tempsVert;     // Durée phase verte (ms)
    uint8_t repetitions;    // Nombre de répétitions (cycles Rouge->Vert)
};
```

#### Disciplines prédéfinies (9)

| ID | Nom | Rouge | Vert | Répétitions |
|----|-----|-------|------|-------------|
| 0 | Precision 300s | 7s | 300s | 1 |
| 1 | Duel 3/7 | 7s | 3s | 5 |
| 2 | Standard 150s | 7s | 150s | 1 |
| 3 | Standard 20s | 7s | 20s | 1 |
| 4 | Standard 10s | 7s | 10s | 1 |
| 5 | VO 8s | 7s | 8s | 1 |
| 6 | VO 6s | 7s | 6s | 1 |
| 7 | VO 4s | 7s | 4s | 1 |
| 8 | Partie perso. | 3s | 3s | 3 |

#### API Publique

| Fonction | Description |
|----------|-------------|
| `GameEngine::begin()` | Initialise le moteur |
| `GameEngine::start()` | Démarre la partie |
| `GameEngine::stop()` | Arrête la partie |
| `GameEngine::reset()` | Remet à l'état WaitStart |
| `GameEngine::setDiscipline(uint8_t id)` | Sélectionne une discipline |
| `GameEngine::setCustomDiscipline(...)` | Définit discipline personnalisée |
| `GameEngine::setOnStateChange(callback)` | Définit le callback de changement d'état |
| `GameEngine::update()` | À appeler dans loop() |
| `GameEngine::skipReloadTime()` | Passe le temps de rechargement |

#### Diagramme de la machine à états

```
                    ┌─────────────┐
           start()  │  WaitStart  │
        ┌──────────►│    (0)      │◄─────────────┐
        │           └──────┬──────┘              │
        │                  │ start()             │ stop()
        │                  ▼                     │
        │           ┌─────────────┐              │
        │           │ ReloadTime  │──(skip)──┐   │
        │           │    (1)      │          │   │
        │           └──────┬──────┘          │   │
        │                  │ temps écoulé    │   │
        │                  ▼                 ▼   │
        │           ┌─────────────┐              │
        │           │   Rouge     │              │
        │           │    (2)      │              │
        │           └──────┬──────┘              │
        │                  │ tempsRouge écoulé   │
        │                  ▼                     │
        │           ┌─────────────┐              │
        │           │   Vert      │──────────────┤
        │           │    (3)      │              │
        │           └──────┬──────┘              │
        │                  │ tempsVert écoulé    │
        │                  ▼                     │
        │    rep < max ┌─────────────┐           │
        │   ┌─────────►│PauseEntreRep│           │
        │   │          │    (4)      │           │
        │   │          └──────┬──────┘           │
        │   │                 │ rep >= max       │
        │   │                 ▼                  │
        │   │          ┌─────────────┐           │
        └───┼──────────│   Finish    │───────────┘
            │          │    (5)      │
            │          └─────────────┘
            │                 │
            └─────────────────┘
              (via ReloadTime si répétition)
```

---

### 4.3 WiFiManager

**Fichiers** : [src/WiFiManager/WiFiManager.h](src/WiFiManager/WiFiManager.h), [WiFiManager.cpp](src/WiFiManager/WiFiManager.cpp)

#### Description
Gère la connexion WiFi en mode AP (Point d'Accès) ou STA (Station). Le mode est déterminé par l'état du GPIO 7. Utilisé dans les deux modes (**EspLed25m** et **EspCentralisateur**).

#### Constantes
```cpp
#define WIFI_MODE_PIN   7               // GPIO pour sélection mode
#define AP_SSID         "ESP32-S3"      // SSID en mode AP
#define AP_PASSWORD     "123456789"     // Mot de passe AP (min 8 caractères)
```

#### Stockage NVS (Preferences)
Les données sont stockées en mémoire non-volatile :

**Namespace `wifi`** :
- `sta_ssid`, `sta_pass` : Identifiants WiFi mode STA

**Namespace `game`** :
- `tempsRouge`, `tempsVert`, `repetitions` : Discipline personnalisée
- `reloadTime` : Temps de rechargement (ms)
- `ledGreenPWM`, `ledRedPWM` : Intensité des LEDs (0-255)
- `ledEnabled` : Activation des LEDs (bool)

#### API Publique

| Fonction | Description |
|----------|-------------|
| `WiFiManager::begin()` | Initialise WiFi selon GPIO 7 |
| `WiFiManager::isAPMode()` | Retourne true si mode AP |
| `WiFiManager::getIP()` | Retourne l'adresse IP actuelle |
| `WiFiManager::getSSID()` | Retourne le SSID actuel |
| `WiFiManager::isConnected()` | Retourne true si connecté (mode STA) |
| `WiFiManager::saveCredentials(ssid, pass)` | Sauvegarde WiFi STA en NVS |
|----------|-------------|
| `WiFiManager_begin()` | Initialise le WiFi selon le mode |
| `WiFiManager_isAPMode()` | Retourne true si mode AP |
| `WiFiManager_getDeviceName()` | Retourne le nom unique (Voyant_XXXX) |
| `WiFiManager_getIP()` | Retourne l'adresse IP |
| `WiFiManager_saveSTACredentials(ssid, pass)` | Sauvegarde les identifiants STA |
| `WiFiManager_getSTASSID()` | Retourne le SSID sauvegardé |
| `WiFiManager_scanNetworks()` | Scanne les réseaux disponibles |

#### Logique de sélection du mode

```cpp
// GPIO 7 avec pull-up interne
pinMode(WIFI_MODE_PIN, INPUT_PULLUP);

if (digitalRead(WIFI_MODE_PIN) == HIGH) {
    // Mode AP : l'ESP32 crée son réseau
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
} else {
    // Mode STA : l'ESP32 se connecte à un réseau
    WiFi.mode(WIFI_STA);
    WiFi.begin(savedSSID, savedPassword);
}
```

---

### 4.4 WSManager (WebSocket Manager)

**Fichiers** : `src/WebSocket/WSManager.h`, `WSManager.cpp`

#### Description
Gère la communication WebSocket bidirectionnelle. En mode AP, l'ESP32 est **serveur WebSocket**. En mode STA, il peut être **client WebSocket** (pour se connecter à un centraliseur).

#### Endpoint WebSocket
- **URL** : `ws://<IP>/ws`
- **Port** : 80 (même que HTTP)

#### Format des messages (JSON)

**Du client vers l'ESP32 :**
```json
{ "cmd": "start" }
{ "cmd": "stop" }
{ "cmd": "discipline", "id": 3 }
{ "cmd": "options", "tempsRouge": 5000, "tempsVert": 10000, "repetitions": 3, "series": 1 }
```

**De l'ESP32 vers le client :**
```json
{
    "state": "Vert",
    "stateId": 2,
    "chrono": 5230,
    "phaseTime": 10000,
    "rep": 1,
    "totalRep": 3,
    "series": 1,
    "totalSeries": 1,
    "ledR": 0,
    "ledG": 255,
    "discipline": "Standard 10s",
    "disciplineId": 4
}
```

#### API Publique

| Fonction | Description |
|----------|-------------|
| `WSManager_init(isAPMode)` | Initialise en mode serveur ou client |
| `WSManager_attachToServer(server)` | Attache le WS au serveur HTTP |
| `WSManager_broadcast(message)` | Envoie un message à tous les clients |
| `WSManager_setOnMessage(callback)` | Définit le callback de réception |
| `WSManager_update()` | À appeler dans loop() |

---

### 4.5 Discovery (UDP)

**Fichiers** : `src/Discovery/Discovery.h`, `Discovery.cpp`

#### Description
Module de découverte automatique via UDP broadcast. Utilisé en mode STA pour s'enregistrer auprès d'un "Centraliseur de cible" (master).

#### Protocole

- **Port UDP** : 5000
- **Intervalle** : 5 secondes
- **Type** : Broadcast (255.255.255.255)

#### Messages JSON

**Beacon de découverte (envoyé par le Voyant) :**
```json
{
    "type": "discover",
    "name": "Voyant_A1B2",
    "ip": "192.168.1.50",
    "port": 80,
    "version": "1.0",
    "mac": "AA:BB:CC:DD:EE:FF"
}
```

**Réponse ACK (envoyée par le Centraliseur) :**
```json
{
    "type": "ack",
    "ws_url": "ws://192.168.1.1:81/ws"
}
```

#### API Publique

| Fonction | Description |
|----------|-------------|
| `Discovery_init()` | Initialise le socket UDP |
| `Discovery_start()` | Démarre l'envoi des beacons |
| `Discovery_stop()` | Arrête la découverte |
| `Discovery_setOnMasterFound(callback)` | Callback quand master trouvé |
| `Discovery_update()` | À appeler dans loop() |

---

### 4.6 web_server

**Fichiers** : `src/ServerWeb/web_Server.h`, `web_Server.cpp`

#### Description
Serveur HTTP asynchrone gérant les API REST et servant les pages web statiques.

#### Initialisation
```cpp
void startWebServer();  // Démarre le serveur sur port 80
```

---

## 5. API REST

### 5.1 Endpoints disponibles

| Méthode | Endpoint | Description |
|---------|----------|-------------|
| GET | `/api/disciplines` | Liste toutes les disciplines |
| POST | `/api/discipline` | Sélectionne une discipline |
| POST | `/api/start` | Démarre le jeu |
| POST | `/api/stop` | Arrête le jeu |
| GET | `/api/state` | État actuel du jeu |
| GET | `/api/info` | Informations du device |
| GET | `/api/wifi` | Configuration WiFi actuelle |
| POST | `/api/wifi` | Sauvegarde les identifiants WiFi |
| GET | `/api/wifi/scan` | Scanne les réseaux WiFi |
| GET | `/api/options` | Options de jeu |
| POST | `/api/options` | Sauvegarde les options |
| POST | `/api/reboot` | Redémarre l'ESP32 |

### 5.2 Détail des endpoints

#### GET /api/disciplines
Retourne la liste des disciplines disponibles.

**Réponse :**
```json
[
    {
        "id": 0,
        "name": "Precision 300s",
        "tempsRouge": 7000,
        "tempsVert": 300000,
        "repetitions": 1,
        "series": 1
    },
    ...
]
```

#### POST /api/discipline
Sélectionne une discipline.

**Corps de la requête :**
```json
{ "id": 3 }
```

#### GET /api/state
Retourne l'état actuel du jeu.

**Réponse :**
```json
{
    "state": "WaitStart",
    "stateId": 0,
    "disciplineId": 0,
    "discipline": "Precision 300s",
    "chrono": 0,
    "rep": 0,
    "series": 0
}
```

#### GET /api/info
Informations sur le device.

**Réponse :**
```json
{
    "name": "Voyant_A1B2",
    "version": "1.0",
    "ip": "192.168.4.1",
    "mac": "AA:BB:CC:DD:EE:FF",
    "mode": "AP",
    "uptime": 12345
}
```

#### POST /api/wifi
Sauvegarde les identifiants WiFi pour le mode STA.

**Corps de la requête :**
```json
{
    "ssid": "MonReseau",
    "password": "motdepasse123"
}
```

#### GET /api/wifi/scan
Scanne les réseaux WiFi disponibles.

**Réponse :**
```json
[
    { "ssid": "Reseau1", "rssi": -45, "encryption": "WPA2" },
    { "ssid": "Reseau2", "rssi": -67, "encryption": "Open" }
]
```

---

## 6. Communication WebSocket

### 6.1 Connexion

Le client se connecte à `ws://<IP>/ws` (ou `wss://` si HTTPS).

### 6.2 Commandes client → serveur

| Commande | Format | Description |
|----------|--------|-------------|
| Start | `{"cmd":"start"}` | Démarre le jeu |
| Stop | `{"cmd":"stop"}` | Arrête le jeu |
| Skip | `{"cmd":"skip"}` | Passe le temps de rechargement |
| Discipline | `{"cmd":"discipline","id":X}` | Change de discipline |
| Options | `{"cmd":"options",...}` | Configure la discipline perso |

### 6.3 États serveur → client

Le serveur envoie automatiquement l'état à chaque changement :

```json
{
    "state": "Vert",       // Nom de l'état
    "stateId": 2,          // ID numérique
    "chrono": 5230,        // Temps écoulé dans la phase (ms)
    "phaseTime": 10000,    // Durée totale de la phase (ms)
    "rep": 1,              // Répétition actuelle
    "totalRep": 3,         // Total répétitions
    "series": 1,           // Série actuelle
    "totalSeries": 1,      // Total séries
    "ledR": 0,             // Intensité LED rouge (0-255)
    "ledG": 255,           // Intensité LED verte (0-255)
    "discipline": "...",   // Nom discipline
    "disciplineId": 4      // ID discipline
}
```

### 6.4 Gestion de la reconnexion

Le client JavaScript gère automatiquement la reconnexion :
- Délai de reconnexion : 3 secondes
- Tentatives illimitées
- Callback `onConnectionChange(connected)` pour l'UI

---

## 7. Pages Web

### 7.1 Structure des fichiers

```
web/
├── index.html            # Page d'accueil
├── ChoixDiscipline.html  # Sélection de discipline
├── ChoixDiscipline.js
├── ConfigPersoGame.html  # Configuration discipline personnalisée
├── ConfigPersoGame.js
├── Game.html             # Interface de jeu
├── Game.js
├── GameEngine.js         # Client WebSocket
├── Option.html           # Options générales (LED, rechargement)
├── Option.js
├── WiFiConfig.html       # Configuration WiFi
├── WiFiConfig.js
├── connectionStatus.js   # Indicateur de connexion commun
├── favicon.ico           # Icône du site
└── oldstyle.css             # Styles communs + animations
```

### 7.2 Description des pages

#### index.html - Accueil
- Menu principal avec 3 boutons
- Indicateur de connexion
- Affichage du nom du device

#### ChoixDiscipline.html - Sélection
- Liste déroulante des 9 disciplines
- Validation → redirige vers Game.html

#### Game.html - Interface de jeu
- Grand cercle coloré avec animations (pulse/glow selon l'état)
- Affichage du chrono avec animations
- Compteur de répétitions ("Rep X/Y" ou "Fin : X/Y")
- Bouton START/SKIP
- Accès aux options via bouton ⚙️

#### ConfigPersoGame.html - Configuration personnalisée
- Sliders avec boutons +/- pour :
  - Temps rouge (1-30s)
  - Temps vert (1-300s)
  - Répétitions (1-10)
  - Séries (1-10)
- Sauvegarde en NVS

#### Option.html - Options générales
- Temps de rechargement (0-30s)
- Intensité LED verte/rouge (0-255)
- Activation/désactivation LEDs

#### WiFiConfig.html - Configuration WiFi
- Affichage du mode actuel (AP/STA)
- Scan des réseaux disponibles
- Saisie SSID/mot de passe
- Bouton reboot

### 7.3 GameEngine.js (Client WebSocket)

Ce module gère toute la communication avec l'ESP32 :

```javascript
// Initialisation
await GameEngine_init();

// Callbacks
GameEngine_setCallbacks({
    onStateChange: (stateId) => { },
    onChrono: (msLeft) => { },
    onLed: ({green, red}) => { },
    onDisciplineChange: (disc) => { },
    onConnectionChange: (connected) => { },
    onError: (msg) => { }
});

// Commandes
GameEngine_start();
GameEngine_stop();
GameEngine_setDiscipline(id);
GameEngine_setCustomOptions(tempsRouge, tempsVert, reps, series);

// Getters
GameEngine_getDisciplines();
GameEngine_getState();
GameEngine_isConnected();
```

---

## 8. Protocole de découverte UDP

### 8.1 Architecture multi-cibles

```
┌─────────────────────────────────────────────────────────────┐
│                    Réseau WiFi existant                      │
│                                                              │
│   ┌──────────────┐     ┌──────────────┐     ┌──────────────┐│
│   │  Voyant #1   │     │  Voyant #2   │     │  Voyant #3   ││
│   │  (STA mode)  │     │  (STA mode)  │     │  (STA mode)  ││
│   └──────┬───────┘     └──────┬───────┘     └──────┬───────┘│
│          │                    │                    │         │
│          └────────────────────┼────────────────────┘         │
│                               │ UDP Broadcast                │
│                               ▼                              │
│                    ┌──────────────────┐                      │
│                    │   Centraliseur   │                      │
│                    │   (Master AP)    │                      │
│                    │   Port 5000      │                      │
│                    └──────────────────┘                      │
└─────────────────────────────────────────────────────────────┘
```

### 8.2 Séquence de découverte

```
Voyant (STA)                          Centraliseur (Master)
     │                                        │
     │──── UDP Broadcast (port 5000) ────────►│
     │     {"type":"discover",...}            │
     │                                        │
     │◄─── UDP Response ──────────────────────│
     │     {"type":"ack","ws_url":"..."}      │
     │                                        │
     │──── WebSocket Connect ────────────────►│
     │     ws://master_ip:81/ws               │
     │                                        │
     │◄═══ WebSocket Messages ═══════════════►│
     │     (start, stop, state updates)       │
```

---

## 9. Configuration et paramètres

### 9.1 platformio.ini

Le projet supporte deux environnements matériels :

#### Environnement ESP32-S3 (esp32s3n16r8)
```ini
[env:esp32s3n16r8]
platform = espressif32
board = esp32-s3-devkitc-1
framework = arduino

; Mémoire
board_build.arduino.memory_type = qio_opi
board_build.flash_mode = qio
board_build.psram_type = opi
board_upload.flash_size = 16MB
board_build.partitions = default_16MB.csv

; Options
board_build.extra_flags = 
  -DBOARD_HAS_PSRAM
  -DARDUINO_USB_CDC_ON_BOOT=0
```

#### Environnement ESP32-C3 (esp32-c3-devkitc-02) - **Actif par défaut**
```ini
[env:esp32-c3-devkitc-02]
platform = espressif32
board = esp32-c3-devkitc-02
board_build.mcu = esp32c3

board_build.extra_flags = 
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DARDUINO_USB_MODE=1
```

#### Configuration commune
```ini
[platformio]
default_envs = esp32-c3-devkitc-02  ; Sélection de l'environnement actif

[env]
framework = arduino

; Bibliothèques
lib_deps =
    ESP32Async/ESPAsyncWebServer @^3.9.4
    ESP32Async/AsyncTCP @^3.4.10
    links2004/WebSockets @^2.4.1
    bblanchon/ArduinoJson @^7.0.0

; Flags de compilation
build_flags = 
  -D DEBUG_DISCOVERY=1
  -D DEBUG_GAMEENGINE=1
  -D DEBUG_HARDWARECONTROLLER=1
  -D DEBUG_SERVERWEB=1
  -D DEBUG_CENTRALISATEUR=1
  -D DEBUG_COMMANDPROCESSOR=1
  -D DEBUG_WIFIMANAGER=1
  -D DEBUG_HTTPWEBSOCKET=1
  -D HARDWARE_TYPE=\"EspLed25m\"     ; ou \"EspCentralisateur\"

; Script de conversion Web → C++
extra_scripts = pre:tools/Web2CPP.py

build_type = release
monitor_speed = 115200
upload_port = COM9
monitor_port = COM9
monitor_filters = esp32_exception_decoder
```

### 9.2 Sélection du type de Hardware

Pour basculer entre mode Voyant et Centralisateur, modifiez le flag dans `build_flags` :

**Mode Voyant (avec LEDs physiques)** :
```ini
-D HARDWARE_TYPE=\"EspLed25m\"
```

**Mode Centralisateur (contrôle distant)** :
```ini
-D HARDWARE_TYPE=\"EspCentralisateur\"
```
### 9.3 Paramètres modifiables

| Paramètre | Fichier | Valeur par défaut |
|-----------|---------|-------------------|
| GPIO LED Rouge | HardwareController.h | 4 |
| GPIO LED Verte | HardwareController.h | 5 |
| GPIO Switch WiFi | WiFiManager.h | 7 |
| SSID AP | WiFiManager.h | "ESP32-S3" |
| Password AP | WiFiManager.h | "123456789" |
| Port UDP Discovery | Discovery.h | 5000 |
| Intervalle beacon | Discovery.cpp | 5000 ms |

---

## 10. Compilation et déploiement

### 10.1 Prérequis

- [PlatformIO](https://platformio.org/) installé (extension VS Code ou CLI)
- Python 3.x (pour le script Web2CPP.py)
- Carte ESP32-C3 ou ESP32-S3

### 10.2 Commandes PlatformIO

**Compiler le projet**
```bash
pio run
```

**Compiler et uploader**
```bash
pio run --target upload
```

**Moniteur série**
```bash
pio device monitor
```

**Nettoyer le build**
```bash
pio run --target clean
```

**Changer d'environnement**
```bash
# Pour ESP32-C3
pio run -e esp32-c3-devkitc-02

# Pour ESP32-S3
pio run -e esp32s3n16r8
```

### 10.3 Tâches VS Code

Le projet inclut des tâches PlatformIO pré-configurées :

- **Convert Web folder to assets.h and .cpp** : Génère les assets web
- **Sync SquareLine UI** : Synchronise l'interface SquareLine (si utilisée)

Exécution : `Terminal` → `Run Task...` → Sélectionner la tâche

### 10.4 Process de compilation

1. **Pre-build** : `Web2CPP.py` convertit les fichiers du dossier `web/` en assets C++
2. **Compilation** : Tous les fichiers `.cpp` sont compilés
3. **Link** : Génération du firmware `.bin`
4. **Upload** : Flash vers l'ESP32 via USB

### 10.5 Conversion Web → C++

Le script [tools/Web2CPP.py](tools/Web2CPP.py) :
- Lit tous les fichiers dans [web/](web/)
- Minifie HTML, CSS et JS
- Génère [src/ServerWeb/web_assets.h](src/ServerWeb/web_assets.h) (déclarations)
- Génère [src/ServerWeb/web_assets.cpp](src/ServerWeb/web_assets.cpp) (données + routes)

Ce script est exécuté automatiquement avant chaque compilation via `extra_scripts = pre:tools/Web2CPP.py`

---

## 11. Dépannage

### 11.1 L'ESP32 ne démarre pas en mode AP

**Vérifier :**
- GPIO 7 doit être flottant (pull-up interne) ou HIGH
- Le condensateur de découplage sur GPIO 7

**Solution :**
```cpp
// Forcer le mode AP temporairement
WiFi.mode(WIFI_AP);
WiFi.softAP("ESP32-S3", "123456789");
```

### 11.2 Impossible de se connecter au WiFi

**Vérifier :**
- SSID : `ESP32-S3`
- Password : `123456789` (exactement 9 caractères)
- Distance au device

### 11.3 Les LEDs ne fonctionnent pas

**Vérifier :**
- Mode matériel : `HARDWARE_TYPE="EspLed25m"` (pas Centralisateur)
- Branchement sur GPIO 4 (rouge) et GPIO 5 (verte)
- Résistance de limitation
- Polarité des LEDs

**Test en mode série :**
```cpp
// Dans le Serial Monitor
HardwareController::setRed(255);
HardwareController::setGreen(255);
```

### 11.4 WebSocket ne se connecte pas

**Vérifier :**
- Connexion WiFi établie
- Adresse IP correcte (192.168.4.1 en mode AP)
- Console navigateur pour les erreurs JS

### 11.5 Le jeu ne démarre pas

**Vérifier :**
- Discipline sélectionnée
- État "WaitStart" affiché
- Bouton START actif (connexion OK)

### 11.6 Logs série

Activer le monitoring pour voir les logs :
```bash
pio device monitor
```

Messages typiques :
```
[Main] Voyant25m V2 - ESP32-C3/S3
[WiFi] Mode AP démarré
[WiFi] IP: 192.168.4.1
[WS] Client HTTP connecté
[Game] État: Rouge
[Game] État: Vert
[HardwareController] R:0 G:255
```

### 11.7 Problèmes de compilation

**Erreur "Web2CPP.py not found"**
- Vérifier que Python est installé
- Vérifier le chemin dans `extra_scripts`

**Erreur de mémoire insuffisante**
- Utiliser ESP32-S3 avec PSRAM
- Réduire les assets web (minification)

**Erreur WebSocket library**
- Vérifier versions des librairies dans `platformio.ini`
- Nettoyer et recompiler : `pio run --target clean`

---

## 12. Système Centralisateur

### 12.1 Vue d'ensemble

Le système centralisateur permet de contrôler plusieurs voyants ESP32 depuis une seule interface web. Il utilise le même firmware que les voyants mais configuré avec `HARDWARE_TYPE="EspCentralisateur"`.

### 12.2 Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                    Centralisateur ESP32                         │
│                                                                  │
│  ┌─────────────┐  ┌──────────────┐  ┌─────────────────┐       │
│  │ Web Server  │  │  Discovery   │  │  CentralWS      │       │
│  │   (HTTP)    │  │    (UDP)     │  │  Manager        │       │
│  └─────────────┘  └──────────────┘  └─────────────────┘       │
│         │                │                    │                 │
└─────────┼────────────────┼────────────────────┼─────────────────┘
          │                │                    │
          ▼                ▼                    ▼
    ┌──────────┐    ┌──────────┐        WebSocket Clients
    │  Client  │    │  Beacon  │              │
    │   Web    │    │  Listen  │              │
    └──────────┘    └──────────┘       ┌──────┴───────┐
                                        │              │
                                   ┌────▼────┐   ┌────▼────┐
                                   │Voyant 1 │   │Voyant 2 │
                                   │ESP32 LED│   │ESP32 LED│
                                   └─────────┘   └─────────┘
```

### 12.3 Fonctionnalités

#### Découverte automatique
Le centralisateur écoute les beacons UDP envoyés par les voyants et construit automatiquement la liste des devices disponibles.

#### Commandes synchronisées
- **Start** : Lance tous les voyants simultanément
- **Stop** : Arrête tous les voyants
- **ChangeDiscipline** : Change la discipline sur tous les voyants
- **SkipReload** : Passe le rechargement sur tous les voyants

#### Supervision
- État en temps réel de chaque voyant
- Indicateur de connexion
- Affichage de l'état du jeu (WaitStart, Rouge, Vert, etc.)

### 12.4 Communication WebSocket Centralisateur

#### Messages du Client Web → Centralisateur

**Start Game**
```json
{
  "type": "command",
  "command": "start"
}
```

**Stop Game**
```json
{
  "type": "command",
  "command": "stop"
}
```

**Change Discipline**
```json
{
  "type": "command",
  "command": "changeDiscipline",
  "disciplineId": 3
}
```

**Skip Reload**
```json
{
  "type": "command",
  "command": "skipReload"
}
```

#### Messages Centralisateur → Client Web

**Device List Update**
```json
{
  "type": "event",
  "event": "deviceListUpdate",
  "devices": [
    {
      "id": "ESP32_AABBCC",
      "ip": "192.168.1.100",
      "name": "Voyant 1",
      "type": "EspLed25m",
      "connected": true,
      "state": {
        "gameState": 0,
        "currentDiscipline": 0
      }
    }
  ]
}
```

**Device State Change**
```json
{
  "type": "event",
  "event": "deviceStateChange",
  "deviceId": "ESP32_AABBCC",
  "state": {
    "gameState": 2,
    "currentDiscipline": 3,
    "tempsRestant": 7000
  }
}
```

### 12.5 Configuration Centralisateur

Pour compiler en mode centralisateur, modifier [platformio.ini](platformio.ini#L23) :

```ini
build_flags = 
  -D DEBUG_DISCOVERY=1
  -D DEBUG_GAMEENGINE=1
  -D DEBUG_HARDWARECONTROLLER=1
  -D DEBUG_SERVERWEB=1
  -D DEBUG_CENTRALISATEUR=1
  -D DEBUG_COMMANDPROCESSOR=1
  -D DEBUG_WIFIMANAGER=1
  -D DEBUG_HTTPWEBSOCKET=1
  -D HARDWARE_TYPE=\"EspCentralisateur\"
```

### 12.6 Modules spécifiques Centralisateur

#### CentralWebSocket

**Fichiers** : [src/WebSocket/CentralWebSocket/CentralWebSocket.h](src/WebSocket/CentralWebSocket/CentralWebSocket.h), [CentralWebSocket.cpp](src/WebSocket/CentralWebSocket/CentralWebSocket.cpp)

Gère les connexions WebSocket vers les voyants distants et transmet les commandes depuis l'interface web.

**API** :
- `CentralWebSocket::begin()` : Initialise le système
- `CentralWebSocket::connectToDevice(ip, port)` : Connexion à un voyant
- `CentralWebSocket::sendCommandToAll(cmd)` : Envoie une commande à tous les voyants
- `CentralWebSocket::update()` : Mise à jour des connexions

#### CentralMsgSchema

**Fichiers** : [src/WebSocket/CentralWebSocket/CentralMsgSchema.h](src/WebSocket/CentralWebSocket/CentralMsgSchema.h), [CentralMsgSchema.cpp](src/WebSocket/CentralWebSocket/CentralMsgSchema.cpp)

Définit le format des messages échangés entre le centralisateur et les voyants.

**Types de messages** :
- `MessageType::Command` : Commande du centralisateur vers voyant
- `MessageType::Event` : Événement du voyant vers centralisateur
- `MessageType::Response` : Réponse à une commande

**Commandes** :
- `CommandType::Start` : Démarrer le jeu
- `CommandType::Stop` : Arrêter le jeu
- `CommandType::ChangeDiscipline` : Changer de discipline
- `CommandType::SkipReload` : Passer le rechargement

### 12.7 Documentation complète

Pour plus de détails sur l'architecture et les spécifications du centralisateur, consultez [Centralisateur.md](Centralisateur.md).

---

## � Structure du Projet

```
Prestatir_Voyant25m/
├── .pio/                       # Build artifacts PlatformIO
├── .vscode/                    # Configuration VS Code
├── Docs/                       # Documentation supplémentaire
├── include/                    # Headers publics
│   ├── debug.h                # Macros de debug
│   └── README
├── lib/                        # Bibliothèques locales
│   └── README
├── src/                        # Code source principal
│   ├── main.cpp               # Point d'entrée
│   ├── Discovery/             # Découverte UDP
│   │   ├── Discovery.h
│   │   └── Discovery.cpp
│   ├── GameEngine/            # Moteur de jeu
│   │   ├── GameEngine.h
│   │   ├── GameEngine.cpp
│   │   └── Disciplines.h
│   ├── HardwareController/    # Contrôle hardware (LEDs)
│   │   ├── HardwareController.h
│   │   └── HardwareController.cpp
│   ├── ServerWeb/             # Serveur web et assets
│   │   ├── web_server.h
│   │   ├── web_server.cpp
│   │   ├── web_assets.h       # Généré par Web2CPP.py
│   │   └── web_assets.cpp     # Généré par Web2CPP.py
│   ├── WebSocket/             # Communication WebSocket
│   │   ├── WSManager.h
│   │   ├── WSManager.cpp
│   │   ├── HTTP/              # WebSocket HTTP (voyant)
│   │   │   ├── HTTPWebSocket.h
│   │   │   ├── HTTPWebSocket.cpp
│   │   │   ├── HTTPMsgSchema.h
│   │   │   └── HTTPMsgSchema.cpp
│   │   └── CentralWebSocket/  # WebSocket Central (centralisateur)
│   │       ├── CentralWebSocket.h
│   │       ├── CentralWebSocket.cpp
│   │       ├── CentralMsgSchema.h
│   │       └── CentralMsgSchema.cpp
│   ├── WiFiManager/           # Gestion WiFi AP/STA
│   │   ├── WiFiManager.h
│   │   └── WiFiManager.cpp
│   └── Utils/                 # Utilitaires
├── test/                       # Tests unitaires
│   └── README
├── Tools/                      # Scripts de build
│   └── Web2CPP.py             # Conversion Web → C++
├── web/                        # Interface web (sources)
│   ├── index.html             # Page d'accueil/portail
│   ├── Game/                  # Pages de jeu
│   │   ├── ChoixDiscipline.html
│   │   ├── ChoixDiscipline.js
│   │   ├── ConfigPersoGame.html
│   │   ├── ConfigPersoGame.js
│   │   ├── Game.html
│   │   ├── Game.js
│   │   └── GameEngine.js      # Client WebSocket
│   ├── Option/                # Configuration
│   │   ├── Option.html
│   │   └── Option.js
│   ├── Utils/                 # Utilitaires web
│   │   ├── connectionStatus.js
│   │   ├── NoSleep.js
│   │   ├── Portail.html
│   │   ├── Portail.js
│   │   └── oldstyle.css
│   └── Wifi/                  # Configuration WiFi
│       ├── WiFiConfig.html
│       └── WiFiConfig.js
├── Centralisateur.md          # Doc spécifique centralisateur
├── platformio.ini             # Configuration PlatformIO
└── README.md                  # Ce fichier
```

---

## �📝 Changelog

### Version 2.0 (Actuelle)
- ✨ **Nouveau** : Support ESP32-C3 en plus de l'ESP32-S3
- ✨ **Nouveau** : Système centralisateur pour contrôle multi-cibles
- ✨ **Nouveau** : Architecture modulaire HardwareController
- ✨ **Nouveau** : Communication WebSocket centralisateur/voyants
- ✨ **Nouveau** : Découverte automatique UDP pour centralisateur
- ✨ **Nouveau** : Interface web centralisée
- 🔧 Amélioration du système de WebSocket (HTTP + Central)
- 🔧 Refactoring des modules (namespaces)
- 🔧 Support de deux types de hardware (EspLed25m / EspCentralisateur)

### Version 1.0
- Implémentation initiale
- 9 disciplines prédéfinies
- Mode AP et STA
- Interface web responsive
- Communication WebSocket temps réel
- Découverte UDP

---

## 📄 Licence

Ce projet est destiné à un usage personnel pour stand de tir sportif.

---

## 🔗 Ressources

- [PlatformIO Documentation](https://docs.platformio.org/)
- [ESP32 Arduino Core](https://github.com/espressif/arduino-esp32)
- [ESPAsyncWebServer](https://github.com/dvarrel/ESPAsyncWebSrv)
- [ArduinoJson](https://arduinojson.org/)
- [WebSockets Library](https://github.com/Links2004/arduinoWebSockets)

---

## 📧 Support

Pour toute question ou problème :
1. Consulter la section [Dépannage](#11-dépannage)
2. Vérifier les logs série avec `pio device monitor`
3. Consulter [Centralisateur.md](Centralisateur.md) pour le mode centralisateur

---

*Documentation générée pour Voyant 25m V2 - ESP32-S3/C3 - Version 2.0*
*Dernière mise à jour : Janvier 2026*
