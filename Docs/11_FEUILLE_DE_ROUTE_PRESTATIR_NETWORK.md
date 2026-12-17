# Reprise du 17 décembre 2026 — Prestatir Network

**Sans matériel : poursuivre le lot 6.4 (groupes et coordination).** Le lot 7.3 est reporté.
Les lots 6.2 et 6.3 sont validés sur PC. Les recettes OTA et batterie sur cartes
restent à faire. Aucun flash ni export signé du voyant le 17 au matin.

Ordre proposé : **6.2 OTA → 6.3 batterie → 7.2 web → 6.4 groupes → 7.3 à 7.6 web → validation sur un projet neuf**.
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
| `execute`, `applyRequest`, `receive`, `resetMembership`, `update` | Rôle, propriétaire, groupe, démarrage et bail dans `Membership`. Le voyant décide quand quitter et réinitialise ses périphériques. |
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
  avec la batterie et l’horloge. `RequestBatch` reste le chemin PNX à résultats
  JSON, sans phase d’annulation ; les deux utilisent `ConfirmationWindow`.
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

## Lot 7 — Reprendre le web, sans refaire le travail livré

Le client WebSocket (7.1), la lecture HTTP et le journal de session (7.2) sont intégrés.
Le 17 décembre : 98 tests Node, 9 tests du générateur et les deux builds C3 réussis.
Les images ont augmenté de 2 176 octets chacune. Reconnexion et navigation simulées,
à confirmer sur banc en 7.6.
Suivre le [plan détaillé](../../Prestatir_Network/Docs/PLAN_LOT_7_WEB.md) :

| Ordre | Travail restant | Vérification |
|---|---|---|
| 7.3 | Extraire styles, boutons et panneaux communs. | Comparer mobile et bureau, mesurer le poids embarqué. |
| 7.4 | Mutualiser connexion, notifications, voisins, diagnostic et batterie. | Fonctionnement aussi sans batterie ni groupe. |
| 7.5 | Regrouper les réponses HTTP, l’identité et les instantanés C++. | Schémas JSON préservés, pas de lecture concurrente d’état mutable. |
| 7.6 | Recette intégrée voyant et capteur. | Pages, ressources, WebSocket, reprise, radio et retour à l’état libre. |

## Validation finale du socle

- [ ] Rejouer le [tutoriel cinq voies](../../Prestatir_Network/Docs/Utilisation/02_Cinq_voies.md)
  depuis un projet vide, puis tester une dépendance Git figée au lieu du lien local.
- [ ] Mettre à jour le guide développeur au fil de chaque lot. Ne mutualiser les
  traces radio que si un second produit en partage réellement le besoin.
