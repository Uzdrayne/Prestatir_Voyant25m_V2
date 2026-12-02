# Comparaison des transports radio

Ce programme est un **outil de diagnostic**, séparé du futur firmware. Il met les GPIO 5 (rouge) et 6 (vert) à zéro au démarrage pour éteindre les LED, ne lance aucune série et ne doit pas être utilisé pour le tir.

Il compare des échanges courts avec confirmation applicative :

- ESP-NOW : chaque voyant crée son propre point d'accès ; les nœuds annoncent leur présence et le maître leur envoie des pings individuels.
- TCP brut : le maître crée un point d'accès ; les nœuds s'y connectent tout en créant leur propre point d'accès.

Dans les deux cas, le maître envoie au plus un ping en attente par nœud. Le nœud renvoie un accusé ; un envoi accepté par la bibliothèque n'est pas compté comme une confirmation. Le délai limite est d'une seconde. Les envois ont lieu au plus toutes les 250 ms par nœud.

**Limites :** ce test ne réalise pas l'interface web, l'association utilisateur, le transfert d'un voyant, une série de tir ou une synchronisation des LED. Il n'utilise pas WebSocket mais TCP brut. Les mesures d'aller-retour ne démontrent pas le respect des 100 ms entre LED. Les réseaux créés sont ouverts et les messages ne sont pas authentifiés : utiliser ces firmwares uniquement pour des essais, jamais comme solution de production.

## Préparation

Il faut au minimum deux voyants ESP32-C3 et un moyen de les flasher. Le voyant maître doit être relié au PC pendant la mesure pour lire son moniteur série à 115200 bauds. Ces prototypes ne surveillent pas la batterie : utiliser une alimentation adaptée et surveillée, sans compter sur eux pour empêcher une décharge excessive.

Flasher un prototype remplace le firmware présent sur le voyant. Le firmware de référence est conservé dans `legacy/` ; il surveille la batterie et peut se mettre en veille si son entrée de mesure n'est pas raccordée. Vérifier l'alimentation et le câblage avant de le reflasher. Aucun flash n'est lancé automatiquement par la compilation.

Depuis PowerShell à la racine du projet :

```powershell
$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\platformio.exe'
& $pio device list
```

Les commandes suivantes utilisent `COM4` uniquement comme exemple : remplacer par le port du voyant effectivement connecté. Ne pas flasher tant que l'identité et le port du voyant ne sont pas vérifiés.

## Essai ESP-NOW, groupe A

1. Connecter un voyant qui servira de nœud et le flasher :

   ```powershell
   & $pio run --project-dir .\experiments\transport_probe -e now-node-a -t upload --upload-port COM4
   ```

2. Alimenter ce nœud, puis connecter le voyant qui servira de maître et le flasher :

   ```powershell
   & $pio run --project-dir .\experiments\transport_probe -e now-master-a -t upload --upload-port COM4
   ```

3. Ouvrir le moniteur série du maître, en adaptant son port :

   ```powershell
   & $pio device monitor --port COM4 --baud 115200
   ```

Le maître annonce `Peer ... discovered` puis affiche les compteurs toutes les dix secondes. Laisser tourner plusieurs minutes et sauvegarder le journal avec les conditions de l'essai. Ajouter d'autres nœuds avec le même environnement `now-node-a` pour tester un groupe plus grand.

## Essai TCP, groupe A

Reprendre les mêmes étapes, sur les mêmes voyants et dans les mêmes conditions, avec :

- `tcp-node-a` pour chaque nœud ;
- `tcp-master-a` pour le maître.

Le nœud rejoint automatiquement le réseau ouvert `Probe-TCP-A`. Si la liaison TCP est interrompue, les compteurs de la connexion terminée sont affichés, puis une nouvelle connexion repart avec de nouveaux compteurs.

## Deux groupes simultanés

Les environnements `now-master-b`, `now-node-b`, `tcp-master-b` et `tcp-node-b` permettent un second groupe. Ne lancer qu'un maître par groupe et par technologie. Pour comparer équitablement, utiliser la même disposition et le même nombre de voyants à chaque essai. Les groupes utilisent le même canal radio ; ils restent susceptibles de se gêner par congestion même si les messages de groupe différent sont ignorés.

Pour ESP-NOW, `Other-group packets ignored` indique le nombre de messages d'autres groupes rejetés. Il ne s'agit pas d'une protection contre une personne malveillante.

## Lecture des compteurs

- `sent` : pings acceptés pour envoi par le transport.
- `ack` : réponses applicatives reçues avant le délai limite.
- `timeout` : pings dont la réponse n'a pas été confirmée en une seconde, y compris une connexion TCP perdue avec un ping en attente.
- `late` : réponses arrivées après expiration ou ne correspondant plus au ping attendu.
- `send_errors` : envois rejetés immédiatement ; ils ne sont pas inclus dans `sent`.
- `rtt_last` et `rtt_max` : dernier et maximum des allers-retours confirmés, en millisecondes.
- `pending` : ping en attente au moment de l'affichage.
- `Queue drops` : événements ESP-NOW que la file locale n'a pas pu recevoir. Ils sont comptés séparément et faussent potentiellement les résultats.
- `ESP-NOW callbacks` : réceptions, trames de taille invalide et retours d'envoi de la couche radio. Un retour `sent_ok` ne prouve pas qu'un autre voyant a reçu le message.
- `Wi-Fi station status` et `Wi-Fi channel` : état et canal radio, utiles au diagnostic de connexion.
- `Wi-Fi TX power` : puissance d'émission maximale configurée, en quarts de dBm.
- `AP clients` : nombre d'appareils associés au point d'accès du maître ; en TCP il comprend aussi les nœuds Wi-Fi.

### Premier essai sur matériel

Avec deux voyants à environ 30–50 cm, alimentés au banc, les prototypes n'ont d'abord pas établi de liaison. Après changement des antennes et redémarrage, les deux transports ont communiqué :

| Transport | Intervalle entre relevés | Pings confirmés | Délais dépassés | RTT maximal indiqué au dernier relevé |
|---|---:|---:|---:|---:|
| TCP brut | 50 s | 200 sur 200 | 0 | 30 ms |
| ESP-NOW | 60 s | 240 sur 240 | 0 | 24 ms |

Les maxima sont cumulés depuis le début de la connexion ou du programme, pas seulement sur l'intervalle entre les relevés. Aucun événement ESP-NOW n'a été perdu dans la file locale durant l'essai. Ces mesures courtes à faible distance ne suffisent pas à choisir un protocole ni à établir la cause de l'échec initial ; elles ne mesurent pas la synchronisation des LED.

Après déplacement d'un voyant à environ 2 m :

| Transport | Intervalle entre relevés | Pings confirmés | Délais dépassés | RTT maximal cumulé |
|---|---:|---:|---:|---:|
| TCP brut | 60 s | 240 sur 240 | 0 | 107 ms |
| ESP-NOW | 50 s | 200 sur 200 | 0 | 31 ms |

Le maximum TCP était déjà présent au premier relevé : il peut donc précéder l'intervalle observé. Un RTT de 107 ms ne démontre ni le respect ni le dépassement de l'objectif de 100 ms entre LED.

Avec le téléphone connecté au point d'accès TCP du maître à environ 2 m, deux clients Wi-Fi étaient présents et 200 pings sur 200 ont été confirmés entre deux relevés espacés de 50 s, sans délai dépassé ; le RTT maximal cumulé indiqué était de 101 ms. Avant cet intervalle, une interruption de liaison a été observée et le nœud a été redémarré ; sa cause n'est pas établie.

Avec le téléphone connecté au point d'accès ESP-NOW du maître à environ 2 m, un client Wi-Fi était présent et 240 pings sur 240 ont été confirmés entre deux relevés espacés de 60 s, sans délai dépassé ; le RTT maximal cumulé indiqué était de 39 ms. Le téléphone n'a pas simulé le trafic d'une interface web.

Une série de mesures doit noter la technologie, les numéros de voyants, la durée, la distance entre voyants, les obstacles, la présence d'un téléphone connecté et les compteurs de chaque maître. Tester ensuite la portée, plusieurs nœuds, deux groupes et une coupure volontaire. Le téléphone peut rejoindre le point d'accès du maître, mais le prototype ne sert aucune page web et ne simule pas encore le trafic d'une interface réelle.
