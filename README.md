# Prestatir Voyant 25 m

Ce projet est en cours de refonte. Les besoins et le plan de travail sont décrits dans le [cahier des charges](Docs/Cahier_des_charges_refonte.md).

## Organisation

- `legacy/` : copie du firmware de référence le plus récent, avec ses pages web et ses outils.
- `legacy_original/` : ancienne copie de référence, conservée pour ne pas perdre son contenu.
- `src/App/` et `src/main.cpp` : initialisation et orchestration du prototype.
- `src/Game/`, `src/Sync/`, `src/Hardware/` : moteur de série, calcul d'horloge et commande des LED.
- `src/Radio/` : point d'accès Wi-Fi et découverte ESP-NOW.
- `src/Group/` : protocole portable d'appairage temporaire, confirmations et commandes de test.
- `src/Web/` : serveur HTTP de diagnostic et portail DNS captif.
- `test/series/` : tests du moteur de série exécutables sur ordinateur.
- `test/group/` : tests du protocole avec radio simulée, pertes et redémarrages.
- `test/web/` : tests de génération des ressources web.
- `experiments/transport_probe/` : firmwares de diagnostic pour comparer ESP-NOW et TCP.
- `web/` : ressources web intégrées automatiquement au firmware par PlatformIO.
- `tools/` : générateur des ressources et intégration à PlatformIO.
- `platformio.ini` : configuration et dépendances du firmware.

### Interface web

- `web/index.html` : structure de la page des voyants.
- `web/styles.css` : couleurs, composants et mise en page responsive, réutilisables par les futures pages.
- `web/common.js` : accès HTTP, validation des réponses et suivi des confirmations, communs aux deux pages.
- `web/devices.js` : recherche, affichage des cartes et gestion du groupe.
- `web/test.html` et `web/test.js` : test manuel du vert sur le groupe.

L'interface reprend le principe des cartes de `Prestatir_Server`, sans ses dépendances au centralisateur. Les noms affichés sont dérivés des adresses MAC, pas des noms configurés. Le compteur concerne uniquement les autres voyants détectés, sans inclure le voyant qui héberge la page. La disponibilité annoncée reste indicative : l'appairage peut être refusé par le voyant. En cas de perte de connexion, la liste est retirée plutôt que présentée comme actuelle. Les fichiers CSS et JavaScript sont intégrés comme le HTML lors de la compilation ; aucun accès Internet n'est nécessaire.

Le nouveau firmware est un **prototype incomplet** : il propose la découverte, un premier appairage et des commandes manuelles de test, mais pas de commandes de tir, de synchronisation ou de surveillance de batterie. Ne pas l'utiliser pour une séance de tir ni compter sur lui pour empêcher une décharge excessive. La luminosité d'attente (rouge et vert) est provisoirement fixée à 5 sur 255 et doit être validée sur le matériel.

Chaque voyant crée un réseau Wi-Fi ouvert `Prestatir-test-...` sur le canal 1. S'y connecter puis ouvrir `http://192.168.4.1/`. Les annonces et commandes ne sont pas authentifiées ; le réseau ouvert et ce prototype sont réservés aux essais. Ne pas y utiliser de services sensibles. L'interface utilise HTTP, pas WebSocket.

### Identification, groupe et test

1. Mettre **tous les voyants à jour** avec ce firmware. Un ancien firmware de découverte est encore visible, mais marqué « Mise à jour requise » et non commandable.
2. « Identifier » fait clignoter uniquement le vert pendant deux secondes, puis restaure la consigne précédente.
3. Créer un groupe sur le voyant choisi comme maître, puis appairer jusqu'à quatre autres voyants. L'association est exclusive et temporaire. Un voyant associé refuse les commandes de son navigateur local et celles d'un autre maître.
4. Ouvrir « Test du vert ». Les boutons visent le maître et tous les membres retenus. Allumer est bloqué si une appartenance ou une liaison est incertaine ; éteindre reste possible pour tenter d'atteindre les autres membres. Ces tests mettent le rouge à zéro. Éteindre met aussi le vert à zéro.
5. Vérifier les résultats **par voyant**, puis les LED physiquement. Une confirmation indique le traitement logiciel de l'ordre, pas une mesure lumineuse ni une synchronisation. Les sorties ne sont pas modifiées à la fermeture de la page.
6. Libérer un membre ou le groupe pour revenir à l'attente. Après un délai sans réponse, une réservation incertaine est conservée et doit être retentée ou libérée ; ne pas supposer que le voyant distant est libre. Après un redémarrage détecté, libérer l'ancienne entrée avant de réappairer.

Le maître réessaie les ordres toutes les 300 ms pendant trois secondes. Chaque ordre porte un numéro, le groupe et un identifiant de démarrage du destinataire ; les doublons ne réappliquent pas l'action, les anciennes commandes et anciennes confirmations ne remplacent pas une commande récente. L'identification n'est pas prolongée par les réessais. Les annonces expirent après dix secondes. Sans annonce ou commande valide du maître pendant deux minutes, un membre de ce **mode test** quitte le groupe et retrouve l'attente, même si son vert de test était allumé. Le maître ne libère pas automatiquement son groupe à la déconnexion du téléphone.

Ce premier groupe est limité aux essais : pas encore de demande de libération à un autre utilisateur, de phase rouge de cinq secondes à la libération, de gestion d'une série en cours ou de renvoi automatique d'un Stop au retour d'un membre. Une extinction non confirmée peut avoir échoué : réessayer et vérifier le voyant, voire intervenir physiquement. Les règles définitives de tir du cahier des charges restent à implémenter.

Les callbacks HTTP placent les commandes dans une file ; seule la boucle applicative modifie le groupe et les consignes LED. `POST /api/action` accepte un formulaire `action` et, pour identifier/appairer/libérer un voyant, `mac`. La réponse 202 fournit un `requestId` : elle indique uniquement la mise en file, pas l'exécution ni la réception radio. `GET /api/status` expose le résultat et les confirmations. Une seule commande est admise à la fois (409 sinon) ; format invalide : 400, radio indisponible : 503. Le navigateur n'effectue pas de réessai automatique d'un POST dont la réponse est perdue.

Le serveur DNS répond avec l'adresse du voyant et des routes HTTP répondent aux sondes captives Android, iOS et Windows. L'ouverture automatique dépend du téléphone et de ses réglages ; si elle échoue ou si la fenêtre captive est limitée, saisir l'adresse ci-dessus dans un navigateur. Le portail ne fournit pas Internet et ne peut pas intercepter HTTPS. Les chemins inconnus, y compris les API inconnues, répondent 404. Si le DNS ne démarre pas, une erreur est affichée sur le port série et le serveur web n'est pas lancé.

Premier essai sur deux ESP32-C3 avec l'ancien serveur de diagnostic : la page affiche le second voyant, le retire après son extinction et l'affiche à nouveau après son rallumage. Avec le nouveau serveur sur COM14, un téléphone a ouvert automatiquement le portail et affiché l'autre voyant. Les autres téléphones, l'expiration des annonces avec ce nouveau serveur, la portée et le comportement sous charge restent à tester. Le serveur asynchrone lit une copie protégée des données de découverte ; cela ne démontre pas à lui seul le respect d'échéances de tir.

Depuis un PC connecté au point d'accès du voyant COM14, le DNS captif, la page, les redirections des sondes et les réponses 404 ont été vérifiés. Treize requêtes de diagnostic sur au moins 12 secondes ont conservé l'autre voyant visible, sans débordement de file locale ; la durée HTTP maximale observée était de 1,443 s. Cet essai court et à faible charge ne mesure ni les pertes radio réelles ni la synchronisation des LED.

## Compilation et ressources web

Depuis la racine, compiler sans flasher :

```powershell
pio run -e esp32-c3-devkitc-02
```

PlatformIO exécute `tools/platformio_web.py`, qui utilise `tools/embed_web.py` pour générer les ressources dans le répertoire de build. Toute modification, création ou suppression dans `web/` est prise en compte à la compilation suivante. Le générateur utilise uniquement la bibliothèque standard Python, sans installation implicite ni minification. Il exige `index.html`, ignore les fichiers cachés et refuse les formats ou chemins non pris en charge au lieu de les omettre silencieusement. Les types acceptés sont définis dans `tools/embed_web.py`.

Tests du générateur :

```powershell
python -m unittest discover -s test\web -p "test_*.py" -v
```

Le moteur calcule les phases à partir d'une heure de départ et d'échéances absolues. Le calcul d'horloge estime le décalage entre deux voyants à partir d'un échange de quatre timestamps ; un faible temps aller-retour ne garantit pas à lui seul la précision de l'estimation. Les tests simulent notamment des retards de traitement et le bouclage de l'horloge ; ils ne démontrent pas la précision radio ou physique des LED.

Les [prototypes de transport](experiments/transport_probe/README.md) compilent séparément et ont communiqué lors d'un premier essai à courte distance. Des essais plus complets restent nécessaires ; ils ne remplacent pas le firmware fonctionnel historique.

Les tests peuvent être compilés avec un compilateur C++11 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror src\Game\SeriesEngine.cpp src\Game\Disciplines.cpp src\Sync\ClockSync.cpp test\series\test_series.cpp -o test_series.exe
.\test_series.exe
```

Tests du protocole de groupe, sans ESP32 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror src\Group\GroupController.cpp src\Group\GroupProtocol.cpp test\group\test_group.cpp -o test_group.exe
.\test_group.exe
```

Les tests simulent notamment une concurrence entre maîtres, la perte d'accusés, une extinction non confirmée, les limites du groupe, un redémarrage et le bouclage de l'horloge. Ils ne remplacent pas un essai sur les cartes.

Sur les deux ESP32-C3 COM14/COM15, l'identification distante, la création du groupe, l'appairage, le vert allumé/éteint et la libération ont obtenu leurs confirmations applicatives, sans débordement de file locale observé. Le parcours création/appairage/test/libération a aussi été effectué dans le navigateur directement sur le voyant. Les scénarios de perte et de concurrence restent simulés ; les LED n'ont pas fait l'objet d'une mesure optique. Les essais ont été terminés par l'extinction du vert et la libération du groupe pour retrouver l'attente.

## Ancien firmware

Le firmware de référence conserve ses sources, ses pages web, ses outils et sa propre configuration dans `legacy/`. Cette copie exclut les caches, l'environnement virtuel, le dépôt Git et les réglages VS Code locaux. L'ancienne copie, dont le brochage LED diffère du PCB testé, reste dans `legacy_original/`.

Le firmware de référence surveille la batterie et peut se mettre en veille si son entrée de mesure n'est pas raccordée. Avant tout flash, vérifier l'alimentation, le câblage et le port choisi. Pour le compiler sans le flasher depuis la racine avec PlatformIO :

```powershell
pio run --project-dir legacy -e esp32-c3-devkitc-02
```

Cette commande compile le firmware de référence, pas la nouvelle version. ESP-NOW est retenu pour la suite de la refonte ; sa portée, sa fiabilité et sa coexistence avec une interface active restent à valider sur matériel.
