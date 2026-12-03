# Suivi d'avancement et reprise du projet

Dernière mise à jour : **3 décembre 2026**. Cette synthèse couvre les travaux et essais des 2 et 3 décembre.

Ce fichier est le point d'entrée pour reprendre le développement, notamment sur un autre PC. Le [cahier des charges](Cahier_des_charges_refonte.md) décrit la cible ; le présent document distingue ce qui fonctionne déjà de ce qui reste à construire. Le [README](../README.md) détaille l'utilisation et le protocole WebSocket.

## 1. Où en est-on ?

**Le projet est un prototype de découverte, d'appairage et de commande manuelle. Ce n'est pas encore un voyant utilisable pour le tir.**

- Le téléphone se connecte au Wi-Fi d'un voyant, sans centralisateur, routeur ni Internet.
- Ce voyant présente les autres voyants découverts par ESP-NOW et peut devenir maître d'un groupe temporaire.
- L'identification, l'appairage, le test du vert et la libération fonctionnent sur deux ESP32-C3.
- La communication navigateur utilise maintenant WebSocket : états poussés, heartbeat, confirmations et reconnexion, sans polling HTTP.
- Les tests logiciels et les essais d'incidents décrits ci-dessous sont terminés avec succès.
- Les deux cartes d'essai ont été utilisées lors des essais précédents ; la préparation WebSocket ajoutée ensuite n'a pas été flashée ni validée sur matériel.
- Fin des essais : maître et membre libres, sans groupe ni consigne de test verte active. Retour à l'attente, qui allume faiblement rouge et vert : ce n'est pas une extinction physique complète.
- Le cycle local, la préparation distribuée, les échanges d'horloge, le départ synchronisé, Passer, Stop et Recommencer sont implémentés. Le parcours comporte une page de sélection/préparation, puis une page Jeu qui attend le clic explicite de départ et affiche la phase et le temps restant. Le rechargement ne commence qu'à l'échéance programmée trois secondes après ce clic ; aucune de ces nouvelles commandes n'a été validée sur cartes.

### Attention avant de changer de PC

Le seul dépôt distant configuré est [Uzdrayne/Prestatir_Voyant25m_V2](https://github.com/Uzdrayne/Prestatir_Voyant25m_V2), branche `main`. Son historique a été créé indépendamment de celui de l'ancien projet.

**Les modifications de la présente séance sont locales et non commitées.** Le point de départ observé est `6dcd4ab` (`BIG UPDATE`), aligné sur la référence locale `origin/main`. Vérifier `git status` et le diff avant de poursuivre ; aucun commit ni push de ces changements n'a été effectué.

Pour retrouver le travail ailleurs, il faut d'abord vérifier le diff, commiter et pousser les modifications vers ce nouveau dépôt. Une compilation ou un flash ne sauvegarde pas les sources sur GitHub.

## 2. Décisions et règles à préserver

| Sujet | Décision actuelle |
| --- | --- |
| Architecture | Modules séparés ; ne pas remettre toute la logique dans `main`. |
| Téléphone | Wi-Fi + navigateur ; choix du premier voyant dans les réglages Wi-Fi, pas un scan des réseaux par JavaScript. |
| Entre voyants | ESP-NOW retenu ; TCP conservé seulement dans les prototypes comparatifs. |
| Navigateur ↔ voyant | HTTP pour les ressources et le diagnostic ; WebSocket `/ws` pour commandes et états. |
| Groupe | Temporaire, exclusif, au plus cinq voyants, maître inclus. Même firmware pour tous. |
| Commandes | Une admission ou un succès d'envoi radio ne prouve pas l'exécution distante. Afficher les confirmations par voyant ; seul Stop est retenté automatiquement au retour d'une cible non confirmée. |
| Coupure | Ne pas renvoyer automatiquement une commande dont le résultat est inconnu. Interroger le journal après reconnexion. |
| Téléphone absent | Sa déconnexion, la fermeture ou la mise en arrière-plan de la page ne doivent pas réinitialiser le groupe ou une future série. |
| Redémarrage | Identifiant de démarrage renouvelé ; aucune reprise automatique d'un groupe ou d'une série. |
| Synchronisation future | Objectif physique : 100 ms maximum entre transitions. Aucun essai actuel ne démontre cet objectif. |
| Sécurité et alimentation | Wi-Fi ouvert, radio non authentifiée, aucune surveillance batterie dans le nouveau prototype. Essais seulement. |

Un voyant isolé ne peut pas recevoir un arrêt. Un Stop non confirmé reste explicitement incertain ; le maître le retente lorsque le membre redevient joignable et interdit le redémarrage tant que l'état n'est pas résolu.

## 3. Ce qui est implémenté

### 3.1 Conservation de l'existant et organisation

- [legacy](../legacy/) : firmware de référence le plus récent, récupéré de `Prestatir_Voyant25m`, avec ses pages et outils.
- [legacy_original](../legacy_original/) : copie historique plus ancienne, conservée séparément.
- Ces dossiers sont des références, pas les sources actives de la refonte. Les caches, environnements virtuels et anciens dépôts Git ne font pas partie de la copie de référence.
- Le principe des cartes de l'ancien `Prestatir_Server` a été repris sans conserver la dépendance au centralisateur. Ce projet externe n'est pas nécessaire pour compiler le nouveau firmware.

### 3.2 Cœur portable et matériel

| Module | Réalisé | Limite actuelle |
| --- | --- | --- |
| [App](../src/App/) et [main](../src/main.cpp) | Orchestration de préparation, départ, passage du rechargement et arrêt ; les sorties LED lisent l'engine de la session pilotée par le groupe. | Comportement des LED et timings non validés sur carte. |
| [Game](../src/Game/) | Moteur à échéances absolues et `SeriesSession` : préparation idempotente, départ programmé, temps restant par phase, passage du rechargement, arrêt et nouvelle préparation après une session terminée. | Précision et transitions LED non mesurées physiquement. |
| [Group](../src/Group/) et [Discovery](../src/Radio/Discovery.cpp) | `series-start` exige préparation/horloges qualifiées et programme une échéance locale par voyant ; `series-skip-reload` est bloqué si un membre est déjà injoignable. `series-stop` confirme chaque cible, conserve les arrêts incertains et les retente à la reconnexion ; un Stop confirmé débloque la préparation suivante. Le protocole est v5 ; les annonces v3/v4 restent détectables mais incompatibles. | Perte pendant la transmission de Passer ou Stop, atomicité et synchronisation des LED à valider sur cartes. |
| [Disciplines](../src/Game/Disciplines.cpp) | Huit préréglages et configuration personnalisée sur [session.html](../web/session.html), avec rechargement par défaut de 60 s. La page Jeu propose Passer pendant le rechargement, Stop pendant une partie, puis Recommencer la même discipline en re-préparant sans départ automatique. | Commandes non essayées physiquement ; les fonctions de reset et les autres étapes de libération restent hors interface. |
| [Sync](../src/Sync/) | Échanges d'horloge lancés automatiquement par le maître ; qualité affichée par membre après au moins trois mesures récentes. Seuil provisoire d'indication : âge ≤ 2 s, RTT ≤ 20 ms, incertitude ≤ 8 ms. | Seuils non validés sur carte et pas de suivi continu de dérive ; cet état indique la qualité mesurée, pas une garantie de simultanéité. |
| [Hardware](../src/Hardware/) | Sorties LED PWM : GPIO 5 rouge, GPIO 6 vert. Attente provisoire : 5/255 sur les deux sorties ; test vert ON : rouge 0, vert 255. | Pas de réglage utilisateur des luminosités ni de validation optique. |

Une préparation confirmée signifie que chaque voyant a chargé la même configuration. La préparation attend les confirmations au plus 10 s ; dès que tous les voyants ont répondu OK, la page Jeu est disponible sans attendre cette limite. Le rechargement ne commence qu'après le clic distinct de départ et son échéance synchronisée ; la préparation et l'ouverture de page ne lancent aucun compte à rebours. Recommencer renvoie la même configuration en préparation puis attend un nouveau clic de départ. Un départ confirmé signifie que les échéances ont été programmées, pas que les cartes ont effectivement commuté leurs LED simultanément. Le délai provisoire de départ est de 3 s ; un membre refuse une échéance située à moins de 1 s. Les seuils d'horloge et l'annulation compensatoire ne garantissent pas une atomicité absolue en cas de perte radio.

Si le départ ou Passer n'est pas confirmé, le maître conserve un état incertain et bloque les nouvelles opérations, sauf Stop. Stop arrête les voyants joignables ; les confirmations manquantes sont retentées lorsque le membre réapparaît. La préparation/reprise reste bloquée jusqu'à confirmation complète. Si le membre a redémarré ou ne revient pas, vérifier physiquement son état et arrêter les essais ; redémarrer le maître ne prouve pas l'état des membres.

### 3.3 Wi-Fi et serveur embarqué

Les modules [Radio](../src/Radio/) et [Web](../src/Web/) assurent :

- Un point d'accès ouvert `Prestatir-test-<suffixe MAC>` sur le canal 1.
- L'accès manuel `http://192.168.4.1/`.
- Un DNS captif wildcard et les redirections des sondes Android, iOS et Windows. L'ouverture automatique a fonctionné sur un téléphone, mais n'est pas garantie sur tous les appareils.
- Un serveur asynchrone ESPAsyncWebServer ; le diagnostic lit une copie protégée des données, pas le contrôleur en mutation.
- `GET /api/status` pour le diagnostic manuel et `GET /api/disciplines` pour le catalogue. L'ancienne commande HTTP `POST /api/action` répond maintenant 405 `use-websocket`.
- Des événements radio et WebSocket mis en file ; la logique applicative et les consignes LED sont modifiées dans la boucle principale, pas dans les callbacks réseau.

### 3.4 Découverte, groupes et identification

Le [contrôleur de groupe](../src/Group/) et le [transport ESP-NOW](../src/Radio/Discovery.cpp) implémentent :

- Rôles libre / maître / membre ; découverte, disponibilité indicative, anciennes annonces reconnues comme incompatibles.
- Création de groupe, appairage exclusif, libération individuelle et dissolution.
- Identification : clignotement vert de deux secondes, puis restauration de la consigne précédente. Un doublon ne prolonge pas l'identification.
- Le test manuel du vert a servi aux essais précédents ; son accès a été retiré de l'interface au profit de la préparation de séance.
- Confirmations applicatives individuelles, réessais toutes les 300 ms et délai limite de trois secondes.
- Conservation des appairages incertains après timeout, refus des commandes périmées, protection contre les anciennes incarnations après redémarrage.
- Annonces chaque seconde, expiration de découverte après dix secondes.
- Bail du **mode test** : un membre sans maître valide se libère après deux minutes et retrouve l'attente. La règle définitive « après la fin de la série + rouge cinq secondes » n'est pas encore implémentée.
- Paquets radio explicites de 50 octets, version 5, avec configuration ou identifiant de série selon le type ; le décodeur reconnaît les annonces v3/v4 pour les signaler incompatibles, mais refuse leurs commandes. Aucun format mémoire de structure C++ n'est transmis. Tous les voyants d'un groupe doivent utiliser le même firmware v5.

### 3.5 Interface et génération des pages

- [index.html](../web/index.html) : gestion du groupe et des voyants à proximité ; le bouton fixe donne accès à la sélection après vérification de disponibilité.
- [session.html](../web/session.html) et [session.js](../web/session.js) : sélection de discipline, configuration personnalisée et préparation confirmée ; navigation vers le jeu seulement après tous les OK.
- [game.html](../web/game.html) et [game.js](../web/game.js) : attente du clic explicite avant tout départ, affichage de l'état, de la phase et du compte à rebours ; commandes avec confirmation Passer/Stop et Recommencer via une nouvelle préparation sans démarrage automatique.
- [styles.css](../web/styles.css) et [devices.js](../web/devices.js) : présentation, groupe automatique, états de disponibilité et navigation.
- [common.js](../web/common.js) : validation des états, commandes et résultats par voyant.
- `GET /api/disciplines` : catalogue canonique des préréglages et temps de rechargement par défaut, chargé par la page de sélection après la préparation du groupe.
- [embed_web.py](../tools/embed_web.py) et [platformio_web.py](../tools/platformio_web.py) : génération déterministe à chaque compilation, sans paquet Python tiers ni commande manuelle ; `web/new_web_migration/` est volontairement exclu des assets embarqués.

**Les sources à modifier sont dans [web](../web/), pas dans le fichier généré.** Les ressources deviennent `.pio\build\esp32-c3-devkitc-02\web-generated-src\web_assets.cpp`, puis sont compilées dans le firmware. Aucun serveur externe ni système de fichiers web à téléverser séparément.

L'interface crée le groupe dès que la connexion radio est prête. Après une libération volontaire, il reste libre jusqu'à une action qui nécessite un groupe ou au rechargement de la page. L'affichage mobile a été vérifié sur un petit serveur web ; le portail captif reste à tester sur téléphone.

### 3.6 Fiabilité WebSocket

- [WebSocketControl.cpp](../src/Web/WebSocketControl.cpp) : protocole JSON versionné `v:1`, hello/welcome, état complet, commandes et reçus ; `series-prepare` transmet la configuration, `series-start` lance une séance préparée, et les commandes `series-skip-reload`/`series-stop` agissent sur la séance courante.
- [CommandJournal](../src/Web/CommandJournal.h) : huit identités client, un reçu par identité, aucun reçu actif évincé ; déduplication et barrière contre le rejeu d'une ancienne demande oubliée.
- [connection.js](../web/connection.js) : identité d'onglet, séquences monotones, demande en attente et reçu terminal conservés dans `sessionStorage`.
- Phases distinctes : `accepted`, `completed`, `rejected`. Un résultat `completed` peut contenir un échec ou une cible non confirmée.
- Après reconnexion : récupération du reçu connu ; `unknown` si oublié, `restarted` si le voyant a changé/redémarré. Aucun rejeu automatique de l'ordre.
- Le résultat d'un autre navigateur ne remplace pas celui de l'onglet, même après navigation entre pages.
- Ping applicatif toutes les trois secondes ; invalidation côté navigateur après neuf secondes sans pong. Fermeture serveur après cinq secondes sans hello ou dix secondes sans message applicatif valide.
- Reconnexion progressive de 0,5 à 8 secondes ; commandes réactivées seulement après réception d'un état complet. Le retour d'un onglet suspendu provoque une resynchronisation.
- Quatre connexions maximum ; messages entrants limités à 384 octets, fragmentation comprise ; file d'événements de 16 entrées et au plus huit messages applicatifs en attente d'envoi par connexion.
- États poussés sur changement, vérifiés toutes les 50 ms, et au moins toutes les cinq secondes. L'âge d'annonce affiché est celui du dernier état reçu.
- Un onglet remplacé par un duplicata de même identité cesse de se reconnecter plutôt que de reprendre la main en boucle.

## 4. Tests effectués et résultats

Les essais matériels précédents se sont déroulés sur deux ESP32-C3 ; leurs confirmations ne constituent pas une mesure lumineuse. Pour les changements du départ coordonné décrits ci-dessus, distinguer la compilation et les vérifications disponibles dans cette reprise des anciennes exécutions natives.

### 4.1 Tests automatisés sans carte

| Suite | Résultat et couverture |
| --- | --- |
| [Moteur et horloges](../test/series/test_series.cpp) | Cycle mis à jour pour re-préparer après une session terminée ; les moteurs et mesures sont simulés, pas les cartes ni la radio. |
| [Protocole de groupe](../test/group/test_group.cpp) | Cas de version v3/v4 incompatibles, échéance distante et départ futur, rollback, passage bloqué si membre absent, passage confirmé, Stop confirmé, reprise après reconnexion et nouvelle préparation. Simulation logicielle uniquement. |
| [Journal et réassemblage WebSocket](../test/web/test_web_protocol.cpp), 5 scénarios | Réussis : récupération/déduplication, conflit, rejet non transformé en acceptation par un réessai, configuration incluse dans l'identité d'une commande, reçu actif non évincé, journal borné, demande oubliée non rejouable, fragments/chunks et tailles/métadonnées invalides. |
| [Connexion navigateur](../test/web/test_connection.cjs), 11 scénarios | Réussis avec faux sockets/horloges/stockage : attente de l'état complet, heartbeat absent/valide, aucune répétition d'ordre, configuration de série journalisée, récupération après coupure/navigation, reçu oublié, redémarrage, anciens événements ignorés, reçu d'une autre demande ignoré, timeout de confirmation, message invalide, onglet remplacé, erreur d'envoi et reçu terminal conservé après navigation. |
| [Validation du statut](../test/web/test_common.cjs), 4 scénarios | Accepte les données de phase/compte à rebours et les rapports Passer/Stop, rejette un état incomplet et vérifie que seul Stop reste autorisé en état incertain. |
| [Page sélection](../test/web/test_session.cjs), 3 scénarios | Navigation vers la page Jeu après confirmation complète ; préparation explicitement confirmée et choix bloqué si un membre est indisponible. |
| [Page jeu](../test/web/test_game.cjs), 7 scénarios | Identifiants HTML, aucun démarrage automatique, revalidation au clic, contrôle Passer/Stop, blocage en cas de membre absent/incertitude et Recommencer sans départ automatique. |
| [Générateur web](../test/web/test_embed_web.py), 3 tests | Réussis : données binaires et régénération après modification ; refus explicite des ressources invalides ; exclusion du dossier `new_web_migration`. |

Les suites C++ sont exécutées avec MSVC (`/EHsc /std:c++14 /W4 /WX`). Les scénarios de groupe incluent un accusé tardif, un départ refusé et une annulation non confirmée bloquante. Les tests Node.js, du générateur web et les syntaxes JavaScript ont réussi. Le parcours de départ a aussi été vérifié dans un navigateur avec état et transport simulés.

### 4.2 Compilation et déploiement

- Firmware principal ESP32-C3 compilé avec succès, puis flashé et vérifié par esptool sur COM14 et COM15.
- Compilation PlatformIO de ce lot réussie : RAM statique 47 324 / 327 680 octets (14,4 %) ; programme 981 316 / 1 310 720 octets (74,9 %). Ce n'est pas une mesure du pic de mémoire dynamique. Le build a signalé un Core PlatformIO local 6.1.19 obsolète, mais a réussi avec la plateforme Espressif32 6.12.0. Aucun flash ni essai sur carte n'a été effectué.
- Prototypes séparés ESP-NOW/TCP compilés et exécutés lors de la comparaison initiale.
- L'environnement ESP32-S3 présent dans la configuration **n'a pas été validé** avec ce firmware.

### 4.3 Comparaison initiale TCP / ESP-NOW

Après remplacement des antennes, les deux transports ont communiqué. La cause exacte des échecs initiaux n'a pas été établie.

| Conditions | Transport | Intervalle observé | Pings confirmés | Timeouts | RTT maximal cumulé indiqué |
| --- | --- | --- | --- | --- | --- |
| Environ 30–50 cm | TCP brut | 50 s | 200/200 | 0 | 30 ms |
| Environ 30–50 cm | ESP-NOW | 60 s | 240/240 | 0 | 24 ms |
| Environ 2 m, sans téléphone | TCP brut | 60 s | 240/240 | 0 | 107 ms |
| Environ 2 m, sans téléphone | ESP-NOW | 50 s | 200/200 | 0 | 31 ms |
| Environ 2 m, téléphone connecté | TCP brut | 50 s | 200/200 | 0 | 101 ms |
| Environ 2 m, téléphone connecté | ESP-NOW | 60 s | 240/240 | 0 | 39 ms |

Les maxima étaient cumulés depuis le démarrage ou la connexion, pas nécessairement produits pendant l'intervalle de comptage. Une interruption TCP a précédé l'intervalle avec téléphone ; le nœud a été redémarré, sans cause établie. Ces programmes ne servaient pas l'interface web et ne simulaient pas son trafic. Aucun débordement de file ESP-NOW n'avait été observé sur ces relevés. Voir le [rapport des prototypes](../experiments/transport_probe/README.md).

**Ne pas comparer ces RTT à l'écart physique de 100 ms entre LED comme s'il s'agissait de la même grandeur.**

### 4.4 Serveur HTTP, portail et interface

- Ouverture automatique du portail réussie sur un téléphone, avec affichage du second voyant.
- Depuis le PC connecté au voyant : DNS captif, ressources embarquées, redirections des sondes et réponses 404 vérifiés.
- Essai HTTP historique : treize diagnostics sur au moins douze secondes, autre voyant toujours visible, aucun débordement local ; durée HTTP maximale observée 1,443 s. Ce n'est pas un RTT WebSocket.
- Découverte/retrait/retour d'un second voyant vérifiés avec le premier serveur de diagnostic.
- Parcours navigateur réel, d'abord HTTP puis WebSocket : identification, création, appairage, test vert ON/OFF et libération.
- Avec WebSocket : confirmations obtenues pour les deux cartes, et **aucune requête de polling HTTP** pendant le parcours.
- Dernier test de navigation : un second client crée un groupe ; l'onglet initial conserve son propre reçu d'identification, y compris en passant sur la page de test.

### 4.5 Incidents WebSocket réellement provoqués

| Incident | Résultat observé |
| --- | --- |
| Pings applicatifs supprimés dans le navigateur | État invalidé et boutons désactivés ; consigne du groupe inchangée ; reconnexion et resynchronisation réussies après restauration. |
| Commande identique envoyée deux fois | Même reçu et même `requestId`, pas de nouvelle exécution admise. |
| Même séquence, autre action | Refus `conflict`. |
| Autre client commande entre-temps | Le premier retrouve son propre reçu terminal, pas le dernier ordre global. |
| Déconnexion après admission d'un appairage | Reçu final récupéré après reconnexion, sans répétition de l'ordre par le client. |
| Plus de huit identités successives | Ancien reçu évincé : `unknown` ; renvoi de l'ancien numéro refusé `stale`. |
| JSON malformé / 385 octets / message binaire | Fermetures respectives 1008 / 1009 / 1003. |
| Client connecté sans heartbeat applicatif | Fermé vers dix secondes ; dernier relevé environ 9,99 s. |
| Connexion sans hello | Fermée au délai prévu de cinq secondes. |
| Quatre clients actifs, puis un cinquième | Les quatre reçoivent leur état ; le cinquième est fermé avec 1013. |
| Rafale de 500 pings d'un client | Client fermé avec 1013 ; un autre client et le diagnostic HTTP répondent encore ; aucun débordement de file radio observé. |

Le scénario reproductible [check_device.cjs](../test/web/check_device.cjs) couvre une partie de ces essais. La suppression des pings dans le navigateur, les limites/surcharges et les manipulations série ci-dessous ont été exécutées séparément.

### 4.6 Disparition et redémarrages des cartes

1. **Membre indisponible** : maintenu dans le bootloader via esptool, sans effacement ni écriture du firmware. Une commande OFF confirme le maître, puis expire après trois secondes pour le membre : résultat `timeout`, cible distante `unconfirmed`.
2. **Commande concurrente pendant cette attente** : refus `busy`, `requestId: 0`. Après la fin de l'attente, le doublon de cette demande reste refusé : il n'est pas devenu une nouvelle commande.
3. **Membre redémarré** : retour libre, ancienne appartenance non joignable côté maître, ON bloqué. Libération de l'ancienne entrée puis appairage explicite : ON/OFF et libération du groupe réussissent de nouveau.
4. **Maître redémarré** : nouveau `bootId`, groupe vide et consigne de test verte inactive. Récupération d'un ancien reçu : `restarted`. Nouvelle commande portant l'ancien démarrage : refusée. Aucun groupe recréé automatiquement.
5. **Bail réel du membre** : après le redémarrage du maître, le membre reste provisoirement dans l'ancien groupe, puis redevient libre à expiration des deux minutes. Les annonces de la nouvelle incarnation du maître ne prolongent pas l'ancien bail. Observation finale environ 113 s après reconnexion du PC, le redémarrage ayant eu lieu plus tôt.
6. Fin : les deux cartes libres, sans consigne de test verte active ; zéro débordement de file radio au diagnostic.

### 4.7 Ce que ces tests ne valident pas

- Le protocole de recette sur cartes, y compris le départ, est dans le [plan de tests matériel](TESTS_MATERIEL.md).
- Aucune mesure optique ni mesure simultanée des sorties LED ; aucune synchronisation physique démontrée.
- Pas d'essai de portée à 25 m ou 50 m, ni de campagne avec obstacles/interférences du stand.
- Pas de groupe physique de cinq voyants, ni de deux groupes physiques concurrents. Les limites/concurrences du contrôleur ont été simulées.
- Pas de recette complète Android et iPhone, ni de test prolongé d'onglet mobile suspendu.
- Pas d'essai d'endurance avec clients à lecture lente, ni de profilage du pic mémoire.
- Pas de mesure de dérive sur une longue série, d'autonomie, de batterie ou de comportement en décharge.
- Pas d'audit de sécurité ni d'authentification ; l'identifiant de groupe n'empêche pas un attaquant.

## 5. Reprendre sur un autre PC

### 5.1 Récupérer et compiler

Après publication du lot local, cloner le dépôt depuis un dossier parent, puis ouvrir sa racine dans VS Code :

```powershell
git clone https://github.com/Uzdrayne/Prestatir_Voyant25m_V2.git
Set-Location .\Prestatir_Voyant25m_V2
git status --short --branch
pio run -e esp32-c3-devkitc-02
```

Prérequis : Git, PlatformIO (extension VS Code ou CLI), Python pour les tests du générateur, Node.js pour les tests navigateur, compilateur C++ pour les tests natifs. Aucun `npm install` n'est nécessaire.

Si `pio` n'est pas reconnu sous Windows, utiliser le terminal PlatformIO de VS Code ou remplacer `pio` par `& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe"`. Le Python de cet environnement est accessible de la même façon dans `penv\Scripts\python.exe`.

Environnement ayant effectivement réussi les essais :

- Windows, PlatformIO Core 6.2.0 ; plateforme Espressif32 6.12.0, Arduino ESP32 2.0.17.
- ESPAsyncWebServer 3.12.1, AsyncTCP 3.6.1, ArduinoJson 7.4.2, déclarés dans [platformio.ini](../platformio.ini).
- Python 3.11.7, Node.js 24.15.0, MSVC 2019 Build Tools.

La plateforme est déclarée `platform = espressif32` sans version figée : un autre PC peut résoudre une version différente. Comparer les journaux de build avant de conclure à une régression du code. Les chemins `.pio` sont reconstruits ; ne pas copier le cache du PC précédent.

### 5.2 Relancer les tests logiciels

Depuis la racine :

```powershell
python -m unittest discover -s test\web -p "test_*.py" -v
node --test test\web\test_connection.cjs
```

Pour reproduire les tests C++ avec MSVC, ouvrir un **Developer PowerShell** où `cl` est disponible. Ne pas définir `NDEBUG`, qui désactiverait les assertions :

```powershell
New-Item -ItemType Directory -Force .pio\native-tests | Out-Null

cl /nologo /EHsc /std:c++14 /W4 /WX /Fe:.pio\native-tests\test_series.exe /Fo:.pio\native-tests\ test\series\test_series.cpp src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp src\Game\Disciplines.cpp src\Sync\ClockSync.cpp
if ($LASTEXITCODE -ne 0) { throw "Compilation moteur échouée" }
& .\.pio\native-tests\test_series.exe
if ($LASTEXITCODE -ne 0) { throw "Tests moteur échoués" }

cl /nologo /EHsc /std:c++14 /W4 /WX /Fe:.pio\native-tests\test_group.exe /Fo:.pio\native-tests\ test\group\test_group.cpp src\Group\GroupController.cpp src\Group\GroupProtocol.cpp src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp src\Sync\ClockSync.cpp
if ($LASTEXITCODE -ne 0) { throw "Compilation groupe échouée" }
& .\.pio\native-tests\test_group.exe
if ($LASTEXITCODE -ne 0) { throw "Tests groupe échoués" }

cl /nologo /EHsc /std:c++14 /W4 /WX /Fe:.pio\native-tests\test_web.exe /Fo:.pio\native-tests\ test\web\test_web_protocol.cpp src\Web\CommandJournal.cpp src\Group\GroupProtocol.cpp
if ($LASTEXITCODE -ne 0) { throw "Compilation WebSocket échouée" }
& .\.pio\native-tests\test_web.exe
if ($LASTEXITCODE -ne 0) { throw "Tests WebSocket échoués" }
```

À défaut de MSVC, les commandes `g++` sont dans le [README](../README.md). Il s'agit de tests sur ordinateur, pas de tests à flasher avec `pio test`.

### 5.3 Retrouver les cartes et refaire le parcours matériel

Dernières identités observées :

| Carte | Port sur le PC d'essai | MAC | Réseau |
| --- | --- | --- | --- |
| Maître utilisé pour les essais | COM14 | `AC:A7:04:96:16:8C` | `Prestatir-test-96168C` |
| Membre utilisé pour les essais | COM15 | `AC:A7:04:96:16:C0` | `Prestatir-test-9616C0` |

**Les ports COM ne sont pas portables.** Les valeurs COM14 de la configuration sont locales à la machine précédente. Vérifier les identités avant tout flash et remplacer le port :

```powershell
pio device list
pio run -e esp32-c3-devkitc-02 -t upload --upload-port COM14
```

Flasher tous les voyants avec la même version. Ne pas lancer un environnement de [transport_probe](../experiments/transport_probe/) ou le firmware [legacy](../legacy/) par inadvertance. Le prototype ne surveille pas la LiPo ; utiliser une alimentation surveillée.

1. Rejoindre le Wi-Fi du voyant choisi comme maître ; ouvrir `http://192.168.4.1/` si le portail ne s'ouvre pas.
2. Vérifier l'autre voyant, identifier, créer le groupe et appairer.
3. Attendre une appartenance et une liaison confirmées ; tester ON puis OFF depuis la page de test.
4. Vérifier les résultats par voyant et les LED physiquement.
5. Libérer le groupe ; vérifier le retour à l'attente.

Pour le scénario automatisé sur deux cartes initialement libres :

```powershell
node test\web\check_device.cjs ws://192.168.4.1/ws AC:A7:04:96:16:C0
```

**Ce script commande réellement le vert.** Adapter la MAC ; ne pas manipuler le groupe depuis un autre navigateur pendant l'essai. En cas d'échec, il ferme ses sockets mais ne garantit ni OFF ni libération : relire le diagnostic et reprendre explicitement les commandes nécessaires.

Les incidents série ont utilisé esptool 4.9.0. Exemple de manipulation du **membre d'essai identifié**, à adapter aux ports et aux chemins du nouveau PC :

```powershell
$python = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'
$esptool = Join-Path $env:USERPROFILE '.platformio\packages\tool-esptoolpy\esptool.py'

# Suspend le firmware en restant dans le bootloader, sans le réécrire.
& $python $esptool --chip esp32c3 --port COM15 --before default_reset --after no_reset --no-stub read_mac

# Après l'essai d'indisponibilité, redémarrer impérativement la carte.
& $python $esptool --chip esp32c3 --port COM15 --before no_reset --after hard_reset --no-stub read_mac
```

Ne pas déduire une extinction physique de l'entrée dans le bootloader. Vérifier le retour du firmware, le nouveau démarrage et l'état d'association après cette manipulation.

## 6. Ce qui reste à faire, dans l'ordre conseillé

La sélection, la préparation et le départ coordonné sont exposés dans l'interface et testés en simulation, mais pas encore validés sur cartes.

1. **Valider le parcours Jeu sur cartes** en suivant le [plan de tests matériel](TESTS_MATERIEL.md) : départ, Passer, Stop, confirmations manquantes, reprise à la reconnexion et Recommencer ; mesurer les transitions LED avec un instrument adapté.
2. **Compléter la libération définitive** : demande à un autre utilisateur, acceptation/refus, protection du maître, rouge cinq secondes, bail compatible avec une série en cours.
3. **Valider physiquement et rétablir les fonctions nécessaires** : sorties/LED mesurées simultanément, objectif 100 ms, cinq voyants, portée 25 m puis étude 50 m, téléphones Android/iPhone, coupures, charge prolongée et surveillance batterie avant tout usage de tir.

L'interface pourra être améliorée, mais ne doit pas masquer les états inconnus. Le cahier des charges reste la référence pour les garanties de tir non encore réalisées.

## 7. Tenir ce suivi à jour

À la fin de chaque prochaine séance, actualiser :

- date, point d'arrêt précis, fonctions réellement intégrées et non seulement préparées ;
- commit/version testés et état de publication Git ;
- tests exécutés, conditions, résultats et ce qui n'a pas été mesuré ;
- firmware/identités des cartes et état laissé après les essais ;
- prochaine tâche concrète et éventuelles décisions encore nécessaires.

Conserver la distinction entre **simulation**, **confirmation logicielle sur carte** et **mesure physique**. Ne pas transformer un objectif du cahier des charges en fonctionnalité supposée acquise.
