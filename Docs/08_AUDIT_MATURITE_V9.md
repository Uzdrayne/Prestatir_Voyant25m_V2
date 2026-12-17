# Audit de maturité — Prestatir v9

> État historique avant le lot OTA. Depuis cet audit, [l’OTA signée a été implémentée et essayée sur COM13](09_MISE_A_JOUR_OTA.md).

15 décembre 2026 · [Exigences](00_Cahier_des_charges_refonte.md) · [Mesures et incidents](05_REVUE_FIABILITE_2026-12-15.md) · [Contrat web](07_API_WEB_WEBSOCKET_V1.md)

**Décision proposée : conserver la v9 comme version de banc.** Le parcours courant fonctionne sur trois C3. Les deux écarts fonctionnels les plus nets sont la demande de libération entre utilisateurs et l’absence de mise à jour Wi-Fi. La synchronisation optique, la batterie, la portée et le fonctionnement entre groupes restent à démontrer. Une bonne expérience sur téléphone ne valide pas ces quatre points.

Statuts : **validé** = résultat observé dans le périmètre indiqué ; **à confirmer** = code présent, preuve physique ou couverture insuffisante ; **partiel** = une partie du comportement manque ; **manquant** = fonctionnalité non disponible ; **reporté** = hors du lot actuel. Les tests historiques ne sont pas présentés comme rejoués aujourd’hui.

## 1. Revue par exigence

| Référence | Statut | Constat et critère restant |
|---|---|---|
| §1, §3.1.1–3 — accès autonome | Validé sur le banc | Interface locale, découverte et maître participant, sans serveur central. Accès explicite `http://192.168.4.1/`. |
| §3.1.4 — plateformes mobiles | À confirmer | Essai utilisateur positif sur téléphone avec trois voyants. OS non précisé. Vérifier séparément Android et iOS sans Internet, ouverture manuelle et réveil. |
| §3.1.5 — voyant occupé | Partiel | Mode suiveur affiché, commandes de groupe refusées au suiveur. Un seul appareil Wi-Fi par point d’accès : ne pas promettre un accès simultané au même point d’accès. Le réseau de banc ouvert ne définit pas une identité de propriétaire. |
| §3.2 — taille, identification, association | Validé jusqu’à trois ; à confirmer à cinq | Le contrôleur prévoit un maître et quatre membres. Identification locale ou distante. Association de deux membres testée ; vérifier cinq appareils physiques et un refus à pleine capacité. |
| §3.2 — exclusivité et séparation | À confirmer | Vérifications d’appartenance dans le contrôleur. Recette à deux groupes, y compris deux demandes concurrentes sur le même voyant, non acquise. |
| §3.2 — groupes temporaires | À confirmer | Appartenance en mémoire de travail ; paramètres utilisateur persistants distincts. Vérifier les redémarrages maître et membre sur la version candidate. |
| §3.2 — perte du maître | Partiel | Bail de 120 s et libération différée pendant une série programmée ou en cours. L’interface signale les pertes mais ne restitue pas clairement la durée restante du bail et ses restrictions. |
| §3.3.1–3 — demande par un autre utilisateur | Manquant | `unpair` et `dissolve` sont des commandes du maître actuel. Ni demande entrante, ni acceptation/refus, ni expiration explicite sans transfert. Concevoir d’abord le parcours avec deux utilisateurs, sans supposer deux téléphones associés au même point d’accès. |
| §3.3.4–6 — libération définitive | Manquant | Le scénario de libération individuelle acceptée et la phase rouge de cinq secondes, y compris après expiration du bail, ne sont pas implémentés. Préserver l’exclusion du maître et l’absence de reprise automatique lors de la conception. |
| §3.4 — disciplines, personnalisation et répétitions | Validé pour le parcours essayé | Huit préréglages et mode personnalisé. Retour utilisateur : partie complète, passage du rechargement, changement de discipline, nouvelles parties et recréation du groupe. Ne vaut pas essai exhaustif des valeurs limites. |
| §3.4 — attente, fin et redémarrage | À confirmer | Deux couleurs à faible niveau en attente, rouge à la fin dans le code. Niveau de base `5` avant adaptation de luminosité. Rendu réel et redémarrage inopiné à valider. |
| §3.4 — réglages | Validé logiciellement | Aperçu, sauvegarde locale, refus des conflits et luminosités du maître en RAM côté membres. L’ancien point « rétablir les réglages » n’est plus un développement à refaire. Confirmer le rendu et la persistance sur le PCB définitif. |
| §3.5 — préparation et confirmations | Validé sur le banc, partiellement | Préparation distincte du lancement, états de disponibilité et résultats par cible. 20 formations du groupe et 40 cycles rapides réussis sur trois C3 dans la campagne documentée. Incidents antérieurs conservés dans la revue. |
| §3.5 — écart maximal de 100 ms | À confirmer | Aucune mesure optique instrumentée. Les ACK, temps de réponse web et observations à l’œil ne prouvent pas le respect de cette exigence. |
| §3.6 — commandes et incidents | À confirmer | États incertains, résultats par cible et mécanisme de reprise présents. Les cas de perte avant ou pendant une commande, de retour d’un membre et de redémarrage restent à valider sur la version candidate. |
| §3.6 — téléphone déconnecté | Partiel | Perte et retour réels vérifiés sur Réglages. Reprise de demandes sans réémission testée logiciellement. Refaire sur téléphone en cours de partie, avec suspension réelle de l’onglet. |
| §3.7 — batterie et alertes | Reporté pour le matériel | Mesure, estimation, diffusion et états d’alerte présents dans les sources. Profils USB sans batterie ; le profil S3 hérite actuellement de la désactivation commune. Calibration et validation électrique non faites. |
| §4 — interface compacte | Validé en mise en page locale | Notifications Groupe et Jeu sous l’en-tête, sans superposition ni capture tactile. Confirmation courte 1,5 s ; erreurs Groupe 8 s. Alertes persistantes et dialogues de confirmation conservés. Vérifier le confort sur le téléphone utilisateur. |
| §2, §7 — PCB, portée et autonomie | Reporté | Le cahier cite encore le C3 ; le PCB cible est le S3 16 Mo. Marge flash favorable, mais pas de conclusion sur le comportement réel. Cinq voyants, groupes 5 + 3, 25 m et étude 50 m restent ouverts. |
| §8 — mise à jour du firmware | Manquant, désormais prioritaire | Mentionnée comme évolution dans le texte initial et demandée explicitement pour téléphone ou ordinateur via Wi-Fi. Le bouton Réglages actuel est désactivé ; aucune route d’installation. |
| §8 — longue absence du téléphone, endurance | Reporté | Ne pas lancer de campagne longue sans accord, scénario, durée et état de départ définis. |

### Sources permettant de reprendre l’audit

- [Contrôleur et bail](../src/Voyant/VoyantController.cpp), [capacités](../src/Voyant/VoyantController.h), [affichage et sauvegarde](../src/App/Application.cpp), [batterie](../../Prestatir_Network/src/Battery/BatteryMonitor.h).
- [Point d’accès](../src/Radio/WifiAccessPoint.cpp), [commandes](../src/Web/WebSocketControl.cpp), [routes](../src/Web/DiagnosticServer.cpp), [profils](../platformio.ini).
- [Groupe](../web/devices.js), [Jeu](../web/game.js), [Réglages](../web/settings.html), [styles](../web/styles.css), [tests web](../test/web/).

## 2. Validation de ce lot

85 tests Node et 6 tests du générateur réussis ; compilation `esp32-c3-clock-trial` réussie, 89,2 % de la partition applicative. Test géométrique local du HTML/CSS avec messages de confirmation injectés : sur Groupe et Jeu, aux largeurs 320 et 390 px et hauteur 568 px, message d’environ 25 px, déplacement vertical du bouton mesuré 0 px, aucune intersection. Ce test de mise en page ne simule pas le firmware. Pas de flash ni de test d’endurance.

## 3. Prochain chantier proposé : OTA locale

**Objectif :** choisir un fichier depuis le navigateur du téléphone ou de l’ordinateur, sans Internet, pour mettre à jour uniquement le voyant connecté. Utiliser une page dédiée accessible depuis Réglages. La première installation du firmware compatible OTA nécessite encore l’USB sur les cartes actuelles.

1. **Livrable de compilation.** Identifier modèle, profil, version, longueur et empreinte. Distinguer l’image applicative du chargeur, de la table de partitions et des images fusionnées. Ne pas proposer une image de diagnostic comme version de production.
2. **Autorisation et authenticité.** Le Wi-Fi actuel est ouvert. Définir qui peut déclencher une mise à jour et comment le voyant vérifie l’origine de l’image. Une somme de contrôle seule ne prouve pas sa provenance. Ne pas activer une route d’écriture anonyme.
3. **Transfert.** Vérifier côté voyant la disponibilité, le modèle et la place dans la partition inactive. Écrire par blocs, sans garder tout le fichier en RAM ni le mettre en cache HTTP. Empêcher les opérations concurrentes pendant l’installation.
4. **Validation et bascule.** Ne sélectionner l’image suivante qu’après transfert complet et contrôles réussis. En cas d’interruption avant validation, conserver l’image courante. Distinguer cet abandon du retour automatique après échec de démarrage, qui dépend du chargeur effectivement installé.
5. **Interface.** Afficher appareil, version actuelle, fichier, progression, vérification, redémarrage et reconnexion. Vérifier à nouveau identité et version avant d’annoncer un succès. Prévoir des erreurs explicites et une procédure USB de récupération.
6. **Recette séparée.** Vérifier fichier invalide, mauvais modèle, coupure de transfert, refus si le voyant est occupé, mise à jour valide, conservation des réglages et nouveau chargement des ressources web. Ne pas faire de première installation sur tout le groupe.

## 4. Fin de projet : campagne autonome, non lancée

Prévoir un pilote local à durée bornée, avec contrôle initial des cartes et arrêt sur anomalie non récupérable. Stocker les événements horodatés localement. Générer un bilan unique : durée réelle, versions, essais tentés/réussis/interrompus, causes, percentiles et maxima, redémarrages, pertes, mémoire avant/après, état final et liens vers les traces utiles. Distinguer une campagne incomplète d’une réussite. Ne pas transmettre les journaux complets à l’assistant par défaut.
