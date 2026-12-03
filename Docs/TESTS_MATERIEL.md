# Plan de tests sur voyants

## Objectif et état actuel

Ce plan décrit la recette sur cartes physiques, à réaliser après flash du firmware contenant les pages [Séance](../web/session.html) et [Jeu](../web/game.html). Les derniers changements ont été compilés, mais pas flashés ni validés sur voyants.

Le firmware inclut le parcours groupe → sélection/préparation → jeu, ainsi que les commandes Passer, Stop et Recommencer. Tous les voyants du groupe doivent être flashés avec le même firmware v5. **Aucune de ces fonctions de jeu ni le pilotage des LED n'ont été validés sur cartes.** Les essais ci-dessous sont à réaliser lorsque les voyants seront disponibles.

Tous les essais se font sur table ou dans une zone contrôlée, sans arme ni munition. Une confirmation logicielle n'est pas une preuve du comportement lumineux ou temporel.

## Préparation de la recette

- Utiliser d'abord deux ESP32-C3 identifiés comme maître et membre, avec la même version du firmware.
- Prévoir une alimentation stable, un téléphone, un PC pour les journaux série et un moyen simple de redémarrer chaque carte.
- Commencer à courte distance, sans obstacle important. Noter la distance, les obstacles, l'alimentation et les perturbations radio éventuelles.
- Garder un accès physique aux voyants. Ne pas poursuivre après une annulation non confirmée ou un état logiciel ambigu.
- Avant chaque série de cas, vérifier que les deux cartes sont libres, que les LED sont revenues à l'attente et qu'aucune commande n'est encore en cours.

## Essais disponibles avec le firmware actuel

### M-01 — Démarrage et ressources embarquées

1. Flasher la même version v5 sur le maître et le membre.
2. Connecter le téléphone au Wi-Fi du maître et ouvrir `http://192.168.4.1/`.
3. Vérifier la page du groupe, la connexion WebSocket et la liste des voyants à proximité.
4. Depuis le maître, ouvrir directement `/session.html`, puis `/game.html`, et revenir à la page d'accueil.

**Attendu :** les pages et scripts sont servis par le voyant ; le membre v5 apparaît comme compatible et un voyant v4 est signalé incompatible. Aucun fichier ne dépend d'Internet.

### M-02 — Ordre des étapes et disponibilité du groupe

1. Sur un groupe libre, vérifier que « Choisir une discipline » reste désactivé.
2. Attendre la création du groupe maître, appairer le membre depuis « À proximité » et vérifier son état.
3. Attendre les mesures d'horloge nécessaires.
4. Vérifier que le bouton reste désactivé si le membre est injoignable, non appairé ou pas encore synchronisé.
5. Une fois tous les états prêts, ouvrir la page de sélection depuis le bouton du bas.

**Attendu :** la discipline ne peut être choisie qu'après la préparation du groupe ; l'écran de séance explique explicitement tout état qui bloque.

### M-03 — Catalogue et configuration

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

**Attendu :** chaque voyant confirme la même configuration ; la préparation ne démarre pas la série. La page Jeu s'ouvre dès que toutes les confirmations OK sont reçues, sans attendre la limite de 10 s. Elle annule une éventuelle consigne manuelle de vert et doit revenir à l'attente, sans enchaîner les phases de la série. La page Jeu affiche la durée de rechargement prévue sans lancer son compte à rebours ; celui-ci reste arrêté tant que l'utilisateur n'a pas cliqué sur « Lancer la partie » et confirmé.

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
3. Vérifier la navigation groupe ↔ sélection ↔ jeu, la lisibilité des contrôles, les dialogues, le défilement et l'usage en fenêtre captive.

**Attendu :** pas de débordement horizontal ; les commandes restent accessibles et leurs états ne sont pas masqués par la barre fixe ou le clavier mobile.

## Essais du départ coordonné et du moteur LED

À exécuter uniquement après les essais de préparation, sur les voyants disponibles et en environnement contrôlé.

### M-09 — Départ coordonné et chronométrage

1. Vérifier qu'un départ est impossible sans préparation confirmée et horloges qualifiées.
2. Préparer une configuration sur deux voyants à courte distance et vérifier que la page Jeu reste en attente sans clic.
3. Vérifier que le compte à rebours de rechargement n'a pas commencé ; utiliser « Lancer la partie » et confirmer.
4. Mesurer les transitions lumineuses des deux cartes avec photodiodes et oscilloscope/logiqueur, ou un dispositif équivalent suffisamment rapide. Une vidéo ordinaire ne suffit pas à valider un écart de l'ordre de 100 ms.
5. Mesurer séparément la marge de synchronisation, le rechargement à partir de son échéance, les durées rouge/vert, le nombre de répétitions et l'écart de départ entre cartes.
6. Répéter plusieurs fois, puis augmenter progressivement la distance et ajouter les obstacles représentatifs.

**Attendu :** les transitions sont dans les tolérances définies par le cahier des charges ; les mesures et la méthode d'instrumentation sont consignées. Le délai provisoire de départ est de 3 s et devra être vérifié sur matériel.

### M-09b — Départ partiel et annulation incertaine

Sur table, avec accès physique aux deux voyants :

1. Préparer une séance puis provoquer une perte radio pendant la demande de départ.
2. Relever les confirmations individuelles de départ et d'annulation ; si l'annulation est confirmée, vérifier que les deux voyants ne démarrent pas.
3. Répéter en empêchant une confirmation d'annulation. Vérifier que l'interface indique l'état incertain et bloque les nouvelles opérations, sauf Stop.
4. Utiliser Stop et vérifier que les membres joignables passent au rouge. Si un membre reste absent, ne pas redémarrer la série ; attendre son retour et la nouvelle tentative, puis vérifier les confirmations.
5. Si le membre ne revient pas ou a redémarré, arrêter les essais et vérifier physiquement tous les voyants. Un redémarrage du maître ne prouve pas l'état des membres.

**Attendu :** aucune confirmation manquante n'est présentée comme une réussite ; un membre peut rester programmé si l'annulation ne lui parvient pas.

### M-10 — Passer, Stop et Recommencer

1. Pendant le rechargement, choisir Passer et confirmer. Vérifier les accusés individuels et mesurer le passage en phase rouge.
2. Déconnecter un membre **avant** de demander Passer. Vérifier que le bouton est bloqué et que le calendrier initial de chaque voyant continue.
3. Rétablir la liaison, puis refaire Passer. Couper un membre pendant l'envoi et vérifier l'état incertain et le blocage des nouvelles commandes.
4. Utiliser Stop pendant une partie ; vérifier que le maître et les membres passent au rouge et que chacun confirme.
5. Couper un membre au moment de Stop. Vérifier que les joignables passent au rouge, que le membre absent est signalé et que le redémarrage reste bloqué.
6. Rallumer/rétablir le membre sans le redémarrer. Vérifier que le maître renvoie Stop et ne débloque la préparation qu'après confirmation.
7. Depuis une partie terminée par Stop ou naturellement, choisir Recommencer. Vérifier la re-préparation de la même configuration, sans compte à rebours ni départ automatique. Un nouveau clic explicite doit rester nécessaire.
8. Refaire les cas de perte/reconnexion en conservant la page Jeu ouverte, puis la recharger ; vérifier qu'aucun ordre n'est émis automatiquement.

**Attendu :** Passer est bloqué si un voyant est déjà injoignable. Les confirmations manquantes de Passer ou Stop restent explicites ; un Stop non confirmé est retenté au retour du voyant et empêche Recommencer jusqu'à résolution. Recommencer prépare uniquement la configuration précédente, sans démarrer la série.

### M-11 — Taille du groupe et environnement

À effectuer seulement après réussite des essais à deux cartes :

- répéter le départ coordonné avec cinq voyants ;
- mesurer les écarts entre toutes les paires de sorties, pas seulement entre maître et un membre ;
- répéter à la portée visée de 25 m, puis étudier 50 m si nécessaire ;
- tester les téléphones suspendus, pertes/reprises Wi-Fi, redémarrages et fonctionnement prolongé.

**Attendu :** aucune mesure ne dépasse la tolérance définie ; les coupures, confirmations manquantes et états de récupération restent explicites.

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
|  |  |  |  |  |  |  |

Un essai logiciel réussi ne remplace pas une mesure physique. Les seuils de synchronisation actuels (âge ≤ 2 s, RTT ≤ 20 ms, incertitude ≤ 8 ms) sont provisoires tant qu'ils ne sont pas confrontés aux mesures sur cartes.
