# GOLD OBJECTIF — L’API idéale de Prestatir Network

Si je devais repartir d'une feuille blanche, avec toute l'expérience acquise sur Prestatir Network, je chercherais à construire **une bibliothèque qui me permette de penser uniquement à ce que doit faire mon appareil.**

Je vais te montrer exactement le genre de code que j'aimerais écrire, sans me préoccuper pour l'instant des contraintes de notre architecture actuelle.

Prenons comme exemple un afficheur connecté programmable, capable de fonctionner seul ou en groupe.

Tout ce qui suit est une **proposition d'API idéale**, pas du code déjà disponible.

## 1. Déclarer mon appareil

Dans un fichier `Config.h` :

```cpp
#pragma once

#include <PrestatirNetwork.h>

DeviceConfig config = {
    .product = "Afficheur",
    .version = "1.0.0",

    .wifi    = true,
    .web     = true,
    .radio   = true,
    .group   = true,
    .sync    = true,
    .battery = true,
    .ota     = true,

    .maxMembers = 5
};
```

C'est tout ce que je veux avoir à connaître de l'infrastructure.

Les paramètres avancés seraient disponibles uniquement si j'ai besoin de les personnaliser.

## 2. Déclarer mes données métier

Je veux simplement utiliser des variables C++ classiques.

```cpp
enum class Mode {
    Idle,
    Animation,
    Message
};

struct AppState {
    Mode mode = Mode::Idle;
    bool running = false;
    int brightness = 80;
    int counter = 0;
};

AppState state;
```

Puis déclarer celles que je souhaite rendre accessibles :

```cpp
void registerStates() {

    device.state("mode",       state.mode);
    device.state("running",    state.running);
    device.state("brightness", state.brightness);
    device.state("counter",    state.counter);

}
```

Le socle s'occupe automatiquement :

- De détecter les changements.
- De publier les valeurs.
- De leur sérialisation.
- De leur disponibilité pour les interfaces clientes.
- De leur retransmission après reconnexion.

Je ne veux pas avoir à écrire une fonction de comparaison de deux structures.

## 3. Déclarer mes commandes

C'est probablement ici que je voudrais le plus de simplicité.

```cpp
void registerCommands() {

    device.command("setMode",       setMode);
    device.command("setBrightness", setBrightness);
    device.command("start",         start);
    device.command("stop",          stop);
    device.command("reset",         reset);

}
```

Chaque commande correspond directement à une fonction métier.

Je ne veux pas déclarer son nom à cinq endroits différents.

### Avec des paramètres

```cpp
void setBrightness(Command& cmd) {

    int value = cmd.get<int>("value");

    if (value < 0 || value > 100) {
        cmd.reject("invalid-brightness");
        return;
    }

    state.brightness = value;

    display.setBrightness(value);

    cmd.success();
}
```

Ou mieux encore, avec une validation déclarative :

```cpp
device.command("setBrightness", setBrightness)
      .parameter("value", Integer, 0, 100);
```

Ainsi, ma fonction métier reçoit uniquement des paramètres déjà validés.

## 4. Écrire mes fonctions métier

C'est ici que je souhaite passer 90 % de mon temps de développement.

```cpp
void start(Command& cmd) {

    if (state.running) {
        cmd.reject("already-running");
        return;
    }

    if (state.mode == Mode::Idle) {
        cmd.reject("no-mode-selected");
        return;
    }

    display.start();

    state.running = true;

    cmd.success();
}
```

```cpp
void stop(Command& cmd) {

    display.stop();

    state.running = false;

    cmd.success();
}
```

```cpp
void reset(Command& cmd) {

    state.counter = 0;

    cmd.success();
}
```

Aucune connaissance du protocole réseau.

La fonction ne sait même pas si la commande provient du navigateur, d'un PC, d'un autre ESP32 ou d'un bouton local.

Et sauf besoin particulier, elle n'a pas à le savoir.

## 5. Lire les informations du socle

Je souhaiterais disposer d'une API organisée par domaine, facilement découvrable grâce à l'autocomplétion de VS Code.

```cpp
// Identité
device.identity.name();
device.identity.mac();
device.identity.version();

// Réseau
device.network.connected();
device.network.ip();
device.network.available();

// Groupe
device.group.active();
device.group.isCoordinator();
device.group.isParticipant();
device.group.size();

// Synchronisation
device.sync.ready();
device.sync.uncertainty();

// Batterie
device.battery.percent();
device.battery.voltage();
device.battery.low();

// Maintenance
device.ota.available();
device.ota.updating();
```

Pas besoin de connaître la structure interne d'un `GroupEngine`, d'un `ClockExchange` ou d'un `GroupEndpoint`.

## 6. Réagir aux événements du socle

Je voudrais pouvoir m'abonner uniquement aux événements qui m'intéressent.

```cpp
void registerEvents() {

    device.on(Event::Connected, onConnected);

    device.on(Event::Disconnected, onDisconnected);

    device.on(Event::GroupJoined, onGroupJoined);

    device.on(Event::GroupLeft, onGroupLeft);

    device.on(Event::BatteryLow, onBatteryLow);

}
```

Avec des fonctions très simples :

```cpp
void onBatteryLow() {
    display.showWarning();
}
```

Le produit décide du comportement métier. Le socle détecte la situation.

## 7. Publier mes propres événements

Si quelque chose se produit spontanément dans mon application :

```cpp
void onButtonPressed() {

    state.counter++;

    device.emit("button.pressed", state.counter);

}
```

Je voudrais que cette information soit accessible aux interfaces intéressées, sans avoir à construire moi-même une trame JSON.

Avec une distinction fondamentale :

| Type | Signification |
|---|---|
| `state` | Ce qui est vrai maintenant |
| `event` | Ce qui vient de se produire |
| `command` | Ce que je demande de faire |
| `result` | Le résultat de cette demande |

## 8. Enregistrer mes paramètres

La persistance devrait également être déclarative.

```cpp
void registerSettings() {

    device.setting("brightness", state.brightness)
          .range(0, 100)
          .defaultValue(80);

}
```

Le socle se charge de la lecture en mémoire persistante, de la validation et de la gestion des erreurs d'enregistrement.

Je conserve néanmoins la maîtrise du moment où l'enregistrement définitif est demandé.

## 9. Mon programme principal idéal

Et c'est là qu'on voit si notre bibliothèque est réellement réussie.

```cpp
#include <PrestatirNetwork.h>
#include "Config.h"
#include "Display.h"
#include "Commands.h"

Device device(config);

void setup() {

    Serial.begin(115200);

    display.begin();

    registerStates();
    registerCommands();
    registerEvents();
    registerSettings();

    if (!device.begin()) {
        Serial.println(device.lastError());
        return;
    }
}

void loop() {

    device.update();

    display.update();

    application.update();

}
```

**Voilà le niveau de simplicité que je viserais.**

## 10. À quoi ressemblerait le projet ?

```text
MonAppareil/
│
├── src/
│   ├── main.cpp
│   ├── Config.h
│   ├── State.h
│   ├── Commands.cpp
│   │
│   ├── Application/
│   │   ├── Application.h
│   │   └── Application.cpp
│   │
│   └── Hardware/
│       ├── Display.h
│       └── Display.cpp
│
├── web/
│   ├── index.html
│   ├── app.js
│   └── style.css
│
└── platformio.ini
```

Aucun dossier réseau dans le produit.

Aucun serveur Web à construire manuellement.

Aucun protocole radio à redéfinir pour les opérations standard.

## 11. Et côté interface Web ?

Je souhaiterais exactement la même philosophie.

```javascript
const device = new Prestatir();

device.connect();
```

### Lire les états

```javascript
device.onState(state => {

    document.querySelector("#counter").textContent =
        state.counter;

});
```

### Envoyer une commande

```javascript
await device.command("setBrightness", {
    value: 75
});
```

### Recevoir un événement

```javascript
device.on("button.pressed", event => {

    console.log(event);

});
```

La reconnexion, le journal des commandes et la gestion des erreurs de transport restent dans la bibliothèque JavaScript.

## 12. Comment je construirais le socle derrière cette API ?

Je distinguerais trois niveaux.

```mermaid
flowchart TB
    subgraph L1["Niveau 1 — Développeur produit"]
        A[Configuration]
        B[Commandes métier]
        C[États métier]
        D[Application]
    end

    subgraph L2["Niveau 2 — API publique Prestatir"]
        E[Device]
        F[Command]
        G[State]
        H[Event]
        I[Settings]
    end

    subgraph L3["Niveau 3 — Moteurs internes"]
        J[Wi-Fi et ESP-NOW]
        K[Transactions]
        L[Groupes]
        M[Synchronisation]
        N[HTTP et WebSocket]
        O[Persistance]
        P[Batterie et OTA]
    end

    L1 --> L2
    L2 --> L3
```

L'important est que **le niveau 1 n'ait jamais besoin de connaître le niveau 3 pour les usages courants**.

Un accès avancé pourrait toujours être disponible lorsque le produit présente un besoin véritablement particulier.

## 13. Les exigences que je fixerais pour cette bibliothèque

| Critère | Objectif |
|---|---|
| Créer un appareil minimal | Moins de 30 lignes |
| Ajouter une commande simple | Une déclaration et une fonction |
| Ajouter un état | Une déclaration |
| Ajouter un événement simple | Une déclaration et une émission |
| Activer une fonctionnalité standard | Une option de configuration |
| Modifier le protocole pour une nouvelle commande standard | Jamais |
| Écrire du JSON dans le métier courant | Jamais |
| Manipuler des templates complexes dans le produit | Jamais |
| Modifier le socle pour un nouveau produit standard | Jamais |

Avec, en interne, des allocations maîtrisées, des capacités bornées et des erreurs explicites. La simplicité de l'API ne doit pas se payer par une consommation mémoire incontrôlée sur ESP32.

---

## Mon avis sur notre projet actuel

Je ne jetterais surtout pas tout le travail réalisé.

Nous avons construit beaucoup de mécanismes techniques nécessaires et déjà éprouvés en simulation. En revanche, nous les avons rendus beaucoup trop visibles pour le développeur produit.

Il nous manque principalement **une véritable API publique de haut niveau**, accompagnée d'une rationalisation des composants internes qui font doublon.

Et je pousserais même le raisonnement plus loin :

> Un développeur qui découvre Prestatir Network devrait pouvoir créer son premier appareil connecté sans jamais ouvrir un seul fichier source de Prestatir Network.

Pour moi, c'est le meilleur indicateur de réussite de notre future architecture.
