# Plan : actions synchronisées avec une avance de 500 ms

## Statut et objectif

Comportement implémenté le 4 décembre 2026 après le diagnostic radio v5 :
protocole v6, tests C++ et web réussis, variantes ESP32-C3 normale et diagnostic
compilées. Les deux cartes sont flashées en v6 diagnostic et 20 cycles rapides
sont confirmés ([mesures](04_MESURES_TEMPORELLES.md)). La recette optique reste à réaliser.

Objectif : aligner visuellement les transitions de tous les voyants, tout en
réduisant le temps entre le clic et l'action. Le lancement du rechargement et
le passage au premier rouge sont les deux actions prioritaires. À la demande
retenue ensuite, Stop utilisateur suit aussi cette programmation ; seuls
les arrêts de récupération et l'annulation d'une préparation restent immédiats.

## Principe retenu pour une première version

- Conserver les vérifications de groupe et de qualité des horloges avant envoi.
- Programmer Lancer, Passer et Stop utilisateur à T = maintenant +500 ms.
- Traduire T dans l'horloge locale de chaque membre avec le décalage estimé.
- Ne pas déplacer T après réception des confirmations ni après retransmission.
- Confirmer la programmation de l'action, pas une exécution lumineuse mesurée.
- Continuer à utiliser un calendrier local pour les phases suivantes :
  aucun ordre radio à chaque changement rouge/vert.
- En cas d'échec, récupérer immédiatement, sans ajouter un nouveau délai de 500 ms.

### Fenêtre implémentée, à éprouver sur matériel

| Depuis l'envoi initial | Action |
| --- | --- |
| 0 ms | Programmer T = +500 ms localement et transmettre aux membres. |
| +100 ms | Retransmettre aux seuls membres sans confirmation, même identifiant et même T. |
| +250 ms au plus tard | Si un membre manque ou refuse, commencer la récupération avant T. Un refus explicite peut la déclencher plus tôt. |
| +500 ms | Exécution locale si l'action reste programmée. |

Les marges sont des hypothèses de départ, pas des garanties tirées d'un RTT
moyen. Les délais de traitement, les files et les valeurs extrêmes comptent.
Les actions programmées utilisent une seule retransmission à 100 ms et un
timeout à 250 ms ; les membres exigent au moins 50 ms de marge à réception.
L'opération reste occupée jusqu'à T même si tous les ACK sont déjà reçus.
Les mesures d'horloge peuvent reprendre dès que tous ces ACK sont reçus,
pour garder des échantillons frais pendant les enchaînements rapides.
Les autres commandes conservent leurs délais existants.

## Récupération

- Lancer : annuler le départ programmé sur tous les voyants, y compris ceux
  qui n'ont pas confirmé (leur réponse a pu être perdue).
- Passer ou Stop : annuler/arrêter la séance sur tous les voyants plutôt que
  reconstruire le calendrier précédent.
- Le message interne `SeriesAbort` v6 invalide immédiatement l'action différée,
  avec une nouvelle séquence qui bloque les anciens ordres. Pendant le
  rechargement, il peut annuler vers l'attente ; après début des phases,
  il termine la séance en rouge. Stop normal termine aussi en rouge.
- Si Stop ne peut pas qualifier les horloges ou joindre tous les membres,
  signaler l'échec de programmation et tenter immédiatement la récupération.
- Annulation/arrêt confirmé partout : signaler l'échec et permettre une nouvelle
  préparation. Ne jamais relancer automatiquement.
- Confirmation d'annulation/arrêt absente : état incertain explicite, nouveau
  départ bloqué, tentatives d'arrêt au retour du voyant.
- Un départ déjà exécuté ne peut pas être effacé. Si l'annulation arrive trop
  tard ou est refusée, passer à un arrêt et conserver l'incertitude tant que
  toutes les cibles ne sont pas confirmées.
- Une commande ancienne ou dupliquée ne doit ni déplacer l'échéance, ni
  s'appliquer à une autre séance. Stop doit invalider les actions différées.
- Passer est refusé si son échéance atteint ou dépasse la fin naturelle du
  rechargement, sans faire repartir un cycle rouge.
- Les mesures d'horloge sont suspendues pendant une incertitude pour ne pas
  dépasser la barrière de séquence des arrêts encore à confirmer.

Une absence de réponse ne permet pas de distinguer ordre perdu et réponse
perdue. Une annulation peut également être perdue : aucune variante de ce
protocole radio ne garantit une exécution ou une annulation atomique sous
coupure arbitraire.

## Comparaison des approches

| Approche | Bénéfice | Coût / limite |
| --- | --- | --- |
| Ordre programmé + ACK + annulation anticipée (retenue) | Proche de l'existant, attente fixe courte, une retransmission ciblée. | Prévoir une marge de récupération ; annulation perdue possible. |
| Préparation de l'action puis validation finale | Sépare la vérification de disponibilité de l'autorisation d'exécuter. | Plus d'états et de messages ; la validation finale peut n'atteindre qu'une partie du groupe. |
| Exécution proche puis confirmations au-delà de T | Tolère davantage de retard de confirmation sans abandonner. | Peut commencer puis interrompre la séance. |
| Ordres immédiats à réception | Très simple et réactif. | Décalage de calendrier possible lors des retransmissions ; écart non prouvé par observation à l'oeil. |

Le suivi reste non bloquant dans la boucle existante : pas besoin d'ajouter
des tâches concurrentes. Le coût principal est la machine d'états de Passer
programmé et la récupération aux limites temporelles, pas le suivi des ACK.

## Mesures préalables

1. Capturer les échanges individuels d'horloge, sans ne garder que les meilleurs.
2. Distinguer RTT corrigé du traitement du pair, aller-retour applicatif complet,
   temps en file de réception et délai de confirmation d'une commande.
3. Calculer effectifs, moyenne, médiane, p95, p99, maximum ; compter erreurs
   d'envoi, réponses absentes et retransmissions.
4. Conserver les mesures hors seuil, les traces brutes et les conditions :
   cartes, firmware, durée, Wi-Fi actif, distance connue ou non.
5. Tester deux puis cinq voyants, puis pertes et retards injectés. Une mesure
   sur deux cartes sans perte ne valide ni cinq cartes ni la portée de 25 m.
6. Mesurer séparément les LED avec un instrument adapté : le RTT et les ACK ne
   prouvent pas la simultanéité physique.

Le champ `ClockQuality.roundTripMs` actuel est le meilleur RTT parmi les
échantillons récents utilisables, pas une moyenne. L'offset est une médiane ;
l'incertitude combine la dispersion des offsets et une demi-valeur du meilleur
RTT. Ne pas présenter ces champs comme une distribution des échanges.

## Vérification et limites

Les suites natives couvrent notamment l'échéance conservée après retry,
la récupération après ACK absent ou refus explicite, l'arrêt de secours avec
horloges périmées, la récupération tardive, les doublons, la fin naturelle du
rechargement et le bouclage des compteurs. Les tests web vérifient l'attente,
les boutons et les messages d'échec. Ils ne remplacent pas la recette
[matérielle](TESTS_MATERIEL.md), les pertes radio réelles ou la mesure optique.
Tous les voyants doivent recevoir le même firmware v6.

## Diagnostic de l'existant

Une instrumentation optionnelle existe dans l'environnement
`esp32-c3-timing`, sans différence de protocole ou de délais avec la variante
normale du même code. Les mesures historiques v5 et leurs limites figurent dans
[04_MESURES_TEMPORELLES.md](04_MESURES_TEMPORELLES.md).
