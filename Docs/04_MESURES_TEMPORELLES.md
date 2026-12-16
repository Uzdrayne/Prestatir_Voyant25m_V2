# Mesures temporelles sur deux ESP32-C3

La première campagne porte sur le firmware historique v5. La campagne v6 à
500 ms, réalisée ensuite, est distinguée plus bas : ne pas mélanger les mesures.

La [recette autonome ultérieure](RAPPORT_RECETTE_AUTONOME_2026-12-04.md)
couvre les fins naturelles, les commandes dans le navigateur réel et les
incidents de connexion/membre. Elle utilise COM3 comme maître et le binaire
incluant le verrouillage du retour ; ses données restent séparées des
campagnes ci-dessous.

## Campagne initiale v5 du 4 décembre 2026

Ces chiffres proviennent des deux cartes physiques, pas d'une simulation.
Ils mesurent les échanges logiciels ESP-NOW et les confirmations de commandes.
**Ils ne mesurent pas la simultanéité des LED.**

### Conditions et version

- Maître : COM7, MAC `AC:EB:E6:4B:66:54`.
- Membre : COM3, MAC `E4:B3:23:C2:41:44`.
- Deux ESP32-C3, même firmware radio v5, environnement `esp32-c3-timing`.
- SHA-256 du binaire compilé :
  `ffd2668c09c8ef901f762e41ac990a3c0da9a47e59e50e595890b83f23c7d227`.
- Les deux écritures flash ont été vérifiées par esptool.
- Wi-Fi ouvert du maître, canal 1 ; PC connecté pendant la mesure et pilotage
  par WebSocket. Un seul appareil Wi-Fi autorisé par voyant.
- Distance et disposition physique entre cartes non mesurées. Le signal Windows
  de -70 dBm concerne PC-vers-point-d'accès, pas la liaison ESP-NOW entre cartes.
- Capture série simultanée COM3/COM7 à 115200, sans assertion DTR/RTS.
- Capture totale : environ 239 s, dont environ 150 s d'échanges de groupe
  enregistrés, de 09:42:40 à 09:45:10, heure locale UTC+1.
- Environ 60 s au repos après appairage, puis 20 cycles
  Préparer → Lancer → attendre le rechargement → Passer → Stop.
- Configuration de chaque cycle : rechargement 60 s, rouge 7 s, vert 10 s,
  une répétition. Stop demandé peu après le passage au rouge ; les durées
  complètes des phases et le vert ne sont pas validés par cet essai.
- Aucun incident radio volontairement injecté. Aucun essai à cinq voyants.
- Comportement existant conservé : départ à +3 000 ms, Passer immédiat.

### RTT des échanges d'horloge

Les quatre horodatages sont ceux du firmware, en millisecondes :

- T1 : requête d'horloge créée côté maître ;
- T2 : réception dans le callback radio du membre ;
- T3 : traitement de la requête et préparation de la réponse côté membre ;
- T4 : réception dans le callback radio du maître.

Calculs : aller-retour complet = T4 - T1 ; temps de traitement du membre =
T3 - T2 ; RTT corrigé = (T4 - T1) - (T3 - T2).
Ce sont des durées applicatives horodatées, pas une mesure RF pure. Le temps
de mise en file avant émission peut notamment rester inclus.
La date de lecture Windows n'est pas utilisée pour calculer ces RTT :
les sorties série peuvent arriver groupées.

| Mesure (ms) | N | Minimum | Moyenne | Médiane | p95 | p99 | Maximum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| RTT corrigé, tous échanges | 300 | 2 | 3,20 | 3 | 6 | 7 | 20 |
| Aller-retour complet | 300 | 3 | 3,57 | 3 | 6 | 8 | 21 |
| Traitement/file côté membre, T3 - T2 | 300 | 0 | 0,37 | 0 | 1 | 1 | 1 |
| File de réception côté maître, traitement - T4 | 300 | 0 | 0,75 | 1 | 1 | 1 | 2 |
| RTT corrigé avant les cycles de commandes | 123 | 2 | 3,20 | 3 | 6 | 8 | 8 |
| RTT corrigé à partir du premier cycle | 177 | 2 | 3,21 | 3 | 6 | 7 | 20 |

Percentiles : rang supérieur `ceil(p × N)` ; médiane : moyenne des deux
valeurs centrales pour un effectif pair. Les 123 premiers échanges incluent
l'acquisition initiale des horloges ; les 177 suivants incluent les intervalles
entre commandes, pas uniquement les instants où une commande est en vol.

- 300 requêtes d'horloge et 300 réponses corrélées.
- Aucune réponse absente observée, aucun refus, aucune erreur d'envoi remontée.
- Aucun RTT corrigé supérieur à 20 ms ; un maximum de 20 ms est bien conservé,
  sans filtrage sur les meilleurs échantillons.
- La résolution de 1 ms ne permet pas de conclure à un traitement réellement
  nul lorsque la valeur mesurée est 0.

Le champ `ClockQuality.roundTripMs` utilisé pour autoriser un départ n'est
**pas** cette moyenne : il retient le meilleur RTT des échantillons récents
utilisables. L'offset utilisé est une médiane.

### Confirmations des commandes

Durée radio/applicative ci-dessous : premier appel à `esp_now_send` côté maître
→ réception de l'ACK dans son callback radio. La colonne « traité » inclut
aussi la file de réception du maître jusqu'à la prise en compte de l'ACK.
Ces chiffres excluent le trajet navigateur → maître.

| Commande | N | Moyenne ACK (ms) | Médiane | p95 | p99 | Maximum ACK | Maximum traité |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Appairer | 1 | 7 | 7 | 7 | 7 | 7 | 7 |
| Préparer | 20 | 3,55 | 3 | 6 | 7 | 7 | 7 |
| Lancer | 20 | 3,60 | 3 | 6 | 7 | 7 | 8 |
| Passer | 20 | 3,85 | 3 | 7 | 7 | 7 | 8 |
| Stop | 20 | 3,55 | 3 | 5 | 6 | 6 | 8 |

- 81 commandes radio distinctes, 81 ACK reçus avec résultat OK.
- Aucune retransmission applicative observée ; aucune réponse de commande
  manquante. Les éventuelles retransmissions internes Wi-Fi ne sont pas visibles
  ici et ne sont donc pas comptabilisées.
- Les 20 cycles WebSocket se sont terminés sans échec, avec Stop confirmé.
- Le reçu WebSocket côté PC a parfois pris beaucoup plus longtemps que l'ACK
  radio : maximum observé environ 519 ms pour Préparer, contre 7 ms pour son ACK
  radio au maximum sur cette campagne. Ne pas utiliser les latences du
  navigateur pour piloter une échéance radio de 500 ms.

### Incidents et qualité de capture

- Zéro trace diagnostique abandonnée sur chacun des deux ports pendant la
  fenêtre analysée (compteur cumulatif à 0 du début à la fin).
- Zéro débordement de la file radio dans le dernier état publié par le maître.
- Huit messages `WebSocket application heartbeat expired` apparaissent sur
  COM7. Leur origine exacte n'est pas établie : ils ne permettent pas d'imputer
  une perte à ESP-NOW. Le client de mesure a conservé sa connexion et terminé
  ses 20 cycles. Ces messages ne sont pas supprimés des traces.
- L'instrumentation vérifie l'espace disponible avant d'écrire sur le port
  série, mais le formatage, les appels au pilote USB et l'instrumentation
  elle-même ont un coût. Les résultats décrivent ce firmware instrumenté,
  pas une borne garantie du firmware sans instrumentation.

### Conclusion pour la proposition à 500 ms

Dans ces conditions, le maximum d'aller-retour d'horloge mesuré est de 21 ms
et le maximum d'ACK de commande traité de 8 ms. Une avance de 500 ms laisse
donc une marge importante **sur cet échantillon**. Les trois secondes actuelles
ne sont pas expliquées par les délais courants observés.

Cela justifie d'essayer le [plan à 500 ms](03_PLAN_SYNCHRONISATION_500MS.md),
mais ne valide pas encore ses seuils de nouvelle tentative à 100 ms et
d'annulation à 250 ms : aucune perte ni annulation tardive n'a été provoquée.
Il reste à tester cinq voyants, la portée, la charge radio, les réponses
perdues et les annulations perdues, puis à mesurer optiquement les transitions.
Zéro perte sur 300 échanges n'est pas une garantie d'absence de perte future.

État final : groupe conservé, séance terminée par Stop, maître et membre
confirmés, aucune incertitude signalée, aucun départ programmé.
Les ports série ont été libérés à la fin de la capture.

## Données conservées

- [Trace brute COM7, maître](Mesures/2026-12-04/timing-COM7.log).
- [Trace brute COM3, membre](Mesures/2026-12-04/timing-COM3.log).
- [Statistiques détaillées](Mesures/2026-12-04/timing-summary.json).

SHA-256 des fichiers bruts :

| Fichier | SHA-256 |
| --- | --- |
| COM7 | `68cb62770bf165299a4d010b97a24e1958dc5b312625c5ad3f7bb08f01cb5c64` |
| COM3 | `9c0c46f908b2db3d86d4c6abff87c3d492dd5b0003718cacfb75071996fc73a6` |

### Format des traces et recalcul

Chaque ligne `TIMING`, éventuellement précédée de la date de collecte PC,
contient les colonnes CSV :

```text
TIMING,dropped,direction,peer,type,sequence,boot,targetBoot,group,session,timestamp,handled,value,sendError,t1,t2,t3,deadline
```

- `dropped` : nombre cumulatif de traces abandonnées localement ; une variation
  invalide une conclusion d'absence de réponse sur la portion concernée.
- `direction` : `tx` ou `rx` ; `peer` : MAC distante sans séparateurs.
- `timestamp` : juste avant l'appel d'envoi pour TX, callback radio pour RX.
- `handled` : après l'appel d'envoi pour TX, entrée du traitement de l'événement
  radio pour RX. La trace RX est écrite après le traitement et l'éventuel ACK.
- `value` : résultat distant pour un ACK ; `sendError` : retour d'`esp_now_send`
  pour TX (0 = envoi accepté par le pilote, pas preuve de réception).
- Types utiles : Pair=1, Ack=6, Prepare=7, Cancel=8, ClockRequest=9,
  ClockReply=10, Start=11, Skip=12, Stop=13, Abort=14 (v6). Résultat OK=0.
- Les annonces périodiques ne sont pas journalisées.

Corréler requête TX et réponse RX par MAC, groupe, séquence et identifiants
de démarrage croisés (`boot`/`targetBoot`). Pour les horloges, vérifier aussi
T1. Toutes les différences de compteurs sont calculées modulo 2^32.
Regrouper les TX de même identité pour compter les tentatives et mesurer
l'ACK depuis le premier envoi, pas depuis la dernière retransmission.

## Refaire une campagne

Décommenter `-DPRESTATIR_TIMING_DIAGNOSTICS` dans `[env]` de [platformio.ini](../platformio.ini).

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e c3-test
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e c3-test -t upload --upload-port COM3
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run -e c3-test -t upload --upload-port COM7
```

Le flash redémarre les cartes. Reconnecter le PC au Wi-Fi du maître, recréer
le groupe, lire les deux ports sans réinitialisation et laisser les horloges
s'acquérir. Capturer avant les commandes et après leurs réponses, vérifier les
compteurs de traces perdues, puis appliquer les calculs décrits ci-dessus.
Ne pas assimiler l'heure de lecture Windows à l'heure d'arrivée radio.

Recommenter l’option et reflasher `c3-test` pour revenir à un firmware sans instrumentation.

## Campagne v6 à 500 ms du 4 décembre 2026

Même paire de cartes : COM7 maître, COM3 membre, PC connecté au Wi-Fi du
maître. Distance non mesurée, aucune perte injectée, pas de mesure optique.
Les deux flashs du firmware `esp32-c3-timing` ont été vérifiés par esptool.
SHA-256 du binaire final :
`636d71335a611291168a4c196d8f7833f0f719afe61cd93c4188ede17cb0b3ac`.

### Incidents préalables et correction

- Une première préparation a été refusée avant qualification des horloges :
  le client de test vérifiait une liste de membres encore vide après appairage.
  Le client attend désormais explicitement le membre appairé, joignable et prêt.
- Un premier enchaînement rapide Lancer → Passer → Stop a révélé une péremption
  des échantillons : les mesures d'horloge étaient suspendues pendant toute
  l'attente de chaque action. Stop a signalé `unavailable`, puis sa récupération
  immédiate a été confirmée sur les deux cartes.
- Correction : reprendre les mesures dès que **toutes** les programmations sont
  confirmées, sans attendre T. Les suspendre tant qu'un ACK manque, pendant
  une récupération ou une incertitude, pour préserver les séquences de retry.
  Un test C++ couvre cette reprise. Les deux cartes ont ensuite été reflashées.

Ces incidents restent conservés dans
[le refus initial](Mesures/2026-12-04/v6-preflight-failure.json),
[l'échec avant correction](Mesures/2026-12-04/v6-clock-refresh-failure.json)
et les traces initiales
[COM7](Mesures/2026-12-04/v6-initial-COM7.log) /
[COM3](Mesures/2026-12-04/v6-initial-COM3.log).
Ce premier binaire avait le SHA-256
`0f33e0e3cf6e8a5912ecdb77ec47a3689462fc1deaf9381a0844ecd081907af8`.

### Résultats après correction

20 cycles Préparer → Lancer → Passer → Stop, avec rechargement 60 s,
rouge 7 s, vert 10 s, une répétition. Les actions sont enchaînées dès
confirmation et mise à jour de l'état, avec 500 ms entre cycles.

| Mesure | Résultat |
| --- | --- |
| Cycles complets | 20 / 20, aucune récupération ni incertitude |
| Commandes radio distinctes / ACK OK | 81 / 81 (appairage + 4 commandes × 20) |
| Retransmissions applicatives | 0 |
| ACK radio de commande | moyenne 4,74 ms ; p95 8 ms ; maximum 14 ms |
| Échéance maître moins timestamp TX, 60 actions programmées | 499 à 500 ms |
| RTT corrigé, 110 échanges / 110 réponses | moyenne 4,20 ms ; p95 6 ms ; maximum **35 ms**, conservé dans les statistiques |
| Erreurs série / erreurs d'envoi / traces perdues | 0 / 0 / 0 |
| Traces croisées maître et membre | 382 lignes de chaque côté, identités et échéances correspondantes |

Le délai de 499 ms signifie que l'envoi radio a eu lieu 1 ms après le calcul
de l'échéance à +500 ms. Ce n'est **pas** une mesure de commutation des LED.
Les 60 actions ont publié un état programmé/occupé avant leur reçu terminal.

Durées PC de l'envoi WebSocket au reçu terminé (incluant l'attente de T) :

| Action, 20 mesures chacune | Minimum | Moyenne | Maximum |
| --- | --- | --- | --- |
| Lancer | 508,04 ms | 511,21 ms | 520,85 ms |
| Passer | 507,42 ms | 525,99 ms | **827,92 ms** |
| Stop | 507,61 ms | 511,37 ms | 529,00 ms |

Le maximum WebSocket de Passer ne doit pas être assimilé à un retard radio
ou lumineux : le calendrier est exécuté localement, pas à réception du reçu PC.
L'origine précise de ce délai PC n'est pas établie.

État final : groupe conservé, COM7 maître et COM3 membre joignable, séance
terminée, Stop confirmé pour les deux, aucune incertitude ni timer actif ;
ports série libérés. Les pertes réelles d'ACK/annulation, cinq voyants, la
portée et la précision physique restent à tester.

### Données v6 conservées

- [Reçus et états de l'exercice](Mesures/2026-12-04/v6-exercise.json).
- [Statistiques détaillées et SHA-256](Mesures/2026-12-04/v6-summary.json).
- [Trace COM7](Mesures/2026-12-04/v6-COM7.log), SHA-256
  `c047c9d363c7b71a7a076b3f39294a051f73538f33f923c9217fa11ad32c75ba`.
- [Trace COM3](Mesures/2026-12-04/v6-COM3.log), SHA-256
  `1fcb640486f08cd4f3952b42fde46f1f72c540cd7d5b19555d87c9bac3b570b5`.
