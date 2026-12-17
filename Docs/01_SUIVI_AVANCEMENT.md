# Suivi d'avancement et reprise du projet

**Vision de référence : [GOLD OBJECTIF — L’API idéale de Prestatir Network](12_GOLD_OBJECTIF.md)** — exemples d’utilisation et critères de simplicité visés, pas l’API actuellement disponible.

**Prochaine session : [feuille de route du 17 décembre](11_FEUILLE_DE_ROUTE_PRESTATIR_NETWORK.md)** — groupes PNX/MessagePack uniquement. Mettre à jour toutes les cartes avant la recette radio ; les essais PV2G ci-dessous sont historiques.

Dernière mise à jour : **16 décembre 2026**. Cette synthèse couvre les travaux et essais depuis le 2 décembre.

**[Prestatir Network](10_SUITE_PRESTATIR_NETWORK.md)** : lot 4 et compléments du lot 3 déployés sur COM7, COM13 et COM3 (`20261216T201319Z`). Portail testé avec les deux produits, trois confirmations et retour libre vérifiés. S3 compilé uniquement. La découverte intermittente de COM3 par COM7 reste à surveiller.

**Application multiplateforme :** [dossier développeur autonome](10_Application/OUVRIR.html) et [cahier des charges illustré](10_Application/10_CAHIER_DES_CHARGES.md). Les captures utilisent des données simulées. Les annexes API et OTA sont des instantanés à actualiser avec le guide HTML avant une nouvelle diffusion si le contrat évolue.

**À investiguer : portail captif sur COM3.** Le 15 décembre, l’utilisateur signale une connexion très lente à l’ouverture automatique sur téléphone, COM3 seul branché. Délai non chronométré et firmware à confirmer. Comparer sur le même téléphone le délai avant ouverture de la fenêtre, puis le temps jusqu’à une interface utilisable, avec un accès direct à `http://192.168.4.1/` une fois le Wi-Fi connecté.

**[OTA signée v0.1.0](09_MISE_A_JOUR_OTA.md).** Sur COM13, installation USB puis mise à jour par navigateur PC (`20261215T142531Z`). L’utilisateur confirme aussi la réussite de l’essai sur téléphone après redémarrage. La recette S3, la demande de libération et l’endurance restent ouvertes.

**[Option 3 du plan v9](06_PLAN_OPTIMISATION_V9.md) :** [bilan A à D](05_REVUE_FIABILITE_2026-12-15.md#bilan-option-3). Nettoyage de secours espacé et envois sur état périmé bloqués. COM13 seul mis à jour, libre. COM3 non visible en Wi-Fi. Prochaine comparaison utile : téléphone sur COM13, sur accord distinct. Endurance toujours reportée.

### Étape précédente : localisation des retards WebSocket

- [Essais courts COM13](05_REVUE_FIABILITE_2026-12-15.md#latence-websocket-et-boucle-sur-com13) : 224 et 226 ms côté PC pour 0 et 2 ms de traitement applicatif. Pas de pause comparable dans la boucle. Les pics de plusieurs secondes restent inexpliqués. Prochaine comparaison utile : même carte et mêmes conditions avec un autre appareil client, sans changer le canal radio.
- COM13 seul mis à jour, libre après les essais ; endurance reportée.

### Étape précédente : cache versionné sur COM13

- [Validation navigateur](05_REVUE_FIABILITE_2026-12-15.md#cache-versionné-sur-com13) : à chaud, zéro transfert pour les sept dépendances de Réglages ; identification médiane en 85 ms contre 241 ms sur trois visites par version. Seul COM13 mis à jour, libre au dernier contrôle.
- Reste à isoler les pics Wi-Fi, distincts du chargement HTTP. Endurance toujours reportée.

### Étape précédente : optimisation HTTP et reprise au premier plan

- [Mesures sur COM13](05_REVUE_FIABILITE_2026-12-15.md#optimisation-http-sur-com13) : gzip −75,4 % sur les cinq ressources Jeu. Les 304 évitent les corps mais restent lents en requêtes séquentielles. Comparer ensuite les navigations en navigateur réel avec des URL versionnées avant de généraliser.
- Seul COM13 a reçu ce lot. COM7 et COM13 libérés ; COM3 non visible lors des derniers essais, état non confirmé. Aucun test d'endurance lancé.

### Étape précédente : trois C3 et régulation WebSocket

- [Recette à trois](05_REVUE_FIABILITE_2026-12-15.md#trois-c3-et-régulation-websocket) : COM3 maître, COM7 et COM13 membres, même profil `esp32-c3-clock-trial`. 20/20 formations du groupe, 40/40 cycles, retour libre vérifié. Un client lent ne bloque pas son voisin lors du test de rétention d'ACK.
- À poursuivre : isoler les retards Wi-Fi (pic à 4 433 ms à l'appairage), tester la reconnexion en navigateur réel, puis mesurer les transitions optiques sur S3.

### Étape précédente : diagnostic temporel v9 et acquisition rapide sur deux C3

- [Résultats instrumentés](05_REVUE_FIABILITE_2026-12-15.md#diagnostic-des-refus-et-acquisition-rapide--15-décembre-2026) : référence 100/100 cycles ; variante 2, 94/95 et qualification médiane 347 ms, p95 528 ms sur 20 appairages. Les deux C3 sont libres et flashés en `esp32-c3-clock-trial`, batterie désactivée. Aucun changement de cadence activé sur le S3.
- Refus reproduits : incertitude de 9 ms et trois RTT hors limite dans deux essais distincts. Pic de 1 803 ms côté PC pour 504 ms internes. Comparer ensuite la livraison WebSocket à un et deux clients, puis mesurer sur S3 et instrumenter les LED.

### Étape précédente : premier lot de fiabilité v9 et essais sur deux C3

- [Revue et suivi des corrections](05_REVUE_FIABILITE_2026-12-15.md#suivi-du-premier-lot) : horodatage après réception radio, recyclage limité des tables, reçu privé des sauvegardes, enregistrement NVS unique, surveillance de fraîcheur web, bouton Passer et allègement des états.
- Validé sur PC : 6 suites C++, 80 tests Node, 3 tests du générateur et 4 builds PlatformIO. [Recette v9 sur COM3 et COM7](05_REVUE_FIABILITE_2026-12-15.md#recette-complémentaire-sur-deux-c3--15-décembre-2026) : deux C3 flashés en diagnostic, 50 cycles complets sur 52 tentés, un repli de Stop confirmé et une préparation refusée. Les deux voyants sont libres en fin de recette. Avant de modifier les délais, isoler les pertes de qualification et les pics WebSocket. La précision optique et le S3 restent à valider.

### Étape précédente : migration complète de l'interface web et réglages du voyant (non flashée)

- **Interface refaite** d'après les maquettes de `web/new_web_migration/` : Groupe (synchronisation, voyant perdu), Jeu (rechargement, rouge, vert, terminé, liaison perdue, arrêt non confirmé), Réglages. Disciplines, préparation, confirmations et mode « voyant piloté » reprennent le même style (maquettes absentes, à valider). Police Barlow Condensed embarquée (`web/fonts/`, mise en cache longue ; licence OFL dans `Docs/OFL_BarlowCondensed.txt`). L'ancienne interface est archivée dans `legacy/web_v7/`. La page orpheline `test.html` (test du vert, déjà non fonctionnelle) n'est plus embarquée.
- Règles d'affichage conservées : « N / M voyants synchronisés » ne compte que les voyants appairés, joignables et à horloge qualifiée ; pas de compte à rebours en cas d'état incertain ou de liaison perdue (dernier état connu et âge seulement) ; Stop reste accessible pendant le rechargement. Le compte à rebours du téléphone reste une extrapolation : les LED font foi.
- **Réglages (nouveau firmware)** : nom du voyant (20 caractères) et luminosité rouge/vert (10 à 100 %) enregistrés **uniquement dans la mémoire persistante du maître**. Le maître les transmet dans `SeriesPrepare` (protocole **v8**, octets 47-48) ; les suiveurs les appliquent **en RAM seulement**, sans jamais les enregistrer, et les oublient en quittant le groupe. Aperçu en direct sur le maître seul (cases à cocher rouge/vert, allumé tant que la page est ouverte et la case cochée, rafraîchi chaque seconde, éteint par le voyant 3 s après la dernière trame, jamais pendant une série) ; réglages refusés pendant une série préparée ou en cours. OTA : bloc grisé sans fonction.
- Protocole v8 : les voyants v7 deviennent « mise à jour requise » ; **tous les voyants doivent être reflashés ensemble**.
- **Libérer le voyant maître :** « Libérer le groupe » libère aussi le maître, qui devient disponible pour un autre utilisateur. Ce choix est retenu par voyant dans le navigateur (`sessionStorage`) : au rechargement, le voyant libéré ne reprend pas de groupe tout seul. Toucher sa ligne (« Libre ») propose « Réutiliser dans mon groupe » ; ajouter un voyant à proximité le reprend aussi. Le nom des voyants (cf. v9) ne sert qu'à l'affichage.
- **Retour à l'attente après une partie :** une série terminée garde tous les voyants en rouge (utile pour Recommencer). En quittant l'écran de jeu (Changer de discipline) ou en ouvrant la page Groupe, l'interface envoie une seule commande `series-cancel` si tous les voyants sont joignables ; maître et suiveurs repassent à l'affichage d'attente (rouge et vert faibles ensemble). Une récupération de groupe laisse en revanche la série terminée en rouge. Essai sur deux ESP32-C3 : confirmations des deux voyants, série revenue à `idle`.
- Historique **v9** avant PND v2 : les annonces diffusaient le nom personnalisé par morceaux de 10 octets. Le nom est purement visuel ; l'identification reste l'adresse MAC. Essai sur deux ESP32-C3 : parcours identification, appairage, partie complète, libération, luminosité du maître propagée au suiveur sans écriture NVS côté suiveur. Un premier flash v9 plantait (`stack overflow in task loopTask` : les copies d'état avec les noms dépassaient la pile de 8 Ko) ; corrigé en sortant les tampons de réassemblage des copies et en portant la pile de boucle à 16 Ko.
- Validation logicielle : tests web Node, suites C++ (groupe avec propagation de luminosité, réglages, série, protocole web), tests du générateur et compilation `esp32-c3-devkitm-1` (flash 84 %). Rendu vérifié dans un navigateur avec un WebSocket simulé (390 px). **Aucun flash ni essai sur téléphone réel ou sur LED pour ce lot.**

### Étape précédente : batterie intégrée dans les sources, non flashée

- Décisions confirmées : LiPo 1S 4,2 V max, GPIO 3 via diviseur par deux ; profils USB explicitement désactivés ; seuil 3,5 V filtré confirmé cinq secondes ; **seul le voyant faible s'arrête**, les autres continuent.
- Module portable [BatteryMonitor](../../Prestatir_Network/src/Battery/BatteryMonitor.cpp) : 25 mesures espacées de 200 ms, courbe non linéaire indicative, détection de mesure hors plage. Le [voyant](../src/App/Application.cpp) conserve l’avertissement rouge non bloquant (trois fois 300 ms ON/OFF puis 500 ms éteint) et le sommeil profond sans réveil programmé. Ni pourcentage calibré ni coupure électrique matérielle garantis.
- Le bail de perte du maître est différé pendant une série programmée/en cours : un maître éteint sur batterie faible n'interrompt plus les membres au bout de deux minutes. La phase de libération rouge cinq secondes et la demande de libération restent à terminer.
- Protocole **v7**, toujours 50 octets : batterie dans les annonces existantes, sans nouvelle interrogation radio. Versions v3 à v6 visibles mais incompatibles. JSON HTTP/WebSocket local/membres/voisins, pourcentage estimé, tension, état et âge ; avertissement de péremption après trois secondes sans annonce. Le bandeau commun et les listes présentent les informations et incidents.
- Profils `esp32-c3-devkitm-1` et `esp32-c3-timing` : mesure/protection désactivées. Profil `esp32-c3-battery` : activées, uniquement pour le PCB câblé et vérifié. Voir le [README](../README.md#batterie-lipo-1s) et M-14 du [plan matériel](TESTS_MATERIEL.md).
- Validation : **50 tests web, quatre suites C++ strictes et trois tests du générateur web réussis ; trois profils ESP32-C3 compilés**. Tests natifs couvrant filtrage, seuil exact/délai, débordement de millis, clignotements, retour de tension, ADC invalide, télémétrie/ancienne version, refus de préparation et protection locale avec maintien du vert sur les autres voyants, ainsi qu'une série dépassant le bail du maître.
- Navigateur avec données simulées : batterie locale non mesurée, pourcentages des membres et voisins libres/occupés, alerte critique et Stop accessible ; vues 390 et 320 px sans débordement horizontal. Aucun ordre réel envoyé.
- **Aucun flash ni essai électrique batterie effectué pour ce lot. Les cartes restent sur le firmware v6 diagnostic de la recette précédente**, décrit ci-dessous. La précision ADC, la courbe réelle et la mise en veille physique restent à vérifier avec une alimentation réglable puis la batterie protégée.

### Étape précédente : récupération explicite du groupe après redémarrage

- Parcours choisi et implémenté : **Récupérer le groupe**, après vérification physique et confirmation de l'opérateur. Le maître et la liste des membres sont conservés ; aucune reprise de la séance, préparation ou relance automatique.
- Arrêt immédiat des voyants encore appairés, réappairage des appartenances à rétablir, puis nouvel arrêt confirmé de tous avec une séquence distincte des ACK d'appairage. Tous les membres doivent être annoncés récemment, compatibles et libres ou encore dans le groupe. Un refus, timeout ou nouveau redémarrage détecté conserve l'incertitude.
- Horloges invalidées puis resynchronisées ; nouvelle préparation et nouveau clic Lancer nécessaires. Une récupération non admise ne stoppe pas la série : Stop reste disponible. Voir la [procédure](../README.md) et le [rapport, section 9](RAPPORT_RECETTE_AUTONOME_2026-12-04.md).
- **44 tests web, trois suites C++ et deux builds réussis ; les deux cartes sont flashées.** Cinq tests natifs ciblés couvrent notamment pertes d'ACK, refus, membre absent/autre groupe et second redémarrage. Sur deux cartes : trois récupérations confirmées, dont l'ancien Stop incertain et une interruption réelle du vert ; nouvelle préparation/Lancer/Stop manuels vérifiés.
- Les nouveaux journaux heartbeat sont inclus et vérifiés sur carte : absence de hello, absence de ping et fermeture volontaire 4000 correctement distinguées. Les anciennes erreurs restent individuellement non attribuées.
- **État actuel : COM3 maître, COM7 membre**, même groupe 1 conservé pendant les récupérations, séance 13 terminée par Stop 15 confirmé sur les deux cartes, aucune incertitude. PC revenu au maître, captures arrêtées, ports série libérés. Réglages de test : **rechargement 5 s, rouge 1 s, vert 30 s, une répétition**.
- Firmware diagnostic installé : SHA-256 `09d574bd4d3441096ccb34653b4e96c01db2eaf53a7dd39bfe9519a8e7f3a89d`. Aucune mesure optique supplémentaire ni essai à cinq voyants/25 m.

### Diagnostic précédent : heartbeat WebSocket

- [Résultats détaillés, section 8](RAPPORT_RECETTE_AUTONOME_2026-12-04.md) : navigateur stable pendant environ 5 min 42 s, témoin Node sans décrochage. Expirations de 5 s sans `hello` et 10 s sans ping reproduites volontairement.
- Pause JavaScript de 12 s : expiration attendue, reconnexion sans rejeu, même séance. Le témoin Node continue de recevoir ses pongs ; pas de panne globale du serveur observée. Ce n'est pas un essai de suspension sur téléphone réel.
- Le message générique de transport est aussi reproduit par une fermeture applicative volontaire, code 4000. Les logs serveur sont précisés : client, code de fermeture, temps ESP, durée de silence et seuil ; distinction session non enregistrée/heartbeat. Aucun changement de seuil ou de comportement.
- Deux compilations et 11 tests de connexion réussis à l'issue de ce diagnostic. Les journaux ont ensuite été flashés et vérifiés pendant la recette de récupération ci-dessus. La séance 4 et la dernière commande 5 décrivent l'état antérieur au nouveau flash.
- L'attribution individuelle des erreurs historiques reste ouverte. Ne pas les présenter toutes comme expliquées, ni ce court essai comme un test d'endurance.

### Recette précédente du 4 décembre, après le flash du verrouillage du retour

- [Rapport complet](RAPPORT_RECETTE_AUTONOME_2026-12-04.md) : navigateur réel et deux cartes, quatre fins naturelles, Recommencer, Passer, Stop au vert/rechargement, annulation de préparation et retour bloqué pendant la partie.
- Rechargement/fermeture de page, coupure WebSocket et vraie coupure du Wi-Fi client : même séance conservée, aucun rejeu observé. 41 tests web et trois suites C++ réussis.
- Membre maintenu en bootloader : Passer bloqué, récupération de Stop explicitement non confirmée, nouvelle préparation interdite. Après redémarrage du membre, l'ancien Stop reste incertain ; remise en état explicite du groupe effectuée. Parcours de reprise à améliorer.
- Erreurs WebSocket conservées dans les traces : une ligne de transport et onze lignes d'expiration de heartbeat ; attribution individuelle non établie. Ne pas les présenter comme résolues.
- **État actuel : COM3 maître, COM7 membre**, groupe recréé et joignable, séance terminée naturellement sur les deux cartes, aucune incertitude, ports série libérés. Derniers réglages de test : rechargement 5 s, rouge 5 s, vert 5 s, 2 répétitions.
- Retour utilisateur à 12 h 27 : LED observées pendant les tests et jugées bien synchronisées à l'œil sur les deux cartes. Validation visuelle obtenue ; écart temporel non mesuré, seuil de 100 ms non certifié.
- Pas de nouveau flash ni de changement de firmware pendant cette recette ; aucune mesure instrumentée des LED, aucun essai à cinq voyants ou à 25 m.

### Point de reprise du 4 décembre : actions à 500 ms

- [Plan de synchronisation](03_PLAN_SYNCHRONISATION_500MS.md) **implémenté** en v6 : Lancer, Passer et Stop utilisateur à +500 ms ; retry unique à 100 ms, récupération immédiate si refus ou ACK manquant à 250 ms.
- Annulation d'une préparation et Stop de récupération restent immédiats. Un échec reste affiché même après récupération confirmée ; une incertitude bloque le redémarrage, sans reprise automatique.
- Validation logicielle : suites C++ série/groupe/journal WebSocket et 38 tests web réussis ; compilations ESP32-C3 normale et diagnostic réussies. Recette optique et pertes radio réelles encore à effectuer.
- **Les deux cartes sont flashées en v6 diagnostic.** Après correction d'une péremption des échantillons lors des actions rapprochées, 20 cycles rapides Préparer/Lancer/Passer/Stop sont confirmés : 81 commandes/ACK, aucune retransmission, aucune incertitude, aucune erreur série. Échéances radio à 499–500 ms ; ce n'est pas une mesure optique. Voir la [campagne v6](04_MESURES_TEMPORELLES.md).
- État actuel : COM7 maître, COM3 membre, groupe conservé, séance terminée par Stop confirmé, ports série libérés. Les mesures d'horloge continuent pendant l'attente de T dès que tous les ACK sont reçus.

### Diagnostic temporel préalable (firmware v5)

- Le diagnostic ci-dessous précède l'implémentation v6 ; ses mesures ne démontrent pas le nouveau comportement à 500 ms.
- Deux cartes flashées avec l'environnement optionnel `esp32-c3-timing` ; la version normale n'active pas les traces série. La limitation à un appareil Wi-Fi et le correctif des confirmations sur la page discipline sont inclus dans ce flash.
- [Mesures et données brutes](04_MESURES_TEMPORELLES.md) : 300 échanges d'horloge, RTT corrigé moyen 3,20 ms, p99 7 ms, maximum 20 ms ; 20 cycles Préparer/Lancer/Passer/Stop confirmés, ACK radio de commande au maximum 7 ms. Pas de perte radio observée ni injectée ; huit expirations de heartbeat WebSocket consignées, sans échec du client de mesure.
- État final de cette campagne : COM7 maître, COM3 membre, groupe conservé, séance terminée par Stop confirmé, aucune incertitude, ports série libérés.
- Ces mesures valident des échanges logiciels sur deux cartes, **pas** la simultanéité physique des LED, les cinq voyants ou la portée. Les mentions d'absence d'essai matériel plus bas décrivent l'état antérieur à cette campagne.

Ce fichier est le point d'entrée pour reprendre le développement, notamment sur un autre PC. Le [cahier des charges](00_Cahier_des_charges_refonte.md) décrit la cible ; le présent document distingue ce qui fonctionne déjà de ce qui reste à construire. Le [README](../README.md) détaille l'utilisation et le protocole WebSocket.

## 1. Où en est-on ?

**16 décembre — nettoyage du voyant** : réglages, validation des pourcentages et pilote LED réunis dans `HardwareSettings.h` et `HardwareSettings.cpp`. `GroupRadio` ignore désormais les anciennes annonces `PV2D` de cinq octets. Les trames de groupe de 50 octets, les traces spécifiques au voyant et la découverte PND v2 restent inchangées. Deux profils compilés et quatre suites natives réussies, sans flash.

**16 décembre — deux profils actifs** : `c3-test` sur COM3 et COM7 (`20261216T221154Z`, réglages conservés) ; `c3-pcb` compilé, PCB débranché et non reflashé. Prochaine connexion du PCB : [migration USB du profil](09_MISE_A_JOUR_OTA.md) avant tout nouvel essai signé. Les anciens noms ci-dessous identifient les campagnes historiques. Diagnostics optionnels, cadence de référence conservée.

**16 décembre — [migration des partitions C3](09_MISE_A_JOUR_OTA.md)** : les cinq profils compilés ont la même table. Migration USB vérifiée sur COM7 et COM3 (`20261216T220519Z`), puis COM12 batterie (`20261216T220557Z`). Sur chaque carte : capacité inactive 2 031 616 octets, réglages inchangés, 17 ressources et 14 URL versionnées vérifiées. Le fichier binaire batterie de 1 301 824 octets laisse 729 792 octets par partition. Reste à tester la bascule Wi-Fi signée vers le nouvel emplacement `app1`, puis le retour vers `app0` avec un second build plus récent.

**16 décembre — premier PCB final** : ESP32-C3-WROOM-02U, 4 Mo, et non S3. COM12 sous `esp32-c3-battery` (`20261216T215725Z`, SHA-256 `DD7370B99BF1582F2874660EF7C8A5252FA34C69D3394A11DB41A157FA6EBA41`). USB connecté, LiPo 1S branchée. 25 relevés filtrés : 3 707 à 3 718 mV, moyenne 3 712 mV. Reprise après redémarrage et télémétrie reçue par COM7. Ni calibration au multimètre, ni seuil d’arrêt, ni autonomie validés par cet essai.

17 ressources et 14 URL versionnées vérifiées, reconnexion WebSocket réussie. Groupe de trois avec COM3 et COM7 : horloges prêtes en 1 990 ms avec COM12 maître, 2 532 ms avec COM12 suiveur. Trois confirmations à chaque essai, annulation pendant le rechargement puis dissolution. Profil OTA vérifié par API, sans transfert signé. Image : 1 246 854 sur 1 310 720 octets.

**16 décembre — [lot 6.1](10_SUITE_PRESTATIR_NETWORK.md)** : trois voyants C3 sous `20261216T214923Z`, PND v2 et Wi-Fi 17 dBm. Le nom complet est diffusé en une trame par le socle. Les annonces de groupe v9 ne portent plus de fragments ; mettre à jour toutes les cartes ensemble.

**16 décembre — [lot 7 web](../../Prestatir_Network/Docs/PLAN_LOT_7_WEB.md)** : client WebSocket et lectures JSON communs. COM7 restauré en voyant `20261216T211957Z` après test de reprise sur capteur. COM3 et COM13 restent au lot 6.

**16 décembre — [lot 6](10_SUITE_PRESTATIR_NETWORK.md)** : découverte multi-produit dans le socle, pilote voyant limité à l’adaptation v9. Trois C3 sous `20261216T205819Z`, libres après recette.

**Le projet est un prototype de découverte, d'appairage et de commande manuelle. Ce n'est pas encore un voyant utilisable pour le tir.**

- Le téléphone se connecte au Wi-Fi d'un voyant, sans centralisateur, routeur ni Internet.
- Ce voyant présente les autres voyants découverts par ESP-NOW et peut devenir maître d'un groupe temporaire.
- L'identification, l'appairage, le test du vert et la libération fonctionnent sur deux ESP32-C3.
- La communication navigateur utilise maintenant WebSocket : états poussés, heartbeat, confirmations et reconnexion, sans polling HTTP.
- Les tests logiciels et les essais d'incidents décrits ci-dessous sont terminés avec succès.
- Les deux cartes ont effectué la préparation WebSocket et 20 cycles complets en v6, avec confirmations applicatives ; les résultats actuels sont ceux du point de reprise ci-dessus.
- En attente, rouge et vert sont faiblement allumés ; Stop normal termine en rouge. Ne pas confondre ces états avec une extinction physique complète.
- Le cycle local, la préparation distribuée, les échanges d'horloge, le départ synchronisé, Passer, Stop et Recommencer sont implémentés. La page Jeu attend le clic explicite puis l'échéance à +500 ms avant de lancer le rechargement. Les essais v5 ont confirmé les échanges logiciels ; la simultanéité physique des LED n'est pas mesurée.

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
| Sécurité et alimentation | Wi-Fi ouvert, radio non authentifiée. Batterie implémentée en v7, désactivée sur USB, non flashée et non validée électriquement. Essais seulement ; protection LiPo indépendante requise. |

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
| [App](../src/App/) et [main](../src/main.cpp) | Orchestration de préparation, départ, passage du rechargement et arrêt ; les sorties LED lisent l'engine de la session pilotée par le groupe. Protection batterie locale dans les sources v7. | LED v6 observées sur deux cartes ; timings non mesurés. Protection batterie non validée électriquement. |
| [Game](../src/Game/) | Moteur à échéances absolues et `SeriesSession` : préparation idempotente, départ programmé, temps restant par phase, passage du rechargement, arrêt et nouvelle préparation après une session terminée. | Précision et transitions LED non mesurées physiquement. |
| [Voyant](../src/Voyant/) et [GroupRadio](../../Prestatir_Network/src/Radio/GroupRadio.h) | Lancer/Passer/Stop utilisateur programmés à +500 ms avec horloges qualifiées ; retry ciblé à 100 ms, récupération immédiate à 250 ms ou sur refus. Annulation de préparation immédiate ; arrêts non confirmés retentés à la reconnexion. Protocole PNX distinct de la présence PND. | Pertes radio réelles, atomicité et synchronisation des LED à valider sur cartes. |
| [Disciplines](../src/Game/Disciplines.cpp) | Huit préréglages et configuration personnalisée sur [session.html](../web/session.html), avec rechargement par défaut de 60 s. La page Jeu propose Passer pendant le rechargement, Stop pendant une partie, puis Recommencer la même discipline en re-préparant sans départ automatique. | Parcours v6 essayé sur deux cartes ; réglages de luminosité et libération définitive restent à terminer. |
| [Sync](../../Prestatir_Network/src/Sync/) | Échanges d'horloge lancés automatiquement par le maître ; qualité affichée par membre après au moins trois mesures récentes. Seuil provisoire d'indication : âge ≤ 2 s, RTT ≤ 20 ms, incertitude ≤ 8 ms. | Seuils non validés sur carte et pas de suivi continu de dérive ; cet état indique la qualité mesurée, pas une garantie de simultanéité. |
| [Hardware](../src/Hardware/) | Sorties LED PWM : GPIO 5 rouge, GPIO 6 vert. Attente provisoire : 5/255 sur les deux sorties ; test vert ON : rouge 0, vert 255. Batterie LiPo 1S filtrée, estimation non linéaire et protection locale dans le profil batterie v7. | Pas de réglage utilisateur des luminosités ni de mesure optique ; batterie non validée électriquement. |

Une préparation confirmée signifie que chaque voyant a chargé la même configuration. La préparation attend les confirmations au plus 10 s ; dès que tous les voyants ont répondu OK, la page Jeu est disponible. La préparation et l'ouverture de page ne lancent aucun compte à rebours. Recommencer renvoie la même configuration puis attend un nouveau départ. Les actions programmées utilisent +500 ms, avec au moins 50 ms de marge exigée à réception. Un ACK confirme une programmation, pas la commutation physique des LED. Les seuils et la récupération ne garantissent pas une atomicité absolue sous perte radio.

Si Lancer, Passer ou Stop échoue, le maître annule/arrête immédiatement toutes les cibles. Après récupération confirmée, une nouvelle préparation est possible, sans relance automatique. Sinon l'incertitude bloque la reprise, sauf Stop ; les arrêts non confirmés sont retentés au retour du membre. Les mesures d'horloge sont suspendues pendant cette incertitude pour préserver les séquences de récupération. Si un membre redémarre ou ne revient pas, vérifier physiquement son état et arrêter les essais ; redémarrer le maître ne prouve pas l'état des membres.

### 3.3 Wi-Fi et serveur embarqué

Les modules [Radio du socle](../../Prestatir_Network/src/Radio/) et [Web](../src/Web/) assurent :

- Un point d'accès ouvert `Prestatir-test-<suffixe MAC>` sur le canal 1.
- L'accès manuel `http://192.168.4.1/`.
- Un DNS captif wildcard et les redirections des sondes Android, iOS et Windows. L'ouverture automatique a fonctionné sur un téléphone, mais n'est pas garantie sur tous les appareils.
- Un serveur asynchrone ESPAsyncWebServer ; le diagnostic lit une copie protégée des données, pas le contrôleur en mutation.
- `GET /api/status` pour le diagnostic manuel et `GET /api/disciplines` pour le catalogue. Les commandes passent exclusivement par WebSocket ; `POST /api/action` est une route inconnue (404).
- Lot 8 : seul le bloc NVS `settings-v1` est lu. Sans ce bloc, le nom est vide et les deux luminosités valent 100 %. Les anciennes clés séparées ne sont ni migrées ni effacées.
- Lot 9 : [moteur de transactions commun et recette à poursuivre](11_FEUILLE_DE_ROUTE_PRESTATIR_NETWORK.md#lot-9--transactions-distribuées). Côté capteur, `sample.sync` attend le résultat réel ; un ACK de programmation ne suffit pas. La précision physique reste à mesurer.
- Lot 10 : [fonctionnalités déclaratives](11_FEUILLE_DE_ROUTE_PRESTATIR_NETWORK.md#lot-10--fonctionnalités-déclaratives) sur le capteur de démonstration. Vérifier sur carte l’événement `sample.changed` et la reprise de l’état après déconnexion.
- Des événements radio et WebSocket mis en file ; la logique applicative et les consignes LED sont modifiées dans la boucle principale, pas dans les callbacks réseau.

### 3.4 Découverte, groupes et identification

Le [contrôleur du voyant](../src/Voyant/), le [routage de groupe](../../Prestatir_Network/src/Group/GroupEndpoint.h) et le [transport ESP-NOW](../../Prestatir_Network/src/EspNow/EspNowTransport.cpp) implémentent :

- Rôles libre / maître / membre ; découverte, disponibilité indicative, anciennes annonces reconnues comme incompatibles.
- Création de groupe, appairage exclusif, libération individuelle et dissolution.
- Identification : clignotement vert de deux secondes, puis restauration de la consigne précédente. Un doublon ne prolonge pas l'identification.
- Le test manuel du vert a servi aux essais précédents ; son accès a été retiré de l'interface au profit de la préparation de séance.
- Confirmations applicatives individuelles, réessais toutes les 300 ms et délai limite de trois secondes.
- Conservation des appairages incertains après timeout, refus des commandes périmées, protection contre les anciennes incarnations après redémarrage.
- Annonces chaque seconde, expiration de découverte après dix secondes.
- Bail : un membre sans maître valide se libère après deux minutes, en attendant la fin d'une série programmée/en cours, puis retrouve l'attente. Le rouge de libération cinq secondes reste à ajouter.
- Paquets radio explicites de 50 octets, version 7 dans les sources, avec configuration, identifiant de série ou batterie selon le type ; les annonces v3/v4/v5/v6 sont signalées incompatibles. Aucun format mémoire de structure C++ n'est transmis. Tous les voyants d'un groupe doivent utiliser la même version ; les cartes d'essai restent en v6 jusqu'au prochain flash.

### 3.5 Interface et génération des pages

- [index.html](../web/index.html) : gestion du groupe et des voyants à proximité ; le bouton fixe donne accès à la sélection après vérification de disponibilité.
- [session.html](../web/session.html) et [session.js](../web/session.js) : sélection de discipline, configuration personnalisée et préparation confirmée ; retour au groupe et navigation vers le jeu seulement après tous les OK.
- [game.html](../web/game.html) et [game.js](../web/game.js) : retour au choix de discipline ; si la séance est seulement préparée, le retour annule d'abord la préparation et n'ouvre la sélection qu'après confirmation de tous les voyants. Une annulation incertaine reste sur la page Jeu pour permettre une nouvelle tentative. Badge de connexion mis à jour selon l'état WebSocket, attente du clic explicite avant tout départ ; départ et Passer sans dialogue de confirmation supplémentaire, avec contrôles d'état conservés ; confirmation maintenue pour Stop et Recommencer via une nouvelle préparation sans démarrage automatique.
- [styles.css](../web/styles.css) et [devices.js](../web/devices.js) : présentation, groupe automatique, états de disponibilité et navigation.
- [common.js](../web/common.js) : validation des états, commandes et résultats par voyant.
- `GET /api/disciplines` : catalogue canonique des préréglages et temps de rechargement par défaut, chargé par la page de sélection après la préparation du groupe.
- [embed_web.py](../../Prestatir_Network/tools/embed_web.py) et [platformio_web.py](../../Prestatir_Network/tools/platformio_web.py) : génération commune déterministe, sans paquet Python tiers ni commande manuelle ; `web/new_web_migration/` est volontairement exclu des assets embarqués.

**Les sources à modifier sont dans [web](../web/), pas dans le fichier généré.** Les ressources deviennent `.pio\build\<profil>\web-generated-src\web_assets.cpp`, puis sont compilées dans le firmware. Aucun serveur externe ni système de fichiers web à téléverser séparément.

L'interface crée le groupe dès que la connexion radio est prête. Après une libération volontaire, il reste libre jusqu'à une action qui nécessite un groupe ou au rechargement de la page. L'affichage mobile a été vérifié sur un petit serveur web ; le portail captif reste à tester sur téléphone.

### 3.6 Fiabilité WebSocket

- [VoyantWeb.cpp](../src/Web/VoyantWeb.cpp) : adaptation des commandes et réglages du voyant au [transport JSON v1](../../Prestatir_Network/src/WebSocket/WebSocketV1.h) ; `series-prepare` transmet la configuration, `series-start` lance une séance préparée, et les commandes `series-skip-reload`/`series-stop` agissent sur la séance courante.
- [Journal](../../Prestatir_Network/src/WebSocket/Journal.h) : huit identités client, un reçu par identité, aucun reçu actif évincé ; déduplication et barrière contre le rejeu d'une ancienne demande oubliée.
- [connection.js](../../Prestatir_Network/web-control/connection.js) : identité d'onglet, séquences monotones, demande en attente et reçu terminal conservés dans `sessionStorage`.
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
| [Connexion navigateur](../../Prestatir_Network/test/web/test_connection.cjs) | Réussis avec faux sockets/horloges/stockage : attente de l'état complet, heartbeat absent/valide, aucune répétition d'ordre, configuration de série journalisée, récupération après coupure/navigation, reçu oublié, redémarrage, anciens événements ignorés, reçu d'une autre demande ignoré, timeout de confirmation, message invalide, onglet remplacé, erreur d'envoi et reçu terminal conservé après navigation. |
| [Validation du statut](../test/web/test_common.cjs), 4 scénarios | Accepte les données de phase/compte à rebours et les rapports Passer/Stop, rejette un état incomplet et vérifie que seul Stop reste autorisé en état incertain. |
| [Page sélection](../test/web/test_session.cjs), 3 scénarios | Navigation vers la page Jeu après confirmation complète ; préparation explicitement confirmée et choix bloqué si un membre est indisponible. |
| [Page jeu](../test/web/test_game.cjs), 7 scénarios | Identifiants HTML, aucun démarrage automatique, revalidation au clic, contrôle Passer/Stop, blocage en cas de membre absent/incertitude et Recommencer sans départ automatique. |
| [Générateur web](../../Prestatir_Network/test/web/test_embed_web.py), 8 tests | Réussis : fusion, choix de l’accueil, suppression, chemins réservés, collisions, compression, versionnage et exclusions. |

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
pio run -e c3-test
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
node --test ..\Prestatir_Network\test\web\test_connection.cjs
```

Pour reproduire les tests C++ avec MSVC, ouvrir un **Developer PowerShell** où `cl` est disponible. Ne pas définir `NDEBUG`, qui désactiverait les assertions :

```powershell
New-Item -ItemType Directory -Force .pio\native-tests | Out-Null

cl /nologo /EHsc /std:c++14 /W4 /WX /I..\Prestatir_Network\src /Fe:.pio\native-tests\test_series.exe /Fo:.pio\native-tests\ test\series\test_series.cpp src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp src\Game\Disciplines.cpp ..\Prestatir_Network\src\Sync\ClockSync.cpp
if ($LASTEXITCODE -ne 0) { throw "Compilation moteur échouée" }
& .\.pio\native-tests\test_series.exe
if ($LASTEXITCODE -ne 0) { throw "Tests moteur échoués" }

cl /nologo /EHsc /std:c++14 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /I..\Prestatir_Network\src /I.pio\libdeps\c3-test\ArduinoJson\src /Fe:.pio\native-tests\test_group.exe /Fo:.pio\native-tests\ ..\Prestatir_Network\src\Protocol\*.cpp test\group\test_group.cpp src\Voyant\*.cpp src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp ..\Prestatir_Network\src\Sync\ClockSync.cpp ..\Prestatir_Network\src\Sync\ClockExchange.cpp
if ($LASTEXITCODE -ne 0) { throw "Compilation groupe échouée" }
& .\.pio\native-tests\test_group.exe
if ($LASTEXITCODE -ne 0) { throw "Tests groupe échoués" }

cl /nologo /EHsc /std:c++14 /W4 /WX /I..\Prestatir_Network\src /I.pio\libdeps\c3-test\ArduinoJson\src /Fe:.pio\native-tests\test_web.exe /Fo:.pio\native-tests\ ..\Prestatir_Network\src\Protocol\*.cpp test\web\test_web_protocol.cpp ..\Prestatir_Network\src\WebSocket\TextFrame.cpp src\Voyant\VoyantProtocol.cpp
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
pio run -e c3-test -t upload --upload-port COM3
```

Flasher tous les voyants avec la même version. Ne pas lancer un environnement de [transport_probe](../experiments/transport_probe/) ou le firmware [legacy](../legacy/) par inadvertance. Les profils USB ne surveillent pas la LiPo ; le profil batterie doit être vérifié électriquement avant tout usage. Utiliser une alimentation surveillée.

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

Le parcours Jeu, les reconnexions et la récupération ont été essayés sur deux cartes en v6 ; les LED ont été jugées synchrones visuellement. Cela ne termine ni les fonctions manquantes ni la recette physique.

1. **Déployer et vérifier le lot batterie v7** : flasher tous les voyants de test avec le profil USB désactivé ; vérifier découverte, groupe, interface et commandes. Puis, sur PCB câblé, vérifier ADC/diviseur au multimètre et protection avec alimentation réglable, avant les essais sur batterie protégée. Ne pas vider volontairement la LiPo pour tester le seuil.
2. **Compléter la libération définitive** : demande par un autre utilisateur, acceptation/refus, interdiction de libérer le maître, rouge cinq secondes avant retour libre. Le report du bail jusqu'à la fin de série est implémenté et testé nativement, pas encore sur cartes.
3. **Rétablir les réglages de luminosité rouge/verte**, leur application à tout le groupe et la conservation des réglages nécessaires. Les niveaux de fonctionnement sont encore fixés dans le firmware.
4. **Faire la recette physique restante** : mesurer les transitions LED et la dérive sur séries longues (objectif 100 ms), cinq voyants, deux groupes simultanés (cinq + trois), portée 25 m puis étude 50 m, Android/iPhone sans Internet et onglet suspendu, pertes radio ciblées, endurance et mémoire, autonomie et décharge réelle.
5. **Consolider la livraison** : documentation d'installation/connexion finale et sauvegarde des sources par commit/push après revue. Aucun commit/push effectué automatiquement.

L'interface pourra être améliorée, mais ne doit pas masquer les états inconnus. Le cahier des charges reste la référence pour les garanties de tir non encore réalisées.

## 7. Tenir ce suivi à jour

À la fin de chaque prochaine séance, actualiser :

- date, point d'arrêt précis, fonctions réellement intégrées et non seulement préparées ;
- commit/version testés et état de publication Git ;
- tests exécutés, conditions, résultats et ce qui n'a pas été mesuré ;
- firmware/identités des cartes et état laissé après les essais ;
- prochaine tâche concrète et éventuelles décisions encore nécessaires.

Conserver la distinction entre **simulation**, **confirmation logicielle sur carte** et **mesure physique**. Ne pas transformer un objectif du cahier des charges en fonctionnalité supposée acquise.
