# Prestatir Voyant 25 m

Ce projet est en cours de refonte. Les besoins et le plan de travail sont décrits dans le [cahier des charges](Docs/00_Cahier_des_charges_refonte.md).

**Pour reprendre le projet : consulter le [suivi d'avancement et des tests](Docs/01_SUIVI_AVANCEMENT.md)** (état implémenté, résultats, limites et prochaines étapes).

**Développement Android et iOS :** [référence HTTP et WebSocket v1](Docs/07_API_WEB_WEBSOCKET_V1.md) — requêtes JSON, groupes, séries, réglages, confirmations et reconnexion.

**[Mises à jour Wi-Fi, version et signature](Docs/09_MISE_A_JOUR_OTA.md)** : chaque compilation exporte un fichier signé dans `firmware/<profil>/`. Avant un premier build sur un autre poste, restaurer la clé de signature hors dépôt.

**Compilation locale :** placer [Prestatir_Network](../Prestatir_Network/README.md) avec le lot 2.4 ESP-NOW à côté de ce dépôt. PlatformIO utilise directement ses sources via `symlink://../Prestatir_Network` ; la révision initiale `df641c4` ne suffit pas.

## Organisation

- `legacy/` : copie du firmware de référence le plus récent, avec ses pages web et ses outils.
- `legacy_original/` : ancienne copie de référence, conservée pour ne pas perdre son contenu.
- `src/App/` et `src/main.cpp` : initialisation et orchestration du prototype.
- `src/Game/`, `src/Hardware/` : moteur et cycle local de session de série, commande des LED. Horloges et échéances : [Prestatir Network](../Prestatir_Network/src/Sync/).
- [GroupRadio](../Prestatir_Network/src/Radio/GroupRadio.h) : pilote ESP-NOW du socle, instancié dans [Application](src/App/Application.h) avec le [profil du voyant](src/App/ProductConfig.h).
- [Voyant](src/Voyant/) : commandes des LED, séries, luminosité, décisions liées à la batterie et récupération. Le [socle PNX](../Prestatir_Network/src/Group/GroupEndpoint.h) assure les échanges communs du groupe.
- `src/Web/` : ressources HTTP, diagnostic, portail DNS captif et commandes du voyant. Le [transport WebSocket v1](../Prestatir_Network/src/WebSocket/) et les reçus sont dans le socle.
- `test/series/` : tests du moteur de série exécutables sur ordinateur.
- `test/group/` : tests du protocole avec radio simulée, pertes et redémarrages.
- `test/settings/` : tests du nom et de la luminosité du voyant.
- `test/web/` : tests du générateur, du journal de commandes, de la liaison et des pages navigateur.
- `experiments/transport_probe/` : firmwares de diagnostic pour comparer ESP-NOW et TCP.
- `web/` : ressources web intégrées automatiquement au firmware par PlatformIO.
  Les textes sont précompressés en gzip si cela réduit leur taille. La compilation versionne les liens absolus HTML vers les scripts et styles, et les URL CSS des polices, sous `/_v/<empreinte>/<chemin>`. Seules ces URL exactes sont immuables pendant un an. Les pages et chemins d'origine sont revalidés par ETag (`no-cache`), les API restent en `no-store`.
- `tools/` : générateur des ressources et intégration à PlatformIO.
- `platformio.ini` : configuration et dépendances du firmware.

### Interface web

- `web/index.html` et `web/devices.js` : page « Mon groupe » (voyants numérotés, incident de liaison, voyants à proximité).
- `web/styles.css` : système visuel commun (Barlow Condensed embarquée dans `web/fonts/`, licence OFL dans `Docs/OFL_BarlowCondensed.txt`).
- [Client WebSocket commun](../Prestatir_Network/web-control/connection.js) : heartbeat, reconnexion et récupération des reçus. `web/common.js` adapte les commandes et les réglages du voyant.
- `web/common.js` : validation des états, nommage des voyants (Maître, Voyant 2…), batterie et accès aux commandes.
- `web/session.html` et `web/session.js` : choix de discipline, réglages personnalisés et préparation confirmée.
- `web/game.html` et `web/game.js` : écrans plein couleur (rechargement, rouge, vert, terminé), liaison perdue, arrêt non confirmé, Passer, Stop et Recommencer.
- `web/settings.html` et `web/settings.js` : nom, luminosités avec aperçu et accès à la mise à jour locale.
- [Page OTA commune](../Prestatir_Network/web-ota/ota.html) : sélection du paquet PTOTA002, progression et contrôle après redémarrage.

L'ancienne interface est conservée dans `legacy/web_v7/` (référence de fonctionnement, non embarquée). Les maquettes d'origine sont dans `web/new_web_migration/`.

**Réglages du voyant.** Le nom (20 caractères) et les luminosités rouge/vert (10 à 100 %) sont enregistrés dans la mémoire persistante (NVS) **du voyant maître uniquement**. À chaque préparation de série, le maître transmet ses luminosités aux voyants du groupe (`series.prepare`) ; un suiveur les applique mais ne les enregistre **jamais** : elles restent en RAM et sont oubliées quand il quitte le groupe. L'aperçu en direct n'agit que sur le maître : cocher le carré rouge et/ou vert allume ces couleurs à la luminosité de leur curseur, tant que la page reste ouverte et la case cochée (la page rafraîchit l'aperçu chaque seconde ; le voyant l'éteint de lui-même 3 s après la dernière trame) ; les suiveurs prennent la nouvelle valeur à la préparation suivante. Les réglages sont refusés pendant une série préparée ou en cours. Rien de tout cela n'est encore validé sur matériel.

L'interface reprend le principe des cartes de `Prestatir_Server`, sans ses dépendances au centralisateur. Les voyants sont nommés selon leur rang (Maître, Voyant 2, Voyant 3…) et identifiés par les six derniers caractères de leur MAC ; seul le nom du voyant qui héberge la page est connu. Le compteur concerne uniquement les autres voyants libres et compatibles détectés, sans inclure le voyant qui héberge la page. La disponibilité annoncée reste indicative : l'appairage peut être refusé par le voyant. En cas de perte de connexion, la liste est retirée plutôt que présentée comme actuelle, et la page de jeu affiche l'écran « Liaison perdue » avec le dernier état connu, sans compte à rebours extrapolé. Un groupe est créé automatiquement lorsque la connexion radio est prête. Les fichiers CSS, JavaScript et polices sont intégrés comme le HTML lors de la compilation ; aucun accès Internet n'est nécessaire.

Le nouveau firmware reste un **prototype incomplet**. Le départ synchronisé est accessible et le moteur pilote les LED, mais leur précision lumineuse n'est pas mesurée. La surveillance batterie est implémentée, désactivée sur les profils USB et non validée électriquement ; les règles définitives de libération restent à terminer. Ne pas l'utiliser pour une séance de tir ni compter sur lui pour empêcher une décharge excessive. La luminosité d'attente (rouge et vert) est provisoirement fixée à 5 sur 255 et doit être validée sur le matériel.

Chaque voyant crée un réseau Wi-Fi ouvert `Prestatir-test-...` sur le canal 1. S'y connecter puis ouvrir `http://192.168.4.1/`. Les annonces et commandes ne sont pas authentifiées ; le réseau ouvert et ce prototype sont réservés aux essais. Ne pas y utiliser de services sensibles. HTTP sert les ressources et le diagnostic ; WebSocket transporte les commandes et les états, sans polling.

### Identification, groupe et séance

1. Mettre **tous les voyants à jour** avec ce firmware. Un ancien firmware de découverte est encore visible, mais marqué « Mise à jour requise » et non commandable.
2. « Identifier » fait clignoter uniquement le vert pendant deux secondes, puis restaure la consigne précédente.
3. Le groupe est créé automatiquement sur le voyant choisi comme maître ; appairer jusqu'à quatre autres voyants depuis « À proximité ». L'association est exclusive et temporaire. Un voyant associé refuse les commandes de son navigateur local et celles d'un autre maître.
4. Attendre la confirmation de l'appairage, de la liaison et de la synchronisation pour chaque membre. Le bouton « Choisir une discipline » en bas de la page du groupe devient alors disponible.
5. Choisir un préréglage ou personnaliser les durées sur la page « Séance », puis confirmer la préparation. Les confirmations sont détaillées par voyant ; cette action ne démarre ni la partie ni le rechargement. Elles sont attendues au plus 10 s, mais si tous les voyants répondent OK avant, la page « Jeu » s'ouvre immédiatement.
6. Sur la page « Jeu », vérifier que la partie est en attente puis appuyer sur « Lancer la partie », sans confirmation supplémentaire. Le maître vérifie à nouveau les liaisons et horloges ; le départ est programmé 500 ms plus tard. Le rechargement (60 s par défaut) ne commence qu'à cette échéance. Ouvrir la page ou préparer la discipline ne lance jamais le compte à rebours.
7. Après la fin de la séance, choisir Recommencer pour re-préparer la même discipline sans départ automatique, ou libérer un membre/le groupe pour revenir à l'attente. Après un Stop non confirmé, Recommencer est bloqué. Si le membre revient sans redémarrage, attendre la confirmation du Stop ou le retenter. S'il a redémarré, vérifier physiquement tous les voyants puis utiliser **Récupérer le groupe** sur la page Jeu et confirmer.

La récupération conserve le maître et les membres sélectionnés. Elle exige que tous les membres soient récemment annoncés, compatibles et libres ou encore dans ce groupe ; un voyant absent ou pris par un autre groupe bloque son admission. Elle arrête immédiatement la séance locale et les membres encore appairés, réappaire ceux dont l'appartenance doit être rétablie, puis exige une confirmation d'arrêt de chacun avec une nouvelle séquence distincte des ACK d'appairage. L'ancien Stop n'est pas présenté comme confirmé. En cas de refus, de timeout ou de nouveau redémarrage détecté, l'incertitude est conservée et la reprise reste bloquée ; Stop reste disponible après la fin de la tentative. Si la récupération n'est pas admise, elle ne modifie pas la série : utiliser Stop si nécessaire.

Après récupération réussie, les anciennes mesures d'horloge sont invalidées et de nouveaux échanges reprennent. Attendre les horloges prêtes, puis préparer à nouveau la partie et cliquer explicitement sur Lancer. **Aucune reprise de la séance interrompue, préparation ou relance automatique.** Cette récupération est immédiate, contrairement aux actions normales à +500 ms. Selon l'état précédent, le voyant revient à l'attente ou termine en rouge ; un voyant redémarré est initialement en attente. Un ACK est une confirmation logicielle, pas un contrôle physique des LED.

Le maître actualise les mesures d'horloge toutes les 500 ms et l'interface indique si chaque membre a une mesure récente (au moins trois échantillons, âge maximal 2 s, RTT maximal 20 ms, incertitude maximale 8 ms). Ces seuils sont provisoires et non validés sur carte. La préparation est refusée si l'appartenance, la liaison ou l'horloge d'un membre n'est pas prête ; une préparation échouée déclenche l'annulation des préparations confirmées ou incertaines. La préparation passe à l'état confirmé dès que tous les voyants ont répondu, sans attendre la limite de 10 s. Le rechargement ne commence qu'après l'ordre distinct de départ ; son temps n'est pas utilisé pour attendre des confirmations.

`series-start`, `series-skip-reload` et le Stop utilisateur programment une échéance commune à +500 ms, traduite dans l'horloge de chaque membre. Le départ exige une préparation confirmée ; les trois actions exigent liaisons et horloges qualifiées. **Passer** exige aussi plus de 500 ms de rechargement restant. Les ACK confirment la programmation, pas la commutation physique ; les contrôles restent occupés jusqu'à l'échéance. Une seule retransmission ciblée est faite à +100 ms ; un refus ou une confirmation manquante à +250 ms déclenche une récupération immédiate sur toutes les cibles. Cette récupération annule vers l'attente si possible, sinon termine en rouge, sans relancer automatiquement. Si Stop ne peut pas être programmé, l'erreur est signalée et cette récupération est tentée immédiatement. Un arrêt non confirmé bloque une nouvelle préparation, mais laisse Stop disponible et est retenté au retour du membre. **Recommencer** prépare la même discipline et attend un nouveau départ. Le protocole ne garantit pas une annulation atomique sous perte radio ; vérifier physiquement les voyants non confirmés. Voir le [plan et les limites](Docs/03_PLAN_SYNCHRONISATION_500MS.md).

Le parcours matériel à effectuer après flash, avec les cas qui attendent le départ synchronisé, est décrit dans [Docs/TESTS_MATERIEL.md](Docs/TESTS_MATERIEL.md).

Les groupes utilisent [PNX v1 / MessagePack](../Prestatir_Network/src/Protocol/GroupPacket.h) sur ESP-NOW (250 octets maximum, en-tête compris). **Mettre à jour tous les voyants ensemble** : les trames PV2G v3 à v9 sont rejetées, même pour la liste des appareils à associer. Le nom complet est transmis séparément en une annonce [PND v2](../Prestatir_Network/src/Discovery/Announcement.h). Il ne sert qu'à l'affichage : les voyants restent identifiés par leur adresse MAC. La puissance maximale Wi-Fi demandée est de 17 dBm.

La trame `SeriesPrepare` porte les luminosités rouge/vert du maître (octets 47 et 48). Les membres refusent une action programmée reçue avec moins de 50 ms de marge. Les autres commandes gardent leurs délais existants. Chaque ordre porte un numéro, le groupe et un identifiant de démarrage du destinataire ; les doublons ne déplacent pas l'échéance et ne réappliquent pas l'action. La récupération utilise un ordre immédiat `SeriesAbort` avec une nouvelle barrière de séquence. Les annonces expirent après dix secondes. Sans annonce ou commande valide du maître pendant deux minutes, un membre quitte le groupe après la fin de sa série programmée ou en cours et retrouve l'attente. Le maître ne libère pas automatiquement son groupe à la déconnexion du téléphone.

Ce premier groupe est limité aux essais : la demande de libération à un autre utilisateur, la phase rouge de cinq secondes à la libération et la séquence finale de libération restent à implémenter. Le bail est désormais différé jusqu'à la fin d'une série, notamment si le maître s'éteint sur batterie faible. Les échanges logiciels sur deux cartes ne valident pas la précision physique des LED. Les règles définitives de tir du cahier des charges restent à valider.

Les callbacks WebSocket placent les événements dans une file bornée ; seule la boucle applicative interprète les commandes et modifie le groupe et les consignes LED. `GET /api/status` reste disponible pour le diagnostic manuel. L'ancienne route `POST /api/action` répond 405 `use-websocket`.

### Batterie LiPo 1S

Le [moniteur commun](../Prestatir_Network/Docs/Utilisation/03_Modules_et_suite.md#batterie-lipo-1s) gère l’acquisition et la décision de veille. Une lecture ADC nulle invalide la mesure comme une tension reconstruite supérieure à 4,4 V : il faut à nouveau 25 mesures valides. Les alertes LED et la préparation à la veille restent dans le voyant.

Le PCB final utilise un **ESP32-C3-WROOM-02U (4 Mo)** avec le profil `c3-pcb`. [Première recette sur PCB](Docs/01_SUIVI_AVANCEMENT.md) : mesure et diffusion vérifiées, pas la calibration ni la protection électrique.

Le câblage retenu est celui du legacy : **GPIO 3, diviseur par 2, LiPo 1S à 4,2 V maximum**. Ne jamais raccorder directement la LiPo à l'ADC. Vérifier la tension au multimètre et le diviseur avant d'activer le profil batterie.

- `c3-test` définit `PRESTATIR_BATTERY_ENABLED=0` : aucune lecture ADC ni extinction automatique. L'interface affiche **Batterie non mesurée**, pas 0 %. On ne peut pas détecter sûrement une batterie absente à partir d'une entrée flottante.
- `c3-pcb` définit `PRESTATIR_BATTERY_ENABLED=1`. Il lit `analogReadMilliVolts(GPIO3)` toutes les 200 ms, multiplie par deux, puis moyenne 25 échantillons. La première mesure filtrée prend environ cinq secondes. Les nouvelles préparations/départs et Passer sont bloqués pendant l'initialisation, une tension basse, une mesure invalide ou l'extinction ; Stop reste disponible.
- Une tension **strictement inférieure à 3 500 mV pendant cinq secondes après filtrage** déclenche une protection locale irréversible jusqu'au redémarrage : arrêt de la série locale, trois clignotements rouges de 300 ms ON / 300 ms OFF à 50/255, puis 500 ms éteint et sommeil profond sans réveil programmé. Aucun `delay()` dans cette séquence : radio et interface continuent jusqu'à la veille.
- **Les autres voyants ne reçoivent pas de Stop automatique et poursuivent leur série.** Si le maître s'éteint, son Wi-Fi disparaît ; les membres peuvent terminer même au-delà du bail de deux minutes. Le rouge de cinq secondes avant libération reste à ajouter.
- Le pourcentage utilise une interpolation non linéaire indicative : par exemple 3,5 V → environ 5 %, 3,7 V → 20 %, 3,8 V → 50 %, 4,2 V → 100 %. Ce n'est pas une jauge calibrée : charge des LED, température, chimie et vieillissement modifient la correspondance. Le seuil d'arrêt est indépendant du pourcentage et ne signifie donc pas « batterie à 0 % ». La courbe doit être ajustée à la batterie réelle.

Chaque voyant diffuse tension, pourcentage estimé et état dans ses annonces ESP-NOW existantes, une fois par seconde, avec annonce anticipée lors d'un changement d'état. Le maître les reçoit pour **ses membres et les voisins libres ou occupés**, sans interrogations supplémentaires. Une annonce n'est pas acquittée : la réception de l'avertissement avant extinction n'est pas garantie.

Le JSON HTTP/WebSocket ajoute `battery` à la racine, dans `members[]` et `devices[]` :

```json
{"state":"normal","millivolts":3800,"percent":50,"ageMs":0}
```

États : `disabled`, `measuring`, `normal`, `low`, `shutdown`, `fault`. Pour un état non mesuré, `millivolts` et `percent` sont `null`. L'objet entier est `null` si l'information distante est inconnue, incompatible ou ne correspond pas au démarrage du membre. `ageMs` est l'âge de l'annonce au moment de publier le statut (0 pour le voyant local) ; à partir de trois secondes sans annonce, les informations distantes sont signalées périmées, pas effacées comme si la batterie était vide. Les alertes batterie sont distinctes des confirmations de commandes et ne prétendent pas que le groupe entier est arrêté.

Le bandeau commun affiche la batterie locale et les défauts des membres ; la page Groupe présente aussi les valeurs sur les cartes des membres et voisins, et la page Jeu dans sa liste des voyants.

**Validation électrique encore nécessaire.** Un ADC hors plage 1S (> 4,4 V après diviseur) signale une mesure invalide et bloque une nouvelle série ; il ne prouve pas l'état réel de la cellule. Le sommeil profond n'est pas une coupure physique : régulateur, diviseur et autres composants peuvent encore consommer. Conserver une protection électrique de batterie indépendante. Voir les [essais batterie](Docs/TESTS_MATERIEL.md#m-14--batterie-lipo-1s).

Test portable du filtrage, de la courbe, du seuil, des délais et des clignotements :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror -I..\Prestatir_Network\src -Itest\battery\fakes ..\Prestatir_Network\src\Battery\BatteryMonitor.cpp ..\Prestatir_Network\src\Battery\BatteryAdc.cpp test\battery\test_battery.cpp -o test_battery.exe
.\test_battery.exe
```

La méthode tension seule et ses limites sont expliquées par [Texas Instruments](https://www.ti.com/document-viewer/lit/html/SSZT786). La table indicative du firmware n'est pas une courbe constructeur issue de cette référence.

### Liaison WebSocket

Le point d'entrée est `/ws`, avec des messages JSON versionnés `v: 1` :

- Le navigateur envoie `hello` avec `client` (16 chiffres hexadécimaux), `seq` (dernier numéro émis), et `pending: null` ou `{bootId, seq}`. Le serveur répond par `welcome` avec `bootId`, puis un état complet `state` contenant `revision` et `status` (même structure que le diagnostic HTTP).
- Une commande est `{v:1,type:"command",bootId,seq,action,mac?,config?}`. Les actions incluent `create`, `pair`, `unpair`, `identify`, `green-on`, `green-off`, `dissolve`, `series-prepare`, `series-start`, `series-skip-reload`, `series-stop` et `series-recover`. La MAC est requise pour identifier, appairer ou libérer un voyant ; `series-prepare` requiert `config:{reloadMs,redMs,greenMs,repetitions}`. `series-start`, `series-skip-reload`, `series-stop` et `series-recover` agissent sur la séance courante ou sa récupération et ne prennent pas de configuration.
- `status.series.recoveryAvailable` indique l'admissibilité actuelle d'une récupération explicite, recalculée côté serveur au traitement. `operation.recoveryPairing` distingue sa première phase d'arrêt/réappairage de la confirmation finale d'arrêt. Le reçu de récupération est journalisé comme les autres commandes ; une reconnexion ne le réexécute pas.
- Un reçu `command` contient `bootId`, `seq`, `requestId`, `phase` et `error`. `accepted` signifie seulement admis dans la file. `completed` inclut `operation` avec le résultat et les confirmations individuelles ; il ne signifie pas nécessairement réussite. `rejected` signale notamment `busy` ou `radio-unavailable`, avec `requestId: 0`.
- Un doublon identique retrouve son reçu, sans réexécution. Réutiliser un numéro avec un autre contenu produit `conflict`. Un ancien numéro produit `stale`. Une seule commande peut être en cours sur le voyant.
- Après reconnexion, `hello.pending` interroge le journal, **sans renvoyer l'ordre**. Un journal oublié répond `unknown` ; un démarrage différent répond `restarted`. Aucun de ces résultats ne prouve que l'ordre avait échoué. Les commandes d'un ancien démarrage sont refusées.

Le journal RAM conserve le dernier reçu de huit identités ; un reçu en cours n'est pas évincé. Quatre connexions simultanées sont admises. Les messages entrants sont limités à 384 octets, fragmentation comprise ; les clients invalides, silencieux ou dont les files saturent sont fermés explicitement. La file d'événements contient au plus 16 entrées et chaque connexion conserve au plus huit messages applicatifs en attente d'envoi. Les états sont poussés sur changement (vérification toutes les 50 ms), au moins chaque seconde ou toutes les 500 ms en série programmée ou active. Après trois secondes sans nouvelle révision, le navigateur invalide l'état et se reconnecte, même si les pongs arrivent.

Une trame `settings` en mode `save` exige `bootId`, `seq` non nul (séquence distincte des commandes), `revision` du brouillon, `name`, `red` et `green`. Seul le socket demandeur reçoit `settings-result` avec `bootId`, `seq` et `error` (`none` après écriture, `busy`, `stale`, `storage` ou motif de refus). Une coupure laisse le résultat non confirmé, sans renvoi automatique. Les aperçus restent sans reçu. Au premier enregistrement réussi, une clé NVS unique `settings-v1` remplace en lecture les trois clés historiques, laissées intactes. Un ancien firmware ne verra pas les réglages plus récents.

Le navigateur envoie un `ping` applicatif toutes les trois secondes et attend un `pong` portant le même identifiant et le même démarrage. Après neuf secondes sans pong, les états sont invalidés et les commandes désactivées. Le serveur ferme une session sans hello après cinq secondes, ou sans message applicatif valide après dix secondes. Les pings WebSocket natifs sont complémentaires, pas une preuve de disponibilité applicative. La reconnexion utilise un délai progressif de 0,5 à 8 secondes ; l'interface attend un état complet avant de réactiver les commandes. Une confirmation trop lente provoque aussi une interrogation du journal après reconnexion.

L'identité, le compteur, la demande en attente et le dernier reçu terminal sont conservés dans `sessionStorage` pour les navigations entre pages. Un reçu d'un autre navigateur ne remplace pas celui de l'onglet. Le stockage de session et WebSocket doivent être disponibles ; sinon une erreur est affichée et les commandes restent désactivées. Si un onglet dupliqué reprend la même identité, l'ancien cesse de se reconnecter plutôt que de reprendre la main en boucle. Le retour d'un onglet suspendu provoque une resynchronisation, jamais une commande matérielle. Une déconnexion du navigateur ne modifie pas la consigne des voyants.

Le serveur DNS répond avec l'adresse du voyant et des routes HTTP répondent aux sondes captives Android, iOS et Windows. L'ouverture automatique dépend du téléphone et de ses réglages ; si elle échoue ou si la fenêtre captive est limitée, saisir l'adresse ci-dessus dans un navigateur. Le portail ne fournit pas Internet et ne peut pas intercepter HTTPS. Les chemins inconnus, y compris les API inconnues, répondent 404. Si le DNS ne démarre pas, une erreur est affichée sur le port série et le serveur web n'est pas lancé.

Premier essai sur deux ESP32-C3 avec l'ancien serveur de diagnostic : la page affiche le second voyant, le retire après son extinction et l'affiche à nouveau après son rallumage. Avec le nouveau serveur sur COM14, un téléphone a ouvert automatiquement le portail et affiché l'autre voyant. Les autres téléphones, l'expiration des annonces avec ce nouveau serveur, la portée et le comportement sous charge restent à tester. Le serveur asynchrone lit une copie protégée des données de découverte ; cela ne démontre pas à lui seul le respect d'échéances de tir.

Depuis un PC connecté au point d'accès du voyant COM14, le DNS captif, la page, les redirections des sondes et les réponses 404 ont été vérifiés. Treize requêtes de diagnostic sur au moins 12 secondes ont conservé l'autre voyant visible, sans débordement de file locale ; la durée HTTP maximale observée était de 1,443 s. Cet essai court et à faible charge ne mesure ni les pertes radio réelles ni la synchronisation des LED.

## Compilation et ressources web

Depuis la racine, compiler sans flasher. `c3-test` est le profil par défaut. Le passage des anciens noms aux nouveaux profils [nécessite une installation USB](Docs/09_MISE_A_JOUR_OTA.md) sur chaque carte.

```powershell
pio run -e c3-test
pio run -e c3-pcb
```

`custom_network_web = web` active le [générateur de Prestatir Network](../Prestatir_Network/tools/embed_web.py) via le [script PlatformIO de la bibliothèque](../Prestatir_Network/tools/platformio_web.py). Le catalogue est généré dans le répertoire de compilation. Il ignore les fichiers cachés et `web/new_web_migration/`, refuse les chemins et formats non pris en charge et sert `web/index.html` (Groupe) à la racine. Sans accueil produit, la racine sert Infos.

Tests des générateurs web et OTA (Python PlatformIO avec `cryptography`) :

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -B -m unittest discover -s test\web -p "test_*.py" -v
```

Tests de la connexion et des pages navigateur, sans paquet Node externe ni matériel :

```powershell
node --test test\web\test_*.cjs ..\Prestatir_Network\test\web\test_*.cjs
```

Tests des réglages (nom, luminosité) :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror -I..\Prestatir_Network\src test\settings\test_settings.cpp -o test_settings.exe
.\test_settings.exe
g++ -std=c++11 -Wall -Wextra -Werror -I..\Prestatir_Network\src -Itest\settings\fakes src\App\SettingsStore.cpp test\settings\test_store.cpp -o test_store.exe
.\test_store.exe
```

### Diagnostic temporel sur deux C3 de banc

Pour instrumenter les deux profils, décommenter `-DPRESTATIR_TIMING_DIAGNOSTICS` dans `[env]` de [platformio.ini](platformio.ini), puis recompiler. Recommenter avant un export de livraison : l’identité OTA ne distingue pas les builds instrumentés. La cadence reste celle de référence (500 ms), sans la variante expérimentale de la [recette du 15 décembre](Docs/05_REVUE_FIABILITE_2026-12-15.md).

Les profils de diagnostic ajoutent `serverMs` aux états et reçus WebSocket, `receivedMs` à l'admission et `queued` aux reçus. Les compteurs de sondes sont échantillonnés à la qualification d'un membre, pas pour les commandes de gestion. Lors d'un refus de qualification, `operation.refusal` conserve le motif, la MAC et les statistiques disponibles, y compris après repli.

Sur **cartes de test libres uniquement**, même firmware diagnostic, PC connecté au maître, utiliser Node avec WebSocket natif. Remplacer les MAC par celles des cartes. Le premier scénario effectue 20 appairages/libérations ; les suivants pilotent réellement les LED sur 20 cycles rapides. Indiquer une à quatre MAC de membres séparées par des virgules, sans espace. Par défaut deux clients WebSocket sont ouverts sur le même PC ; `--single` en ouvre un seul. Vérifier `stateAck: true` dans les traces pour les essais de regroupement des états. Chaque sortie doit être un nouveau fichier. En cas d'échec le script s'arrête sans rejouer d'ordre : vérifier l'état des cartes et revenir explicitement au repos.

```powershell
node test\web\check_timing.cjs ws://192.168.4.1/ws <MAC_MAITRE> <MAC_MEMBRE> paires.jsonl --pairs
node test\web\check_timing.cjs ws://192.168.4.1/ws <MAC_MAITRE> <MAC_MEMBRE> cycles.jsonl
node test\web\check_timing.cjs ws://192.168.4.1/ws <MAC_MAITRE> "<MAC_1>,<MAC_2>" trois.jsonl --single
```

**Diagnostic et accès → Infos appareil et diagnostic réseau** ouvre `/info.html` dans un nouvel onglet. La page affiche la fiche locale, les compteurs depuis le démarrage et les horloges des membres. Utiliser **Actualiser** pour obtenir un nouvel instantané. La consultation n’envoie aucune commande. PlatformIO fusionne [les ressources communes](../Prestatir_Network/web/) avec celles du voyant avant versionnage et compression ; un doublon de chemin bloque la génération.

Contrôle HTTP en lecture seule depuis le PC connecté au voyant : `node test\web\check_http.cjs http://192.168.4.1 <MAC_MAITRE>`. Ajouter `--baseline` pour mesurer les cinq ressources Jeu sur un ancien firmware sans exiger la compression. Sans cette option, le contrôle compare aussi les ressources HTML/CSS/JS aux fichiers locaux, vérifie le repli brut et les réponses 304. Les profils de diagnostic exposent le tas libre, son minimum et le plus grand bloc disponible en en-têtes de `/api/status`.

Mesure WebSocket sans commande sur firmware diagnostic à jour : `node test\web\check_latency.cjs ws://192.168.4.1/ws <MAC_MAITRE>`. Le script acquitte les états et mesure 20 pings espacés de 250 ms après réponse. `dispatchMs` va du callback de réception de la dernière partie du ping à la construction du pong, avant envoi. `maxLoopGapMs` indique le plus grand intervalle entre entrées dans la mise à jour web depuis le ping précédent de ce client (depuis la connexion pour le premier). Ces mesures n'incluent pas toute la pile TCP.

Ajouter `--profile` au test de latence pour demander les compteurs au premier et au dernier ping. Les moyennes sont en µs par tour : `cleanupUsPerLoop` est inclus dans `updateUsPerLoop`. `publishUsPerLoop` est distinct ; `serializeUs` cumule les constructions de trames d’état sur la fenêtre. `stackFreeMin` est la marge minimale de pile en octets depuis le démarrage de la tâche. Les compteurs sont communs à tous les clients et réservés au firmware diagnostic.

Tests du journal et du réassemblage, avec un compilateur C++11 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror -I..\Prestatir_Network\src -I.pio\libdeps\c3-test\ArduinoJson\src ..\Prestatir_Network\src\Protocol\*.cpp ..\Prestatir_Network\src\WebSocket\TextFrame.cpp src\Voyant\VoyantProtocol.cpp test\web\test_web_protocol.cpp -o test_web.exe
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
g++ -std=c++11 -Wall -Wextra -Werror -I..\Prestatir_Network\src src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp src\Game\Disciplines.cpp ..\Prestatir_Network\src\Sync\ClockSync.cpp test\series\test_series.cpp -o test_series.exe
.\test_series.exe
```

Tests du protocole de groupe, sans ESP32 :

```powershell
g++ -std=c++11 -Wall -Wextra -Werror -I..\Prestatir_Network\src -I.pio\libdeps\c3-test\ArduinoJson\src ..\Prestatir_Network\src\Protocol\*.cpp src\Voyant\VoyantController.cpp src\Voyant\VoyantProtocol.cpp src\Game\SeriesEngine.cpp src\Game\SeriesSession.cpp ..\Prestatir_Network\src\Sync\ClockSync.cpp ..\Prestatir_Network\src\Sync\ClockExchange.cpp test\group\test_group.cpp -o test_group.exe
.\test_group.exe
```

Les tests simulent notamment une concurrence entre maîtres, la perte d'accusés, une extinction non confirmée, les limites du groupe, un redémarrage, la préparation/annulation de série et des échanges d'horloge avec offset, dispersion, fraîcheur et réponse tardive. Ils ne remplacent pas un essai sur les cartes.

Sur les deux ESP32-C3 COM14/COM15, l'identification distante, la création du groupe, l'appairage, le vert allumé/éteint et la libération ont obtenu leurs confirmations applicatives, sans débordement de file locale observé. Le parcours WebSocket création/appairage/test/libération a aussi été effectué dans le navigateur directement sur le voyant, sans requête de polling. Une suppression des pings applicatifs a désactivé les commandes et déclenché la reconnexion, sans modifier la consigne du groupe.

Les essais matériels WebSocket ont aussi vérifié un doublon avec le même `requestId`, un conflit refusé, la conservation du reçu malgré un autre client et une navigation, la coupure pendant un appairage, l'éviction d'un reçu sans rejeu et les fermetures 1008/1009/1003 pour message malformé/trop grand/binaire. Une session sans heartbeat applicatif a été fermée après environ dix secondes. Quatre clients ont reçu un état complet ; le cinquième a été fermé avec 1013. Un client envoyant une rafale de 500 pings a été fermé avec 1013, tandis qu'un autre client et le diagnostic HTTP répondaient encore, sans débordement de la file radio observé. Cela ne constitue pas un essai d'endurance avec des clients à lecture lente.

Le membre a été maintenu dans le bootloader, sans modifier sa flash : OFF a confirmé uniquement le maître, avec le membre explicitement NON CONFIRMÉ après trois secondes ; une commande concurrente a été refusée et son réessai identique est resté refusé. Au redémarrage du membre, l'ancienne appartenance n'était plus joignable, ON était bloqué, et une libération/réassociation explicite a permis de reprendre les tests. Un redémarrage réel du maître a invalidé les anciens reçus et ordres, sans recréer de groupe. Le membre a quitté l'ancien groupe après le bail de deux minutes, malgré les nouvelles annonces du maître redémarré. Ces essais ne mesurent ni la portée à 25 m ni les LED optiquement. Ils se sont terminés avec les deux voyants libres, sans consigne verte active.

### Suite : séries synchronisées

`SeriesSession` fournit le cycle local portable et les échéances différées de départ, Passer et Stop à +500 ms. Passer conserve l'origine temporelle programmée même si la boucle reprend en retard ; Stop invalide les actions en attente. La récupération et l'annulation d'une préparation restent immédiates. Recommencer transmet une nouvelle préparation avec la configuration précédente mais ne lance pas la partie. Les tests C++/web et la compilation ne démontrent pas les délais ni la simultanéité physique des LED.

## Ancien firmware

Le firmware de référence conserve ses sources, ses pages web, ses outils et sa propre configuration dans `legacy/`. Cette copie exclut les caches, l'environnement virtuel, le dépôt Git et les réglages VS Code locaux. L'ancienne copie, dont le brochage LED diffère du PCB testé, reste dans `legacy_original/`.

Le firmware de référence surveille la batterie et peut se mettre en veille si son entrée de mesure n'est pas raccordée. Avant tout flash, vérifier l'alimentation, le câblage et le port choisi. Pour le compiler sans le flasher depuis la racine avec PlatformIO :

```powershell
pio run --project-dir legacy -e esp32-c3-devkitc-02
```

Cette commande compile le firmware de référence, pas la nouvelle version. ESP-NOW est retenu pour la suite de la refonte ; sa portée, sa fiabilité et sa coexistence avec une interface active restent à valider sur matériel.
