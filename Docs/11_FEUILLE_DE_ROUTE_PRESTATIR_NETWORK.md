# Reprise du 17 décembre 2026 — Prestatir Network

**Sans matériel : lot 10 testé sur PC et compilé sur quatre profils. Recette radio et Web à faire sur cartes.**
Reste la recette physique du voyant et du capteur. CSS (7.3) en dernier.
La connexion STA et l’application PC ne sont pas implémentées.
Les lots 6.2 et 6.3 sont validés sur PC. Les recettes OTA et batterie sur cartes
restent à faire. Aucun flash ni export signé du voyant le 17 au matin.

Ordre : **6.2 OTA → 6.3 batterie → 7.2 web → 6.4 à 6.9 groupes → 6.10 produit neuf → 7.5 → 7.4 → 7.6 → 7.7 → 8 simplification → 9 transactions → 10 fonctionnalités → 7.3 CSS**.
Les cases ci-dessous indiquent le travail restant, pas des fonctionnalités déjà livrées.

## État de départ au 16 décembre au soir

- Le [voyant](../platformio.ini) utilise [Prestatir Network](../../Prestatir_Network/README.md)
  par `symlink://../Prestatir_Network`. Travailler sur les deux dépôts ensemble.
- COM3 et COM7 : dernier flash `c3-test`, build `20261216T221154Z`. Les nettoyages
  de `GroupRadio` et `HardwareSettings` ont ensuite été compilés et testés sur PC,
  **pas reflashés**.
- PCB final : ESP32-C3-WROOM-02U, 4 Mo, débranché en fin de session. Dernier flash
  sur COM12 : `esp32-c3-battery`, build `20261216T220557Z`. La nouvelle table est
  déjà installée, mais le passage au profil `c3-pcb` exige encore un **flash USB**.
  Vérifier le port et la MAC à la reconnexion. Le S3 reste une cible du socle uniquement.
- Les deux [partitions OTA](../partitions/ota_4mb.csv) font chacune 2 031 616 octets.
  Le démarrage USB et la capacité annoncée sont vérifiés, pas encore l’aller-retour
  Wi-Fi signé sur cette nouvelle table.
- [Historique des extractions](10_SUITE_PRESTATIR_NETWORK.md) ·
  [résultats et limites](01_SUIVI_AVANCEMENT.md) ·
  [guide développeur](../../Prestatir_Network/Docs/Utilisation/00_Demarrage.md).

## Lot 6.2 — Finaliser l’OTA commune

Le format `PTOTA002`, l’installateur et la page OTA sont déjà communs. Il reste
à déplacer la gestion des clés et à automatiser le chargement du script de build.

### Architecture cible proposée

```text
Prestatir_Network/
├── src/
│   └── Ota/
├── tools/
│   ├── embed_web.py
│   ├── platformio_web.py
│   ├── platformio_ota.py
│   ├── ota_format.py
│   └── ota_keys.py             ← gestion générique, aucune clé du produit
└── Docs/Utilisation/

Prestatir_Voyant25m_V2/
├── src/
├── web/
├── partitions/ota_4mb.csv
├── keys/ota-signing-public.der ← clé publique du voyant
└── platformio.ini
```

**Le socle fournit les outils, pas les clés.** Chaque produit conserve sa propre
identité et sa propre paire de clés. Cible proposée : clé privée chiffrée dans
un stockage sécurisé hors des dépôts, phrase de passe séparée. Préserver la paire
existante du voyant. Ne rien supprimer ni régénérer pendant la migration.

### Première passe, sans matériel

1. [x] Le [script de bibliothèque](../../Prestatir_Network/tools/platformio_web.py)
   appelle le [configurateur commun](../../Prestatir_Network/tools/platformio_ota.py)
   avant la compilation et déclare la dépendance de `OtaUpdate.cpp.o` à `OtaBuild.h`.
2. [x] Extraire [ota_keys.py](../../Prestatir_Network/tools/ota_keys.py). Résoudre les chemins à partir du projet consommateur,
   jamais du dossier de la bibliothèque. Vérifier la correspondance avec la clé publique
   déjà embarquée avant de basculer. Documenter sauvegarde et restauration.
3. [x] Déclencher la configuration OTA une seule fois si `custom_ota_product` est
   défini. Sans cette option, le capteur doit compiler sans clé ni page OTA.
   Conserver la priorité de `PRESTATIR_OTA_PACKAGE` sur `custom_ota_package`.
4. [x] Adapter les tests et la [documentation OTA](09_MISE_A_JOUR_OTA.md).
   Retirer les anciens scripts et `extra_scripts` du voyant seulement après validation.
   Vérifier le contenu résiduel de `tools` avant d’envisager sa suppression.

Configuration OTA visée dans le produit, en complément du profil et du portail :

```ini
custom_network_web = web
custom_ota_product = voyant25m-v2
custom_version = 0.1.0
custom_ota_package = 0
```

Point de départ depuis le terminal PlatformIO du voyant :

```powershell
$env:PRESTATIR_OTA_PACKAGE = "0"
pio run -e c3-test -e c3-pcb
pio run -d ..\Prestatir_Network
```

**Critère de sortie logiciel :** deux compilations successives sans accès à la clé
privée ni export signé, date réellement présente dans chaque image, profils distincts
et tests de signature avec clés temporaires. Le projet sans OTA compile également.

**17 décembre, vérifié sur PC** avec le Core PlatformIO de VS Code et
`PLATFORMIO_BUILD_DIR=.pio\verify62` : `c3-test` 06:45:42 → 06:50:52 UTC,
`c3-pcb` 06:48:12 → 06:52:27 UTC. Dates, profils, produit et DER contrôlés
dans les quatre images. DER identique à celui du firmware PCB avant migration.
Les deux cibles du socle (C3 et S3) compilent sans en-tête ni page OTA.
Les deux fichiers de clés historiques restent dans `tools` ; la restauration
de la clé privée externe et l’export réel ne sont pas testés.

### Recette matérielle, dès que les cartes sont disponibles

- [ ] Sur un C3 de test libre, utiliser deux exports signés explicitement demandés,
  du même profil et de dates croissantes. Vérifier `app0 → app1 → app0`, le nouveau
  `bootId`, la capacité, la MAC et les réglages après chaque redémarrage.
- [ ] Vérifier le refus d’un autre produit, d’un mauvais profil et d’un ancien build.
- [ ] Recharger le PCB, vérifier l’alimentation et le flasher en USB avec `c3-pcb`.
  Contrôler `/api/ota` et la batterie avant de tester un paquet signé `c3-pcb`.
  Ne pas attendre la disponibilité du PCB pour avancer sur les tests logiciels.

## Lot 6.3 — Extraire la gestion batterie avant la suite du web

[BatteryMonitor](../../Prestatir_Network/src/Battery/BatteryMonitor.cpp) et
[acquisition ADC](../../Prestatir_Network/src/Battery/BatteryAdc.cpp) dans le socle.
[HardwareSettings.h](../src/Hardware/HardwareSettings.h) définit la broche (GPIO 3)
et le facteur (×2). [Application](../src/App/Application.cpp) active ou désactive
la mesure selon le profil PlatformIO. Le 17 décembre : builds `c3-test` et `c3-pcb`, tests
natifs batterie et groupe et 70 tests web réussis. Aucun essai électrique.

- [x] Extraire acquisition périodique, filtrage, estimation indicative, états,
  délais, décision de veille et données de diagnostic. Garder la logique de calcul
  testable sans Arduino.
- [x] Conserver un mode explicitement désactivé sur USB. Ne jamais interpréter une
  mesure absente ou invalide comme 0 %. Laisser au produit les alertes LED et la
  préparation de ses périphériques à la veille.
- [x] Tester les seuils, les délais, le débordement de `millis()`, un autre diviseur
  (×2,5) et la télémétrie locale et distante en simulation.
- [ ] Comparer au multimètre sur PCB. Tester les
  seuils sur alimentation réglable, sans décharger volontairement une cellule.
- [x] Compiler l’[exemple du guide](../../Prestatir_Network/Docs/Utilisation/03_Modules_et_suite.md#batterie-lipo-1s)
  sur C3 et S3. Le dossier matériel du voyant se limite à `HardwareSettings.h` et `.cpp`.

## Lot 6.4 — Groupes et coordination locale ou externe

**Audit du 17 décembre** du [contrôleur](../src/Voyant/VoyantController.cpp).
Un coordinateur choisit les destinataires et suit les réponses. Un appareil
exécute les opérations locales. En autonome le voyant cumule les deux rôles ;
un futur coordinateur PC ne doit pas devenir un voyant fictif.

| Fonctions auditées | Décision |
|---|---|
| `begin`, `observe`, `memberReachable`, `canForgetPeer` | Réutiliser `Roster` et `PeerRegistry`. Les opérations en cours peuvent empêcher un oubli côté produit. |
| `execute`, `applyCommand`, `receive`, `onGroupLeft`, `update` | Rôle, propriétaire, groupe, démarrage et bail dans `Membership`. Le voyant décide quand quitter et réinitialise ses périphériques. |
| `transmit`, `nextSequence`, encodage/décodage | Enveloppe de groupe PNX dans le socle. La séquence radio est distincte de la requête WebSocket. |
| `prepareSeries`, `startSeries`, `cancelSeries`, `skipSeriesReload`, `stopSeries`, `recoverSeries` | Initialisation unique ; instantané commun des réservations ordinaires. Échéances par appareil et récupération après redémarrage restent spécifiques. |
| `startOperation`, `sendOperation`, `applyAck`, `finishOperation` | Cycle de lancement unique. `ConfirmationWindow` et `ReceiptStore` déjà communs ; distinguer réponse initiale et annulation. |
| `qualifyMember`, `synchronizeClocks`, `clockQuality`, `scheduleSeriesAction` | Garder les seuils produit ; réutiliser `ClockExchange` et `Deadline`. |
| `finishSeriesRecovery`, `startSeriesRollback`, `abortSeries`, `*PendingSeriesStop*`, `recoveryPeer`, `seriesRecoveryAvailable` | Politiques de récupération du voyant, ne pas les imposer au capteur. |
| `setBatteryStatus`, `memberPowerReady`, `ledOverride`, `setBrightness`, `ledBrightness` | Décisions locales propres au produit. |

- [x] 6.4.1–3 : audit, [contrat produit](../src/Voyant/VoyantProtocol.h) séparé,
  [appartenance](../../Prestatir_Network/src/Group/Membership.h) et
  [ciblage](../../Prestatir_Network/src/Group/Roster.h) indépendants du transport.
- [x] 6.4.4–5, première passe : mutualiser les sept initialisations et lancements,
  les cinq sélections ordinaires et le contrôle d’identité du coordinateur.
- [x] 6.4.4–5, deuxième passe : [Confirmations](../../Prestatir_Network/src/Reliability/Confirmations.h)
  suit les réponses par MAC et démarrage, les délais et les annulations séparées.
  `Roster` gère les fiches communes et les annonces. Le voyant étend ces fiches
  avec la batterie et l’horloge. Le chemin spécifique aux résultats JSON a été
  remplacé au lot 9 par un adaptateur du moteur commun.
  Tests PC rejoués, dont les confirmations sans cible locale, et quatre builds réussis.
- [x] 6.4.7–8 : [profil du voyant](../src/App/ProductConfig.h) et
  [temporisations communes](../../Prestatir_Network/src/Group/GroupConfig.h).
  Le navigateur lit `groupConfig` ; sans ce champ, il conserve les limites
  historiques de cinq participants et seize voisins.
- [x] 6.4.9–11 : [moteur portable](../../Prestatir_Network/src/Group/GroupEngine.h),
  coordination avec ou sans participant local et routage des requêtes admises.
  Le voyant fournit le traitement métier.
- [x] 6.4.12 : le voyant utilise le moteur pour les échanges d’horloge et
  `GroupRound` pour les délais, relances et accusés de chaque phase. Les décisions
  de série, de batterie et de récupération restent locales.
- [x] 6.4.13 : profils indépendants simulés sur PC, dont un coordinateur externe
  à deux places sans cible locale. Capacité PNX testée à sept participants.
  Ni application PC ni transport PC livrés. 101 tests Node et 9 tests du
  générateur réussis ; les quatre profils embarqués compilent.
- [x] 6.4.6, première passe sur PC : 50 scénarios groupe avec et sans diagnostics,
  protocole WebSocket, tests natifs du socle (dont coordinateur externe simulé),
  builds voyant C3 test/PCB et capteur C3/S3. Aucun flash ni export signé.
- [x] 6.4.14 : remplacement de PV2G par [PNX/MessagePack](../../Prestatir_Network/src/Protocol/GroupPacket.h).
  Pas de rétrocompatibilité à maintenir avant commercialisation. Les simulations
  encodent et décodent chaque envoi. Préparation maximale testée : 216/250 octets.
- [ ] Mettre à jour toutes les cartes ensemble et rejouer les scénarios radio.
  Mesurer notamment le délai des sondes et la mémoire libre : la file de 32
  événements passe de 72 à 250 octets de charge utile par place (+5 696 octets).

## Lot 6.5 — Radio de groupe PNX commune

- [x] [GroupRadio](../../Prestatir_Network/src/Radio/GroupRadio.h) remplace
  `src/Radio` dans le voyant : découverte, capacités, échanges PNX, horodatage,
  interrogation des horloges et traces série. Le contrat `GroupTransport<Message>`
  reste indépendant d’ESP-NOW pour les simulations et un futur transport PC.
- [x] Le [profil](../src/App/ProductConfig.h) associe contrôleur et codec.
  Le codec du voyant fournit les paramètres métier et les champs de diagnostic.
- [x] Tests natifs avec et sans diagnostics : profil sans horloge, groupes
  désactivés, synchronisation activée, rejet de trame tronquée, traces TX/RX
  et scénarios du voyant. Builds voyant C3 test/PCB et capteur C3/S3 réussis.
- [x] Audit de `Group` : aucune dépendance ESP-NOW dans le contrôleur.
  La consultation de la qualité d’horloge et le remplissage des champs communs
  par destinataire restent mutualisables. Le choix entre annulation, arrêt et
  récupération ainsi que l’application des luminosités relèvent du voyant.
- [ ] Sur cartes : vérifier découverte, association, mesures de synchronisation
  et traces sous charge. Aucun essai radio réel pour ce lot.

## Lot 6.6 — Séparer le métier Voyant du routage de groupe

- [x] [VoyantController](../src/Voyant/VoyantController.cpp) et
  [VoyantProtocol](../src/Voyant/VoyantProtocol.cpp) remplacent le module local
  `Group`. Le produit décide des actions, des refus, des annulations et des reprises.
- [x] [GroupEndpoint](../../Prestatir_Network/src/Group/GroupEndpoint.h) porte
  les annonces, l’adressage, le routage, les réponses et les sondes PNX.
  `GroupEngine` qualifie les horloges, recherche les membres récupérables et
  convertit une échéance locale en échéances distantes.
- [x] Tests PC : capteur sans horloge, commande en double, libération unique,
  coordinateur externe sans cible locale avec une place libérée et rebouclage
  du compteur. Tests voyant avec et sans diagnostics, WebSocket, 101 tests
  navigateur et quatre compilations embarquées réussis.
- [ ] Recette PNX sur cartes, commune aux lots 6.4 à 6.6.

## Lot 6.7 — Protocole métier déclaratif

- [x] [GroupCodec](../../Prestatir_Network/src/Protocol/GroupCodec.h) et
  [GroupEndpoint](../../Prestatir_Network/src/Group/GroupEndpoint.h) traitent les six
  messages `core.*`. La [table du voyant](../src/Voyant/VoyantProtocol.h) déclare
  neuf commandes, leurs noms PNX et leurs règles d’appartenance. Les actions
  utilisateur comme `create` ou `dissolve` ne sont pas des commandes radio métier.
- [x] Les paramètres, la luminosité, les refus liés à la batterie ou à la série
  restent côté produit. Aucun changement de format PNX ni d’API WebSocket.
- [x] [Capteur à une seule commande](../../Prestatir_Network/test/protocol/test_protocol.cpp)
  et [deux voyants avec coordinateur externe simulé](../test/group/test_group.cpp).
  Association, préparation, perte d’un ACK, relance et rejet du doublon tardif :
  deux résultats, aucune entrée pour le PC. Ce test utilise des trames PNX
  en mémoire, pas le réseau IP, ni le départ synchronisé depuis une application.
- [x] Tests groupe avec et sans diagnostics, protocole commun, WebSocket natif,
  101 tests navigateur, quatre builds C3/S3. Trame de préparation maximale
  testée : 216/250 octets. Recette sur cartes toujours nécessaire.

### Mini-audit du 17 décembre — PC coordinateur

**Deux usages distincts.** Un logiciel PC peut déjà utiliser le [contrat WebSocket
du maître](07_API_WEB_WEBSOCKET_V1.md) sur son point d’accès. Le voyant reste
alors coordinateur et participant. Le [mode STA visé](../../Prestatir_Network/Docs/PLAN_LOT_2_WEBSOCKET_ESPNOW.md)
prévoit au contraire une liaison directe entre le PC et chaque appareil.
Le socle sait gérer des cibles exclusivement distantes, des horloges par membre,
les délais et les confirmations ; il ne fournit pas cette liaison IP.

| Priorité | Constat vérifié | Travail proposé et critère de fin |
|---|---|---|
| 1 — Séparer coordination et exécution | L’ancien contrôleur supposait la première cible locale. | Traité dans le lot 6.8. |
| 1 — Définir la propriété du groupe | [Membership](../../Prestatir_Network/src/Group/Membership.h) suit MAC, démarrage et groupe. Le PC n’a pas encore de session de coordination reconnue par les appareils. | Définir identité du coordinateur, prise de contrôle exclusive, renouvellement, déconnexion et restitution. Garder la MAC pour identifier chaque appareil. Tester deux clients, redémarrage et ancienne commande tardive, sans bascule implicite. |
| 2 — Relier les appareils | [WifiAccessPoint](../../Prestatir_Network/src/Wifi/WifiAccessPoint.cpp) active AP+STA mais ne rejoint pas de réseau existant. La découverte PND et les échanges PNX utilisent ESP-NOW. | Ajouter la connexion STA, la découverte IP et une liaison WebSocket par appareil. Séparer clairement commande individuelle, bilan du groupe et acquittement. Réutiliser les traitements métier sans simuler un pair radio ou un voyant maître. |
| 2 — Temps et bilan | Les sondes et échéances existent, mais la boucle du PC et les délais IP ne sont pas mesurés. | Tester une horloge monotone de référence PC, des échéances locales, un appareil muet et une reconnexion. Puis vérifier sur cartes l’écart physique de 100 ms ; ne pas conclure à partir des seuls ACK. |
| 3 — Simplifier les entrées métier | Le routage de série dépendait de la boucle web. | Traité dans le lot 6.9. |

## Lot 6.8 — Coordination sans moteur de série sur le PC

- [x] [SeriesCoordinator](../src/Voyant/SeriesCoordinator.h) coordonne les demandes,
  les échéances communes, les réponses et la récupération. Seul le
  [participant](../src/Voyant/VoyantController.h) possède une `SeriesSession`
  et pilote les LED. Un maître autonome cumule les deux rôles. Le profil
  `ExternalCoordinator` natif ne réserve aucune place locale.
- [x] Les suiveurs publient l’état et la phase réels dans leurs annonces PNX,
  à chaque changement et périodiquement. `participantReport` et `groupReport`
  distinguent `Current`, `Divergent` et `Unknown`. Ne lire la phase que si
  la qualité est `Current`. Sans rapport recevable depuis trois périodes
  (3 s), l’état est inconnu. Un ACK ne prouve pas une transition de phase.
  Le coordinateur externe n’extrapole pas les états depuis l’heure prévue.
- [x] [Tests natifs](../test/group/test_group.cpp) : perte d’ACK, annulation
  et reprise dans les deux modes ; états divergents, silence, doublon tardif et
  retour d’état sur deux voyants distants. Annonce testée : 179/250 octets.
- [ ] Vérifier sur cartes le trafic supplémentaire aux transitions, la fraîcheur
  des états et les écarts réels. Le bilan est accessible en C++ ; le web
  existant affiche toujours la session locale, pas le bilan du groupe.

## Lot 6.9 — Entrée métier commune

- [x] [VoyantRequest](../src/Voyant/VoyantRequest.h) et `execute(request, nowMs)`
  remplacent le routage web dans [Application](../src/App/Application.cpp).
  Une demande concurrente renvoie `Busy` sans écraser l’opération en cours.
  Identifiants de demande, de session et de séquence radio indépendants.
  La validation des durées est partagée ; chaque transport garde son décodage.

## Lot 6.10 — Produit minimal indépendant

- [x] Le [compteur de test](../../Prestatir_Network/test/espnow/test_retry.cpp)
  combine `GroupCodec`, `GroupEndpoint` et `GroupRadio` avec le SDK simulé,
  sans dépendance au voyant. Réinitialisation hors groupe, incrément réservé au
  membre, rejeu sans double effet et refus après libération. Ce produit de test
  n’est pas un firmware livré sur carte.

## Lot 7 — Reprendre le web, sans refaire le travail livré

Le client WebSocket (7.1), la lecture HTTP et le journal de session (7.2) sont intégrés.
Le 17 décembre : 98 tests Node, 9 tests du générateur et les deux builds C3 réussis.
Les images ont augmenté de 2 176 octets chacune. Reconnexion et navigation simulées,
à confirmer sur banc en 7.6.
Suivre le [plan détaillé](../../Prestatir_Network/Docs/PLAN_LOT_7_WEB.md) :

| Lot | État | Vérification |
|---|---|---|
| 7.5 | Intégré : [WebPortal et WebSnapshot](../../Prestatir_Network/src/Web/WebPortal.h), réponses JSON, identité et batterie. | Le capteur copie aussi son identité avant publication. Comparer les deux schémas HTTP sur cartes. |
| 7.4 | Intégré : [ui.js](../../Prestatir_Network/web/ui.js), connexion, notifications, voisins, diagnostic et présentation batterie. | Sans batterie ni groupe ; aucune commande depuis Infos. Les décisions métier restent dans le voyant. |
| 7.6 | Hors cartes : 102 tests Node, 9 tests du générateur, simulations WebSocket et radio capteur, quatre builds réussis. | Sur banc : HTTP, navigation, reprise WebSocket, radio, retour à l’état libre et restauration du voyant. |
| 7.7 | [Serveur déclaratif](../../Prestatir_Network/src/Web/WebServer.h) commun au capteur et au [voyant](../src/Web/VoyantWeb.cpp). | Tests natifs : commandes standard, cadences, JSON, confirmations, coordinateur externe sans horloge à pleine capacité. Pas de liaison PC directe à ce stade. |
| 7.3 | Reporté en dernier : styles, boutons et panneaux communs. | Comparer mobile et bureau, mesurer le poids embarqué et revérifier les ressources. |

Référence après 7.7, avant CSS : 1 269 330 octets en `c3-test`, 1 269 358 en `c3-pcb`
(+298 octets de flash et −48 octets de RAM statique par voyant),
907 858 et 855 337 pour les profils C3 et S3 du capteur. Catalogues générés
vérifiés hors ligne (gzip, alias, ordre des scripts) : 21 ressources et 15 alias
pour le voyant, 5 ressources et 4 alias pour le capteur.

## Lot 8 — Simplification du firmware produit

| Étape | Résultat hors cartes |
|---|---|
| 8.1 Audit | Doublons identifiés dans les confirmations, l’état Web, les réglages et le démarrage. |
| 8.2 Nettoyage | Seul `settings-v1` est chargé. Sans bloc valide : nom vide, 100 % pour chaque couleur. Ancienne route HTTP de commande retirée, état Web incomplet signalé sans présumer une ancienne version. |
| 8.3 Transactions | [Confirmations](../../Prestatir_Network/src/Reliability/Confirmations.h) repère le premier échec. [Coordinateur](../src/Voyant/SeriesCoordinator.cpp) : traitement partagé des arrêts et annulations programmées, sans confondre leurs reçus. |
| 8.4 État Web | [SeriesStatus](../src/Game/SeriesSession.h) distingue transition et simple décompte. La configuration est celle du moteur local, sans deuxième copie dans la session. |
| 8.5 Réglages | [SettingsStore](../src/App/SettingsStore.h) détient valeurs, révision et erreur. Une écriture ratée avance la révision sans remplacer les valeurs. Admission vérifiée à réception et à application. |
| 8.6 Cycle réseau | [DeviceNetwork](../../Prestatir_Network/src/Wifi/DeviceNetwork.h) : point d’accès, radio, première publication, démarrage Web et suspension radio en maintenance. Diagnostic hors radio autorisé uniquement sur le voyant. |
| 8.7 Produit minimal | [Compteur simulé](../../Prestatir_Network/test/wifi/test_wifi.cpp) : ordre de démarrage, radio absente et maintenance. [Capteur](../../Prestatir_Network/test/compile/src/main.cpp) compilé sur C3 et S3. |
| 8.8 Bilan | Coordinateur : 914 → 885 lignes ; adaptateur Web : 431 → 394 ; application CPP : 198 → 184. Les décisions de récupération et d’annulation restent métier. Le PC ne simule pas la chronologie. |

Tests : 102 Node, 9 générateur, suites natives réglages, NVS, séries, groupe avec diagnostics,
WebSocket, Wi-Fi, protocole commun et radio simulée. Builds (flash / RAM statique en octets) :
`c3-test` 1 267 632 / 53 668 ; `c3-pcb` 1 267 666 / 53 668 ;
capteur C3 908 048 / 46 572 et S3 855 489 / 52 092.

Sur banc : vérifier le démarrage sans bloc NVS puis la persistance après redémarrage,
le diagnostic HTTP, la reprise WebSocket et radio après maintenance et les confirmations
tardives. Le cycle commun ne remplace pas la boucle produit : le voyant traite la radio
avant les commandes, le capteur traite son WebSocket en premier.

## Lot 9 — Transactions distribuées

### Audit et choix (9.1–9.2)

Les deux produits avaient une fenêtre de confirmation commune mais des listes de
réponses, des délais et des enveloppes radio distincts. Une seule mécanique de
transaction suffit. Les profils d’appareil, la découverte PND et les capacités
restent séparés des opérations. Le serveur Web, le journal de reconnexion,
l’OTA et la batterie n’ont pas à connaître les séquences radio. Pas de nouvelle
façade unique imposant tous ces modules à un petit produit.

### Implémentation (9.3–9.8)

- [PNX](../../Prestatir_Network/src/Protocol/GroupPacket.h) : même enveloppe pour
  les commandes et mesures, `core.ack` distinct de `core.result`. Mettre à jour
  ensemble les deux capteurs de démonstration ; aucun décodage de secours.
- [GroupRound](../../Prestatir_Network/src/Group/GroupEngine.h) gère les cibles,
  les relances, les expirations et les compensations. [DataRequests](../../Prestatir_Network/src/Group/DataRequests.h)
  adapte les listes explicites et données JSON, sans second moteur de délais.
- [MeasurementRadio](../../Prestatir_Network/src/Radio/MeasurementRadio.h) :
  mesures immédiates ou programmées par opération, avec qualification de chaque
  horloge distante et traduction de l’échéance avant envoi. Pas de bascule
  implicite vers une mesure immédiate en cas d’échec.
- [ProgressTracker](../../Prestatir_Network/src/Group/ProgressTracker.h) valide
  l’origine et la fraîcheur ; [LateResponses](../../Prestatir_Network/src/Group/LateResponses.h)
  suit les confirmations tardives sans changer de démarrage. Le voyant conserve
  la signification des phases et le choix des actions de récupération.
- Cycle de vie : réutilisation de `DeviceNetwork` et `WebServer` sur les deux
  profils, sans ajouter une deuxième boucle réseau. `sample.sync` est disponible
  en WebSocket pour une cible ; la liste multicible est accessible en C++.
- Groupes hétérogènes : non activés. La présence et le masque de capacités ne
  suffisent pas à prouver que deux produits comprennent les mêmes paramètres
  et les mêmes compensations. Conserver le refus des types incompatibles tant
  qu’une opération interproduits n’a pas de contrat partagé et testé.

### Validation ciblée (9.9–9.10)

Trois suites natives : [groupe voyant](../test/group/test_group.cpp) avec
diagnostics et coordinateur externe, [protocole](../../Prestatir_Network/test/protocol/test_protocol.cpp)
avec deux afficheurs simulés et annulation, [radio](../../Prestatir_Network/test/espnow/test_retry.cpp)
avec mesures perdues puis rejouées, deux décalages (−100 et +800 ms),
résultats inversés et absence de synchronisation. Le PC ne déroule pas les phases.
Annonce : 179/250 octets ; préparation maximale testée : 216/250.

| Profil | Flash (octets) | RAM statique (octets) |
|---|---:|---:|
| Voyant C3 test | 1 268 242 | 53 796 |
| Voyant C3 PCB | 1 268 276 | 53 796 |
| Capteur C3 | 915 008 | 46 700 |
| Capteur S3 | 863 357 | 52 204 |

Coordinateur voyant : 885 → 757 lignes. Les ajouts au socle comprennent le
retour de données synchronisées, pas seulement un déplacement de code.
Sur banc : vérifier les nouvelles lectures via WebSocket, mesurer le décalage
physique entre acquisitions, le tas et la pile en charge et la reprise après
perte radio. La liaison PC directe en Wi-Fi STA reste à développer.

## Lot 10 — Fonctionnalités déclaratives

- **10.1–10.4** : le capteur répétait la liste de commandes dans le décodage
  et le JSON. [Une table produit](../../Prestatir_Network/test/compile/src/main.cpp)
  associe maintenant noms, lecteurs de commandes et champs d’état. Le produit
  garde la logique d’exécution. Aucun changement métier dans le voyant.
- **10.5–10.6** : notifications WebSocket et `core.event` sur le transport de
  mesures. [Contrat et exemple](../../Prestatir_Network/Docs/Utilisation/03_Modules_et_suite.md#déclarer-des-fonctionnalités-optionnelles).
  Pas de relais implicite, ni de livraison garantie. Le voyant ne publie pas
  d’événements métier et son protocole typé les refuse.
- **10.7** : compteur fictif sans modification du socle, aller-retour PNX,
  source incohérente, séparation événements/commandes. Trois suites natives
  (protocole, ESP-NOW, groupe) et 26 tests du client de connexion réussis.
- **10.8** : coût par rapport au lot 9, en octets. Le tas dynamique et la
  fréquence soutenable des événements restent à mesurer sur carte.

| Profil | Flash | Écart | RAM statique | Écart |
|---|---:|---:|---:|---:|
| Voyant C3 test | 1 269 016 | +774 | 53 796 | 0 |
| Voyant C3 PCB | 1 269 050 | +774 | 53 796 | 0 |
| Capteur C3 | 918 900 | +3 892 | 46 788 | +88 |
| Capteur S3 | 867 205 | +3 848 | 52 300 | +96 |

Recette capteur : comparer `/api/status` et `state`, provoquer une lecture locale,
contrôler `sample.changed` et le reçu séparé. Reconnecter le navigateur et
vérifier la récupération du compteur courant sans rejeu des événements.

## Validation finale du socle

- [ ] Rejouer le [tutoriel cinq voies](../../Prestatir_Network/Docs/Utilisation/02_Cinq_voies.md)
  depuis un projet vide, puis tester une dépendance Git figée au lieu du lien local.
- [ ] Mettre à jour le guide développeur au fil de chaque lot. Ne mutualiser les
  traces radio que si un second produit en partage réellement le besoin.
