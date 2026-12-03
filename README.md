# Prestatir Voyant 25 m

Ce projet est en cours de refonte. Les besoins et le plan de travail sont décrits dans le [cahier des charges](Docs/Cahier_des_charges_refonte.md).

**Pour reprendre le projet : consulter le [suivi d'avancement et des tests](Docs/SUIVI_AVANCEMENT.md)** (état implémenté, résultats, limites et prochaines étapes).

## Organisation

- `legacy/` : copie du firmware de référence le plus récent, avec ses pages web et ses outils.
- `legacy_original/` : ancienne copie de référence, conservée pour ne pas perdre son contenu.
- `src/App/` et `src/main.cpp` : initialisation et orchestration du prototype.
- `src/Game/`, `src/Sync/`, `src/Hardware/` : moteur et cycle local de session de série, calcul d'horloge et commande des LED.
- `src/Radio/` : point d'accès Wi-Fi et découverte ESP-NOW.
- `src/Group/` : protocole portable de groupe, confirmations, préparation, départ et commandes de jeu.
- `src/Web/` : ressources HTTP, diagnostic, portail DNS captif et commandes WebSocket.
- `test/series/` : tests du moteur de série exécutables sur ordinateur.
- `test/group/` : tests du protocole avec radio simulée, pertes et redémarrages.
- `test/web/` : tests du générateur, du journal de commandes et de la liaison navigateur.
- `experiments/transport_probe/` : firmwares de diagnostic pour comparer ESP-NOW et TCP.
- `web/` : ressources web intégrées automatiquement au firmware par PlatformIO.
- `tools/` : générateur des ressources et intégration à PlatformIO.
- `platformio.ini` : configuration et dépendances du firmware.

### Interface web

- `web/index.html` : structure de la page des voyants.
- `web/styles.css` : couleurs, composants et mise en page responsive, réutilisables par les futures pages.
- `web/connection.js` : transport WebSocket, heartbeat, reconnexion et récupération des reçus.
- `web/common.js` : validation des états, affichage des confirmations et accès aux commandes.
- `web/devices.js` : page du groupe, affichage des voyants et accès à la préparation d'une séance.
- `web/session.html` et `web/session.js` : choix de discipline, réglages personnalisés et préparation confirmée.
- `web/game.html` et `web/game.js` : attente du départ manuel, phase/compte à rebours, Passer, Stop et Recommencer.

L'interface reprend le principe des cartes de `Prestatir_Server`, sans ses dépendances au centralisateur. Les noms affichés sont dérivés des adresses MAC, pas des noms configurés. Le compteur concerne uniquement les autres voyants libres et compatibles détectés, sans inclure le voyant qui héberge la page. La disponibilité annoncée reste indicative : l'appairage peut être refusé par le voyant. En cas de perte de connexion, la liste est retirée plutôt que présentée comme actuelle. Un groupe est créé automatiquement lorsque la connexion radio est prête. Les fichiers CSS et JavaScript sont intégrés comme le HTML lors de la compilation ; aucun accès Internet n'est nécessaire.

Le nouveau firmware reste un **prototype incomplet**. Le départ synchronisé est accessible dans l'interface et le moteur pilote les LED, mais ils ne sont pas validés sur cartes. Il manque aussi la surveillance de batterie et les règles définitives d'arrêt/libération. Ne pas l'utiliser pour une séance de tir ni compter sur lui pour empêcher une décharge excessive. La luminosité d'attente (rouge et vert) est provisoirement fixée à 5 sur 255 et doit être validée sur le matériel.

Chaque voyant crée un réseau Wi-Fi ouvert `Prestatir-test-...` sur le canal 1. S'y connecter puis ouvrir `http://192.168.4.1/`. Les annonces et commandes ne sont pas authentifiées ; le réseau ouvert et ce prototype sont réservés aux essais. Ne pas y utiliser de services sensibles. HTTP sert les ressources et le diagnostic ; WebSocket transporte les commandes et les états, sans polling.

### Identification, groupe et séance

1. Mettre **tous les voyants à jour** avec ce firmware. Un ancien firmware de découverte est encore visible, mais marqué « Mise à jour requise » et non commandable.
2. « Identifier » fait clignoter uniquement le vert pendant deux secondes, puis restaure la consigne précédente.
3. Le groupe est créé automatiquement sur le voyant choisi comme maître ; appairer jusqu'à quatre autres voyants depuis « À proximité ». L'association est exclusive et temporaire. Un voyant associé refuse les commandes de son navigateur local et celles d'un autre maître.
4. Attendre la confirmation de l'appairage, de la liaison et de la synchronisation pour chaque membre. Le bouton « Choisir une discipline » en bas de la page du groupe devient alors disponible.
5. Choisir un préréglage ou personnaliser les durées sur la page « Séance », puis confirmer la préparation. Les confirmations sont détaillées par voyant ; cette action ne démarre ni la partie ni le rechargement. Elles sont attendues au plus 10 s, mais si tous les voyants répondent OK avant, la page « Jeu » s'ouvre immédiatement.
6. Sur la page « Jeu », vérifier que la partie est en attente puis appuyer explicitement sur « Lancer la partie » et confirmer. Le maître vérifie à nouveau les liaisons et horloges ; le départ est programmé environ 3 s plus tard. Le rechargement (60 s par défaut) ne commence qu'à cette échéance. Ouvrir la page ou préparer la discipline ne lance jamais le compte à rebours.
7. Après la fin de la séance, choisir Recommencer pour re-préparer la même discipline sans départ automatique, ou libérer un membre/le groupe pour revenir à l'attente. Après un Stop non confirmé, Recommencer est bloqué ; attendre le retour du membre et sa confirmation ou vérifier physiquement son état. Après un redémarrage détecté, libérer l'ancienne entrée avant de réappairer.

Le maître actualise les mesures d'horloge toutes les 500 ms et l'interface indique si chaque membre a une mesure récente (au moins trois échantillons, âge maximal 2 s, RTT maximal 20 ms, incertitude maximale 8 ms). Ces seuils sont provisoires et non validés sur carte. La préparation est refusée si l'appartenance, la liaison ou l'horloge d'un membre n'est pas prête ; une préparation échouée déclenche l'annulation des préparations confirmées ou incertaines. La préparation passe à l'état confirmé dès que tous les voyants ont répondu, sans attendre la limite de 10 s. Le rechargement ne commence qu'après l'ordre distinct de départ ; son temps n'est pas utilisé pour attendre des confirmations.

Le backend `series-start` exige une préparation confirmée et des horloges qualifiées, puis programme le départ trois secondes à l'avance comme marge provisoire de synchronisation. Chaque membre reçoit sa propre échéance locale calculée avec l'offset mesuré. La page « Jeu » affiche l'attente, la phase et son temps restant ; le compte à rebours de rechargement ne commence qu'après le clic explicite de départ et l'échéance synchronisée. Les confirmations manquantes ou refusées déclenchent un rollback par annulation. **Passer** est disponible uniquement pendant le rechargement et est bloqué si un membre est déjà injoignable. **Stop** arrête les voyants joignables en rouge, affiche les confirmations individuelles et retente l'ordre au retour d'un membre ; une incertitude bloque la préparation suivante, mais laisse Stop disponible. **Recommencer** prépare la même discipline et attend toujours un nouveau clic de départ. Les pertes pendant un envoi peuvent laisser des états divergents : vérifier physiquement tout voyant non confirmé. **Aucune de ces commandes de jeu n'a été validée sur cartes.**

Le parcours matériel à effectuer après flash, avec les cas qui attendent le départ synchronisé, est décrit dans [Docs/TESTS_MATERIEL.md](Docs/TESTS_MATERIEL.md).

Les paquets ESP-NOW utilisent des trames explicites de 50 octets en protocole de groupe v5 ; les annonces v3/v4 restent visibles mais incompatibles, et les commandes ne fonctionnent qu'entre voyants de même version. Le maître réessaie les commandes pendant trois secondes ; le départ est planifié trois secondes dans le futur et les membres refusent une échéance reçue à moins d'une seconde. Chaque ordre porte un numéro, le groupe et un identifiant de démarrage du destinataire ; les doublons ne réappliquent pas l'action. Les annonces expirent après dix secondes. Sans annonce ou commande valide du maître pendant deux minutes, un membre quitte le groupe et retrouve l'attente. Le maître ne libère pas automatiquement son groupe à la déconnexion du téléphone.

Ce premier groupe est limité aux essais : la demande de libération à un autre utilisateur, la phase rouge de cinq secondes à la libération et le bail final compatible avec une série restent à implémenter. Les commandes de jeu sont disponibles en logiciel mais pas encore validées sur cartes. Les règles définitives de tir du cahier des charges restent à valider.

Les callbacks WebSocket placent les événements dans une file bornée ; seule la boucle applicative interprète les commandes et modifie le groupe et les consignes LED. `GET /api/status` reste disponible pour le diagnostic manuel. L'ancienne route `POST /api/action` répond 405 `use-websocket`.

### Liaison WebSocket

Le point d'entrée est `/ws`, avec des messages JSON versionnés `v: 1` :

- Le navigateur envoie `hello` avec `client` (16 chiffres hexadécimaux), `seq` (dernier numéro émis), et `pending: null` ou `{bootId, seq}`. Le serveur répond par `welcome` avec `bootId`, puis un état complet `state` contenant `revision` et `status` (même structure que le diagnostic HTTP).
- Une commande est `{v:1,type:"command",bootId,seq,action,mac?,config?}`. Les actions incluent `create`, `pair`, `unpair`, `identify`, `green-on`, `green-off`, `dissolve`, `series-prepare`, `series-start`, `series-skip-reload` et `series-stop`. La MAC est requise pour identifier, appairer ou libérer un voyant ; `series-prepare` requiert `config:{reloadMs,redMs,greenMs,repetitions}`. `series-start`, `series-skip-reload` et `series-stop` agissent sur la séance courante et ne prennent pas de configuration.
- Un reçu `command` contient `bootId`, `seq`, `requestId`, `phase` et `error`. `accepted` signifie seulement admis dans la file. `completed` inclut `operation` avec le résultat et les confirmations individuelles ; il ne signifie pas nécessairement réussite. `rejected` signale notamment `busy` ou `radio-unavailable`, avec `requestId: 0`.
- Un doublon identique retrouve son reçu, sans réexécution. Réutiliser un numéro avec un autre contenu produit `conflict`. Un ancien numéro produit `stale`. Une seule commande peut être en cours sur le voyant.
- Après reconnexion, `hello.pending` interroge le journal, **sans renvoyer l'ordre**. Un journal oublié répond `unknown` ; un démarrage différent répond `restarted`. Aucun de ces résultats ne prouve que l'ordre avait échoué. Les commandes d'un ancien démarrage sont refusées.

Le journal RAM conserve le dernier reçu de huit identités ; un reçu en cours n'est pas évincé. Quatre connexions simultanées sont admises. Les messages entrants sont limités à 384 octets, fragmentation comprise ; les clients invalides, silencieux ou dont les files saturent sont fermés explicitement. La file d'événements contient au plus 16 entrées et chaque connexion conserve au plus huit messages applicatifs en attente d'envoi. Les états sont poussés sur changement (vérification toutes les 50 ms), et au moins toutes les cinq secondes ; les âges d'annonces affichés correspondent au dernier état reçu.

Le navigateur envoie un `ping` applicatif toutes les trois secondes et attend un `pong` portant le même identifiant et le même démarrage. Après neuf secondes sans pong, les états sont invalidés et les commandes désactivées. Le serveur ferme une session sans hello après cinq secondes, ou sans message applicatif valide après dix secondes. Les pings WebSocket natifs sont complémentaires, pas une preuve de disponibilité applicative. La reconnexion utilise un délai progressif de 0,5 à 8 secondes ; l'interface attend un état complet avant de réactiver les commandes. Une confirmation trop lente provoque aussi une interrogation du journal après reconnexion.

L'identité, le compteur, la demande en attente et le dernier reçu terminal sont conservés dans `sessionStorage` pour les navigations entre pages. Un reçu d'un autre navigateur ne remplace pas celui de l'onglet. Le stockage de session et WebSocket doivent être disponibles ; sinon une erreur est affichée et les commandes restent désactivées. Si un onglet dupliqué reprend la même identité, l'ancien cesse de se reconnecter plutôt que de reprendre la main en boucle. Le retour d'un onglet suspendu provoque une resynchronisation, jamais une commande matérielle. Une déconnexion du navigateur ne modifie pas la consigne des voyants.

Le serveur DNS répond avec l'adresse du voyant et des routes HTTP répondent aux sondes captives Android, iOS et Windows. L'ouverture automatique dépend du téléphone et de ses réglages ; si elle échoue ou si la fenêtre captive est limitée, saisir l'adresse ci-dessus dans un navigateur. Le portail ne fournit pas Internet et ne peut pas intercepter HTTPS. Les chemins inconnus, y compris les API inconnues, répondent 404. Si le DNS ne démarre pas, une erreur est affichée sur le port série et le serveur web n'est pas lancé.

Premier essai sur deux ESP32-C3 avec l'ancien serveur de diagnostic : la page affiche le second voyant, le retire après son extinction et l'affiche à nouveau après son rallumage. Avec le nouveau serveur sur COM14, un téléphone a ouvert automatiquement le portail et affiché l'autre voyant. Les autres téléphones, l'expiration des annonces avec ce nouveau serveur, la portée et le comportement sous charge restent à tester. Le serveur asynchrone lit une copie protégée des données de découverte ; cela ne démontre pas à lui seul le respect d'échéances de tir.

Depuis un PC connecté au point d'accès du voyant COM14, le DNS captif, la page, les redirections des sondes et les réponses 404 ont été vérifiés. Treize requêtes de diagnostic sur au moins 12 secondes ont conservé l'autre voyant visible, sans débordement de file locale ; la durée HTTP maximale observée était de 1,443 s. Cet essai court et à faible charge ne mesure ni les pertes radio réelles ni la synchronisation des LED.

## Compilation et ressources web

Depuis la racine, compiler sans flasher :

```powershell
pio run -e esp32-c3-devkitc-02
```

PlatformIO exécute `tools/platformio_web.py`, qui utilise `tools/embed_web.py` pour générer les ressources dans le répertoire de build. Toute modification, création ou suppression dans `web/` est prise en compte à la compilation suivante, sauf le dossier source `web/new_web_migration/`, qui est explicitement exclu de l'embarquement. Le générateur utilise uniquement la bibliothèque standard Python, sans installation implicite ni minification. Il exige `index.html`, ignore les fichiers cachés et refuse les formats ou chemins non pris en charge ailleurs dans `web/` au lieu de les omettre silencieusement. Les types acceptés et l'exclusion sont définis dans `tools/embed_web.py`.

Tests du générateur :

```powershell
python -m unittest discover -s test\web -p "test_*.py" -v
```

Tests de la connexion navigateur, sans paquet Node externe ni matériel :

```powershell
node --test test\web\test_connection.cjs
```

Tests du journal et du réassemblage, avec un compilateur C++11 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror src\Web\CommandJournal.cpp src\Group\GroupProtocol.cpp test\web\test_web_protocol.cpp -o test_web.exe
.\test_web.exe
```

Essai WebSocket **sur deux voyants de test**, depuis le PC connecté au Wi-Fi du maître, initialement sans groupe :

```powershell
node test\web\check_device.cjs ws://192.168.4.1/ws AC:A7:04:96:16:C0
```

Cet essai commande réellement le vert des deux cartes ; remplacer la MAC par celle du membre. Il vérifie les doublons, les conflits, les résultats propres à deux clients, la récupération après coupure, l'éviction du journal, les trames invalides et les délais de heartbeat. Il termine normalement par OFF et libération avant les tests de protocole. En cas d'échec, il ferme ses connexions, **sans garantir l'extinction ou la libération** : vérifier l'état et les confirmations avant de reprendre.

Le moteur calcule les phases à partir d'une heure de départ et d'échéances absolues. Le calcul d'horloge estime le décalage entre deux voyants à partir d'un échange de quatre timestamps ; un faible temps aller-retour ne garantit pas à lui seul la précision de l'estimation. L'échange ESP-NOW est déclenché périodiquement par l'application et la qualité nécessite au moins trois mesures. La préparation vérifie cette qualité avant d'envoyer une configuration ; elle n'ordonne pas encore de départ. Les tests simulent des retards et le bouclage, mais ne démontrent ni la précision radio ni la précision physique des LED.

Les [prototypes de transport](experiments/transport_probe/README.md) compilent séparément et ont communiqué lors d'un premier essai à courte distance. Des essais plus complets restent nécessaires ; ils ne remplacent pas le firmware fonctionnel historique.

Les tests peuvent être compilés avec un compilateur C++11 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp src\Game\Disciplines.cpp src\Sync\ClockSync.cpp test\series\test_series.cpp -o test_series.exe
.\test_series.exe
```

Tests du protocole de groupe, sans ESP32 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror src\Group\GroupController.cpp src\Group\GroupProtocol.cpp src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp src\Sync\ClockSync.cpp test\group\test_group.cpp -o test_group.exe
.\test_group.exe
```

Les tests simulent notamment une concurrence entre maîtres, la perte d'accusés, une extinction non confirmée, les limites du groupe, un redémarrage, la préparation/annulation de série et des échanges d'horloge avec offset, dispersion, fraîcheur et réponse tardive. Ils ne remplacent pas un essai sur les cartes.

Sur les deux ESP32-C3 COM14/COM15, l'identification distante, la création du groupe, l'appairage, le vert allumé/éteint et la libération ont obtenu leurs confirmations applicatives, sans débordement de file locale observé. Le parcours WebSocket création/appairage/test/libération a aussi été effectué dans le navigateur directement sur le voyant, sans requête de polling. Une suppression des pings applicatifs a désactivé les commandes et déclenché la reconnexion, sans modifier la consigne du groupe.

Les essais matériels WebSocket ont aussi vérifié un doublon avec le même `requestId`, un conflit refusé, la conservation du reçu malgré un autre client et une navigation, la coupure pendant un appairage, l'éviction d'un reçu sans rejeu et les fermetures 1008/1009/1003 pour message malformé/trop grand/binaire. Une session sans heartbeat applicatif a été fermée après environ dix secondes. Quatre clients ont reçu un état complet ; le cinquième a été fermé avec 1013. Un client envoyant une rafale de 500 pings a été fermé avec 1013, tandis qu'un autre client et le diagnostic HTTP répondaient encore, sans débordement de la file radio observé. Cela ne constitue pas un essai d'endurance avec des clients à lecture lente.

Le membre a été maintenu dans le bootloader, sans modifier sa flash : OFF a confirmé uniquement le maître, avec le membre explicitement NON CONFIRMÉ après trois secondes ; une commande concurrente a été refusée et son réessai identique est resté refusé. Au redémarrage du membre, l'ancienne appartenance n'était plus joignable, ON était bloqué, et une libération/réassociation explicite a permis de reprendre les tests. Un redémarrage réel du maître a invalidé les anciens reçus et ordres, sans recréer de groupe. Le membre a quitté l'ancien groupe après le bail de deux minutes, malgré les nouvelles annonces du maître redémarré. Ces essais ne mesurent ni la portée à 25 m ni les LED optiquement. Ils se sont terminés avec les deux voyants libres, sans consigne verte active.

### Suite : séries synchronisées

`SeriesSession` fournit le cycle local portable. Le contrôleur expose `series-start` après la préparation et la vérification des horloges ; il programme un départ à +3 s et convertit l'échéance pour chaque membre à partir de son offset. Les confirmations radio sont attendues pendant ce délai ; en cas de réponse négative ou manquante, un rollback par annulation est tenté. `series-skip-reload` exige que tous les membres soient joignables avant de changer le calendrier ; toute confirmation manquante crée un état incertain. `series-stop` arrête les membres joignables, les passe au rouge et retente un Stop non confirmé à leur retour ; le redémarrage de la séance reste bloqué jusqu'à confirmation complète. Recommencer transmet une nouvelle préparation avec la configuration précédente mais ne lance pas la partie. Les seuils, délais et transitions n'ont pas été validés physiquement.

## Ancien firmware

Le firmware de référence conserve ses sources, ses pages web, ses outils et sa propre configuration dans `legacy/`. Cette copie exclut les caches, l'environnement virtuel, le dépôt Git et les réglages VS Code locaux. L'ancienne copie, dont le brochage LED diffère du PCB testé, reste dans `legacy_original/`.

Le firmware de référence surveille la batterie et peut se mettre en veille si son entrée de mesure n'est pas raccordée. Avant tout flash, vérifier l'alimentation, le câblage et le port choisi. Pour le compiler sans le flasher depuis la racine avec PlatformIO :

```powershell
pio run --project-dir legacy -e esp32-c3-devkitc-02
```

Cette commande compile le firmware de référence, pas la nouvelle version. ESP-NOW est retenu pour la suite de la refonte ; sa portée, sa fiabilité et sa coexistence avec une interface active restent à valider sur matériel.
