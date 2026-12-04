# Rapport de recette autonome — 4 décembre 2026

## Conclusion

**Les parcours fonctionnels exercés passent sur les deux ESP32-C3 et dans
le navigateur réel.** Quatre séries atteignent leur fin naturelle, dont
une pendant une coupure réelle du Wi-Fi client. Les commandes et les
reconnexions testées ne provoquent pas de relance automatique.

Deux réserves restent importantes :

1. Après redémarrage d'un membre pendant un arrêt non confirmé, le groupe
   reste volontairement incertain. Un nouveau clic sur Stop ne suffit pas
   à récupérer l'ancienne incarnation du membre ; une remise en état
   explicite est nécessaire.
2. Des erreurs WebSocket figurent dans les journaux. Les parcours vérifiés
   aboutissent, mais cette recette ne démontre pas l'absence de problème
   de heartbeat.

**Retour utilisateur du 4 décembre à 12 h 27 : les LED ont été observées
pendant les tests et sont jugées bien synchronisées à l'œil.** Ce constat
complète les vérifications logicielles par une validation visuelle sur les
deux cartes. L'écart temporel n'a pas été mesuré : le seuil de 100 ms
reste à vérifier par une mesure instrumentée.

## 1. Matériel, version et méthode

| Élément | Condition |
| --- | --- |
| Maître | COM3, `E4:B3:23:C2:41:44`, Wi-Fi `Prestatir-test-C24144` |
| Membre | COM7, `AC:EB:E6:4B:66:54` |
| Firmware | Protocole v6, environnement `esp32-c3-timing`, incluant le verrouillage du retour aux disciplines |
| SHA-256 du binaire compilé correspondant au dernier flash | `c22f49907e884cceca7b891aeffb489c0a4728ccdd9e14fa9b71e91ab94f91d8` |
| Interface | Navigateur intégré réel, piloté par Playwright, pages servies par le voyant |
| Petit écran | Fenêtre de 390 × 844 pixels ; pas un essai sur téléphone Android/iPhone réel |
| Observations | États WebSocket, reçus, diagnostic HTTP de chaque carte et captures série ; synchronisation visuelle des LED confirmée par l'utilisateur |
| Environnement physique | Distance et disposition non mesurées ; aucun instrument optique connecté |

Le maître était déjà COM3 au début de la recette, à la suite des essais
manuels. Les rôles ont été conservés. Aucun changement de firmware ni
nouveau flash n'a été effectué pendant cette recette. Les scripts esptool
utilisés pour les incidents chargent un outil en RAM et redémarrent les
cartes ; ils n'effacent ni n'écrivent la flash.

Une difficulté d'association Windows a retardé l'accès initial au maître.
Après libération du Wi-Fi par l'utilisateur, un scan puis une réassociation
ont rétabli l'accès, sans redémarrage des cartes. Une nouvelle association
a également été nécessaire après le redémarrage volontaire du maître.
La cause exacte des premiers refus n'est pas établie.

## 2. Parcours exécutés

« OK » signifie que les assertions logicielles et observations décrites
sont satisfaites, pas que les LED ont été mesurées.

| Cas | Manipulation et résultat | Verdict |
| --- | --- | --- |
| A01 — Préparation | Personnalisée : rechargement 5 s, rouge 3 s, vert 3 s, 3 répétitions. Configuration confirmée sur les deux cartes ; après 1 s sans clic, toujours préparée et aucun chrono lancé. | OK |
| A02 — Fin naturelle personnalisée | Sans Passer ni Stop : rechargement, rouge/vert × 3, puis `finished`. Toutes les transitions et les numéros de répétition sont observés. | OK |
| A03 — Retour interdit | Pendant le départ à +500 ms, le rechargement, le rouge et le vert : lien sans `href`, `aria-disabled=true`, `tabindex=-1`. Clic forcé et activation clavier ne quittent pas la page. Retour rétabli après la fin. | OK |
| A04 — Recommencer | Annuler le dialogue conserve la fin précédente. Confirmer crée une nouvelle séance avec la même configuration, sans départ automatique ; le bouton Lancer reste nécessaire. | OK |
| A05 — Deuxième série naturelle | Même personnalisée, 3 répétitions complètes jusqu'à `finished`. | OK |
| A06 — Coupure WebSocket | Fermeture volontaire du socket pendant A05 : état temporairement inconnu, reconnexion, même séance et même `requestId`, sans rejeu. | OK |
| A07 — Rechargement et fermeture de page | Pendant A05 : rechargement de page, puis navigation sur une page blanche pendant 5 s. Au retour, même séance en cours, même ordre de départ, puis fin naturelle. | OK |
| A08 — Retour avant départ | Une préparation obtenue par Recommencer est annulée par le lien de retour. Les deux cibles confirment ; état `idle`, page discipline accessible, puis retour au groupe possible. | OK |
| A09 — Passer | Préréglage VO 4 s avec rechargement 5 s : Passer est programmé à +500 ms, interface occupée pendant l'attente, puis rouge et confirmations des deux cartes. | OK |
| A10 — Stop pendant le vert | Annuler le dialogue laisse la phase verte se poursuivre. Confirmer le Stop programme +500 ms, désactive les commandes pendant l'attente, puis termine la séance avec les deux confirmations. | OK |
| A11 — Stop pendant le rechargement | Arrêt à +500 ms, deux confirmations, `finished`, aucune incertitude. | OK |
| A12 — Fin de fenêtre de Passer | À 493 ms de rechargement restant, Passer est désactivé ; la série VO 4 s continue naturellement jusqu'à `finished`. | OK |
| A13 — Petit écran | À 390 × 844, page et dialogue Stop sans débordement horizontal constaté. | OK, périmètre navigateur uniquement |
| A14 — Membre indisponible | Pendant un rechargement de 60 s, COM7 est maintenu dans le bootloader. Le maître conserve son calendrier, détecte le membre injoignable, bloque Passer et garde Stop disponible. | OK |
| A15 — Arrêt non confirmé | Stop avec COM7 absent : programmation indisponible, récupération immédiate locale, membre explicitement non confirmé ; avertissement visible, Lancer et nouvelle préparation bloqués. | OK, échec de commande attendu |
| A16 — Retour avec nouveau démarrage | COM7 redémarre libre, sans reprendre la séance. Le maître ne considère pas ce retour comme une confirmation de l'ancien arrêt ; un Stop retenté expire, l'incertitude et le blocage de préparation restent visibles. | Garde-fou OK ; reprise manuelle nécessaire |
| A17 — Remise en état | Diagnostic séparé du membre : libre, `idle`, séance 0 et nouveau `bootId`. Redémarrage explicite du maître, vérification libre/idle, recréation du groupe et réappairage confirmés. | OK |
| A18 — Vraie coupure Wi-Fi client | Nouvelle personnalisée : rechargement 5 s, rouge/vert 5 s, 2 répétitions. Déconnexion du PC pendant 8,135 s avant demande de reconnexion. La série se termine pendant l'absence, sans changement de `bootId`, de séance ou de `requestId`. | OK |
| A19 — Interface hors connexion | Pendant A18 : état inconnu, badge de reconnexion, actions désactivées et lien de retour sans destination. Après reconnexion : état terminé récupéré et retour disponible. | OK |
| A20 — Vérification directe des deux cartes | Après A12, puis après A18, connexion successive aux deux points d'accès et lecture HTTP : même séance terminée, répétitions attendues, aucune incertitude. | OK |

L'état `finished` commande normalement le rouge fixe dans le firmware.
Cette recette vérifie cet état logiciel ; elle n'observe pas directement
la lumière émise. La récupération en erreur pendant le rechargement peut
annuler vers `idle`, contrairement au Stop normal qui termine en `finished`.

## 3. Mesures et contrôles croisés

### Fenêtre fonctionnelle avant les incidents

Les données analysées commencent au premier Prepare de séance 10.
Les anciennes lignes conservées dans les buffers série avant cette fenêtre
sont exclues des statistiques suivantes.

| Mesure | Résultat |
| --- | --- |
| Opérations applicatives suivies, `requestId` 10 à 24 | 15 / 15 OK, deux cibles confirmées |
| Ordres radio associés | 15 distincts, 15 ACK OK, aucune retransmission observée |
| ACK radio de commande | minimum 3 ms ; moyenne 5,73 ms ; maximum **40 ms** |
| Horloges | 566 requêtes et 566 réponses corrélées |
| RTT corrigé d'horloge | moyenne 5,33 ms ; p95 10 ms ; maximum **32 ms**, conservé |
| Traces abandonnées pendant cette fenêtre | compteurs stables à 8686 sur chaque carte, sans augmentation ; ce ne sont pas des compteurs globaux à zéro |
| Format des captures | aucune ligne `TIMING` malformée dans les cinq captures analysées |
| File radio applicative | `droppedEvents=0` aux diagnostics relevés |

Les ordres et leurs échéances sont retrouvés côté réception du membre.
Un ACK reste une confirmation logicielle, pas une mesure de sortie LED.
Les valeurs extrêmes de 40 ms et 32 ms ne sont pas retirées des statistiques.

Délais d'observation PC entre le premier état `scheduled` reçu et le premier
état `finished` reçu :

| Séance | Configuration | Délai observé |
| --- | --- | --- |
| 10 | 5 s + (3 s + 3 s) × 3, départ à +500 ms | 23,471 s |
| 12 | Même configuration | 23,462 s |
| 23 | VO 4 s : 5 s + 7 s + 4 s, départ à +500 ms | 16,503 s |

Ces durées dépendent de la publication des états et du transport vers le PC.
Elles sont cohérentes avec les calendriers, mais ne permettent pas de
certifier la précision des timers ou un écart entre les deux sorties LED.
La quatrième fin naturelle, séance 4 après remise en état, est vérifiée
avant/après la coupure Wi-Fi et directement sur les deux cartes ; son
déroulement complet n'est pas observé dans le navigateur pendant la coupure.

### Erreurs conservées, non masquées

- Une ligne `WebSocket transport error` dans la capture fonctionnelle.
- Dix lignes `WebSocket application heartbeat expired` dans la capture
  d'incidents du maître, dont une avec un préfixe `ERROR:` doublé.
- Une ligne d'expiration de heartbeat dans la dernière capture du membre.
- Le navigateur affiche également des avertissements de fermeture de socket
  autour de certaines navigations et coupures.

Des coupures sont volontaires dans cette campagne, mais les lignes série
d'erreur n'identifient pas le client concerné. Leur attribution individuelle
n'est donc pas établie ; onze lignes d'expiration ne prouvent pas onze
connexions distinctes. Les observateurs passifs ont été fermés proprement
et leurs fichiers contiennent les états attendus. **L'attribution des erreurs
historiques reste ouverte** ; le diagnostic ciblé ajouté en section 8 ne
permet pas de les déclarer toutes expliquées.

## 4. Limite opérationnelle mise en évidence

Un membre redémarré ne peut pas confirmer une commande destinée à son ancien
`bootId`. C'est un garde-fou utile contre les anciens ordres, mais le parcours
de sortie d'incertitude reste contraignant :

1. le membre revenu libre n'est pas automatiquement réintégré ;
2. retenter Stop ne confirme pas l'ancien destinataire ;
3. une nouvelle préparation reste bloquée ;
4. il faut vérifier les cartes et rétablir explicitement un groupe propre.

Dans cette recette, les états logiciels des deux cartes ont été vérifiés
séparément, le maître a été redémarré, puis le membre a été réappairé.
Cela ne remplace pas un contrôle physique lors d'une utilisation réelle.
Un parcours opérateur de récupération plus guidé est une prochaine
amélioration pertinente.

Ce constat décrit la recette initiale. Le parcours explicite implémenté et
testé ensuite, sans redémarrage du maître pour lever ce blocage, figure en
section 9.

## 5. Tests locaux et limites de validation

- **41 tests web réussis** : `node --test test\web\test_*.cjs`.
- Suites C++ **groupe**, **série** et **journal WebSocket** recompilées et
  exécutées avec `-std=c++11 -Wall -Wextra -Werror` : réussies.
- Aucun correctif de firmware nécessaire pour accomplir ces parcours.

Restent non validés :

- luminosité exacte et chronométrage instrumenté des LED ;
- objectif d'écart maximal de 100 ms entre sorties ;
- pertes radio ciblées d'un ordre, d'un ACK ou d'une annulation sans redémarrage ;
- récupération automatique après retour d'un membre avec le même `bootId` ;
- cinq voyants, portée 25 m, obstacles et endurance ;
- téléphones Android/iPhone réels et suspension prolongée du système mobile ;
- autonomie et surveillance batterie.

Le maintien dans le bootloader est une indisponibilité avec réinitialisation,
pas une simulation précise de perte d'ACK et pas une coupure radio seule.

## 6. État final de la recette initiale

L'état actuel, après implémentation et flash de la récupération, est donné
en section 9.

- COM3 maître, COM7 membre réappairé et joignable.
- Séance 4 terminée naturellement sur les deux cartes, deux répétitions,
  aucun timer actif, aucune commande en cours, aucune incertitude.
- PC reconnecté à `Prestatir-test-C24144`, ports série libérés.
- **Dernière configuration : rechargement 5 s, rouge 5 s, vert 5 s,
  2 répétitions. Ce sont des durées de test, à modifier pour la suite.**

## 7. Preuves conservées

Dans [le dossier de cette recette](Mesures/2026-12-04/recette-autonome/) :

- [Synthèse calculée](Mesures/2026-12-04/recette-autonome/summary.json)
  et [empreintes SHA-256 des fichiers](Mesures/2026-12-04/recette-autonome/manifest.json).
- [États WebSocket fonctionnels](Mesures/2026-12-04/recette-autonome/websocket-functional.jsonl)
  et [états pendant les incidents](Mesures/2026-12-04/recette-autonome/websocket-incidents.jsonl).
- Traces fonctionnelles [COM3](Mesures/2026-12-04/recette-autonome/COM3-functional.log)
  et [COM7](Mesures/2026-12-04/recette-autonome/COM7-functional.log).
- [Trace d'incidents du maître](Mesures/2026-12-04/recette-autonome/COM3-incidents.log),
  [Stop retenté non confirmé](Mesures/2026-12-04/recette-autonome/uncertain-after-retry.json)
  et [membre revenu libre](Mesures/2026-12-04/recette-autonome/follower-after-reboot.json).
- [Coupure Wi-Fi horodatée](Mesures/2026-12-04/recette-autonome/wifi-cut.json),
  traces de continuité radio [COM3](Mesures/2026-12-04/recette-autonome/COM3-wifi.log)
  et [COM7](Mesures/2026-12-04/recette-autonome/COM7-wifi.log).
- Diagnostics finaux [maître](Mesures/2026-12-04/recette-autonome/final-master.json)
  et [membre](Mesures/2026-12-04/recette-autonome/final-follower.json).

## 8. Diagnostic ciblé du heartbeat après la recette

Essais supplémentaires en lecture seule, sans flash ni redémarrage des
cartes. COM3 reste maître ; séance 4 terminée, `requestId=5`, aucun ordre de
commande envoyé. Les délais de heartbeat ne sont pas modifiés.

| Cas | Observation vérifiée |
| --- | --- |
| Navigateur visible, environ 5 min 42 s avant injection | Aucun décrochage ; 114 pings émis, 113 pongs déjà reçus au relevé, dernier ping encore en vol. Intervalle maximal entre pings : 3 039,7 ms ; RTT WebSocket maximal : 25,2 ms. |
| Client Node témoin, baseline de 120 s puis incidents contrôlés | 52 pongs, aucune déconnexion imprévue ; RTT WebSocket maximal : 80,35 ms. Ce n'est pas le RTT radio entre voyants. |
| Fermeture normale, code 1000 | Fermeture correcte, sans ligne d'erreur série associée. |
| Fermeture volontaire, code applicatif 4000 | Reproduction du message générique `WebSocket transport error`. La bibliothèque remonte aussi les codes de fermeture supérieurs à 1001 via `WS_EVT_ERROR` : ce message ne prouve donc pas une panne du transport. |
| Connexion sans `hello` | Fermeture 1008 après 5,097 s observées. L'ancien log la présente lui aussi comme une expiration de heartbeat applicatif. |
| `hello` accepté, sans ping applicatif | Fermeture 1008 après 10,065 s observées, conformément au seuil de 10 s. |
| JavaScript du navigateur réellement mis en pause 12 s avec le débogueur | Expiration série pendant la pause ; fermeture 1008 reçue à la reprise, nouveau `hello` puis `welcome` et pong. Même démarrage, séance et dernière opération, sans rejeu. |
| Connexion Node indépendante pendant cette pause | 12 pongs pendant la pause ; 44 sur la fenêtre témoin complète, intervalle maximal de 1 019,05 ms. Le serveur n'était pas globalement indisponible. |

Les trois erreurs de la première capture sont corrélées aux fermetures
provoquées à 15–17 ms près entre horodatages PC. La seconde capture contient
une expiration pendant la pause JavaScript, reçue ensuite par le navigateur.
Les préfixes horaires série sont les heures de lecture sur le PC, pas des
horodatages d'événements ESP.

Un premier essai `Page.setWebLifecycleState(frozen)` n'a pas suspendu les
pings dans ce navigateur : il n'est pas compté comme une suspension réussie.
La pause via `Debugger.pause/resume` a, elle, arrêté le JavaScript.
Cela reproduit une classe de cause possible, **pas** une suspension réelle
Android/iOS ni l'origine individuelle des onze anciennes expirations.

### Ajustement limité aux journaux

Le [traitement serveur](../src/Web/WebSocketControl.cpp) distingue maintenant :

- fermeture signalée par le pair, avec client, code et temps ESP, au lieu
  d'une erreur de transport supposée ; avertissement conservé ;
- expiration d'une session non enregistrée, notamment sans `hello`, contre
  expiration du heartbeat d'une session enregistrée ;
- client, temps ESP, durée de silence, seuil appliqué et emplacement du
  journal pour chaque expiration. Une ancienne connexion remplacée peut
  aussi être non enregistrée ; le log ne suppose pas forcément un `hello`
  absent.

Les seuils, codes de fermeture, reconnexions et règles de non-rejeu sont
inchangés. **Les deux environnements compilent et les 11 tests de connexion
passent. À cette étape, ces nouveaux journaux ne sont pas encore flashés ni
vérifiés sur carte.** Leur flash et validation ultérieurs sont décrits en
section 9 ; le firmware de ce diagnostic reste celui indiqué au début.

Les observateurs et captures sont arrêtés, les ports libérés. Le navigateur
a été rechargé pour retirer toute instrumentation temporaire ; même séance
terminée et aucune incertitude après nettoyage.

Preuves : [synthèse et empreintes des compilations](Mesures/2026-12-04/heartbeat/summary.json),
[manifest SHA-256](Mesures/2026-12-04/heartbeat/manifest.json),
[sondes WebSocket](Mesures/2026-12-04/heartbeat/probes.jsonl),
[capture série initiale](Mesures/2026-12-04/heartbeat/serial-COM3.log),
[résumé navigateur](Mesures/2026-12-04/heartbeat/browser-summary.json),
[capture série pendant la pause](Mesures/2026-12-04/heartbeat/COM3-pause.log)
et [client témoin pendant la pause](Mesures/2026-12-04/heartbeat/pause-control.jsonl).

## 9. Récupération explicite du groupe : implémentation et recette

### Comportement retenu

L'opérateur choisit de conserver le groupe et confirme **Récupérer le
groupe**, après vérification physique de tous les voyants. La récupération
est immédiate, pas programmée à +500 ms :

1. Tous les membres doivent être récemment annoncés, compatibles et libres
   ou encore dans ce groupe. Un absent ou un membre d'un autre groupe
   bloque l'admission ; dans ce cas la série n'est pas modifiée et Stop
   reste disponible.
2. Le maître arrête sa séance et les membres encore appairés ; il réappaire
   ceux dont l'appartenance doit être rétablie, en ciblant leur démarrage
   actuel.
3. Après les ACK de cette première phase, un arrêt immédiat est envoyé à
   tous avec une **nouvelle séquence**. Un ACK d'appairage ne confirme
   jamais cet arrêt.
4. L'incertitude n'est levée que si tous les arrêts sont confirmés et si
   aucun changement de démarrage n'a été détecté. Un refus ou un timeout
   la maintient ; la récupération peut être retentée explicitement.
5. Les anciennes mesures d'horloge sont invalidées. Après resynchronisation,
   il faut préparer à nouveau puis cliquer sur Lancer : **aucune reprise,
   préparation ou relance automatique**.

Les phases sont bornées par les délais de commandes existants : retry à
300 ms, timeout de 3 s par phase. L'ancien Stop échoué reste un échec ;
la récupération possède son propre reçu. Les trames radio v6 existantes
`Pair` et `SeriesAbort` sont réutilisées, sans nouveau format de paquet.

### Validation logicielle

- **44 tests web réussis**, dont confirmation/annulation, disponibilité
  revérifiée au clic, blocage après échec et absence de relance automatique.
- Trois suites C++ recompilées avec `-std=c++11 -Wall -Wextra -Werror` et
  exécutées : groupe, série et journal WebSocket.
- Cinq nouveaux cas natifs : conservation du groupe avec un troisième
  membre inchangé et nouvelle préparation obligatoire ; ACK Pair perdu et
  séparation Pair/Stop ; membre absent ou dans un autre groupe ; second
  redémarrage pendant la récupération ; refus explicite conservant
  l'incertitude et l'entrée du membre.
- Builds normal et diagnostic réussis. Flash **COM7 puis COM3**, données
  vérifiées par esptool. SHA-256 diagnostic installé :
  `09d574bd4d3441096ccb34653b4e96c01db2eaf53a7dd39bfe9519a8e7f3a89d`.

### Essais sur deux cartes et navigateur

Le flash remet initialement les cartes libres ; un groupe de test est recréé.
Ensuite, **ni le maître ni le groupe ne sont réinitialisés pendant les trois
récupérations** : maître `bootId=23346292`, groupe 1.

| Cas | Résultat observé |
| --- | --- |
| A : membre en bootloader pendant un rechargement de 60 s | Après perte de liaison, Stop 5 tente sa récupération mais reste non confirmé. Récupérer est désactivé tant que le membre manque ; Stop reste disponible. |
| A : retour avec nouveau démarrage | L'incertitude demeure jusqu'à la confirmation opérateur. Annuler le dialogue n'envoie rien. Récupération 6 confirmée, retour local à Idle, même groupe ; horloge à nouveau prête, aucun rejeu après 5 s ni après rechargement de page. |
| B : redémarrage initié au vert, récupération après fin naturelle | Récupération 9 confirmée. La séance était déjà terminée au moment du clic : ce cas n'est pas compté comme une interruption du vert. |
| B2 : véritable récupération pendant le vert | Vert de 30 s ; il reste 14 913 ms dans le dernier état avant le clic. Récupération 12 confirmée, passage local à Finished, même groupe et aucune relance après 5 s. |
| Reprise manuelle après B2 | Recommencer prépare la séance 13 ; elle reste préparée pendant l'attente de 2,5 s. Puis Lancer 14 et Stop 15 sont cliqués et confirmés sur les deux cibles. |
| Contrôle direct des cartes | Lectures HTTP séparées : même groupe 1 et séance 13 Finished sur maître et membre, aucune incertitude. PC ensuite revenu sur le maître. |
| Dialogue à 390 × 844 | Largeur 375 px, contenu sans débordement horizontal ; dialogue fermé sans commande puis viewport restauré. Ce n'est pas un essai sur téléphone réel. |

Le moniteur passif retrouve les 13 opérations 3 à 15. Après les
récupérations 6, 9 et 12, la prochaine opération est chaque fois une nouvelle
préparation manuelle ; aucune reprise de l'ancienne séance n'est observée.
L'intervalle de publication PC entre préparation 13 confirmée et nouveau
départ 14 est de 2 556 ms.

Traces radio du maître pour les trois récupérations :

| Reçu | Démarrage membre ciblé | Séquence Pair → arrêt final | TX Pair → RX ACK arrêt |
| --- | --- | --- | --- |
| 6 | 3172296494 | 112 → 113 | 7 ms |
| 9 | 2491171222 | 206 → 207 | 8 ms |
| 12 | 1222573077 | 312 → 313 | 7 ms |

Une transmission Pair par récupération est retrouvée. Ces intervalles sont
des observations logicielles sur le maître, **pas** des délais clic/affichage,
des mesures physiques de LED ou une garantie sous perte radio.
Les 943 lignes `TIMING` ont un format valide ; le compteur de traces ignorées
reste à 102 sur la fenêtre, distinct de `droppedEvents=0` aux diagnostics.

### Journaux heartbeat désormais vérifiés sur carte

Les sondes dédiées, sans commande de voyant, produisent exactement :

- absence de hello : `unregistered session expired`, client identifié,
  `silentMs=5000 timeoutMs=5000 journal=-1` ;
- absence de ping : `application heartbeat expired`, client identifié,
  `silentMs=10000 timeoutMs=10000` ;
- fermeture volontaire 4000 : `WARN: WebSocket peer close`, client et code
  identifiés, au lieu de supposer une panne du transport.

Deux lignes d'erreur et un avertissement sont conservés et correspondent à
ces trois sondes ; aucune autre erreur n'est relevée dans cette capture.
Cela ne réattribue pas les anciennes erreurs historiques.

### État laissé et limites

COM3 maître, COM7 membre, groupe 1 conservé ; séance 13 terminée par Stop 15
confirmé, sans timer, commande en cours ou incertitude. Le navigateur
retrouve le maître et une horloge membre prête. Captures/observateurs
arrêtés, ports libérés, marqueurs temporaires retirés.

**Derniers réglages de test : rechargement 5 s, rouge 1 s, vert 30 s,
une répétition. À modifier pour la suite.**

Restent non couverts matériellement : pertes ciblées d'ACK et refus injectés,
second redémarrage exactement pendant la récupération, cinq voyants et
portée. Les pertes d'ACK, refus et second redémarrage sont couverts
nativement, pas par une injection radio précise. Aucune nouvelle mesure
physique des LED n'est faite.

Preuves : [synthèse calculée](Mesures/2026-12-04/recovery/summary.json),
[manifest SHA-256](Mesures/2026-12-04/recovery/manifest.json),
[états WebSocket](Mesures/2026-12-04/recovery/websocket-recovery.jsonl),
[capture série maître](Mesures/2026-12-04/recovery/serial-COM3.log),
[contrôles navigateur](Mesures/2026-12-04/recovery/browser-checks.json),
[Stop non confirmé](Mesures/2026-12-04/recovery/member-absent.json),
[récupération A](Mesures/2026-12-04/recovery/recovered-A.json),
[récupération au vert](Mesures/2026-12-04/recovery/recovered-B2-during-green.json),
états finaux [maître](Mesures/2026-12-04/recovery/final-master.json) et
[membre](Mesures/2026-12-04/recovery/final-follower.json).
