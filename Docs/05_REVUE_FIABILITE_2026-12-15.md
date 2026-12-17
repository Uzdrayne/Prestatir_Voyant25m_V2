# Revue du 15 décembre 2026 — fiabilité, synchronisation et serveur web

**Décision proposée : conserver les actions à +500 ms pour le moment.** Corriger d'abord le calcul de fraîcheur radio et les confirmations web. Pour gagner du temps perceptible, accélérer la qualification initiale des horloges et alléger la navigation. Réduire le délai de programmation ne réduit pas nécessairement l'écart entre deux LED.

Base : `b91808f`, avec les modifications locales préexistantes de `platformio.ini` et `.vscode/extensions.json`. Revue du projet actif : orchestration, radio, groupe, horloges, moteur, sorties, batterie, stockage, HTTP/DNS, WebSocket, pages, génération des ressources et tests. Les archives `legacy*`, maquettes et expériences ne font pas partie du firmware évalué. Aucun changement fonctionnel, aucun flash.

## Ce qui est vérifié

| Vérification locale | Résultat |
|---|---|
| PlatformIO `run -e esp32s3n16r8 -e esp32-c3-devkitm-1` | Deux builds réussis, surveillance batterie désactivée dans ces profils |
| Suites C++ portables du [README](../README.md), compilées avec MSVC 2019, assertions actives | Batterie, réglages, journal/protocole web, moteur et groupe : 5/5 |
| `node --test test\web\test_*.cjs` et `python -B test\web\test_embed_web.py` | 76/76 et 3/3 |
| Simulations supplémentaires en mémoire, avec les doubles de test du navigateur | Deux défauts reproduits, W1 et W2 ci-dessous ; pas de simulation de la pile TCP réelle |
| Matériel | Aucune mesure nouvelle de latence, de pile, de consommation ou de lumière |

Les [mesures historiques](TESTS_MATERIEL.md#relevé-des-essais) sur **deux C3 v6** indiquent notamment 81 ACK sur 81, maximum 14 ms dans la campagne rapide, et jusqu'à 40 ms dans une autre recette. Ce ne sont ni des limites garanties ni des mesures optiques. Le [protocole actif](../src/Voyant/VoyantController.h#L35) est **v9** ; le README évoque encore v8 pour les réglages et certaines procédures v7. Identifier chaque essai par version radio, empreinte du binaire, carte et profil batterie. Ne pas extrapoler à cinq S3.

## 1. Priorité haute — corriger avant de réduire les délais

### R1. Une annonce neuve peut rendre un membre momentanément indisponible

**Défaut de code.** [Application.cpp](../src/App/Application.cpp#L55) prend l'heure avant la batterie et la radio. [Discovery.cpp](../src/Radio/Discovery.cpp#L93) relit l'heure lors du traitement de chaque événement. Le groupe mémorise cette heure plus récente, mais la synchronisation, les commandes puis la publication réutilisent l'heure du début de boucle.

Exemple : début à 1 000 ms, annonce traitée à 1 001 ms. Dans [memberReachable](../src/Voyant/VoyantController.cpp#L281), `1000 - 1001` en 32 bits non signés vaut 4 294 967 295 ms. La liaison échoue au test des 10 s. Le même problème touche la fraîcheur batterie et les nouveaux échantillons d'horloge. Un affichage transitoire peut disparaître au tour suivant ; une commande refusée, non.

**Correction :** garder l'heure de réception radio pour le calcul du RTT ; reprendre une heure monotone après le traitement radio pour les décisions, puis juste avant la publication. Ne pas remplacer les soustractions modulaires par des comparaisons absolues. **Test :** annonce et commande dans le même tour avec franchissement de 1 ms, puis au passage `0xffffffff → 0`. Exiger liaison et qualité inchangées à données équivalentes.

### W1. Les réglages d'un onglet peuvent être confirmés par ceux d'un autre

**Reproduit côté navigateur.** Avec le simulateur de [test_settings.cjs](../test/web/test_settings.cjs), demander le nom A à la révision 3, puis publier B à la révision 4 sans erreur. [settings.js](../web/settings.js#L80) redirige vers `/` comme si A était enregistré. Un seul téléphone est autorisé par le point d'accès, mais plusieurs onglets peuvent ouvrir des sessions.

Côté [serveur](../src/Web/WebSocketControl.cpp#L339), deux `save` traités avant consommation se remplacent dans une case unique. De plus, si une préparation ou un changement de rôle intervient entre admission et application, [applySettings](../src/App/Application.cpp#L134) peut abandonner la demande sans réponse explicite.

**Correction :** distinguer aperçu remplaçable et sauvegarde avec reçu. Associer client, démarrage et séquence à chaque sauvegarde ; refuser explicitement une deuxième écriture occupée ou une révision dépassée. Répondre après écriture effective, y compris en cas de refus tardif. Ne jamais persister les réglages reçus par un suiveur. **Tests :** deux onglets, préparation simultanée, coupure après écriture, redémarrage. A ne doit jamais quitter la page sur le reçu de B.

### W2. Un WebSocket vivant ne garantit pas un état récent

**Reproduit côté transport.** Dans le simulateur de [test_connection.cjs](../test/web/test_connection.cjs), faire le handshake, puis répondre aux cinq pings espacés de 3 s sans nouvel état. À 15 s : `ready=true`, un seul état reçu. [connection.js](../web/connection.js#L239) surveille les pongs mais pas l'âge du dernier état après initialisation. En fonctionnement normal le [serveur](../src/Web/DiagnosticServer.cpp#L131) pousse au moins toutes les 1 000 ms, ou 500 ms en série. Le scénario isole une publication figée ; il ne prouve pas que les incidents historiques avaient cette cause.

**Correction :** dater chaque nouvelle révision valide côté client. Tester un seuil initial de 3 s sans état, distinct du heartbeat : marquer l'état périmé, suspendre le décompte, demander une resynchronisation, conserver les reçus en attente sans renvoyer la commande. Préserver le parcours d'arrêt et de récupération. **Tests :** pongs seuls, révisions dupliquées, retour au premier plan, reprise sur nouvel état complet.

### R2. Les tables radio peuvent rester pleines après le départ des voyants

**Défaut de cycle de vie.** Les voisins expirent après 10 s, pas les [16 reçus par MAC](../src/Voyant/VoyantController.h#L264). [receive](../src/Voyant/VoyantController.cpp#L1418) alloue un reçu même pour certaines demandes refusées. Sans case libre, une 17e source distincte reçoit `Full`. Ce sont des sources de requêtes, pas de simples annonces. Séparément, [Discovery::send](../src/Radio/Discovery.cpp#L116) ajoute des pairs ESP-NOW sans les retirer. Les deux plafonds sont indépendants.

**Correction :** suivre occupation, refus et échecs d'ajout. Protéger propriétaire, groupe, commandes en cours, récupérations et diffusion ; recycler uniquement les entrées inactives selon une règle qui conserve la protection contre les doublons tardifs. Ne pas vider les reçus à chaque libération. **Test :** faire tourner plus de 16 maîtres successifs sur le banc simulé, puis mesurer la table ESP-NOW sur carte ; vérifier qu'un ancien ordre retardé n'est pas rejoué.

## 2. Synchronisation — où gagner réellement du temps

| Indicateur | Situation actuelle | Expérience recommandée |
|---|---|---|
| Appairage → horloges prêtes | [Interrogation à 500 ms](../src/App/Application.cpp#L15), au moins [3 mesures utilisables sur 5](../../Prestatir_Network/src/Sync/ClockSync.h). Sans perte, environ 1 à 1,5 s selon la phase du poll, hors RTT et blocages. | À l'appairage ou à la reprise, tester trois échanges espacés de 150 ms, puis revenir à 500 ms. Cible expérimentale : p95 inférieur à 700 ms après appairage confirmé en environnement calme. |
| Clic → action locale | Transit web, traitement, puis [avance fixe de 500 ms](../src/Voyant/VoyantController.h#L146). Réessai à 100 ms, décision de récupération à 250 ms, marge minimale de réception 50 ms. | Mesurer séparément clic → reçu navigateur et admission maître → transition. Garder les délais actuels tant que la récupération sous pertes n'est pas caractérisée. |
| Écart entre voyants | Le [moteur](../src/Game/SeriesEngine.cpp#L66) recalcule les phases depuis une origine fixe : pas d'accumulation des retards de boucle. Les oscillateurs locaux peuvent néanmoins diverger. | Comparer première et dernière transition d'une série longue, avec et sans radio. À titre illustratif, 40 ppm de dérive relative donnent 72 ms en 30 min, avant les autres erreurs. Mesurer avant de compenser. |

**Garde-fous pour la qualification accélérée.** Conserver les critères actuels : âge ≤ 2 s, RTT corrigé ≤ 20 ms, incertitude ≤ 8 ms. Respecter [les exclusions du contrôleur](../src/Voyant/VoyantController.cpp#L779) : une séquence d'horloge ne doit pas dépasser une action encore en attente d'ACK. Ne pas accélérer les quatre membres en rafale sans mesurer les files. Le même `T1` est utilisé pour tous les envois d'un tour : comparer cet instant au vrai départ logiciel par rang de membre. Une réponse perdue immobilise actuellement l'échange jusqu'à 1 s ; mesurer ce cas séparément.

**Point de décision :** un délai de 250 ms pour l'action serait déjà atteint au moment du timeout actuel. Toute réduction de l'avance exige donc de revoir ensemble réessai, décision, délai de retour et marge d'exécution. Un ACK confirme une programmation, pas la lumière.

## 3. Serveur web, interface et charge de boucle

### W3. Éviter le travail web inutile dans la boucle de commande — priorité haute pour la mesure

[publish](../src/Web/DiagnosticServer.cpp#L77) recopie 16 voisins et quatre membres avec leur historique, recalcule les qualités puis copie sous verrou à chaque tour. Les 50 ms ne limitent que le contrôle de diffusion. [sendState](../src/Web/WebSocketControl.cpp#L164) construit le JSON complet avant de chercher les destinataires, même sans abonné. [main.cpp](../src/main.cpp#L9) signale un ancien débordement de pile et réserve 16 Kio pour la boucle ; cela ne mesure pas la marge de la tâche HTTP.

1. Éviter la sérialisation périodique sans abonné, conserver un état complet immédiat au `hello` et le diagnostic HTTP.
2. Séparer la finalisation rapide des reçus du rafraîchissement de la vue web. Copier uniquement les données exposées, pas l'estimateur entier. Ne pas déplacer la sérialisation sous verrou.
3. Mesurer durée maximale entre deux mises à jour du moteur, temps de sérialisation, minimum de pile libre par tâche, plus grand bloc mémoire libre et profondeur des files. Comparer zéro, un et quatre onglets, dont un lent. Les files de 32 événements radio, 16 événements web et 8 trames sortantes par client sont bornées ; distinguer les pertes et fermetures par cause.

**Critère :** aucun JSON périodique sans abonné, aucune perte de reçu, aucune transition manquée sous charge. Ne pas changer le découpage des tâches sans mesure de gigue.

### W4. Réduire les transferts HTTP — gain quantifié hors réseau

[Jeu](../web/game.html#L9) charge HTML, CSS et trois scripts. Les cinq fichiers totalisent **87 160 octets bruts, 21 551 octets en gzip niveau 9** par fichier puis sommés, soit **−75,3 %** hors polices et en-têtes. Ce n'est pas une mesure de temps de chargement. Le [générateur](../tools/embed_web.py#L46) lit les octets bruts ; le [serveur HTTP](../src/Web/DiagnosticServer.cpp#L349) applique `no-store` sauf aux polices.

Précompresser à la génération, jamais dans la boucle. Tester la négociation gzip et le repli non compressé, `Content-Encoding`, `Vary`, types MIME, taille flash et portail captif. Pour CSS/JS communs, utiliser une URL versionnée ou une revalidation ETag ; ne pas mettre en cache l'état dynamique. Mesurer navigation Groupe → Séance → Jeu à froid et à chaud jusqu'au premier état exploitable, pas seulement jusqu'au chargement HTML.

### W5. Fin de rechargement : bouton et compteur ne suivent pas la même heure

[game.js](../web/game.js#L28) décide de « Passer » avec le `remainingMs` reçu, tandis que le compteur déduit le temps écoulé localement. Exemple : état à 800 ms, puis 400 ms sans publication ; l'écran peut encore proposer l'action alors qu'il reste environ 400 ms. [Le moteur de session](../src/Game/SeriesSession.cpp#L92) la refuse correctement. De plus, le rendu réinitialise la base du compteur même si l'état est inchangé.

**Correction :** ancrer le compteur à la réception d'un nouvel état uniquement ; recalculer la disponibilité à chaque tick et au clic. Garder l'autorité du firmware. Tester 501/500/499 ms, rendu sans nouvelle révision et retard de livraison.

## 4. Persistance et carte réelle

- **Écriture partielle possible.** [SettingsStore.cpp](../src/App/SettingsStore.cpp#L30) écrit trois clés successivement. Si la deuxième échoue, la RAM garde les anciennes valeurs mais le prochain démarrage peut relire le nouveau nom. Utiliser un enregistrement versionné unique avec migration des trois clés ; tester coupure entre écritures, nom vide, lecture après redémarrage et erreur de stockage.
- **Profil S3 à distinguer du profil USB.** Dans [platformio.ini](../platformio.ini#L8), le S3 hérite de `PRESTATIR_BATTERY_ENABLED=0`. Seul le profil C3 batterie l'active explicitement. Si le PCB final doit mesurer la batterie, prévoir un profil S3 dédié après validation électrique, sans modifier implicitement les profils USB. Vérifier le profil réellement chargé au démarrage. Les tests natifs ne valident ni ADC ni consommation.
- **Diagnostic du démarrage.** [Application::begin](../src/App/Application.cpp#L19) quitte l'initialisation après échec PWM ou Wi-Fi ; une erreur ESP-NOW reste signalée mais sans nouvelle tentative. Tester ces trois échecs sur banc. Distinguer clairement indisponibilité durable et initialisation en cours avant d'introduire une reprise bornée et sans double initialisation.

## 5. Ordre de travail et recette de sortie

1. **Correctifs isolés :** R1, W1, W2, W5 et persistance. Transformer les scénarios ci-dessus en tests rouges avant correction. Traiter R2 avant les essais de rotation longue.
2. **Référence S3 v9 :** reprendre [les essais matériels](TESTS_MATERIEL.md), d'abord deux puis cinq cartes sur banc LED. Enregistrer versions, nombre de clients, distance, pertes, durée et taille de chaque série. Utiliser une base de temps commune pour les capteurs optiques ; ne pas soustraire directement des timestamps navigateur et ESP.
3. **Comparaisons séparées :** W3, W4, puis qualification accélérée, une seule variable par campagne. Proposer 100 cycles par configuration pour dégrossir, publier effectifs, médiane, p95, maximum et échecs. Inclure une série longue, une coupure radio, une perte d'ACK, une reconnexion et un redémarrage membre. Conserver les échecs dans les résultats.
4. **Critère du [cahier des charges](00_Cahier_des_charges_refonte.md#L79) :** pour chaque transition attendue, mesurer `max(t_LED) − min(t_LED)` sur le groupe. **Aucune transition manquante et aucun écart supérieur à 100 ms** dans les conditions retenues. Une moyenne satisfaisante ne suffit pas. Si ce critère échoue, localiser d'abord la part horloge, boucle ou sortie matérielle avant de réduire l'avance.

À préserver : identification par MAC, déduplication des commandes, consultation du journal sans renvoi automatique, autonomie du moteur pendant une coupure, incertitude explicite après échec et réglages des suiveurs en RAM uniquement. Cette revue ne vaut pas validation matérielle du prototype.

## Suivi du premier lot

Le diagnostic ci-dessus décrit l'état **avant** corrections. Le 15 décembre, après modifications locales :

| Point | Implémentation et limites |
|---|---|
| R1 | Heure relue après traitement radio, à la prise de commande et avant publication. Horodatage de réception conservé pour le RTT. Franchissement de milliseconde en boucle réelle à vérifier sur banc. |
| W1 + NVS | Reçu privé `settings-result` identifié par socket, démarrage et séquence ; refus des conflits de révision et sauvegardes simultanées. Une coupure ne déclenche ni succès implicite ni nouvel envoi. Lecture des anciennes clés jusqu'à la première écriture du bloc `settings-v1`. Migration, échec d'écriture et bloc tronqué testés avec un double de `Preferences`, pas de coupure électrique réelle. |
| W2 + W5 | Contrôle de fraîcheur des révisions à chaque tick d'une seconde, seuil 3 s. Compteur et autorisation de passer utilisent la même origine jusqu'au prochain état. Vérifications navigateur avec temps simulé. |
| R2 | Test natif avec 18 maîtres, saturation puis expiration, passage du compteur à zéro et ancien appairage sans annonce de groupe valide. Si la table est pleine, remplacement uniquement pour une source récemment annoncée, après 120 s d'inactivité du reçu évincé. Les barrières ne sont pas conservées indéfiniment après éviction. ESP-NOW : une seule nouvelle tentative d'ajout après retrait d'un pair inactif en cas de table pleine. Comportement du pilote à mesurer. |
| W3 partiel | Pas de JSON de diffusion sans abonné ; les copies web ne contiennent plus l'historique des estimateurs. Cadence de publication et diagnostic HTTP conservés. Coûts de boucle, pile et mémoire dynamique non mesurés. |

**Validation :** 6 suites C++ MSVC, 80 tests Node et 3 tests Python réussis. Builds `esp32s3n16r8`, `esp32-c3-devkitm-1`, `esp32-c3-timing`, `esp32-c3-battery` réussis. Aucun port série disponible, aucun flash. Les essais web simulés ne remplacent pas le test de deux onglets sur le serveur embarqué.

SHA-256 du binaire S3 compilé, non flashé, batterie désactivée : `C7383D4D06EE1D22ABAD0880B14D0F92EF0B222967144DAD241395150288CBA7`. Relever à nouveau l'empreinte en cas de recompilation.

**Prochaine étape :** relever la référence S3 v9 du point 2 du plan avant les comparaisons HTTP (W4) et qualification accélérée. Conserver les 500 ms, les critères de qualité et le profil d'alimentation actuels. Tester notamment la réouverture de la page après déconnexion pendant une sauvegarde, le retour d'un ancien maître et la saturation du pilote radio.

## Recette complémentaire sur deux C3 — 15 décembre 2026

**Bilan : 50 cycles complets sur 52 tentés. Deux refus, dont un Stop avec repli immédiat confirmé par les deux cartes.** Ce bilan porte sur les commandes, pas sur la simultanéité lumineuse. Les essais ont été interrompus au premier refus et ne permettent pas de déduire un taux de panne en exploitation.

Deux ESP32-C3 révision 0.4, flash 4 Mo. COM3 maître, COM7 membre. Flash vérifié sur les deux cartes avec le même binaire `esp32-c3-timing` v9, SHA-256 `DC86BC03CC9871EEBB0CB83A9170613C73F20534D545BC7F4292902943E00BCC`, batterie désactivée. L'empreinte S3 ci-dessus ne correspond pas à ces cartes. Les 11 ressources HTML/CSS/JS téléchargées via HTTP ont la même empreinte que les fichiers locaux. Deux clients Node WebSocket sur le même PC, pas de navigateur graphique. Wi-Fi déconnecté après essais, Ethernet resté actif.

**Réglages :** deux sauvegardes simultanées à la même révision, avec les valeurs existantes : un seul succès (séquence 11), un refus `busy` (22), chacun sur le bon socket, une seule incrémentation. Valeurs conservées après redémarrage du maître. La trace du membre montre le passage de ses luminosités 60/60 à 55/50 pendant la préparation, puis le retour à 60/60 après libération.

### Déroulement et incidents

Cycle : Préparer (60 s de rechargement, 7 s rouge, 3 s vert, une répétition), Lancer, Passer puis Stop dès le reçu terminal précédent. Ce scénario sollicite les commandes rapprochées ; il n'attend pas le vert ni la fin naturelle. Aucun défaut radio injecté. Chaque ligne conserve le relevé original, y compris les échecs.

| Essai | Lecture série | Horloges prêtes après reçu d'appairage | Résultat |
|---|---|---:|---|
| [A](Mesures/2026-12-15/web.json) | Oui | 1 471 ms | 20/20. Dissolution confirmée, mais le second client n'avait pas reçu le dernier état au contrôle après 1,2 s. Assertion finale en échec, à distinguer des cycles réussis. |
| [B](Mesures/2026-12-15/web-repeat.json) | Non | 2 394 ms | 2/3. Stop n° 14 : `unavailable`, repli confirmé sur les deux cibles, `uncertain=false` et série terminée. L'état publié juste avant indiquait `clockReady=true`. Cause exacte non capturée. Retour au repos et dissolution explicites. |
| [C](Mesures/2026-12-15/web-final.json) | Non | 2 002 ms | 8/9. `clockReady=false` à partir de la révision 97, puis préparation n° 51 refusée avant émission (`unavailable`, aucune cible). Le pilote de test envoie sans attendre une nouvelle qualification entre deux cycles, contrairement aux contrôles de l'interface. |
| [D](Mesures/2026-12-15/web-confirm.json) | Oui | 1 477 ms | Retour au repos du groupe précédent, nouvel appairage, 20/20. Les deux clients ont reçu la dissolution puis confirmé `free`, `idle`, même démarrage, 0 événement radio perdu. COM7 libre dans le dernier diagnostic HTTP. |

Les fichiers `web*.json` contiennent les durées en ms et les états sous forme `[heure PC ms, révision, boot, phase, droppedEvents, clockReady du membre ou null, rôle, requestId]` (les deux derniers champs sont absents de A). Après fermeture série standard, un changement de `bootId` de COM3 a été reproduit hors série. Dans D, ouverture avec DTR et RTS désactivés avant ouverture du port : même `bootId` avant et après fermeture. Utiliser ce réglage pour les prochaines acquisitions. La différence entre essais avec et sans lecture série mérite un test contrôlé, pas une conclusion causale.

### Où se situe le délai ?

| Mesure en ms | A | D |
|---|---:|---:|
| Commandes radio acquittées, y compris gestion du groupe | 83/83 | 85/85 |
| ACK radio médiane / p95 / max | 4 / 13 / 15 | 4 / 8 / 28 |
| RTT horloge corrigé médiane / p95 / max | 3 / 6 / 8 (67 échanges) | 3 / 8 / 14 (73 échanges) |
| Marge de programmation à réception membre, min–max | 494–499 | 482–499 |
| Envoi WebSocket → reçu terminal, médiane / p95 / max, 60 actions programmées | 520 / 568 / 768 | 519 / 539 / 1 835 |

Méthode : ACK mesuré du TX à la réception sur le maître par séquence, RTT = `(T4−T1)−(T3−T2)`, marge = échéance locale moins réception locale sur COM7. Durée WebSocket mesurée par Node, lecture des reçus toutes les 10 ms, incluant l'avance programmée de 500 ms. Pas de soustraction entre les horloges du PC et des ESP. Aucune retransmission applicative identifiée dans ces captures. Les 300 trames de A et les 316 de D correspondent une à une entre les deux ports. Compteur de traces omises constant à 0 dans A et à 332 dans D (cumul antérieur, pas 332 pertes pendant la capture).

**Pic à 1 835 ms :** essai D, cycle 17, demande 121, séquence radio 298. ACK en 4 ms, marge membre de 499 ms. Le premier client reçoit trois révisions (197–199) à la même milliseconde après 1 248 ms sans nouvel état. Cela justifie de mesurer séparément la mise en file WebSocket, le transport Wi-Fi et la réception PC ; le pic ne démontre ni une exécution LED tardive ni un défaut isolé du serveur.

Traces A : [COM3](Mesures/2026-12-15/serial-COM3.log), [COM7](Mesures/2026-12-15/serial-COM7.log). Traces D : [COM3](Mesures/2026-12-15/confirm-COM3.log), [COM7](Mesures/2026-12-15/confirm-COM7.log).

**Suite prioritaire :** enregistrer au moment du refus, en RAM et sans dépendre du lecteur USB, le nombre d'échantillons valides, âge, RTT, incertitude et raison du refus. Comparer sous charge identique les modes avec/sans lecteur et instrumenter la publication web. Conserver l'avance de 500 ms et les seuils jusqu'à cette comparaison. Restent à mesurer : écart optique, séries longues, pertes contrôlées et banc S3.

## Diagnostic des refus et acquisition rapide — 15 décembre 2026

**Décision :** conserver la variante 2 sur COM3 et COM7 pour les essais, sans la généraliser au S3. L'acquisition initiale est plus rapide sur ce banc. La fiabilité en série n'est pas démontrée supérieure. Les trois binaires gardent les actions à +500 ms, les délais de récupération et les critères de qualification (3 mesures, 2 s, RTT ≤ 20 ms, incertitude ≤ 8 ms).

### Résultats sur les mêmes deux C3

| Binaire v9 | Appairage confirmé → premier état prêt | Cycles complets | Durée des actions programmées réussies côté PC, médiane / p95 / max |
|---|---|---:|---:|
| Diagnostic de référence, sondes toutes les 500 ms | 1 523 à 2 015 ms sur 5 appairages | 100/100 | 526 / 546 / 1 585 ms (300 actions) |
| Essai 1, trois premières sondes à 150 ms d'intervalle, puis 500 ms | médiane 352 ms, p95 853 ms, max 885 ms sur 20 | 3/4, arrêt au premier refus | 531 / 1 600 / 1 600 ms (10 actions) |
| Essai 2, cinq premières sondes à 150 ms d'intervalle, puis 450 ms | **médiane 347 ms, p95 528 ms**, max 1 333 ms sur 20 | **94/95** | 526 / 538 / 1 803 ms (282 actions) |

Les deux essais rapides annoncent immédiatement le nouveau rôle après appairage. Le maître vérifie les échéances toutes les 25 ms mais n'émet que pour les membres arrivés à échéance, sans dépasser une commande attendant un ACK. Un report ne consomme plus une période complète. La cadence stabilisée de la variante 2 représente environ 11 % de sondes supplémentaires par membre. Sur [COM3](Mesures/2026-12-15/trial2-COM3.log), les quatre intervalles initiaux sont de 150 ms puis de 450 à 454 ms. Sur [COM7](Mesures/2026-12-15/trial2-COM7.log), la marge à réception des 60 actions programmées est de 484 à 499 ms. Ce n'est pas une mesure de l'écart lumineux.

Le p95 est la valeur de rang supérieur à 95 % (19e sur 20). La variante 2 atteint la cible expérimentale de 700 ms au p95, **pas au maximum**. Pour l'appairage le plus lent, les deux clients voient le premier état prêt environ 1 300 ms après le premier état non prêt publié par le serveur. La raison précise de cette attente n'est pas enregistrée. Les séries d'appairages dédiées sont séparées des séries de commandes. Le script arrête un lot au premier refus, sans rejouer la commande ; les tailles d'échantillons sont donc différentes.

### Refus identifiés

- **Essai 1, Passer n° 77.** L'état à 74 192 ms indique encore une horloge prête. À 74 206 ms, la mesure de 72 204 ms a dépassé 2 s. Trois mesures restent utilisables, RTT 13, 12 et 8 ms ; déviation maximale 5 ms + demi-RTT 4 ms = **9 ms d'incertitude**. Le refus est conforme au seuil de 8 ms. Reproduction native dans [test_series.cpp](../test/series/test_series.cpp), [capture maître](Mesures/2026-12-15/trial-COM3.log), [reçu](Mesures/2026-12-15/trial-usb.jsonl). Arrêt puis retour au repos explicitement confirmés.
- **Essai 2, Préparer n° 203.** Deux mesures utilisables, aucune périmée, trois RTT supérieurs à 20 ms (maximum 27 ms), dernière mesure âgée de 46 ms. [L'état web](Mesures/2026-12-15/trial2-no-usb-1.jsonl) signalait déjà `ready=false`. Le scénario rapide sollicite volontairement le contrôleur sans attendre la requalification entre cycles. Aucune nouvelle série n'a été préparée. Retour au repos confirmé.
- Les incidents historiques B et C n'avaient pas ces diagnostics : ne pas leur attribuer rétroactivement les causes observées ici. Référence : 60/60 sans lecteur et 40/40 avec lecteur. Variante 2 : 74/75 sans lecteur et 20/20 avec lecteur. Un refus existe aussi avec lecteur dans la variante 1. Les résultats n'isolent pas une causalité USB.

### Retards WebSocket

L'ESP date le callback du dernier fragment entrant, puis la construction du reçu juste avant appel d'envoi. Le PC mesure l'envoi jusqu'à la lecture du reçu par le script, qui vérifie les trames toutes les 10 ms. Soustraire les **durées** ne requiert pas de synchroniser ces horloges. Le résidu comprend les deux sens du transport, les files après instrumentation et le client, pas uniquement le Wi-Fi.

- Référence : durée interne des 300 actions **503 à 508 ms**, médiane 504 ms. [Stop n° 230](Mesures/2026-12-15/diag-no-usb-2.jsonl) : 1 585 ms côté PC contre 504 ms internes. Les révisions 342 et 343 sont émises à 500 ms d'intervalle, reçues à 1 584 ms d'intervalle sur le premier socket et 517 ms sur le second.
- Variante 2 : durée interne de 503 à 511 ms. Stop n° 198 : **1 803 ms côté PC, 504 ms internes**, file à zéro aux deux observations. Le pic ne s'explique pas par le seul moteur de série. La file instantanée n'exclut pas un blocage ultérieur de livraison.
- Prochaine comparaison : un puis deux clients, mêmes cartes et mêmes conditions, mesurer le délai d'acquittement TCP et la réception navigateur avant de modifier la diffusion. Conserver le refus si la qualité est insuffisante ; afficher son motif et attendre la requalification plutôt que relancer automatiquement. Vérifier sur cinq S3 avant toute adoption du profil rapide.

### Reproductibilité

Scénario [check_timing.cjs](../test/web/check_timing.cjs), fichiers JSONL dans [le répertoire de mesures](Mesures/2026-12-15/). Référence : `diag-no-usb`, `diag-usb`, `diag-no-usb-2`, `diag-no-usb-3`, `diag-usb-2` ; essais dédiés : [appairages 1](Mesures/2026-12-15/trial-pairs.jsonl) et [appairages 2](Mesures/2026-12-15/trial2-pairs.jsonl). Série 2 : `trial2-usb`, `trial2-no-usb-1` à `trial2-no-usb-4`. Les acquisitions série ont été faites DTR et RTS désactivés. Les durées des commandes excluent la dissolution et les vérifications finales. Empreintes SHA-256 des binaires effectivement flashés :

| Profil | SHA-256 |
|---|---|
| Référence instrumentée | `3A784B395EEC53AF416FE1B954431C72DD5BBB306F0261EF6DA30BA0E2B63478` |
| Essai 1, intermédiaire | `66E809D0A86B0A6125B7B79B40EFF6E9209908FC41BF703F1EC258FE7B910496` |
| Essai 2, `esp32-c3-clock-trial` avant régulation | `05AA5C4C36FE85B953F350FFFC1648E804F29F1E1C0ECF912793A6BA8809E5AA` |
| Essai 2 avec régulation WebSocket, vérifié sur COM3, COM7 et COM13 | `A49EA450B8D8844717EDF649EBD7C0F94CF250D4EF492681281A61B09A8E8930` |

## Trois C3 et régulation WebSocket

Avant correction, sur deux voyants : [un client](Mesures/2026-12-15/ws-before-one.jsonl), Passer en 4 761 ms dont 504 ms internes, puis refus de Stop (incertitude 9 ms, repli confirmé) ; [deux clients](Mesures/2026-12-15/ws-before-two.jsonl), Lancer en 5 325 ms puis fermeture 1013 `send-queue-full`. Un client était à la révision 730 quand l'autre recevait la 720. Windows a aussi signalé une déconnexion par le pilote. Après reconnexion, même boot, série terminée sans incertitude, annulation confirmée. Pas de répétition de Lancer.

`queueLen()` ne compte plus les trames entièrement transmises à TCP, même non acquittées. Le navigateur négocie donc `stateAck` dans `hello` / `welcome`. Par client participant, un seul état en vol ; entre-temps un indicateur mémorise le besoin d'une mise à jour. Après `state-ack` de la bonne révision, le serveur publie le dernier état au prochain contrôle (50 ms), sans bloquer reçus ni pongs. Les anciens clients restent sans cette protection. Le navigateur se reconnecte aussi si un nouvel état arrive après 3 s de silence avant le prochain contrôle périodique.

**Banc** : COM3 maître, COM7 et nouveau COM13 (C3 révision 0.4, 4 Mo) membres. Deux clients désignent deux sockets sur un même PC. Statistiques en ms côté PC, rang supérieur pour le p95.

| Campagne | Résultat | Médiane | p95 | Max |
|---|---:|---:|---:|---:|
| [Du dernier reçu Pair aux deux horloges prêtes](Mesures/2026-12-15/ws-ack-three-pairs.jsonl) | 20/20 | 484 | 726 | 1 413 |
| [80 commandes de cycle, un client](Mesures/2026-12-15/ws-ack-three-one.jsonl) | 20/20 cycles | 511 | 533 | 633 |
| [80 commandes de cycle, deux clients](Mesures/2026-12-15/ws-ack-three-two.jsonl) | 20/20 cycles | 515 | 523 | 621 |

Les commandes de cycle sont Préparer, Lancer, Passer et Stop, hors gestion du groupe. Aucune fermeture 1013 ni perte d'événement signalée dans ces trois campagnes. **Le retard réseau persiste** : Pair n°34 a pris 4 433 ms pour 10 ms internes, avant la fenêtre de qualification du tableau. Signal Windows relevé à 32 % lors de la connexion. Le banc Node n'applique pas le délai de reconnexion du navigateur ; ces essais avec un membre supplémentaire ne constituent pas un comparatif à conditions identiques.

Test isolé au repos : ACK retenu 9,6 s sur un client, un seul état reçu et pongs maintenus ; l'autre client reçoit 11 états. Après acquittement, passage de la révision 450 à 462 (9 711 ms de génération), sans rejouer le retard. Maître libre, série inactive, deux membres libres. 82 tests Node, 3 tests Python et compilations C3 standard, C3 expérimental et S3 réussis. Aucun écart optique mesuré.

## Optimisation HTTP sur COM13

15 décembre 2026 — COM7 et COM13 libérés après confirmation, COM13 seul flashé en `esp32-c3-clock-trial` (`4B5672CE9056DD8528E02446056EBECB88A182AB70A8D1CA34DEFD31D56BCB12`). COM3 absent des derniers relevés Wi-Fi. Pas de changement des paramètres radio : veille déjà désactivée et TCP_NODELAY déjà actif côté serveur. Le signal fluctuant et les pics de plusieurs secondes restent à diagnostiquer ; gzip ne compresse pas les WebSocket.

- W3 : écriture directe de l'état dans la trame avec réservation selon les appareils actifs, sans chaîne JSON complète intermédiaire. Reconnexion immédiate au retour au premier plan, sans rejouer une commande ni garder un ancien temporisateur.
- W4 : gzip à la compilation, repli brut, `Vary: Accept-Encoding`, ETag faible du contenu, revalidation des ressources et `no-store` sur les API. [Contrôle reproductible](../test/web/check_http.cjs) : 11 fichiers HTML/CSS/JS identiques aux sources après décompression et en brut, y compris refus explicite `gzip;q=0`. Racine et cinq revalidations vérifiées.
- Jeu, hors polices et en-têtes : **88 454 → 21 782 octets (−75,4 %)** sur le même firmware. Ancienne version : 88 328 octets. Trois passages sur COM13, ordre alterné, cinq requêtes HTTP séquentielles sans réutilisation de connexion :

| Mode | Mesures (ms) | Médiane |
|---|---|---:|
| Brut | 628, 573, 542 | 573 ms |
| gzip | 251, 168, 163 | 168 ms |
| 304 sans corps | 685, 581, 677 | 677 ms |

**Limite :** le 304 économise les octets, pas le temps ici. Mesurer ensuite en navigateur réel, notamment des URL versionnées pour éviter les requêtes CSS/JS à chaud. Ces chiffres ne mesurent ni le rendu ni le chargement complet. Trois ouvertures WebSocket au repos : premier état en 55, 27 et 41 ms, deuxième révision reçue, même boot, aucun événement perdu signalé.

Tas après essais : 160 996 octets libres, minimum 144 760, plus grand bloc 139 252. Mesures ponctuelles, pas de conclusion sur les fuites. RAM statique du profil de banc : 52 268 octets ; flash 89,0 % (C3 standard 88,8 %, S3 17,0 %). 83 tests Node et 4 tests Python réussis, trois compilations réussies. Pas de campagne d'endurance.

## Cache versionné sur COM13

15 décembre 2026 — `esp32-c3-clock-trial`, SHA-256 `7426F234A2F20E73777F0D938A1291160A5C4740810D83466E8422F48E954C71`. Les chemins `/_v/<32 caractères hexadécimaux SHA-256>/<fichier>` réutilisent les mêmes données embarquées. Une police modifiée change l'URL dans le CSS, puis celle du CSS dans le HTML et enfin l'ETag de la page. Seuls les alias exacts sont immuables. Les anciennes URL non versionnées restent utilisables avec revalidation.

Navigateur intégré, même PC et même carte, page Réglages sans action utilisateur. Après une visite initiale, trois navigations à URL de page distincte par version. Temps depuis le début de navigation jusqu'au constat par Playwright du libellé « Voyant · C251E8 ». Transferts des sept dépendances (CSS, trois scripts et trois polices), hors HTML et WebSocket, estimés par Resource Timing.

| Version à chaud | Temps (ms) | Médiane | Dépendances avec transfert par visite |
|---|---|---:|---:|
| Revalidation | 215, 241, 245 | 241 ms | 4 sur 7 |
| URL versionnées | 85, 88, 77 | 85 ms | 0 sur 7 |

Premier chargement versionné : 157 ms, sept ressources transférées. Échantillon court : ce résultat ne mesure pas la latence des commandes ni la stabilité radio. Contrôle HTTP : 11 fichiers, 10 alias et refus d'un alias inconnu vérifiés. 83 tests Node et 6 Python réussis ; builds C3 standard, expérimental et S3 réussis. Sur le profil de banc, +1 716 octets de flash (89,2 %). COM13 libre et inactif, aucun événement perdu signalé.

## Latence WebSocket et boucle sur COM13

15 décembre 2026 — `esp32-c3-clock-trial`, SHA-256 `3DCE525E443A7EBA9DB48BBA38BC7AD8DAB0881CEA47F42379A756DB289B794B`. COM13 seul mis à jour. Signal Windows initial 62 %. Carte libre, sans commande, même PC, même boot 624946317. [Mesure](../test/web/check_latency.cjs) : 20 pings par client et par essai. Tous les temps sont en ms.

| Contexte | RTT médian | p95 | RTT max | Traitement applicatif max | Intervalle de boucle max |
|---|---:|---:|---:|---:|---:|
| Un client | 5 | 14 | 17 | 1 | 6 |
| Un client + contrôle HTTP | 7 | 14 | 16 | 3 | 9 |
| Deux clients A / B | 6,5 / 6,5 | 34 / 36 | 226 / 224 | 3 / 3 | 10 / 10 |
| Deux clients + ICMP | 5 / 6 | 12 / 11 | 12 / 12 | 3 / 3 | 8 / 8 |

Les deux pics correspondent au ping n°4 de chaque client. Du callback de réception au pong avant envoi : 2 et 0 ms ; intervalle maximal entre deux mises à jour web sur ces fenêtres : 6 ms. Le gros du retard observé se situe donc hors de cette portion du traitement. Le passage avec ICMP (20 réponses, 2 à 16 ms) n'a pas reproduit le pic. Impossible de départager le PC, la liaison et les piles réseau ni d'extrapoler aux incidents de plusieurs secondes sur COM3. Aucune modification des paramètres Wi-Fi.

La boucle traite au plus 32 événements radio et 16 événements web par tour. Les traces temporelles évitent d'attendre le lecteur série. La sérialisation WebSocket lit maintenant directement l'instantané sur sa tâche de publication, sans nouvelle copie sur la pile ni verrou supplémentaire. La tâche HTTP conserve sa copie sous verrou. Mesures de ping réservées aux profils diagnostic. 16 tests de connexion, trois builds et contrôle HTTP des 11 fichiers et 10 alias réussis. État final libre, inactif, zéro événement radio perdu signalé.

## Bilan option 3

15 décembre 2026 · [Plan A à D](06_PLAN_OPTIMISATION_V9.md) · COM13 libre, profil `esp32-c3-clock-trial`. Référence instrumentée `CE638F4CCC47856947DB3348E091AA79C20C577BD2B461DB0AF345C167F70415`, version conservée `934EE9607742CE599CB5844C3351523DB2B771E87F17A4B3A995E311C080C17B`.

### A et B — Coût du serveur

[Pilote de mesure](../test/web/check_latency.cjs) avec `--profile`, 20 pings par client ; repos encadré par deux connexions à 2,5 s d’intervalle. Une fenêtre par condition et par version. Moyennes en µs par tour, avant → après. Le nettoyage est **inclus** dans la mise à jour ; la publication est distincte.

| Condition | Tours | Mise à jour web | Dont nettoyage | Publication |
|---|---:|---:|---:|---:|
| Sans abonné entre relevés | 2 663 → 2 639 | 48,57 → 37,35 | 9,86 → 0,33 | 33,00 → 33,38 |
| Un client | 5 195 → 5 150 | 52,38 → 42,22 | 9,74 → 0,39 | 36,52 → 35,67 |
| Deux clients | 5 184 → 5 139 | 59,61 → 49,48 | 10,64 → 0,36 | 37,07 → 36,96 |
| Un client + HTTP | 4 847 → 4 842 | 66,71 → 54,99 | 10,91 → 0,43 | 43,51 → 44,76 |

La bibliothèque retire les clients à la déconnexion. Le balayage complémentaire qui verrouille la liste passe à une fois par 50 ms, par différence non signée. Traitement des événements, expirations, reçus et publications inchangés. Avec un client, cinq sérialisations coûtaient 4 306 µs cumulées sur 5 195 tours : moins de 1 µs par tour. Pas de refonte du JSON ni d’espacement de la construction de l’état, que les commandes et l’API consultent entre deux diffusions. Les compteurs instrumentent les deux versions ; leur surcoût absolu n’a pas été isolé.

Après contrôle HTTP : tas libre 159 168 → 159 328 octets, bloc maximal 135 156 → 135 156, marge minimale de pile 12 356 → 12 308. Aucun gain mémoire revendiqué. Flash finale C3 diagnostic 89,3 % contre 89,2 % avant instrumentation ; ce coût inclut aussi le changement navigateur. Conserver la taille de pile. Pas de conclusion sur l’endurance.

### C — Comparaison PC

Avec un client, RTT médian 6 → 6 ms, p95 11 → 11 ms. Avec deux clients, médianes à 7 ms et maxima 21/19 → 20/20 ms. Sous charge HTTP, maximum 24 → 28 ms et attente applicative maximale 5 → 9 ms : pas de gain réseau démontré. COM3 présent en USB mais absent des relevés Wi-Fi, donc pas de comparaison à conditions équivalentes. Pics historiques non reproduits ; client, liaison et piles réseau restent à départager. Aucun changement de canal ni de configuration Wi-Fi.

### D — Cohérence navigateur

Deux tests ont reproduit avant correction un envoi possible entre le seuil de 3 s sans état neuf et le prochain contrôle périodique. Les commandes et réglages vérifient maintenant la fraîcheur avant chaque envoi, avant toute inscription au journal. En cas d’expiration, l’état est retiré et la reconnexion déclenchée.

Navigateur intégré : les quatre pages ont reçu l’état libre, sans erreur de page ni création de groupe. Après mise à jour, le chemin du script de connexion est passé de `5c5c5288…` à `1e7ffac5…`. Sur Réglages, coupure réelle du Wi-Fi : état retiré, commandes bloquées, puis reprise sans rechargement sur le même boot 2457543936, requête n°0. L’onglet intégré est resté masqué : un événement synthétique n’a pas testé un véritable retour au premier plan. Reprise au premier plan, résultats inconnus, redémarrage et conflits d’onglets couverts par tests logiciels, pas par une campagne physique.

85 tests Node et 6 Python réussis, trois compilations, 11 fichiers HTTP et 10 alias vérifiés. État final COM13 libre et inactif, zéro perte radio signalée. Réseau PC restauré. Lots E à G non lancés.
