# Prestatir Voyant 25 m

Ce projet est en cours de refonte. Les besoins et le plan de travail sont décrits dans le [cahier des charges](Docs/Cahier_des_charges_refonte.md).

## Organisation

- `legacy/` : copie du firmware de référence le plus récent, avec ses pages web et ses outils.
- `legacy_original/` : ancienne copie de référence, conservée pour ne pas perdre son contenu.
- `src/App/` et `src/main.cpp` : initialisation et orchestration du prototype.
- `src/Game/`, `src/Sync/`, `src/Hardware/` : moteur de série, calcul d'horloge et commande des LED.
- `src/Radio/` : point d'accès Wi-Fi et découverte ESP-NOW.
- `src/Web/` : serveur HTTP de diagnostic et portail DNS captif.
- `test/series/` : tests du moteur de série exécutables sur ordinateur.
- `test/web/` : tests de génération des ressources web.
- `experiments/transport_probe/` : firmwares de diagnostic pour comparer ESP-NOW et TCP.
- `web/` : ressources web intégrées automatiquement au firmware par PlatformIO.
- `tools/` : générateur des ressources et intégration à PlatformIO.
- `platformio.ini` : configuration et dépendances du firmware.

Le nouveau firmware est un **prototype incomplet** : il propose une page de diagnostic et la découverte ESP-NOW, mais pas de commandes de tir, de groupe, de synchronisation ou de surveillance de batterie. Ne pas l'utiliser pour une séance de tir ni compter sur lui pour empêcher une décharge excessive. La luminosité d'attente (rouge et vert) est provisoirement fixée à 5 sur 255 et doit être validée sur le matériel.

Chaque voyant crée un réseau Wi-Fi ouvert `Prestatir-test-...` sur le canal 1. S'y connecter puis ouvrir `http://192.168.4.1/` pour consulter les annonces récentes des autres voyants. Ces annonces ne sont pas authentifiées et ne prouvent ni une association ni la réception d'une commande. Le réseau ouvert et ce diagnostic sont réservés aux essais ; ne pas y utiliser de services sensibles. La page n'est pas encore une interface de commande et utilise HTTP, pas WebSocket.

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

## Ancien firmware

Le firmware de référence conserve ses sources, ses pages web, ses outils et sa propre configuration dans `legacy/`. Cette copie exclut les caches, l'environnement virtuel, le dépôt Git et les réglages VS Code locaux. L'ancienne copie, dont le brochage LED diffère du PCB testé, reste dans `legacy_original/`.

Le firmware de référence surveille la batterie et peut se mettre en veille si son entrée de mesure n'est pas raccordée. Avant tout flash, vérifier l'alimentation, le câblage et le port choisi. Pour le compiler sans le flasher depuis la racine avec PlatformIO :

```powershell
pio run --project-dir legacy -e esp32-c3-devkitc-02
```

Cette commande compile le firmware de référence, pas la nouvelle version. ESP-NOW est retenu pour la suite de la refonte ; sa portée, sa fiabilité et sa coexistence avec une interface active restent à valider sur matériel.
