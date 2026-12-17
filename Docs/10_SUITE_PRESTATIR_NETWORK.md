# Suite du projet : développer Prestatir Network

**Lot 6.1 : PND v2 et puissance maximale Wi-Fi réglée à 17 dBm.** Trois C3 sous
`20261216T214923Z`. Le capteur temporaire sur COM13 a reçu le nom de COM7 avant
l’ajout du réglage de puissance. Avec le firmware final, COM13 a diffusé un nom
de 20 caractères (60 octets), puis son effacement. COM7 a confirmé les deux états
dans `neighbors` et `devices`. Réglages initiaux rétablis. Horloges prêtes à
1 995 ms ; trois confirmations, annulation au rechargement et dissolution.
COM3 avait été rapproché avant l’essai : pas de conclusion sur la portée.

**Historique du lot 6 : découverte PND v1 validée sur trois C3, build `20261216T205819Z`.**
Le voyant importe le dépôt voisin via `symlink://../Prestatir_Network`. Mettre à jour ensemble les deux dépôts.
Le [socle](../../Prestatir_Network/src/Discovery/Discovery.h) annonce la présence de tous les produits.
[GroupRadio](../../Prestatir_Network/src/Radio/GroupRadio.h) gère désormais les échanges PNX, notamment l’annonce d’état
qui porte le rôle, le groupe et la batterie. Depuis le lot 6.1, le nom est réservé à PND v2. Le capteur emploie PNX v1 pour ses opérations.

Recette du 16 décembre : COM7 et capteur temporaire COM3 se reconnaissent mutuellement
par MAC, démarrage, produit et capacités. Pas de mesure automatique ni d’admission du capteur
dans `devices`. Retour au voyant sur COM3, réglages des trois cartes conservés. COM7 voit
les deux voisins dans Infos. Horloges prêtes à 7 978 ms ; RTT/incertitude COM13 4/3 ms,
COM3 6/5 ms. Trois confirmations, annulation au rechargement, groupe dissous.
Ces mesures ne garantissent pas une réception continue de COM3.

**Lot 5 : [recette PTOTA002](09_MISE_A_JOUR_OTA.md) réussie sur COM7 via l’API Wi-Fi**, build `20261216T204805Z`. Après une OTA, vérifier le build réellement démarré : sur COM7, l’écriture USB de la seule application en app0 a laissé app1 sélectionnée. Le sélecteur Arduino de la table C3 a permis de redémarrer en app0 sans effacer la NVS.

### Lot 4 — Portail et recette homogène du 16 décembre 2026

Le [portail commun](../../Prestatir_Network/src/Web/WebPortal.cpp) gère DNS, redirections, cache, gzip et catalogue. `custom_network_web = web` conserve Groupe à la racine ; `info` permet au capteur de démarrer sans page produit. Les pages Infos et OTA ne lancent pas de commande de groupe. Les clés et les conditions de maintenance restent propres au voyant.

- Première recette : ArduinoJson 7 effaçait le préfixe de l’enveloppe lors de la sérialisation de la fiche. Correction dans `DeviceInfo` et test natif avec préfixe et suffixe. Ne pas réutiliser le build `20261216T200911Z`.
- COM7, capteur temporaire : `node test\web\check_http.cjs http://192.168.4.1 AC:EB:E6:4B:66:54 --sensor` juste après démarrage. Racine Infos, 3 ressources et 2 alias, revalidation et redirection vérifiées. Aucune lecture déclenchée ; première lecture WebSocket nº 1.
- Voyant réinstallé sur COM7, COM13 et COM3 au build `20261216T201319Z`, noms et luminosités préservés. Sur COM7 : accueil Groupe, 16 ressources et 13 alias vérifiés ; page Infos consultée dans le navigateur. Les trois cartes sont libres, PC reconnecté à COM7.
- `check_sync.cjs` : 4 983 ms avant observation des deux horloges prêtes après le dernier appairage. RTT/incertitude COM13 : 3/8 ms ; COM3 : 6/4 ms. Trois confirmations, annulation pendant le rechargement et dissolution. Aucun débordement ni erreur immédiate d’envoi sur le maître. Relevé ponctuel, pas une mesure optique ni une preuve d’absence de pertes.
- 87 tests JS, 8 tests de génération et tests natifs du protocole réussis. RAM/flash : voyant C3 52 436/1 235 988 octets ; S3 58 036/1 176 213 ; capteur C3 43 596/896 112 ; S3 49 116/844 529. Timing et clock-trial compilés. Restent le matériel S3 et l’essai d’une dépendance Git figée.

### Compléments — Identity, Health et Reliability

**Intégration au voyant :** [Infos appareil](../../Prestatir_Network/web/info.html) via « Diagnostic et accès » sur les quatre pages de commande. `GET /api/status` à l’ouverture et sur demande, sans session WebSocket supplémentaire. Fiche locale commune au capteur et au voyant. La [fenêtre de confirmation](../../Prestatir_Network/src/Reliability/ConfirmationWindow.h) gère les délais et les relances ; les cibles et la récupération restent côté produit. Délais v9 inchangés : relance unique à 100 ms et expiration à 250 ms pour une action programmée, relances à 300 ms pour les commandes ordinaires.

Après intégration : 6 compilations réussies, RAM/flash C3 52 436/1 233 514, S3 58 036/1 173 729 octets. Tests natifs groupe, protocole et rejeu, 86 tests web voyant, 1 test Infos et 7 tests du générateur réussis. Page embarquée vérifiée dans un navigateur sur données simulées, y compris membre injoignable et HTTP 503. À vérifier sur carte après flashage : fiche, compteurs, horloges, ressources et relances.

L’utilisateur a observé les LED synchronisées sur un groupe de trois voyants avant ces compléments. Validation visuelle, sans mesure chiffrée de l’écart ni relevé des versions.

- MAC commune à six octets pour le registre, les cibles web et le routage du capteur. Formats sur le réseau inchangés.
- [Diagnostic web](07_API_WEB_WEBSOCKET_V1.md) : file locale, rejets, erreurs d’envoi, RTT et incertitude des horloges qualifiées.
- [Reçus radio](../../Prestatir_Network/src/Reliability/ReceiptStore.h) partagés ; règles de groupe, d’éviction et de confirmation v9 conservées. Le capteur illustre une relance à 500 ms sans réexécuter la lecture. Perte simulée : réponse identique malgré une autre lecture entre les deux envois.

Tests natifs protocole, ESP-NOW, reprise, groupe et WebSocket réussis, 86 tests web réussis. Six compilations réussies. RAM/flash en octets : voyant C3 52 388/1 223 006, S3 57 996/1 163 337. Aucun téléversement pour ces compléments. Après déploiement, vérifier `radioHealth`, les mesures de chaque membre et la recette ci-dessous.

### Lot 3 — Synchronisation

[Sync](../../Prestatir_Network/src/Sync/) porte l'estimateur, les sondes par pair et les échéances. Le voyant garde la v9, les seuils 2 000/20/8 ms, le blocage pendant les commandes non confirmées, les délais 500/50 ms et la récupération. La réception radio à `UINT32_MAX` n'est plus confondue avec une date absente.

Tests natifs avant/après : série et groupe, dont refus, retransmission à échéance fixe et récupération incertaine. Tests autonomes Sync, WebSocket et 86 tests web réussis. Compilations socle C3/S3, voyant C3/S3, timing et clock-trial réussies. RAM/flash en octets : C3 52 244/1 221 788, S3 57 844/1 161 901 (RAM inchangée, flash +4/+244).

Recette active sur banc libre, connecté au maître COM7 :

```powershell
node test\web\check_sync.cjs ws://192.168.4.1/ws AC:EB:E6:4B:66:54 E4:B3:23:C2:51:E8 E4:B3:23:C2:41:44
```

Le script crée le groupe, attend les horloges prêtes, prépare, lance, vérifie les confirmations et le rechargement du maître, annule puis dissout. Contrôler les états si la connexion est interrompue.
COM7 + COM13 : état prêt observé 2 029 ms après appairage avant extraction, 2 027 ms après mise à jour du maître (`20261216T194237Z`). Avec COM3 en plus : 5 470 ms, trois confirmations, retour libre, zéro débordement côté maître. Relevés unitaires, pas une mesure de performance ni de simultanéité des LED.

COM3 et COM13 restent en `20261216T192412Z` : association Wi-Fi directe non obtenue malgré la visibilité ESP-NOW. Vérifier leur disponibilité avant flashage, contrôler le build exécuté, puis refaire la recette à trois. S3 non testé physiquement.

## Lots 2.5 et 2.6 — Pannes et intégration, 16 décembre 2026

Même code de bibliothèque pour le voyant et le [capteur fictif](../../Prestatir_Network/test/compile/src/main.cpp). Seuls le programme de test et les tests ont été étendus pour cette recette.

| Compilation PlatformIO | RAM statique (octets) | Flash (octets) |
|---|---:|---:|
| Voyant C3 | 52 244 (+40 depuis `175c159`) | 1 221 784 (+1 550) |
| Voyant S3 | 57 844 (+48) | 1 161 657 (+1 248) |
| Capteur fictif C3 | 41 508 | 863 862 |
| Capteur fictif S3 | 47 012 | 806 061 |

**Sur ordinateur :** 86 tests web, suites C++ du groupe et du journal, simulations Wi-Fi et protocole réussies. Réponses tardives, doublons, perte, démarrage incorrect et rebouclage du compteur couverts. Sur le pilote ESP-NOW réel avec file et SDK simulés : 33 arrivées, 32 messages restitués dans l’ordre avec leurs horodatages, 1 perte comptée, reprise après vidage. Une table de pairs pleine sans pair libérable refuse l’envoi.

**Sur deux C3 :** le [client de recette](../test/web/check_network.cjs) a appelé `sample.read` localement sur COM7 et COM13, puis de COM7 vers COM13 par PNX. Le même traitement incrémente un compteur à la source. Durant la commande, un second client reçoit `busy` puis peut commander après clôture. Le premier client se déconnecte après admission, retrouve son reçu et rejoue la même séquence sans seconde lecture. La demande suivante incrémente le compteur d’une seule unité.

Après redémarrage USB de COM13, la commande visant l'ancien démarrage expire (`timeout`). Le compteur de COM13 est toujours à zéro avant la première nouvelle lecture ; la lecture distante réussit avec le nouveau démarrage. COM7 n’a pas redémarré. Le produit fictif dispose d’un délai de test de 1 200 ms avant notification pour rendre la coupure reproductible, absent du voyant.

**Retour au voyant :** image `20261216T192412Z` réinstallée par USB sur COM7/13, identité et réglages relus et comparés avant/après. COM3 inchangé. Sur COM7, `check_http.cjs` et `check_device.cjs` réussis après restauration, dont association à COM13, reconnexion et dissolution. Les trois rôles sont libres.

**Limites :** S3 compilé, non testé physiquement. La saturation est simulée ; les pertes RF, l’endurance et la précision optique ne sont pas qualifiées. L'exemple PNX utilise une destination explicite, pas une découverte automatique de produits mixtes.

## Lot 2.4 — ESP-NOW, 16 décembre 2026

Le [transport ESP-NOW](../../Prestatir_Network/src/EspNow/EspNowTransport.h) et le [registre des voisins et membres](../../Prestatir_Network/src/Group/Roster.h) sont partagés. Les règles d'association et le protocole v9 restent dans le voyant. Tests natifs réussis, dont comparaison des 50 octets d'une trame de référence, expiration au rebouclage du compteur et redémarrage d'un membre.

Build USB `20261216T192412Z` : C3 52 244 octets RAM et 1 221 784 flash ; S3 57 844 RAM et 1 161 657 flash. Profil C3 timing compilé. Association et reprise du reçu vérifiées avec COM7 au lot 2.4 et COM13 au lot 2.3, puis groupe dissous.

Mesure depuis le PC connecté au voyant observateur, 30 relevés espacés d'environ 1 s :

```powershell
node test\web\check_discovery.cjs http://192.168.4.1 AC:EB:E6:4B:66:54 E4:B3:23:C2:41:44 E4:B3:23:C2:51:E8
```

Avant extraction, COM7 voyait COM3 sur 9/30 relevés et COM13 sur 30/30. Après mise à jour de COM7 seul : 30/30 pour chacun, âge maximal de COM3 6 537 ms. Avec les trois C3 sur le même build, les deux voisins étaient présents sur chaque relevé :

| Observateur | Âge maximal COM3 | COM7 | COM13 |
|---|---:|---:|---:|
| COM3 | — | 2 923 ms | 997 ms |
| COM7 | 985 ms | — | 988 ms |
| COM13 | 3 647 ms | 6 940 ms | — |

Trois cartes libres à la fin, `droppedEvents=0`. La présence sur 90 relevés ne prouve pas la réception de chaque annonce : un voisin reste visible 10 s. L’intermittence n’est pas considérée comme résolue.

## Lot 2.3 — WebSocket v1, 16 décembre 2026

Le [transport](../../Prestatir_Network/src/WebSocket/) porte les sessions, l'assemblage des trames, les files, les reçus et la reprise. Les réglages, commandes et états restent propres au voyant. Aucun changement de format v1 ou v9.

- Build USB `20261216T191116Z` sur COM7 puis COM3 et COM13. C3 : 52 236 octets RAM, 1 220 922 flash ; S3 : 57 836 RAM, 1 160 909 flash. Profil `esp32-c3-timing` compilé. Aucun paquet signé exporté.
- Tests natifs du journal et des trames, 86 tests web et simulations du socle réussis. Exemple autonome `uptime.read` compilé C3/S3, pas téléversé.
- COM7 avec COM13 encore au lot 1 : `check_http.cjs` et `check_device.cjs` réussis. Association interrompue côté client après admission : reçu final retrouvé avec le même `requestId`, pas de reçu envoyé à l'autre client. Doublon, conflit, éviction, trames invalides, expiration sans `hello` et heartbeat (9 997 ms) vérifiés. Groupe dissous.
- Trois C3 au même build : identité, rôle libre, `state-ack`, remplacement d'une session et ping/pong vérifiés. Sur COM7, premier contrôle de découverte incomplet : COM3 absent sur 20 relevés HTTP consécutifs espacés d'environ 1 s, puis présent aux relevés 21 à 25 ; COM13 présent sur 25/25. Démarrage de COM7 inchangé, `droppedEvents=0`. Contrôle WebSocket et découverte réussis au second passage. La cause n’est pas établie ; conserver ce cas pour la référence radio avant extraction.

## Référence et vérifications

Avant extraction : voyant `175c159`, socle `df641c4`. Pour revenir à la référence, recompiler le voyant à `175c159` dans un répertoire séparé (pas de dépendance au socle).

| Profil voyant | RAM avant → après (octets) | Flash avant → après (octets) |
|---|---:|---:|
| `esp32-c3-devkitm-1` | 52 204 → 52 204 | 1 220 234 → 1 220 296 |
| `esp32s3n16r8` | 57 796 → 57 804 | 1 160 409 → 1 160 493 |

Compilation du socle et édition de liens du voyant (`pio run -e esp32-c3-devkitm-1 -e esp32s3n16r8 -t checkprogsize`) réussies. Les 86 tests web passent avant et après ; le [test Wi-Fi simulé](../../Prestatir_Network/test/wifi/test_wifi.cpp) passe.

## Recette du 16 décembre 2026 : trois C3 de 4 Mo

Avant extraction sur cartes : COM7 utilisait une ancienne v9 sans ETag ; COM3 et COM13 servaient déjà les ressources compressées. Les trois se découvraient.

Téléversement USB du même build `esp32-c3-devkitm-1` v0.1.0 `20261216T190116Z`, vérifié par `/api/ota` sur chaque carte. Connexion du PC à chaque SSID `Prestatir-test-…` sur le canal 1, sans routeur. Sur chaque carte : 13 ressources et 11 URL versionnées vérifiées par `check_http.cjs`, état WebSocket et ping/pong reçus, rôle libre, deux voisins compatibles. Aucun ordre de jeu envoyé.

| Port | Suffixe | Âge maximal des annonces reçues par ce voyant, 10 relevés à ~1 s |
|---|---|---|
| COM3 | C24144 | COM7 : 733 ms ; COM13 : 993 ms |
| COM7 | 4B6654 | COM3 : 4 319 ms ; COM13 : 420 ms |
| COM13 | C251E8 | COM3 : 4 276 ms ; COM7 : 1 002 ms |

Avant ces séries de relevés, COM13 a vu une annonce de COM3 âgée de **7 663 ms**. Les annonces se sont renouvelées dans les six directions. Le délai d’expiration des voisins est de 10 s. Ces mesures courtes ne déterminent ni le taux de perte ni la cause de l’écart. Restent à vérifier : endurance, portail captif sur téléphone et matériel S3.

## À lire dans l’ordre

Les liens supposent que le dépôt `Prestatir_Network` se trouve à côté de celui du voyant.

1. [Synthèse](../../Prestatir_Network/Docs/SYNTHESE_PROJET.md) — objectifs et rôles du socle et des appareils.
2. [Faisabilité, section 8](../../Prestatir_Network/Docs/FAISABILITE_SOCLE_COMMUN.md) — étapes et critères de validation.
3. [Inventaire](../../Prestatir_Network/Docs/INVENTAIRE_EXTRACTION.md) — fichiers à extraire ou à conserver dans le voyant.
4. [Plan du lot 2](../../Prestatir_Network/Docs/PLAN_LOT_2_WEBSOCKET_ESPNOW.md) — commandes, états et événements communs aux différents appareils.

**Ordre de développement :** Wi-Fi → WebSocket et ESP-NOW → synchronisation → pages web → OTA.
Prévoir dès le lot 2 le futur mode STA où l’application coordonnera directement les appareils, sans l’implémenter pour l’instant.
