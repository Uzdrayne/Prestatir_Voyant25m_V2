# Plan de tests sur voyants

## Objectif et état actuel

Ce plan décrit la recette sur cartes physiques avec les pages [Séance](../web/session.html) et [Jeu](../web/game.html). Les échanges logiciels v5 puis v6 à 500 ms ont été mesurés (tableau final). La version v6 est encore flashée sur les deux cartes ; les sources v7 ajoutent la batterie, sans flash ni validation électrique à ce stade. Les LED ont été observées visuellement, sans mesure instrumentée des 100 ms.

Le firmware inclut le parcours groupe → sélection/préparation → jeu, ainsi que Passer, Stop et Recommencer. Pour tester le lot batterie, tous les voyants doivent être flashés avec le même firmware v7. Lancer, Passer et Stop utilisateur utilisent +500 ms ; les récupérations restent immédiates. **Les ACK ne valident pas la simultanéité physique des LED.**

Tous les essais se font sur table ou dans une zone contrôlée, sans arme ni munition. Une confirmation logicielle n'est pas une preuve du comportement lumineux ou temporel.

## Préparation de la recette

- Utiliser d'abord deux ESP32-C3 identifiés comme maître et membre, avec la même version du firmware.
- Prévoir une alimentation stable, un téléphone, un PC pour les journaux série et un moyen simple de redémarrer chaque carte.
- Commencer à courte distance, sans obstacle important. Noter la distance, les obstacles, l'alimentation et les perturbations radio éventuelles.
- Garder un accès physique aux voyants. Ne pas poursuivre après une annulation non confirmée ou un état logiciel ambigu.
- Avant chaque série de cas, vérifier que les deux cartes sont libres, que les LED sont revenues à l'attente et qu'aucune commande n'est encore en cours.

## Essais disponibles avec le firmware actuel

### M-01 — Démarrage et ressources embarquées

1. Flasher la même version v7 sur le maître et le membre, profil USB sans mesure pour les cartes non câblées.
2. Connecter le téléphone au Wi-Fi du maître et ouvrir `http://192.168.4.1/`.
3. Vérifier la page du groupe, la connexion WebSocket et la liste des voyants à proximité.
4. Depuis le maître, ouvrir directement `/session.html`, puis `/game.html`, et revenir à la page d'accueil.
5. Avec le premier appareil toujours connecté au Wi-Fi du maître, tenter de connecter un second appareil : il doit être refusé (un seul client Wi-Fi autorisé par voyant). Déconnecter le premier du Wi-Fi, puis vérifier que le second peut se connecter. Fermer uniquement la page ne libère pas la connexion Wi-Fi.

**Attendu :** les pages et scripts sont servis par le voyant ; le membre v7 apparaît comme compatible et un voyant v6 ou antérieur est signalé incompatible. Aucun fichier ne dépend d'Internet.

### M-02 — Ordre des étapes et disponibilité du groupe

1. Sur un groupe libre, vérifier que « Choisir une discipline » reste désactivé.
2. Attendre la création du groupe maître, appairer le membre depuis « À proximité » et vérifier son état.
3. Attendre les mesures d'horloge nécessaires.
4. Vérifier que le bouton reste désactivé si le membre est injoignable, non appairé ou pas encore synchronisé.
5. Une fois tous les états prêts, ouvrir la page de sélection depuis le bouton du bas.
6. Après une préparation confirmée sans départ, utiliser « Annuler la préparation et revenir au choix de la discipline » ; vérifier que la page de sélection s’ouvre seulement après confirmation de l’annulation sur les voyants.
7. Depuis la sélection, revenir au groupe ; vérifier que le retrait du membre et la libération du groupe redeviennent disponibles après l’annulation confirmée.

**Attendu :** la discipline ne peut être choisie qu'après la préparation du groupe ; l'écran de séance explique explicitement tout état qui bloque. Une séance préparée bloque les changements de groupe jusqu'à confirmation de son annulation.

### M-03 — Catalogue et configuration

Après l'appairage, vérifier que la rubrique « Préparation » ne présente pas les confirmations d'appairage comme une préparation de séance.

1. Vérifier que les préréglages sont chargés, puis en sélectionner un.
2. Vérifier qu'une configuration personnalisée permet de changer les durées et répétitions.
3. Vérifier que le rechargement initial vaut **60 s**, et qu'un changement du rechargement est repris dans le récapitulatif.
4. Revenir au groupe puis rouvrir la page, et noter le comportement de la sélection après navigation.

**Attendu :** aucun ordre radio n'est envoyé par la simple sélection. Les valeurs du récapitulatif correspondent aux choix affichés.

### M-04 — Préparation confirmée, sans départ

1. Avec le groupe prêt, choisir une discipline et vérifier les voyants destinataires dans la confirmation.
2. Annuler la confirmation et vérifier qu'aucune préparation n'est envoyée.
3. Recommencer puis confirmer la préparation.
4. Vérifier dans l'état détaillé que le maître et chaque membre ont confirmé.
5. Observer les sorties LED pendant l'opération et après la confirmation.

**Attendu :** chaque voyant confirme la même configuration ; la préparation ne démarre pas la série. La page Jeu s'ouvre dès que toutes les confirmations OK sont reçues, sans attendre la limite de 10 s. Elle annule une éventuelle consigne manuelle de vert et doit revenir à l'attente, sans enchaîner les phases de la série. La page Jeu affiche la durée de rechargement prévue sans lancer son compte à rebours ; celui-ci reste arrêté jusqu'au clic explicite sur « Lancer la partie ».

### M-05 — Perte de liaison avant préparation

1. Après appairage, couper l'alimentation du membre avant de demander la préparation.
2. Attendre la mise à jour de la disponibilité, puis examiner le bouton et l'explication affichée.

**Attendu :** la préparation reste bloquée ; aucun ordre de préparation n'est envoyé tant que la liaison n'est pas confirmée. Rallumer le membre et vérifier son état avant de continuer.

### M-06 — Perte de liaison pendant une préparation

Cet essai peut laisser le membre dans un état incertain. Le réaliser seulement sur table, avec accès immédiat à son alimentation.

1. Avec les confirmations prêtes, déclencher la préparation et couper l'alimentation du membre pendant l'échange radio.
2. Relever séparément la confirmation de préparation et celle de l'annulation pour chaque cible.
3. Si l'annulation n'est pas confirmée, **arrêter la recette**. Ne pas tenter de démarrer une série ; redémarrer/inspecter le membre et vérifier explicitement son état avant toute nouvelle commande.
4. Refaire le test en laissant le membre alimenté pour contrôler le retour normal à un état confirmé.

**Attendu :** le maître signale l'échec et tente l'annulation des cibles confirmées ou incertaines. Aucun résultat ambigu ne doit être interprété comme une préparation réussie.

### M-07 — Navigation et reconnexion du téléphone

1. Pendant une commande de préparation, changer de page ou couper brièvement le Wi-Fi du téléphone.
2. Revenir sur le maître et attendre la récupération de l'état et du reçu.
3. Vérifier qu'aucun ordre n'a été renvoyé automatiquement.

**Attendu :** l'interface retrouve le résultat journalisé ou indique explicitement que le résultat est inconnu ; elle ne répète pas la préparation.

### M-08 — Affichage mobile et portail captif

1. Refaire M-01 à M-04 avec un téléphone Android, puis iPhone si disponible.
2. Ouvrir le portail captif automatiquement et aussi en saisissant `http://192.168.4.1/`.
3. Vérifier la navigation groupe → sélection → jeu, puis les retours jeu → sélection → groupe ; vérifier que le badge de connexion passe à l'état connecté quand le WebSocket et l'état sont reçus.
4. Vérifier la lisibilité des contrôles, les dialogues encore présents, le défilement et l'usage en fenêtre captive.

**Attendu :** pas de débordement horizontal ; les commandes restent accessibles et leurs états ne sont pas masqués par la barre fixe ou le clavier mobile.

## Essais du départ coordonné et du moteur LED

À exécuter uniquement après les essais de préparation, sur les voyants disponibles et en environnement contrôlé.

### M-09 — Départ coordonné et chronométrage

1. Vérifier qu'un départ est impossible sans préparation confirmée et horloges qualifiées.
2. Préparer une configuration sur deux voyants à courte distance et vérifier que la page Jeu reste en attente sans clic.
3. Vérifier que le compte à rebours de rechargement n'a pas commencé ; cliquer sur « Lancer la partie » et vérifier que le départ est programmé sans dialogue de confirmation supplémentaire.
4. Mesurer les transitions lumineuses des deux cartes avec photodiodes et oscilloscope/logiqueur, ou un dispositif équivalent suffisamment rapide. Une vidéo ordinaire ne suffit pas à valider un écart de l'ordre de 100 ms.
5. Mesurer séparément la marge de synchronisation, le rechargement à partir de son échéance, les durées rouge/vert, le nombre de répétitions et l'écart de départ entre cartes.
6. Répéter plusieurs fois, puis augmenter progressivement la distance et ajouter les obstacles représentatifs.

**Attendu :** les transitions sont dans les tolérances définies par le cahier des charges ; les mesures et la méthode d'instrumentation sont consignées. Vérifier le départ à +500 ms côté microcontrôleur, distinct du délai clic/transit WebSocket.

### M-09b — Départ partiel et annulation incertaine

Sur table, avec accès physique aux deux voyants :

1. Préparer une séance puis provoquer une perte radio pendant la demande de départ.
2. Relever les confirmations individuelles de départ et d'annulation ; si l'annulation est confirmée, vérifier que les deux voyants ne démarrent pas.
3. Répéter en empêchant une confirmation d'annulation. Vérifier que l'interface indique l'état incertain et bloque les nouvelles opérations, sauf Stop.
4. Utiliser Stop et vérifier que les membres joignables passent au rouge. Si un membre reste absent, ne pas redémarrer la série ; attendre son retour et la nouvelle tentative, puis vérifier les confirmations.
5. Si le membre ne revient pas ou a redémarré, arrêter les essais et vérifier physiquement tous les voyants. Un redémarrage du maître ne prouve pas l'état des membres.

**Attendu :** aucune confirmation manquante n'est présentée comme une réussite ; un membre peut rester programmé si l'annulation ne lui parvient pas.

### M-10 — Passer, Stop et Recommencer

1. Pendant le rechargement, cliquer sur Passer. Vérifier les accusés de programmation et mesurer le passage en rouge à +500 ms, sans confirmation supplémentaire. Avec 500 ms ou moins restant, Passer doit être bloqué.
2. Déconnecter un membre **avant** de demander Passer. Vérifier que le bouton est bloqué et que le calendrier initial de chaque voyant continue.
3. Rétablir la liaison, puis refaire Passer. Couper un membre pendant l'envoi et vérifier l'état incertain et le blocage des nouvelles commandes.
4. Utiliser Stop pendant une partie ; après sa confirmation utilisateur, vérifier la programmation à +500 ms et le passage en rouge. L'interface reste occupée jusqu'à l'échéance, même si les ACK arrivent avant.
5. Couper un membre au moment de Stop. Vérifier que les joignables passent au rouge, que le membre absent est signalé et que le redémarrage reste bloqué.
6. Rallumer/rétablir le membre sans le redémarrer. Vérifier que le maître renvoie Stop et ne débloque la préparation qu'après confirmation.
7. Depuis une partie terminée par Stop ou naturellement, choisir Recommencer. Vérifier la re-préparation de la même configuration, sans compte à rebours ni départ automatique. Un nouveau clic explicite doit rester nécessaire.
8. Refaire les cas de perte/reconnexion en conservant la page Jeu ouverte, puis la recharger ; vérifier qu'aucun ordre n'est émis automatiquement.
9. Pendant le départ programmé, le rechargement et les phases rouge/verte, vérifier que « Retour au choix de la discipline » est grisé et inactif, à la souris comme au clavier. Il redevient disponible après une fin normale ou un Stop confirmé, sans commande en cours ni incertitude. Avant le départ, le retour doit toujours annuler la préparation et attendre sa confirmation.

**Attendu :** Passer est bloqué si une liaison ou une horloge est indisponible. Une seule retransmission des cibles sans ACK est faite à +100 ms, sans déplacer l'échéance. Un refus ou un ACK absent à +250 ms déclenche la récupération immédiate de toutes les cibles. Elle annule vers l'attente si possible, sinon termine en rouge ; l'échec initial reste affiché. Une récupération non confirmée est retentée au retour du voyant et bloque Recommencer. Si Stop ne peut pas qualifier les horloges, vérifier l'erreur explicite et sa récupération immédiate. Recommencer prépare sans démarrer.

Pour les pertes précises d'ordre, d'ACK et d'annulation, utiliser un dispositif
d'injection contrôlée : couper une alimentation ne distingue pas ces cas.
Vérifier qu'une réponse tardive ou un ancien ordre ne relance jamais une action.

### M-10b — Récupération après redémarrage d'un membre

Sur table, avec accès physique à tous les voyants :

1. Provoquer la perte d'un membre pendant une séance, demander Stop puis
   vérifier son résultat non confirmé. Tant que le membre est absent,
   Récupérer le groupe doit être désactivé ; Stop reste disponible.
2. Redémarrer le membre. Sa simple réapparition ne doit pas confirmer
   l'ancien Stop ni réappairer automatiquement le voyant.
3. Vérifier physiquement les voyants, ouvrir Récupérer le groupe puis
   annuler : aucune nouvelle commande ne doit être envoyée.
4. Confirmer la récupération. Vérifier les confirmations d'arrêt, la même
   liste de membres et l'absence de redémarrage du maître/recréation du
   groupe. Les ACK d'appairage doivent avoir une séquence distincte du
   nouvel arrêt.
5. Attendre la resynchronisation ; vérifier qu'aucune préparation ni séance
   ne repart. Préparer explicitement, attendre encore sans lancer, puis
   cliquer sur Lancer et vérifier un nouveau cycle et Stop.
6. Refaire la récupération directement pendant une phase verte suffisamment
   longue, sans attendre sa fin naturelle.
7. Avec une injection contrôlée, perdre un ACK Pair puis un ACK d'arrêt,
   provoquer un refus et un second redémarrage pendant la récupération.
   Une tentative incomplète doit conserver l'incertitude et bloquer la
   reprise. Un voyant pris par un autre groupe ne doit pas être repris.

**Attendu :** arrêt/réappairage immédiats et confirmés, sans reprise de
l'ancienne séance. Si la récupération n'est pas admise parce qu'un membre
manque ou appartient à un autre groupe, elle ne modifie pas la série :
utiliser Stop si nécessaire. Une carte redémarrée revient initialement à
l'attente ; ne pas assimiler cette récupération au Stop normal en rouge.
Les ACK sont des confirmations logicielles, pas un contrôle physique.

### M-11 — Taille du groupe et environnement

À effectuer seulement après réussite des essais à deux cartes :

- répéter le départ coordonné avec cinq voyants ;
- mesurer les écarts entre toutes les paires de sorties, pas seulement entre maître et un membre ;
- répéter à la portée visée de 25 m, puis étudier 50 m si nécessaire ;
- tester les téléphones suspendus, pertes/reprises Wi-Fi, redémarrages et fonctionnement prolongé.

**Attendu :** aucune mesure ne dépasse la tolérance définie ; les coupures, confirmations manquantes et états de récupération restent explicites.

### M-14 — Batterie LiPo 1S

**État : logiciel testé, recette physique non effectuée.** Utiliser d'abord une alimentation de laboratoire limitée en courant, sur le PCB et ses connexions batterie prévus pour cet usage, pas une LiPo volontairement vidée. Vérifier la tension au multimètre ; ne jamais appliquer directement 4,2 V sur GPIO 3. Conserver une protection électrique indépendante de la cellule.

1. **Profils USB :** flasher `esp32-c3-devkitm-1` ou `esp32-c3-timing` sur les deux cartes non câblées. Vérifier « Batterie non mesurée » partout, valeurs JSON `null`, absence de lectures/protection batterie et fonctionnement normal du groupe/Lancer/Passer/Stop.
2. **Chaîne de mesure :** sur le PCB avec diviseur par deux vérifié, flasher `esp32-c3-battery`. Alimenter sur les connexions prévues avec 4,2 V, puis différents paliers vers 3,5 V. Comparer multimètre, diagnostic JSON et interface après stabilisation du filtre de 25 mesures ; relever l'erreur avant de décider une tolérance/calibration. La préparation est bloquée pendant l'initialisation.
3. **Pourcentage :** vérifier l'affichage estimatif non linéaire et tension ; comparer au profil de décharge de la batterie réelle, sous charge des LED et au repos. Ne pas traiter la table indicative comme une mesure de capacité ni une autonomie restante.
4. **Télémétrie :** depuis le maître, vérifier la batterie de lui-même, d'un membre et d'un voisin non associé, puis d'un voisin occupé par un autre groupe. Confirmer l'actualisation et l'absence de commande intergroupe. Une coupure d'annonces doit marquer la dernière information comme périmée après trois secondes, puis inconnue si elle n'est plus conservée ; jamais 0 % par défaut.
5. **Seuil et filtre :** simuler un creux bref puis une remontée ; aucun arrêt ne doit être déclenché si le seuil filtré n'est pas resté strictement sous 3,5 V pendant cinq secondes. Tester ensuite une tension durablement inférieure au seuil : relever tension filtrée, début du décompte bas et déclenchement dans les journaux. Le temps de filtrage s'ajoute à la confirmation, ce n'est pas un arrêt cinq secondes après un changement de tension brute.
6. **Protection locale :** pendant le vert, abaisser seulement l'alimentation du membre. Vérifier arrêt de son moteur, suppression du vert, trois clignotements rouges de 300 ms ON/OFF puis 500 ms éteint ; confirmer disparition du Wi-Fi et consommation de sommeil au multimètre. Les autres poursuivent leur série ; le maître affiche l'annonce critique s'il la reçoit, puis une liaison non confirmée. Ne pas supposer que le message d'alerte sera reçu.
7. **Maître faible :** répéter sur le maître avec une série longue de plus de deux minutes. Son interface disparaît, les membres terminent localement sans être interrompus par le bail. Le rouge cinq secondes avant libération n'est pas encore implémenté.
8. **Réveil et anomalies :** remettre une tension normale après déclenchement ne doit pas annuler l'extinction ; redémarrer explicitement, vérifier nouveau boot et absence de reprise automatique. Tester une mesure ADC invalide avec un montage d'essai adapté, sans dépasser les limites électriques du GPIO : erreur explicite et nouvelle préparation bloquée, pas de fausse mesure valide.

**Attendu :** arrêt du seul voyant faible ; informations estimées, inconnues et périmées non confondues ; aucun arrêt de groupe annoncé sans confirmation. Le sommeil profond et l'avertissement LED doivent être vérifiés physiquement avant de déclarer la protection validée.

### M-15 — Réglages du voyant et nouvelle interface

**État : logiciel testé, recette physique non effectuée.** Flasher **tous** les voyants (protocole v8).

1. **Compatibilité :** un voyant resté en v7 doit apparaître « Mise à jour requise » et ne pas pouvoir être ajouté.
2. **Nom et mémoire :** sur le maître, saisir un nom (accents compris), sauvegarder, redémarrer : le nom et les luminosités sont conservés et affichés sur la ligne du maître.
3. **Aperçu :** cocher le carré « Rouge » et/ou « Vert » allume le maître dans ces couleurs, à la luminosité de chaque curseur (les deux ensemble possibles) ; bouger un curseur change la luminosité en direct. Les couleurs restent allumées tant que la page est ouverte sur ce réglage et que la case est cochée ; décocher, « Annuler », quitter la page ou démarrer une série les éteint (au plus environ 3 s après la fermeture de la page). Aucun aperçu pendant une série préparée/en cours (message explicite).
4. **Propagation, sans persistance :** régler par exemple rouge 50 % / vert 30 %, préparer une série à deux voyants : le suiveur doit afficher les mêmes luminosités. Libérer le groupe, puis redémarrer le suiveur : il doit retrouver 100 %, preuve qu'il n'a rien enregistré. Vérifier aussi qu'un suiveur ne peut pas modifier ses réglages (page « Voyant piloté »).
5. **Écrans de jeu sur téléphones Android et iPhone :** lisibilité en plein soleil, couleurs rouge/vert/orange, compte à rebours, passage en « Liaison perdue » (couper le Wi-Fi du téléphone en série) puis retour à l'état réel sans réinitialisation, « Arrêt non confirmé » avec un membre injoignable. Relever si l'écran du téléphone se met en veille pendant une série (l'API Wake Lock est indisponible en HTTP).
6. **Poids de la page :** mesurer le temps de premier chargement avec les polices (≈ 66 Ko, puis en cache) sur le Wi-Fi du voyant.

**Attendu :** aucune luminosité écrite dans la mémoire d'un suiveur ; luminosités identiques sur tout le groupe après préparation ; aucun changement de luminosité pendant une série.

## Critères d'arrêt

Arrêter l'essai et ne pas annoncer la séance comme prête si l'un des cas suivants se produit :

- un voyant indique une configuration ou un état différent des autres ;
- une préparation ou une annulation reste non confirmée ;
- le bouton autorise une étape alors que le groupe ou les horloges sont indisponibles ;
- une LED change de façon inattendue pendant la préparation ;
- les résultats du téléphone, du diagnostic et des voyants se contredisent ;
- les mesures temporelles ne respectent pas les seuils du cahier des charges.

## Relevé des essais

| Date | Cas | Version firmware | Voyants / distance | Conditions | Résultat et confirmations | Mesures / observations |
| --- | --- | --- | --- | --- | --- | --- |
| 2026-12-04 | Diagnostic des horloges et 20 cycles Préparer/Lancer/Passer/Stop | v5, `esp32-c3-timing`, SHA-256 dans le rapport | 2 ESP32-C3 ; distance non mesurée | PC en Wi-Fi, captures série simultanées ; aucune perte injectée | 300 réponses d'horloge / 300 requêtes ; 81 ACK / 81 commandes radio ; aucune retransmission applicative observée | RTT corrigé moyen 3,20 ms, p99 7 ms, max 20 ms ; max ACK radio 7 ms. LED non mesurées. Voir le [rapport complet](MESURES_TEMPORELLES.md), incluant huit expirations de heartbeat WebSocket. |
| 2026-12-04 | 20 cycles rapides à +500 ms, après correction de la fraîcheur des horloges | v6, `esp32-c3-timing`, SHA-256 dans le rapport | COM7 maître, COM3 membre ; distance non mesurée | PC en Wi-Fi, captures simultanées ; aucune perte injectée | 81 commandes/ACK OK, aucune retransmission, aucune incertitude ni erreur série ; 110 échanges d'horloge | 60 échéances à 499–500 ms du TX ; ACK max 14 ms, RTT corrigé max 35 ms conservé. LED non mesurées. Incidents initiaux et résultats dans le [rapport](MESURES_TEMPORELLES.md). |
| 2026-12-04 | Recette autonome du navigateur, fins naturelles et incidents | v6 diagnostic avec retour verrouillé, SHA-256 dans le rapport | COM3 maître, COM7 membre ; distance non mesurée | Navigateur réel, captures série, bootloader du membre et coupure Wi-Fi client de 8 s | Quatre fins naturelles, commandes et navigation vérifiées ; incertitude après redémarrage du membre conservée puis groupe remis en état explicitement | 41 tests web et trois suites C++ OK ; 15 commandes fonctionnelles/ACK, max ACK 40 ms ; erreurs WebSocket conservées, LED non mesurées. Voir le [rapport autonome](RAPPORT_RECETTE_AUTONOME_2026-12-04.md). |
| 2026-12-04, retour à 12 h 27 | Observation visuelle pendant la recette autonome | Même firmware v6 | Deux cartes de la recette | Observation directe des LED par l'utilisateur pendant les tests | L'utilisateur confirme que les LED sont bien synchronisées à l'œil | Validation visuelle, sans mesure instrumentée de l'écart ; seuil de 100 ms non certifié. |
| 2026-12-04, après la recette | Diagnostic ciblé du heartbeat | Firmware v6 diagnostic inchangé sur les cartes ; logs sources précisés mais non flashés | COM3 maître, COM7 membre | Connexions en lecture seule, fermetures volontaires et pause JavaScript de 12 s | Navigateur stable environ 5 min 42 s ; expirations sans hello/ping reproduites ; reconnexion après pause sans rejeu ni changement de séance | 12 pongs sur le témoin pendant la pause ; fermeture 4000 reproduisant le faux libellé de transport. Deux builds et 11 tests de connexion OK. Nouveaux logs non vérifiés sur carte ; anciennes erreurs non toutes attribuées. Voir section 8 du [rapport](RAPPORT_RECETTE_AUTONOME_2026-12-04.md). |
| 2026-12-04, après le diagnostic heartbeat | M-10b : récupération explicite du groupe | v6 diagnostic SHA-256 `09d574bd4d3441096ccb34653b4e96c01db2eaf53a7dd39bfe9519a8e7f3a89d`, flash vérifié sur les deux cartes | COM3 maître, COM7 membre ; distance non mesurée | Membre en bootloader puis redémarré ; trois récupérations dont une demandée pendant le vert | Groupe et boot maître conservés ; confirmations des trois reprises, aucun départ automatique ; nouvelle préparation/Lancer/Stop manuels OK ; états finaux HTTP sur les deux cartes | Pair/arrêt sur séquences distinctes, intervalles logiciels 7–8 ms ; 44 tests web, trois suites C++ et deux builds OK. Échecs d'ACK/refus/second reboot couverts nativement, pas injectés précisément sur radio. Journaux heartbeat également vérifiés. Voir section 9 du [rapport](RAPPORT_RECETTE_AUTONOME_2026-12-04.md). |

Un essai logiciel réussi ne remplace pas une mesure physique. Les seuils de synchronisation actuels (âge ≤ 2 s, RTT ≤ 20 ms, incertitude ≤ 8 ms) sont provisoires tant qu'ils ne sont pas confrontés aux mesures sur cartes.
