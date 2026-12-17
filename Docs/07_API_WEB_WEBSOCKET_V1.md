# Prestatir — API locale HTTP et WebSocket pour Android et iOS

**Contrat du 17 décembre 2026.** Protocole WebSocket **`v: 1`** ; firmware utilisant le protocole radio **PNX v1**. Les deux versions sont indépendantes. Le téléphone ne parle jamais directement le protocole radio.

## Sommaire

1. [Connexion et identités](#1-connexion-et-identités)
2. [Routes HTTP](#2-routes-http)
3. [Ouverture et maintien du WebSocket](#3-ouverture-et-maintien-du-websocket)
4. [État complet du voyant](#4-état-complet-du-voyant)
5. [Commandes et confirmations](#5-commandes-et-confirmations)
6. [Les 13 actions](#6-les-13-actions)
7. [Exemple de groupe à trois voyants](#7-exemple-de-groupe-à-trois-voyants)
8. [Réglages et aperçu](#8-réglages-et-aperçu)
9. [Reconnexion et résultat inconnu](#9-reconnexion-et-résultat-inconnu)
10. [Erreurs et fermetures](#10-erreurs-et-fermetures)
11. [Intégration mobile et recette](#11-intégration-mobile-et-recette)
12. [Diagnostic et sources](#12-diagnostic-et-sources)

**Parcours minimal :** rejoindre le Wi-Fi du futur maître → lire `GET /api/status` → ouvrir `/ws` → envoyer `hello` → recevoir `welcome` et un premier `state` valide → acquitter si négocié → `create` → `pair` pour chaque membre. Les exemples utilisent des identifiants fictifs. Les blocs `jsonl` montrent **un message WebSocket texte par ligne**, jamais un tableau ni un envoi groupé.

## 1. Connexion et identités

| Paramètre | Valeur actuelle |
|---|---|
| Wi-Fi du banc | `Prestatir-test-XXXXXX` ; suffixe de la MAC locale, réseau ouvert sans Internet |
| HTTP | `http://192.168.4.1` sur le réseau du voyant |
| WebSocket | `ws://192.168.4.1/ws`, port 80, sans sous-protocole applicatif à déclarer |
| Capacité actuelle | 1 appareil associé au point d’accès, jusqu’à 4 connexions WebSocket ; préférer **une seule connexion partagée par toutes les vues** |
| Groupe | Jusqu’à 5 voyants, maître compris ; jusqu’à 16 voisins mémorisés |
| Transport | JSON UTF-8, clés sensibles à la casse. Pas de TLS, de compte ni de jeton d’authentification dans cette version de banc. Ne pas exposer le service à Internet. |

Le téléphone reste connecté au **même voyant** pendant la gestion du groupe. Les autres voyants apparaissent dans `devices` ; il ne faut pas changer de Wi-Fi pour chaque `pair`. Tous les points d’accès peuvent avoir la même IP. Vérifier `self` à chaque connexion, particulièrement après une bascule réseau. L’adresse du point d’accès fournie par le système mobile n’est pas nécessairement la MAC `self` attendue par l’API.

| Identifiant | Produit par | Rôle |
|---|---|---|
| `self`, `mac`, `owner` | Voyants | MAC `AA:BB:CC:DD:EE:FF`. Utiliser les valeurs de l’API, normalisées en majuscules. Le nom personnalisé est uniquement un libellé. |
| `client` | Application | 16 caractères hexadécimaux **minuscules** (`[0-9a-f]{16}`), par exemple 8 octets aléatoires encodés en hexadécimal. Stable lors d’une reconnexion, distinct par client indépendant. Ce n’est pas un secret. |
| `bootId` | Voyant local | Identifie un démarrage. Un changement invalide les opérations de l’ancien démarrage. |
| `seq` | Application | Numéro croissant de commande pour ce `client`. Compteur indépendant pour les sauvegardes. |
| `requestId` | Serveur | Identifie l’opération acceptée ; `0` pour une commande rejetée avant exécution. |
| `groupId`, `sessionId` | Firmware | Groupe temporaire et série courante. Ne pas les inventer ni les ajouter aux requêtes. |
| `state.revision` | Serveur | Numéro de publication WebSocket. N’est ni `settings.revision` ni `seq`. |
| `status.settings.revision` | Serveur | Version des réglages pour éviter l’écrasement d’un autre brouillon. |

Notation : `u32` = entier JSON de 0 à 4 294 967 295 inclus, **pas** une chaîne ni un nombre signé sur 32 bits. Utiliser par exemple `Long` en Kotlin ou `UInt32` en Swift. Les durées sont en millisecondes sauf mention contraire. Les horodatages ESP ne sont pas des dates calendaires ; ne pas les soustraire à l’heure du téléphone.

## 2. Routes HTTP

`GET /api/status` ajoute `neighbors` à la réponse HTTP (pas aux états WebSocket du voyant).
Chaque voisin PND v2 expose `mac`, `bootId`, `name`, `productId`, `capabilityMask`, `ageMs`
([format et codes](../../Prestatir_Network/README.md#découverte-multi-produit)).
Cette liste alimente Infos, pas les commandes de groupe : `devices` reste la liste métier
PNX du voyant. Les deux annonces expirent indépendamment.
Le champ `devices[].name` vient de la présence correspondant à la même MAC et au même
démarrage. Il vaut `""` en l’absence de nom ou de correspondance. Ne jamais identifier un appareil par son nom.

| Méthode et chemin | Réponse et usage |
|---|---|
| `GET /api/status` | `200 application/json`, objet `status` directement, sans enveloppe WebSocket. Lecture ponctuelle de l’identité et diagnostic. |
| `GET /api/disciplines` | `200 application/json`, catalogue ci-dessous. |
| `GET /ota.html` | Page autonome de mise à jour, sans création automatique de groupe. |
| `GET /api/ota` | Métadonnées `version`, `build`, `profile`, `capacity`, `self`, `bootId`, `active`. |
| `POST /api/ota` | Paquet signé brut et en-tête `X-Prestatir-Target`. `202` signifie redémarrage prévu, pas réussite confirmée. [Format et erreurs](09_MISE_A_JOUR_OTA.md#contrat-http). |
| `POST /api/action` | `405`, `{"error":"use-websocket"}`. Aucune commande REST de remplacement. |
| `GET /ws` avec mise à niveau WebSocket | Négociation WebSocket standard ; utiliser le client WebSocket de la plateforme. |
| `GET /`, `/index.html`, `/session.html`, `/game.html`, `/settings.html` | Interface de référence : Groupe, Discipline, Partie, Réglages. `/` sert `index.html`. |
| `GET /styles.css`, `/connection.js`, `/common.js`, `/devices.js`, `/session.js`, `/game.js`, `/settings.js`, `/fonts/barlow-condensed-{500,700,800}.woff2` | Ressources web ; pour les polices, choisir un seul poids. Pas nécessaires en natif. |
| `GET /_v/<empreinte>/<chemin>` | Alias exact généré pour scripts, CSS et polices, 32 premiers caractères hexadécimaux du SHA-256 du contenu embarqué. Ne pas construire ces URL dans l’application native. |
| `GET /generate_204`, `/gen_204`, `/hotspot-detect.html`, `/connecttest.txt`, `/ncsi.txt`, `/redirect`, `/fwlink` | Redirection du portail captif vers la racine. Ne pas s’en servir comme contrôle de disponibilité de l’API. |
| Autre chemin non géré | `404`, texte `Not found`. |

Les lectures JSON sont servies en `no-store`. Le contenu statique peut être en gzip (`Accept-Encoding: gzip`, `Content-Encoding: gzip`, `Vary: Accept-Encoding`). Les chemins ordinaires sont revalidés par ETag faible (`If-None-Match` égal au tag ou `*` → `304` sans corps). Les alias versionnés sont immuables un an. Il n’existe pas de liste des groupes à rejoindre, de sauvegarde des réglages par HTTP, ni d’API de commande par nom.

### Catalogue complet actuel

```json
{
  "defaultReloadMs": 60000,
  "presets": [
    {"id":1,"name":"Standard 10s","redMs":7000,"greenMs":10000,"repetitions":1},
    {"id":2,"name":"Standard 20s","redMs":7000,"greenMs":20000,"repetitions":1},
    {"id":3,"name":"Standard 150s","redMs":7000,"greenMs":150000,"repetitions":1},
    {"id":4,"name":"Precision 300s","redMs":7000,"greenMs":300000,"repetitions":1},
    {"id":5,"name":"Duel 3/7","redMs":7000,"greenMs":3000,"repetitions":5},
    {"id":6,"name":"VO 4s","redMs":7000,"greenMs":4000,"repetitions":1},
    {"id":7,"name":"VO 6s","redMs":7000,"greenMs":6000,"repetitions":1},
    {"id":8,"name":"VO 8s","redMs":7000,"greenMs":8000,"repetitions":1}
  ]
}
```

Lire le catalogue plutôt que le recopier dans l’application. Pour préparer une série, transmettre les quatre valeurs numériques, **pas** `id` ou `name`. Le nom de discipline sélectionné est une information d’affichage locale.

## 3. Ouverture et maintien du WebSocket

Envoyer des **messages texte** JSON, un objet par message, `v:1` et `type` obligatoires. Maximum **384 octets UTF-8 du client vers le voyant**, fragments cumulés, profondeur JSON limitée à 4. Ce plafond ne s’applique pas aux réponses, qui peuvent faire plusieurs kilo-octets. Accepter les champs supplémentaires ; refuser une version ou une structure obligatoire incohérente. Une application native n’a pas besoin d’envoyer `Origin` ; si présent, le serveur attend `http://` suivi de la valeur de `Host`. `Sec-Fetch-Site: cross-site` est refusé.

### 3.1 Première connexion

Client → voyant, dès l’ouverture :

```json
{"v":1,"type":"hello","client":"8c6be180ab721d09","seq":0,"stateAck":true,"pending":null}
```

`seq` est **le dernier numéro déjà attribué**, pas le prochain. Sur une première connexion, `0` convient. `pending` peut être omis ou nul ; voir la section 9 pour la reprise. Un seul `hello` par socket.

Voyant → client :

```json
{"v":1,"type":"welcome","bootId":3141592653,"stateAck":true}
```

Puis un `state` complet (section 4). **Ne pas activer les commandes sur `welcome` seul.** Vérifier l’identité, le `bootId`, la structure et la fraîcheur du premier état. Un reçu récupéré peut suivre immédiatement.

### 3.2 Acquittement des états

Seulement si `welcome.stateAck === true`, répondre après validation de chaque nouvel état, y compris le premier :

```json
{"v":1,"type":"state-ack","revision":42}
```

Il s’agit de la révision de l’enveloppe `state`, sans `bootId` ni `seq`. Une seule publication est en vol par client participant. Sans ACK, les nouveaux états de ce client attendent ; le dernier remplace les intermédiaires. Les reçus et `pong` continuent de circuler. Un ACK incorrect ou dupliqué produit `invalid-state-ack`. Si la capacité n’est pas confirmée, ne pas envoyer d’ACK.

Les révisions sont non nulles, globales au serveur, **pas nécessairement consécutives**. Réinitialiser le suivi à chaque nouvelle connexion. Après la première, accepter une révision si `0 < (nouvelle − précédente) modulo 2^32 < 2^31`. Ne pas rafraîchir le délai de validité pour un doublon ou un état ancien.

### 3.3 Maintien de la liaison

```jsonl
{"v":1,"type":"ping","id":17}
{"v":1,"type":"pong","bootId":3141592653,"id":17}
```

Première ligne : client → serveur ; seconde : réponse. `id` est un `u32` choisi par le client. Ce ping **JSON** n’est pas le ping natif WebSocket. Les `state-ack` ne remplacent pas le ping applicatif.

| Délai | Origine | Comportement |
|---|---|---|
| 5 s | Serveur | Expiration d’une connexion sans inscription. |
| 10 s | Serveur | Expiration d’une session inscrite sans activité applicative prise en compte. Envoyer les pings même si des états arrivent. |
| 3 s | Client web | Intervalle des pings après `welcome`. |
| 3 s sans nouvel état | Client web | Désactiver les contrôles, invalider l’état et se reconnecter, même si les pongs arrivent. Vérifier aussi juste avant chaque envoi. |
| 5 s sans état initial / 9 s sans pong valide | Client web | Abandonner la connexion et reprendre. |
| 12 s sans reçu terminal | Client web | Signaler une confirmation tardive, se reconnecter pour consulter le journal, sans rejouer. |

La boucle de surveillance web vérifie les délais chaque seconde. La publication est examinée toutes les 50 ms, sur changement, sinon environ toutes les 500 ms en `scheduled`/`running` et 1 s au repos. Il ne s’agit pas de garanties de livraison.

## 4. État complet du voyant

Exemple de structure avec un maître et un membre. Pour `GET /api/status`, ne conserver que l’objet sous `status`. Chaque publication est un **instantané complet**, pas un ensemble de différences à fusionner.

```json
{
  "v":1,"type":"state","revision":42,
  "status":{
    "ap":"Prestatir-test-000001","discoveryReady":true,
    "groupConfig":{"enabled":true,"canCreateGroup":true,"canBeLeader":true,
      "canBeFollower":true,"synchronized":true,"maxDevices":5,"maxPeers":16},
    "self":"02:00:00:00:00:01","role":"leader","owner":"02:00:00:00:00:01",
    "groupId":72,"bootId":3141592653,"green":false,"busy":false,
    "battery":{"state":"disabled","millivolts":null,"percent":null,"ageMs":0},
    "settings":{"name":"Poste 1","redPercent":80,"greenPercent":70,"revision":3,"saveFailed":false,"firmware":"v0.1.0 · PNX v1"},
    "series":{
      "sessionId":0,"state":"idle","phase":"idle","remainingMs":0,
      "reloadMs":60000,"redMs":7000,"greenMs":10000,"repetitions":1,
      "repetition":0,"startAtMs":0,"preparedConfirmed":false,
      "uncertain":false,"recoveryAvailable":false
    },
    "members":[
      {"mac":"02:00:00:00:00:02","paired":true,"reachable":true,"clockReady":true,
       "clockRttMs":6,"clockUncertaintyMs":4,
       "battery":{"state":"disabled","millivolts":null,"percent":null,"ageMs":240}}
    ],
    "devices":[
      {"mac":"02:00:00:00:00:02","ageMs":240,"compatible":true,"role":"follower","name":"Poste 2",
       "battery":{"state":"disabled","millivolts":null,"percent":null,"ageMs":240}}
    ],
    "droppedEvents":0,
    "radioHealth":{"dequeued":35,"stale":0,"invalid":0,"lastQueueMs":1,"maxQueueMs":4,"sendAttempts":22,"sendFailures":0},
    "operation":{
      "requestId":102,"action":"pair","sessionId":0,"startAtMs":0,
      "running":false,"scheduled":false,"recoveryPairing":false,
      "rollbackAttempted":false,"rollingBack":false,"rollbackComplete":false,
      "result":"ok","targets":[{"mac":"02:00:00:00:00:02","confirmation":"confirmed","result":"ok"}]
    }
  }
}
```

### Interprétation des champs

| Champ | Utilisation |
|---|---|
| `ap`, `self`, `bootId` | SSID, identité locale et démarrage courant. Les deux derniers déterminent le contexte de la connexion. |
| `role`, `owner`, `groupId` | `free` : libre, propriétaire nul `00:00:00:00:00:00` et groupe `0` ; `leader` : maître, `owner=self` ; `follower` : membre piloté par son maître. |
| `discoveryReady`, `busy` | Radio initialisée ; commande web en cours. Un socket ouvert ne garantit ni disponibilité ni admission. |
| `green` | Indication locale de vert, pas une confirmation pour tous les membres. |
| `devices[]` | Voisins détectés, y compris des membres ou des appareils occupés. `compatible` filtre le protocole ; `ageMs` indique l’ancienneté de l’annonce. Le nom peut être vide. |
| `identity` | Fiche locale commune : `mac` et `bootId` reprennent `self` et `bootId`, `name` est le nom d’affichage, `product` le type de produit et `version` la version du firmware sans préfixe. Absente sur les anciens firmwares, `null` si la sérialisation échoue. Ne pas utiliser le nom pour le routage. |
| `capabilities` | Liste facultative de libellés pour Infos. Ne pas en déduire des droits, des commandes à envoyer ou une compatibilité de firmware. |
| `members[]` | Membres distants du groupe, **sans le maître**. `paired` = association confirmée, `reachable` = joignable, `clockReady` = horloge qualifiée selon le firmware. Ne pas assimiler la présence dans cette liste à une association réussie. |
| `battery` | État local ou distant. Un objet distant peut être `null`. États : `disabled`, `measuring`, `normal`, `low`, `shutdown`, `fault`. Tension en mV et pourcentage estimé susceptibles d’être `null`, jamais à interpréter comme zéro. `ageMs` local vaut 0. |
| `settings` | Nom, luminosités en %, révision, échec de la dernière écriture et libellé du firmware. Ne pas interpréter ce libellé comme version WebSocket. |
| `series` | État courant de la session et de son moteur, détaillé ci-dessous. |
| `operation` | Dernière opération globale connue, éventuellement émise par un autre client. **Ne remplace jamais un reçu privé.** `requestId:0` peut correspondre à l’état initial sans commande. |
| `members[].clockRttMs`, `clockUncertaintyMs` | Meilleur aller-retour des sondes retenues (hors traitement distant) et incertitude estimée en ms. `null` si l’horloge n’est pas qualifiée. |
| `droppedEvents` | Débordements de la file locale ESP-NOW uniquement. Ce n’est pas le nombre de trames perdues sur les ondes. |
| `radioHealth` | Depuis le démarrage, compteurs 32 bits : trames retirées (`dequeued`), périmées (`stale`) ou non décodées (`invalid`) après retrait ; tentatives d’envoi (`sendAttempts`) et erreurs immédiates (`sendFailures`). Dernière attente locale et maximum en ms (`lastQueueMs`, `maxQueueMs`, zéro avant la première réception). Une soumission réussie ne confirme pas la livraison. |

Les anciens firmwares n’exposent pas `radioHealth`, `clockRttMs` ni `clockUncertaintyMs`. Ces mesures sont jointes aux états publiés, sans publication systématique à chaque trame radio.

Associer `members` et `devices` par MAC, jamais par indice, nom ou ordre d’apparition. Un membre sans annonce récente ne doit pas disparaître silencieusement de la liste du groupe. Présenter les mesures anciennes comme telles ; l’interface prend 3 s comme seuil de fraîcheur des annonces batterie. Le firmware considère `normal` et `disabled` comme prêts pour les opérations nécessitant une batterie disponible.

### Session et décompte

- `series.state` : `idle`, `prepared`, `scheduled`, `running`, `finished`.
- `series.phase` : `idle`, `scheduled`, `reloading`, `red`, `green`, `finished`. **Pas de phase `prepared`** : l’état de session et la phase sont deux notions différentes.
- `remainingMs` concerne la phase, pas toute la partie. Pour l’affichage, soustraire le temps monotone local écoulé depuis réception, borner à zéro, puis recaler sur chaque nouvel état. Ne pas inventer la phase suivante et figer le compteur si la liaison est périmée.
- `repetition` : position courante, pouvant valoir 0 ; `repetitions` : total. `startAtMs` est dans le référentiel du voyant. L’application ne programme pas l’instant de départ.
- `preparedConfirmed` indique une préparation confirmée. `uncertain` signale une situation non résolue : ne pas déclarer le groupe prêt ou libéré. `recoveryAvailable` permet de proposer la récupération explicitement.

## 5. Commandes et confirmations

Une seule commande à la fois dans l’application et une seule commande web admise à la fois sur le voyant. Avant l’envoi, vérifier l’état récent et persister l’intention localement (section 9). Exemple complet de création :

**Client → voyant**

```json
{"v":1,"type":"command","bootId":3141592653,"seq":1,"action":"create"}
```

**Voyant → client demandeur**, deux messages distincts :

```jsonl
{"v":1,"type":"command","bootId":3141592653,"seq":1,"requestId":101,"phase":"accepted","error":"none"}
{"v":1,"type":"command","bootId":3141592653,"seq":1,"requestId":101,"phase":"completed","error":"none","operation":{"requestId":101,"action":"create","sessionId":0,"startAtMs":0,"running":false,"scheduled":false,"recoveryPairing":false,"rollbackAttempted":false,"rollingBack":false,"rollbackComplete":false,"result":"ok","targets":[]}}
```

**Autre issue possible**, refus avant exécution :

```json
{"v":1,"type":"command","bootId":3141592653,"seq":1,"requestId":0,"phase":"rejected","error":"busy"}
```

| `phase` du reçu | Interprétation |
|---|---|
| `accepted` | Mise en file, pas un succès. Mémoriser `requestId` et continuer d’écouter. |
| `completed` | Traitement terminé. Vérifier `operation.requestId`, `operation.running === false`, **`operation.result`** et les cibles. `error:"none"` peut coexister avec un échec métier. |
| `rejected` | Refus journalisé, `error` vaut `busy` ou `radio-unavailable`. Ne pas attendre de `completed`. |

Corréler par connexion active, `bootId` et `seq`, puis `requestId` s’il est déjà connu. Après reconnexion, le premier reçu peut être directement terminal. Les messages `state`, `pong` et les reçus peuvent s’intercaler. Ne pas attendre une révision précise pour lire un reçu. Après succès, attendre aussi que l’état courant permette l’étape suivante.

### `operation` et `targets`

Les champs de la section 4 figurent aussi dans un reçu `completed`. `running` indique un traitement, `scheduled` une opération programmée, `recoveryPairing` un réappairage de récupération. `sessionId` et `startAtMs` peuvent être nuls au sens numérique (`0`). `targets` peut être vide ou contenir jusqu’à cinq entrées. `confirmation` vaut `pending`, `confirmed`, `rejected` ou `unconfirmed`. Ne pas présenter une cible non confirmée comme exécutée.

| `result` global ou par cible | Signification |
|---|---|
| `ok` | Opération confirmée au niveau du protocole |
| `busy` | Occupé ou état incompatible |
| `not-member` | Appartenance ou rôle requis absent |
| `unavailable` | Indisponible, incompatible ou conditions non réunies |
| `full` | Capacité atteinte |
| `stale` | Ordre périmé |
| `invalid` | Action ou configuration invalide |
| `timeout` | Pas de confirmation dans le délai prévu |

Si `rollbackAttempted` vaut `true`, chaque cible comporte aussi `rollbackRequired`, `rollbackConfirmation` et `rollbackResult`. `rollingBack` indique un repli en cours ; `rollbackComplete` confirme le repli, **pas la réussite de l’action initiale**. Sinon les trois champs supplémentaires des cibles sont absents. Un reçu n’est pas une mesure physique des LED.

## 6. Les 13 actions

Chaque ligne ci-dessous est un exemple autonome de **requête complète**. Ce catalogue n’est pas un script à exécuter dans l’ordre. Remplacer `bootId`, `seq`, MAC et valeurs de configuration par le contexte courant.

### Groupe et identification

```jsonl
{"v":1,"type":"command","bootId":3141592653,"seq":1,"action":"create"}
{"v":1,"type":"command","bootId":3141592653,"seq":2,"action":"identify","mac":"02:00:00:00:00:02"}
{"v":1,"type":"command","bootId":3141592653,"seq":3,"action":"pair","mac":"02:00:00:00:00:02"}
{"v":1,"type":"command","bootId":3141592653,"seq":4,"action":"unpair","mac":"02:00:00:00:00:02"}
{"v":1,"type":"command","bootId":3141592653,"seq":5,"action":"green-on"}
{"v":1,"type":"command","bootId":3141592653,"seq":6,"action":"green-off"}
{"v":1,"type":"command","bootId":3141592653,"seq":7,"action":"dissolve"}
```

| Action | Cible et résultat attendu |
|---|---|
| `create` | Voyant local `free` → `leader`, groupe initialement sans membre distant. La simple ouverture de `/ws` ne crée rien ; l’autocréation de la page Groupe est un choix du navigateur. |
| `identify` | `mac` obligatoire. Identification visuelle du voyant local (`self`) ou d’un voisin disponible. Ne crée pas d’association. |
| `pair` | Maître → MAC d’un voisin distinct, compatible, récemment découvert et de préférence libre. Attendre la confirmation puis vérifier `members`. Une requête par membre. |
| `unpair` | Maître → MAC d’un membre distant. Vérifier sa disparition de `members`. Ne pas utiliser pour libérer le maître. |
| `green-on` | Test collectif du vert hors série, maître et membres joignables. Pas de MAC. |
| `green-off` | Fin du test collectif. Ne remplace pas l’arrêt d’une série. |
| `dissolve` | Libération du groupe par le maître. Vérifier le résultat par cible et le retour effectif à `free` ; ne pas conclure au succès d’après le seul changement local. |

Ces actions de gestion ne sont pas destinées à un `follower`. Utiliser `idle` hors incertitude. Le firmware peut réinitialiser une session `finished` lors d’une action de gestion. L’application devrait distinguer « retirer un membre », « libérer le groupe » et « quitter la page ». Fermer un socket ne vaut aucune de ces commandes.

### Série

```jsonl
{"v":1,"type":"command","bootId":3141592653,"seq":8,"action":"series-prepare","config":{"reloadMs":60000,"redMs":7000,"greenMs":10000,"repetitions":1}}
{"v":1,"type":"command","bootId":3141592653,"seq":9,"action":"series-start"}
{"v":1,"type":"command","bootId":3141592653,"seq":10,"action":"series-skip-reload"}
{"v":1,"type":"command","bootId":3141592653,"seq":11,"action":"series-stop"}
{"v":1,"type":"command","bootId":3141592653,"seq":12,"action":"series-cancel"}
{"v":1,"type":"command","bootId":3141592653,"seq":13,"action":"series-recover"}
```

| Action | Intention et contrôle côté application |
|---|---|
| `series-prepare` | Préparer sans démarrer. Maître, groupe disponible, membres associés, joignables et `clockReady`. Fournir `config`. Vérifier `prepared` et `preparedConfirmed`. Le serveur attribue l’identifiant de session. |
| `series-start` | Lancer une série préparée et confirmée. Attendre le résultat et suivre `scheduled`/`running`. |
| `series-skip-reload` | Passer la phase `reloading` seulement. Le navigateur vérifie aussi la disponibilité des horloges et la marge de 500 ms sur le temps restant estimé. |
| `series-stop` | Demander l’arrêt de la partie. Vérifier résultat, confirmations, état final et `uncertain`. Une perte de réseau n’équivaut pas à cette commande. |
| `series-cancel` | Annuler une préparation ou revenir de `finished` à `idle`. Pas de `sessionId` envoyé : le firmware utilise la session locale courante. |
| `series-recover` | À proposer uniquement si `recoveryAvailable` et après confirmation explicite. Vise à rétablir une situation de groupe connue, sans préparer ni relancer de partie. Vérifier que l’incertitude est levée. |

`config` contient **quatre entiers obligatoires**. Côté firmware : `reloadMs` et `redMs` ≥ 0, `greenMs` ≥ 1, chacun `u32`, `repetitions` de 1 à 255. Le total `reloadMs + (redMs + greenMs) × repetitions` doit être ≤ 2 147 483 647 ms. Calculer en 64 bits. Une erreur de forme peut produire `invalid-command` ; une configuration décodable mais non valide peut aboutir à `completed` avec `result:"invalid"`.

**Choix de l’interface web, pas limites générales du protocole :** rechargement 5 à 180 s par pas de 5 s ; en mode personnalisé rouge 0 à 30 s, vert 1 à 90 s, répétitions 1 à 20. Certains préréglages dépassent ces limites personnalisées. « Recommencer » et « Changer de discipline » ne sont pas des noms d’action supplémentaires : préparer une nouvelle configuration après la fin, ou revenir à l’attente avant de choisir.

## 7. Exemple de groupe à trois voyants

Supposons `self=02:00:00:00:00:01` et deux appareils libres compatibles se terminant par `02` et `03`. Après l’ouverture décrite en section 3 :

```jsonl
{"v":1,"type":"command","bootId":3141592653,"seq":1,"action":"create"}
{"v":1,"type":"command","bootId":3141592653,"seq":2,"action":"pair","mac":"02:00:00:00:00:02"}
{"v":1,"type":"command","bootId":3141592653,"seq":3,"action":"pair","mac":"02:00:00:00:00:03"}
```

**Attendre entre les lignes :**

1. Après `create`, reçu terminal `ok`, état `leader`, `owner=self`, `groupId` non nul et `busy:false`.
2. Après chaque `pair`, reçu terminal `ok`, puis présence de la MAC attendue et `paired:true`. Si l’association échoue, conserver à l’écran le groupe réel ; ne pas ajouter le poste localement comme si l’opération avait réussi.
3. Pour afficher « 3 voyants », compter le maître et les deux membres confirmés. Avant préparation, vérifier aussi `reachable`, `clockReady`, les batteries et l’absence d’incertitude. Pendant l’attente, continuer les ACK et pings.
4. Pour retirer uniquement le troisième : `unpair` avec sa MAC. Pour tout libérer : `dissolve` sans MAC depuis une situation de repos. En cas d’enchaînement, utiliser un nouveau `seq` à chaque intention.
5. Pour recréer un groupe après libération, attendre `free`, puis envoyer un nouveau `create` seulement sur intention utilisateur. Ne pas relancer `create` à chaque réception d’un état libre.

## 8. Réglages et aperçu

Type `settings`, **distinct de `command`**. Accessible sur le voyant local libre ou maître, en `idle` ou `finished`. Les niveaux sont des pourcentages entiers de **10 à 100 inclus**. Les clés de requête sont `red` et `green`, alors que la réponse d’état utilise `redPercent` et `greenPercent`.

```jsonl
{"v":1,"type":"settings","bootId":3141592653,"mode":"preview","red":80,"green":70,"litRed":true,"litGreen":false}
{"v":1,"type":"settings","bootId":3141592653,"mode":"preview-end"}
{"v":1,"type":"settings","bootId":3141592653,"mode":"save","seq":1,"revision":3,"name":"Poste 1","red":80,"green":70}
```

- `preview` : deux booléens obligatoires ; aperçu local non persistant, sans reçu positif. Le web renouvelle chaque seconde, le firmware laisse expirer après 3 s. Un aperçu peut être ignoré, notamment sur un suiveur ou pendant une sauvegarde en attente.
- `preview-end` : mettre fin à l’aperçu en quittant la vue ou en passant en arrière-plan si la liaison est valide. Ne pas utiliser `0` comme luminosité.
- `save` : `seq` non nul indépendant du journal des commandes. `revision` est celle **du début de l’édition**, pas la dernière reçue à l’instant de sauvegarder. `name` est obligatoire, `""` efface le nom. Sinon UTF-8 valide, maximum 20 caractères et 60 octets, sans caractères de contrôle. Vérifier également la taille de tout le JSON encodé.
- Les réglages du maître ne sont pas enregistrés dans la mémoire persistante des suiveurs. Les niveaux utilisés par le groupe sont transmis lors de la préparation, en mémoire de travail.

Réponse privée de sauvegarde :

```json
{"v":1,"type":"settings-result","bootId":3141592653,"seq":1,"error":"none"}
```

Seul ce reçu sur la bonne connexion avec les bons `bootId` et `seq` confirme l’écriture. `error` : `none`, `stale` (révision différente ou manquante), `busy`, `invalid-settings`, `series-active`, `follower`, `storage` ou `restarted`. Certaines erreurs de forme sans séquence exploitable et erreurs d’aperçu utilisent une trame `error`.

Conserver le brouillon en cas de conflit et faire choisir entre rechargement et nouvelle édition. Une tentative d’écriture en stockage peut incrémenter `revision` même en cas d’échec : relire `settings` et `saveFailed`. Le web attend 6 s avant de signaler une absence de confirmation. **Pas de récupération par `hello.pending` pour `settings`**, ni de renvoi automatique d’une sauvegarde.

## 9. Reconnexion et résultat inconnu

Conserver localement, par MAC du serveur et client logique, au minimum `client`, dernier `seq`, dernier `bootId`, intention `pending` éventuelle et dernier résultat. Le navigateur emploie `sessionStorage` ; une application native doit protéger cet état contre la destruction d’une vue ou du processus.

1. **Avant** d’envoyer une commande, attribuer `seq = précédent + 1` et persister le numéro et l’intention (`bootId`, `seq`, `action`). Ne jamais revenir à 1 avec le même client après débordement ; renouveler l’identité une fois toute incertitude résolue.
2. Si `accepted` arrive, conserver l’intention et noter `requestId`. Ne libérer la commande qu’après résolution. Ne pas utiliser une autre vue pour contourner une commande en cours.
3. À la perte du réseau, invalider les commandes et signaler la déconnexion. Le voyant peut continuer localement. Ignorer les événements tardifs de l’ancien socket.
4. Sur le **même voyant**, rouvrir avec le même `client`, `seq` incluant le numéro déjà attribué, et `pending` contenant le couple d’origine. Exemple après coupure durant la seconde association :

```json
{"v":1,"type":"hello","client":"8c6be180ab721d09","seq":3,"stateAck":true,"pending":{"bootId":3141592653,"seq":3}}
```

5. Traiter `welcome`, le premier état et le reçu disponible. `accepted` signifie encore en cours ; `completed` ou `rejected` résout la demande. `unknown` signifie résultat absent du journal ; `restarted` signifie autre démarrage. Dans ces deux cas, conserver un **résultat inconnu**, relire l’état et demander une décision explicite. Un état plausible ne prouve pas l’origine d’une action.
6. Ne jamais réémettre automatiquement une commande, même si l’envoi initial a renvoyé une erreur. La référence web réessaie la **connexion** après 0,5/1/2/4/8 s, puis plafonne à 8 s. Retour au premier plan : réouverture immédiate, remise à zéro du délai et consultation du journal.

**Limites du journal :** 8 emplacements en RAM, dernier reçu de chaque `client` seulement. Les entrées déconnectées sans commande acceptée en attente peuvent être remplacées. Pour un nouveau client, `hello.seq` pose une barrière : une demande oubliée ne doit pas redevenir une nouvelle commande. Un même numéro encore connu avec mêmes action, cible et configuration renvoie le reçu existant ; avec un contenu différent, `conflict`. Numéro plus ancien : `stale`. Ce mécanisme n’offre pas de garantie d’exécution unique après redémarrage.

Une nouvelle connexion avec le même `client` remplace l’ancienne (`session-replaced`). L’ancienne doit **arrêter** les reconnexions automatiques. Ne pas lancer un socket par écran avec une identité commune.

## 10. Erreurs et fermetures

Exemple de trame d’erreur, distincte d’un reçu de commande ou de sauvegarde :

```json
{"v":1,"type":"error","bootId":3141592653,"seq":3,"code":"unknown"}
```

`seq:0` signifie généralement qu’aucune commande particulière n’est corrélable. Ne pas effacer une demande en attente à cause d’une erreur sans rapport.

| `error.code` | Interprétation et réponse du client |
|---|---|
| `invalid-message` | JSON, enveloppe ou version invalide ; vérifier le format. |
| `invalid-hello`, `hello-required`, `invalid-pending` | Corriger l’identité, l’ordre d’ouverture ou l’objet de reprise. |
| `journal-full` | Aucun emplacement disponible ; attendre, ne pas créer une succession de nouveaux identifiants. |
| `invalid-state-ack` | Vérifier la négociation et la révision exacte ; resynchroniser si nécessaire. |
| `invalid-command` | Type, numéro, MAC, nom d’action ou configuration incorrects. |
| `invalid-settings`, `series-active` | Réglage ou aperçu non valide dans ce contexte. |
| `restarted`, `unknown` | Contexte de démarrage différent ou reçu non retrouvé. Ne jamais rejouer automatiquement. |
| `stale`, `conflict` | Numéro périmé ou réutilisé pour une autre commande. Vérifier l’identité et le compteur local. |
| `busy` | Une demande de ce client est déjà en cours. Un refus global peut aussi arriver sous forme de reçu `rejected`. |
| `queue-full` | Échec de mise en file interne. Signaler l’incident et vérifier l’état, sans boucle de renvoi. |

| Fermeture WebSocket | Raisons émises par le serveur |
|---|---|
| `1002` | `invalid-frame` |
| `1003` | `text-required` |
| `1008` | `invalid-message`, `heartbeat-timeout`, `session-replaced` |
| `1009` | `message-too-large`, `invalid-frame` |
| `1013` | `client-limit`, `session-limit`, `journal-full`, `event-queue-full`, `send-queue-full` |

Le réseau peut aussi disparaître sans motif transmis. Sur `1013`, réduire la charge, vérifier les ACK et appliquer une attente progressive. Sur erreur de format, corriger le client au lieu de boucler. Les files actuelles sont bornées à 16 événements entrants et à un seuil de 8 messages sortants par client ; ce dernier ne représente pas les octets déjà confiés à TCP.

## 11. Intégration mobile et recette

### Architecture conseillée, non imposée par le firmware

- **Transport partagé** : un service par connexion, lecture continue et écritures sérialisées. Android : par exemple OkHttp WebSocket ; iOS : `URLSessionWebSocketTask` avec une boucle de réception. Envoyer des messages texte, pas des données binaires. Ne pas bloquer la lecture en attendant un reçu.
- **Réducteur d’état** : traiter les événements dans l’ordre, vérifier l’identité et le démarrage, publier un modèle immuable aux quatre vues. Acquitter après validation, sans attendre une animation ou un rendu. Les opérations réseau restent indépendantes des changements d’écran.
- **Journal local** : distinguer `déconnecté`, `connexion`, `synchronisé`, `en attente`, `résultat inconnu`. Séparer le reçu de sauvegarde du journal des commandes. Ne pas confondre le client actif avec un autre appareil utilisant la même IP.
- **Réseau mobile** : vérifier les autorisations réseau local et la politique HTTP/WS en clair des versions Android/iOS ciblées ; limiter les exceptions au strict besoin local. Vérifier que le trafic emprunte le Wi-Fi du voyant malgré l’absence d’Internet. Tester sur appareil réel, pas seulement sur émulateur.
- **Ergonomie** : les informations courantes peuvent être compactes et non bloquantes, hors des boutons d’action. Garder les erreurs et les résultats inconnus visibles tant qu’ils ne sont pas résolus.

### Matrice de vérification pour le futur client

| Cas | Critère observable |
|---|---|
| Première connexion et ancien serveur sans `stateAck` | Pas de commande avant l’état initial ; pas d’ACK si non négocié. |
| Groupe de trois, retrait et recréation | Deux membres distincts par MAC, pas de doublon après reconnexion, pas de création involontaire après libération. |
| Deux commandes rapprochées | La seconde est bloquée localement ou le refus est affiché ; jamais deux succès supposés. |
| Perte de réseau après `accepted` | `hello.pending` au retour, aucune seconde émission de l’ordre. |
| Journal oublié, redémarrage, autre voyant à la même IP | Ancien résultat traité comme inconnu, pas de transfert d’intention vers le nouveau voyant. |
| Pongs sans état neuf, révision dupliquée, retour d’arrière-plan | Contrôles désactivés dès expiration ; reprise seulement sur état neuf et valide. |
| Enregistrement simultané de deux clients | Un autre socket ou une diffusion de réglages ne confirme pas l’écriture locale. |
| Nom vide, accents, caractères multioctets, dépassement de taille | Limites en caractères et octets contrôlées séparément. |
| Refus partiel ou repli | Affichage des cibles non confirmées, pas de succès déduit d’un repli réussi. |

## 12. Diagnostic et sources

Les profils `PRESTATIR_TIMING_DIAGNOSTICS` ajoutent des données **facultatives**. L’application doit fonctionner sans elles :

- HTTP `/api/status` : `X-Free-Heap`, `X-Min-Free-Heap`, `X-Max-Alloc-Heap`, en octets.
- `state` : `serverMs`. Reçus `command` : `serverMs`, éventuellement `receivedMs`, `queued`, et en fin d’opération `blockedPolls`, `probeTimeouts`, `probeSendFailures`.
- `operation.refusal` éventuel : `reason`, `member`, `usable`, `expired`, `slow`, `newestAgeMs`, `worstRecentRttMs`, `uncertaintyMs`. `newestAgeMs` et `uncertaintyMs` peuvent être `null`.
- `pong` : `dispatchMs`, `maxLoopGapMs`. Avec `{"v":1,"type":"ping","id":18,"profile":true}` sur le dernier profil instrumenté : `updates`, `updateUs`, `cleanupUs`, `publishUs`, `serializeUs`, `states`, `stackFreeMin`. Les compteurs cumulés sont communs aux clients ; mesurer les différences modulo 2³² à démarrage constant.

| Sujet | Source de référence |
|---|---|
| Wi-Fi et HTTP | [Point d’accès](../../Prestatir_Network/src/Wifi/WifiAccessPoint.cpp), [portail](../../Prestatir_Network/src/Web/WebPortal.cpp), [serveur et JSON](../src/Web/DiagnosticServer.cpp), [ressources](../../Prestatir_Network/tools/embed_web.py) |
| Transport, validations, erreurs | [Transport et limites](../../Prestatir_Network/src/WebSocket/WebSocketV1.h), [journal](../../Prestatir_Network/src/WebSocket/Journal.h), [commandes du voyant](../src/Web/WebSocketControl.cpp) |
| Actions et états | [Contrôleur](../src/Voyant/VoyantController.cpp), [libellés](../src/Voyant/VoyantProtocol.cpp), [sessions](../src/Game/SeriesSession.cpp), [moteur](../src/Game/SeriesEngine.cpp), [catalogue](../src/Game/Disciplines.cpp) |
| Réglages | [Application](../src/App/Application.cpp), [contraintes, validation et conversion PWM](../src/Hardware/HardwareSettings.h) |
| Client web existant | [Transport](../../Prestatir_Network/web-control/connection.js), [validation](../web/common.js), [Groupe](../web/devices.js), [Discipline](../web/session.js), [Partie](../web/game.js), [Réglages](../web/settings.js) |
| Tests de référence | [Reconnexion et reçus](../../Prestatir_Network/test/web/test_connection.cjs), [réglages](../test/web/test_settings.cjs), [HTTP en lecture seule](../test/web/check_http.cjs), [latence sans commande](../test/web/check_latency.cjs) |

Lors d’une évolution du firmware, vérifier en priorité les chaînes d’action, le format des messages, les champs facultatifs et la stratégie de reprise. Aucun exemple de commande de ce document ne doit être envoyé automatiquement au lancement de l’application.
