# Cahier des charges : refonte du voyant 25 m

Version de travail mise à jour le 4 décembre 2026. ESP-NOW est retenu pour poursuivre la refonte ; sa fiabilité et la précision de synchronisation restent à valider sur le matériel.

## 1. Objectif

Supprimer le besoin d'un centralisateur séparé. Un téléphone Android ou iPhone pilote un voyant seul ou un groupe de voyants, sans routeur, connexion Internet, application mobile ou module supplémentaire.

Chaque voyant possède le même firmware et peut être utilisé seul ou devenir le maître temporaire d'un groupe. Le maître est lui-même un voyant participant à la série.

### Contextes d'utilisation

- Utilisateur individuel : un téléphone et un voyant.
- Club : un téléphone pilote plusieurs voyants pour une série commune.
- Plusieurs utilisateurs : plusieurs groupes indépendants fonctionnent simultanément dans le même stand.

## 2. Matériel et environnement

- Conserver les PCB et les voyants existants, avec la configuration ESP32-C3 active dans [platformio.ini](../platformio.ini).
- Huit voyants sont disponibles pour les essais.
- Fonctionnement sur batterie LiPo, en intérieur ou extérieur, avec antenne Wi-Fi déportée.
- Usage principal : tireur et téléphone à environ 25 m du voyant ; usage à 50 m à étudier et tester.
- Les postes sont espacés d'environ 2 m ; pour cinq voyants alignés, les deux extrémités sont séparées d'environ 8 m.
- L'ancien choix AP/STA par GPIO 7 n'est pas à conserver : cet interrupteur n'est pas utilisé sur les PCB.

## 3. Exigences fonctionnelles

### 3.1 Accès depuis le téléphone

1. Chaque voyant allumé rend visible son propre réseau Wi-Fi et héberge une interface web.
2. L'utilisateur choisit un voyant dans les réglages Wi-Fi du téléphone, puis ouvre son interface dans le navigateur.
3. Le voyant choisi peut fonctionner seul ou servir de maître. Les autres voyants sont découverts par le maître et présentés dans son interface.
4. Le fonctionnement doit être vérifié sur Android et iPhone, y compris sans accès Internet. L'ouverture automatique d'un portail captif ne doit pas être supposée : prévoir un moyen explicite d'ouvrir la page si nécessaire.
5. Un voyant occupé reste visible. Son interface doit au minimum indiquer qu'il est occupé et empêcher un second utilisateur de le commander directement.

Le navigateur du téléphone n'est pas supposé pouvoir scanner lui-même tous les réseaux Wi-Fi. Le premier choix s'effectue dans les réglages du téléphone ; la liste des autres voyants est produite par le voyant maître.

### 3.2 Groupes et disponibilité

- Un groupe comprend au moins un voyant et doit pouvoir en comprendre cinq, maître inclus.
- L'utilisateur sélectionne les voyants disponibles et peut les identifier physiquement par un clignotement.
- Un voyant ne doit participer qu'à un seul groupe à la fois. Un voyant occupé ne peut pas être pris automatiquement par un autre groupe.
- Les groupes voisins doivent être isolés : les commandes normales d'un groupe ne doivent pas agir sur l'autre.
- Les associations sont temporaires et ne sont pas mémorisées après extinction : un voyant rallumé peut être utilisé indépendamment.
- Si un voyant perd le maître, celui-ci tente de rétablir la liaison pendant deux minutes et signale le problème à l'utilisateur. Si la liaison ne revient pas, le voyant se libère après ces deux minutes **et après la fin de sa série**, si celle-ci est encore en cours.
- Le fonctionnement et les restrictions éventuelles pendant ces deux minutes doivent être visibles dans l'interface.

### 3.3 Demande de libération

Cette fonctionnalité fait partie de la première version :

1. Un second utilisateur peut demander la libération d'un voyant occupé.
2. Le premier utilisateur reçoit la demande lorsque les liaisons nécessaires sont disponibles et choisit de l'accepter ou non.
3. Sans réponse, il ne se passe rien. Si nécessaire, le second utilisateur peut retrouver et redémarrer physiquement le voyant.
4. Si la demande est acceptée pendant une série, le voyant concerné arrête sa série, passe au rouge pendant cinq secondes, puis revient à l'affichage d'attente et devient disponible. Les autres voyants poursuivent leur série.
5. Le voyant maître ne peut pas être libéré tant qu'il coordonne le groupe.
6. Après libération, le second utilisateur choisit lui-même de reprendre le voyant ; aucune nouvelle série ne démarre automatiquement.

La libération automatique après une longue coupure suit la même règle d'affichage : rouge cinq secondes, puis affichage d'attente. La libération ne doit pas permettre à deux groupes de commander simultanément le voyant.

### 3.4 Moteur de série et affichage

Conserver le fonctionnement du moteur actuel, indépendamment de son ancien mécanisme de synchronisation :

- Les disciplines existantes et la partie personnalisée restent disponibles ; les durées, répétitions et réglages existants sont à préserver.
- Le temps de rechargement est configurable et constitue la seule phase que l'utilisateur peut passer.
- Les phases rouge et verte, ainsi que les répétitions, sont exécutées par chaque voyant.
- À la fin normale de la série, le voyant passe au rouge. L'utilisateur peut recommencer la même discipline, ce qui re-prépare les voyants et attend un nouveau clic de départ, ou revenir à l'attente selon la page de gestion du groupe.
- Au démarrage, l'affichage d'attente souhaité est rouge et vert ensemble à faible luminosité. Une intervention est requise après un redémarrage imprévu : ne pas rejoindre automatiquement une série déjà commencée.
- La luminosité rouge et la luminosité verte du maître s'appliquent à tous les voyants du groupe. Elles n'ont pas besoin d'être enregistrées dans la mémoire permanente de chaque voyant associé.

Le firmware fonctionnel de référence, copié dans `legacy/`, utilise GPIO 5 pour le rouge et GPIO 6 pour le vert. La copie plus ancienne conservée dans `legacy_original/` indique d'autres broches. Le firmware de référence éteint les deux LED lors de l'initialisation matérielle ; l'affichage d'attente demandé ci-dessus reste à vérifier.

### 3.5 Départ et synchronisation

- Le groupe doit se préparer avec les mêmes paramètres de série.
- Si un voyant sélectionné n'est pas prêt ou ne confirme pas sa préparation, le lancement est bloqué et l'interface identifie le voyant en défaut.
- Chaque voyant exécute ensuite le calendrier localement : une perte de liaison ne doit pas l'empêcher de terminer la série déjà lancée.
- Objectif : un écart maximal de **100 ms** entre les changements de LED des voyants d'un même groupe, au départ et pendant les répétitions. La cible vaut pour les conditions et durées retenues lors de la validation, y compris une coupure radio pendant une série.
- L'interface doit distinguer un état confirmé d'un état inconnu ou désynchronisé ; elle ne doit pas annoncer une synchronisation réussie sans preuve.

Une confirmation de préparation ne peut pas garantir un départ absolument simultané en cas de panne exactement pendant l'envoi du lancement. Le protocole doit limiter et détecter ces cas, informer l'utilisateur et ne pas présenter un départ partiel comme une réussite.

### 3.6 Commandes et coupures

- **Passer** : si un voyant sélectionné est déjà signalé déconnecté, empêcher le passage du temps de rechargement ; chaque voyant continue son calendrier initial. Une coupure survenant pendant la transmission peut malgré tout empêcher un ou plusieurs voyants de recevoir l'ordre : le signaler.
- **Stop** : arrêter les voyants joignables et les passer au rouge. Indiquer explicitement les voyants dont l'arrêt n'est pas confirmé. Si un voyant revient alors que l'ordre concernait sa série, lui redemander l'arrêt.
- **Perte de liaison simple** : le voyant poursuit sa série locale ; à la reconnexion, il communique son état. Ne pas reconstruire automatiquement son chronomètre ni prétendre qu'il est synchronisé s'il a pu manquer une commande.
- **Redémarrage d'un voyant** : retour à l'affichage d'attente, pas de reprise automatique en milieu de série. Le maître signale l'incident.
- **Téléphone déconnecté** : le maître et les voyants continuent une série déjà lancée ; le maître attend la reconnexion du téléphone. La page doit réafficher l'état réel au retour, sans réinitialiser automatiquement la série.
- **Maître éteint ou perdu** : les autres voyants terminent localement leur série ; la reprise du groupe et la libération suivent les règles ci-dessus.

Un voyant isolé ne peut pas recevoir un Stop. Aucun message de l'interface ne doit laisser croire que tous les voyants ont été arrêtés tant que ce n'est pas confirmé. Le système radio et l'affichage de ses états ne remplacent pas les consignes et procédures de sécurité du stand.

### 3.7 Batterie et protection locale

- LiPo 1S, 4,2 V maximum ; mesure ADC GPIO 3 via un diviseur par deux, comme le firmware de référence.
- Afficher la tension et un pourcentage **estimé**, obtenu par courbe non linéaire à calibrer sur la cellule réelle, pas par conversion linéaire ni comme une autonomie garantie.
- Diffuser ces informations dans les annonces ESP-NOW pour les voyants associés et ceux à proximité, y compris occupés ; les présenter dans l'interface web avec état inconnu/non mesuré/périmé explicite.
- Sous 3,5 V filtrés pendant cinq secondes, arrêter uniquement le voyant faible, avertir par trois clignotements rouges puis entrer en sommeil profond. Les autres poursuivent leur calendrier, même si le maître s'éteint ; aucune relance automatique.
- Pendant l'avertissement non bloquant, tenter d'annoncer l'incident ; ne pas garantir la livraison du message ni prétendre que le groupe est arrêté. Si le maître s'éteint, son interface devient inaccessible.
- Sur les cartes USB sans batterie, désactiver explicitement la mesure et la protection ; ne pas assimiler une entrée ADC non raccordée à une batterie vide ni à une absence détectée automatiquement.
- Le sommeil profond ne remplace pas une coupure/protection électrique de LiPo. Vérifier la chaîne de mesure, le seuil, les LED et la consommation résiduelle avant utilisation.

Ces fonctions sont implémentées dans les sources v7 et testées logiciellement ; elles ne sont pas encore flashées ni validées sur batterie. Voir la [procédure](../README.md#batterie-lipo-1s).

## 4. Interface et réutilisation

L'interface web doit rester utilisable sur un petit écran et proposer au minimum :

- état de connexion du téléphone et liste des voyants : nom, disponibilité, état de liaison et défauts ;
- identification d'un voyant, association, libération et demande de libération ;
- choix de la discipline, configuration personnalisée, temps de rechargement et luminosités ;
- démarrage, passage du rechargement, arrêt et possibilité de recommencer la même discipline sans départ automatique ;
- affichage de la phase, du temps et des répétitions, ainsi que des actions non confirmées ;
- avertissement explicite en cas de départ impossible, perte de liaison ou divergence d'état.

Les pages de [legacy/web](../legacy/web/) et les composants de gestion de [Prestatir_Server](../../Prestatir_Server/web/devices.js) constituent des références de fonctionnalités et de présentation, pas une obligation de conserver leurs dépendances au centralisateur.

Le script historique [Web2CPP.py](../legacy/Tools/Web2CPP.py) génère les assets embarqués ; son exécution automatique est commentée dans la [configuration historique](../legacy/platformio.ini). Le nouveau prototype génère les ressources de `web/` à chaque compilation PlatformIO avec [embed_web.py](../tools/embed_web.py), sans dépendances Python supplémentaires. Un premier téléphone a ouvert automatiquement le portail et affiché un second voyant ; les autres téléphones et le fonctionnement sous charge restent à valider.

Le code historique de [Game.js](../legacy/web/Game/Game.js) envoie notamment un reset lorsque la page est cachée ou quittée en mode local. Ce comportement est incompatible avec la poursuite d'une série après déconnexion du téléphone et devra être revu.

## 5. Architecture technique candidate

**ESP-NOW est retenu pour les communications entre voyants :**

```text
Téléphone -- Wi-Fi et navigateur --> voyant maître
                                    |-- liaison radio --> voyant associé
                                    |-- liaison radio --> voyant associé
                                    +-- ses propres LED
```

- Wi-Fi en point d'accès sur les voyants pour l'accès aux pages web.
- Liaison entre ESP32 : ESP-NOW pour la découverte, l'association, les commandes, les confirmations et la mesure d'horloge. La coexistence avec le Wi-Fi et le serveur web reste à valider.
- Identifiants de groupe et de séance, gestion exclusive de l'association et numéros de commande afin d'éviter les confusions entre groupes et les commandes périmées.
- Synchronisation des horloges, préparation de la série, confirmations et programmation d'un départ futur ; chaque voyant gère ensuite ses échéances localement. Passer et Stop disposent d'ordres et confirmations dédiés dans le prototype ; leur fiabilité temporelle et leur comportement en perte radio restent à valider sur matériel.
- Éviter la dérive cumulative des phases : calculer et vérifier les échéances sur la durée totale de la série, plutôt que supposer qu'un départ synchronisé suffit.
- Séparer les responsabilités : matériel LED, moteur de série, gestion du groupe et de la synchronisation, transport radio, interface web et stockage des réglages.

Le contrôleur portable dans `src/Group/` gère un groupe temporaire de cinq voyants, l'identification, la préparation, le départ programmé, Passer et Stop avec confirmations applicatives. Les sources utilisent maintenant le protocole v7 (télémétrie batterie) ; les annonces v3 à v6 sont visibles mais incompatibles. Ces fonctions logicielles ne garantissent pas encore la simultanéité physique. Les demandes de libération et la phase rouge de libération restent à réaliser ; les commandes v6 et la récupération ont été essayées sur deux cartes avec observation visuelle des LED, sans mesure instrumentée des 100 ms. La télémétrie/protection batterie v7 reste à flasher et à valider électriquement.

Les points d'accès et le transport retenu doivent être compatibles en pratique, notamment sur le canal radio. La disponibilité d'un voyant occupé via son propre point d'accès, la portée, la charge de deux groupes, les limites de pairs et les accusés de réception doivent être vérifiés sur la version réellement utilisée par PlatformIO et sur les PCB existants. Un premier [outil de mesure](../experiments/transport_probe/README.md) compare ESP-NOW et TCP brut ; il ne valide pas encore l'interface web, l'association ou la synchronisation physique.

Une identification de groupe empêche les erreurs de routage ordinaires mais n'est pas une authentification. Les codes ou mots de passe individuels ne sont pas requis pour le moment : une personne cherchant volontairement à interférer n'est donc pas nécessairement empêchée de le faire. Prévoir la possibilité d'ajouter une protection ultérieurement sans promettre qu'elle se résumera à générer un mot de passe.

Références : [ESP-NOW pour ESP32-C3, Espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/network/esp_now.html) et [API Wi-Fi iOS, Apple](https://developer.apple.com/documentation/technotes/tn3111-ios-wifi-api-overview).

## 6. Plan de réalisation

1. **Valider ce cahier des charges** et lever les points ouverts ci-dessous.
2. **Valider ESP-NOW** sur les voyants existants : points d'accès, découverte, occupation, deux groupes et coexistence avec les téléphones. Mesurer la portée et l'effet sur la batterie.
3. **Prototyper la synchronisation** : mesure des horloges, préparation, départ programmé, exécution locale et gestion des pertes. Mesurer les LED physiquement.
4. **Définir les messages applicatifs ESP-NOW** : association, arbitrage, commandes, confirmations, délais, identification des séances et traitement des états inconnus.
5. **Construire le cœur du firmware** : sorties matérielles, machine d'états et disciplines, indépendamment du transport.
6. **Implémenter la gestion des groupes et incidents**, puis adapter l'interface web existante et son intégration au firmware.
7. **Valider sur matériel** et documenter la compilation, le flash, l'utilisation, les limites et la reprise après incident.

Une réécriture est envisagée, mais le choix des éléments à conserver ou réutiliser sera guidé par ces résultats. Aucun changement de code ne doit être considéré comme validé avant les essais correspondants.

## 7. Scénarios de validation proposés

La méthode, le nombre de répétitions et la durée exacte des essais sont à confirmer avant la recette.

| Scénario | Résultat attendu |
| --- | --- |
| Un voyant seul | Accès web, disciplines, luminosités, départ, Passer, Stop et réinitialisation fonctionnent sans routeur. |
| Cinq voyants | Chaque changement de LED observé reste dans l'objectif d'écart maximal de 100 ms sur les essais retenus, y compris sur plusieurs répétitions et sur une série longue. |
| Deux groupes simultanés | Avec huit voyants, tester par exemple un groupe de cinq et un de trois ; aucune commande d'un groupe ne modifie l'autre. |
| Perte avant lancement | Le lancement est bloqué et le voyant concerné est identifié. |
| Perte pendant la série | Le voyant termine sa série locale ; mesurer l'écart pendant la coupure et vérifier le signalement. |
| Passer avec un voyant déjà perdu | La commande est bloquée et les chronomètres initiaux continuent. |
| Stop avec un voyant perdu | Les voyants joignables passent au rouge ; le voyant non confirmé est identifié et reçoit à nouveau le Stop à son retour si applicable. |
| Téléphone déconnecté | La série continue ; la reconnexion affiche l'état réel sans réinitialisation automatique. |
| Voyant redémarré | Affichage d'attente et intervention nécessaires ; pas de reprise automatique en série. |
| Demande acceptée | Le voyant libéré passe cinq secondes au rouge puis à l'attente ; les autres continuent ; le maître ne peut pas être libéré. |
| Libération automatique | Après deux minutes sans maître et la fin de la série, même affichage de libération ; après extinction, aucune réservation ne subsiste. |
| Stand et téléphones | Vérifier Android et iPhone à 25 m, puis étudier 50 m, sans Internet et avec les antennes et batteries réelles. |

Pour la synchronisation, privilégier une mesure simultanée des sorties LED, par exemple vidéo à cadence connue ou capteurs, plutôt que le seul jugement visuel. Relever les décalages maximaux observés et les conditions de test, y compris les perturbations radio et les pertes.

## 8. Points restant à préciser

- Valeur exacte de la faible luminosité de l'affichage d'attente et manière de la régler ou de la vérifier.
- Procédure précise de connexion au premier voyant : nom Wi-Fi, adresse de la page, éventuel portail captif et comportement Android/iPhone.
- Seuils et délais de détection d'une liaison perdue, de préparation, de lancement et de confirmation des commandes.
- Gestion de deux maîtres demandant presque simultanément le même voyant, et information présentée à chacun.
- Validation sur matériel du comportement si Passer ou Stop est accepté puis que la liaison se coupe avant confirmation, notamment le délai et la précision d'une nouvelle tentative.
- Validation en conditions réelles de la procédure opérateur après un Stop non confirmé : le prototype propose une récupération explicite du groupe après vérification des voyants, réappairage et confirmations d'arrêt, sans reprise automatique. Un membre absent ou pris par un autre groupe maintient le blocage ; voir le [parcours actuel](../README.md).
- Durée maximale des séries à couvrir, nombre d'essais de recette et méthode de mesure permettant de vérifier les 100 ms.
- Besoin éventuel de contrôle d'accès, de chiffrement et de mise à jour firmware dans une version ultérieure. La batterie fait désormais partie du périmètre actuel (§3.7) ; sa calibration et sa validation électrique restent ouvertes.
- Avertissement visuel après une longue absence du téléphone : fonctionnalité reportée.
