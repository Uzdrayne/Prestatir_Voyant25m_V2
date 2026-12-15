# Plan d’optimisation et de validation des voyants v9

**15 décembre 2026 · Option 3 retenue · [Bilan des lots A à D](05_REVUE_FIABILITE_2026-12-15.md#bilan-option-3)**

A et B terminés pour le serveur au repos. C et D réalisés dans les limites du banc PC : comparaison avec COM3 et retour au premier plan physique non vérifiés. E à G non lancés.

## 1. Décider du périmètre

**Recommandation : enchaîner A et B, puis faire un point avant de modifier le comportement réseau.** La boucle n’a pas reproduit les pauses de plusieurs secondes. Il est donc utile de réduire le travail répétitif mesurable, mais pas de changer les paramètres Wi-Fi à l’aveugle.

| Option | Contenu | Intervention nécessaire | Point d’arrêt |
|---|---|---|---|
| 1 — Lot par lot | A seul, puis décision pour chaque lot | Aucune pour l’analyse locale | Premier bilan chiffré ou mesure manquante |
| 2 — Bloc ciblé, recommandé | A + B, tests ciblés regroupés | Banc libre si une mesure physique est nécessaire | Bilan avant/après, puis décision sur C et D |
| 3 — Tout le bloc logiciel | A + B + partie PC de C + D, dans la même session | Banc disponible pour les essais courts | Résultats, limites, liste des validations manuelles restantes |

**Hors de ces trois options :** téléphone et manipulations physiques (E), arbitrages fonctionnels (F), recette matérielle et endurance (G). Une autorisation du bloc logiciel ne vaut pas accord pour ces lots. Si un test nécessite un matériel absent, le noter comme non vérifié et poursuivre les tâches indépendantes.

## 2. Point de départ vérifié

| Sujet | Acquis | Limite à garder en tête |
|---|---|---|
| Serveur web | Gzip, ETag, URL versionnées. Sur Réglages à chaud : médiane de 241 à 85 ms, aucun transfert pour les sept dépendances. | Trois visites par version sur PC, pas une mesure sur téléphone. |
| WebSocket | Un état en vol par client qui négocie les ACK. Reconnexion sans rejouer les ordres. | Le pilote Node et le navigateur ne réagissent pas à l’identique aux silences prolongés. |
| Latence | Sur COM13, pics de 224 et 226 ms, traitement applicatif de 0 et 2 ms. | Les anciens pics de 4 à 5 s sur COM3 restent inexpliqués. Deux sockets sur un PC ne représentent pas deux téléphones. |
| Banc | Trois C3 testés ensemble auparavant. Dernier firmware instrumenté sur COM13 uniquement. | Vérifier les cartes, les rôles et les binaires avant toute comparaison ; COM3 n’était plus visible lors des derniers relevés Wi-Fi. |
| Validation | Compilations C3 et S3 réussies. | Une compilation S3 n’est pas une validation du PCB. Les ACK ne mesurent pas l’écart optique. |

Les références de mesure et empreintes restent dans le [rapport de fiabilité](05_REVUE_FIABILITE_2026-12-15.md). Les mentions v6/v7 de certains documents sont historiques : vérifier le code et les dernières entrées du [suivi](01_SUIVI_AVANCEMENT.md) avant de rouvrir un chantier déjà traité.

## 3. Lots de travail

### A — Mesurer le coût de la boucle et de la mémoire · priorité haute

**Prérequis :** aucun pour l’analyse. Même carte et même profil pour toute comparaison physique.

- [x] Identifier les traitements exécutés à chaque tour, à chaque événement et à chaque diffusion : construction de l’état, calculs de disponibilité, sérialisation, nettoyage des clients.
- [x] Réutiliser les mesures existantes du tas, du plus grand bloc libre et des intervalles de boucle. Si nécessaire, ajouter uniquement en diagnostic le temps cumulé et le nombre d’appels des fonctions suspectes, ainsi que la marge de pile.
- [x] Comparer brièvement repos sans abonné, un client, deux clients et chargement HTTP.
- [ ] Isoler le coût des sondes elles-mêmes si une mesure absolue devient nécessaire ; instrumentation identique pour les comparaisons.

**Terminé lorsque :** les postes coûteux sont classés par fréquence et coût observé, avec une référence reproductible. Si aucun coût significatif n’est démontré, conclure sans refonte. Ne pas déduire une fuite mémoire d’une baisse ponctuelle du tas.

### B — Réduire les calculs et allocations inutiles · priorité haute

**Prérequis :** résultats de A. Ne retenir que les pistes étayées.

- [x] Examiner les reconstructions de l’état complet entre deux publications. Conserver la fraîcheur des données utilisées par les commandes.
- [x] Évaluer la sérialisation : pas de refonte justifiée au repos. Espacer le nettoyage de secours uniquement.
- [x] Vérifier les périodes sans client et conserver la vérification des expirations à chaque tour. Calcul de période par soustraction non signée vérifié par lecture, sans simulation de débordement sur carte.
- [x] Comparer le même scénario avant/après, en séparant le gain de temps, de mémoire et de taille flash.

**Terminé lorsque :** un gain mesuré est reproductible sans dégradation observable de la fraîcheur des états, des reçus ou de la mémoire disponible. Écarter une optimisation qui ajoute de la complexité sans gain. Ne pas réduire la pile sur la seule base du test au repos.

### C — Isoler les pics Wi-Fi et WebSocket · priorité haute

**Prérequis :** banc libre ; indépendant de B. Fixer le binaire pendant chaque comparaison.

- [x] Reprendre [le test de latence](../test/web/check_latency.cjs) et [le contrôle HTTP](../test/web/check_http.cjs). Garder les mesures de COM13 comme référence, sans répéter systématiquement tous les scénarios.
- [ ] Si COM3 est disponible, comparer les deux cartes à position, client, profil et charge identiques. Ne changer qu’un facteur par essai.
- [ ] En cas de pic, corréler les intervalles côté client, l’attente dans le serveur, la boucle, les erreurs réseau et le boot. Ne pas soustraire directement les horloges PC et ESP.
- [x] Si le problème n’est pas reproduit, préciser quelles hypothèses restent ouvertes. Si une piste se confirme, proposer un essai isolé et réversible avant de changer un réglage par défaut.

**Terminé lorsque :** le retard est localisé ou ses limites sont explicitement documentées. Une absence de pic sur quelques secondes ne clôt pas l’incident. La comparaison sur téléphone relève de E.

### D — Reprise et cohérence des quatre pages · priorité moyenne

**Prérequis :** tests locaux possibles indépendamment de C ; navigateur réel sur banc libre.

- [x] Parcourir Groupe, Séance, Jeu et Réglages sur carte libre ; vérifier les contrôles et la perte réelle de liaison sur Réglages.
- [x] Tester par simulation le retour au premier plan, les conflits d’onglets, le redémarrage et le résultat inconnu.
- [ ] Confirmer le retour au premier plan réel et les deux onglets avec demande en attente sur appareil.
- [x] Vérifier qu’un navigateur ayant gardé les anciennes ressources récupère les bonnes versions après mise à jour.

**Terminé lorsque :** aucune commande répétée automatiquement, aucun état périmé présenté comme actuel, aucune sauvegarde confirmée par le mauvais onglet. Ajouter une régression ciblée pour chaque défaut corrigé.

### E — Comparaison sur téléphone · intervention à prévoir

**Retour utilisateur du 15 décembre 2026 (essai exploratoire, hors campagne comparative)** : groupe de trois voyants, passage du rechargement, partie complète, changement de discipline, nouvelles parties, libération puis recréation du groupe. Aucun blocage rapporté. Les notifications d’information sont parfois trop grandes et recouvrent le prochain bouton à toucher. Piste ergonomique non bloquante : réserver un emplacement compact hors des commandes, sans masquer les erreurs. Téléphone, navigateur et délais non relevés.

**Prérequis :** un téléphone disponible et le même voyant que pour C. Clients successifs, le point d’accès n’accepte qu’un appareil Wi-Fi à la fois.

- [ ] Comparer PC et téléphone au même emplacement. Relever appareil, navigateur, connexion sans Internet, délai jusqu’au premier état et incidents.
- [ ] Tester mise en veille, réveil, changement d’onglet et retour après perte du réseau. Vérifier Android et iOS selon le matériel disponible.

**Terminé lorsque :** les écarts constatés sont rattachés à des conditions précises. Ne pas généraliser à une plateforme non essayée.

### F — Décisions fonctionnelles et préparation du PCB · accord distinct

- [ ] Confronter le [cahier des charges](00_Cahier_des_charges_refonte.md) à la v9 : classer chaque écart restant en absent, partiel, implémenté non validé ou validé. Vérifier notamment la libération du groupe et les réglages déjà intégrés.
- [ ] Décider séparément des évolutions visibles par l’utilisateur. Ne pas mêler ajout de fonctionnalité, optimisation et changement de protocole dans le même lot.
- [ ] Préparer une matrice des profils [PlatformIO](../platformio.ini) : C3 standard, C3 diagnostic, C3 expérimental, S3. Documenter les différences et les prérequis de validation, sans généraliser les paramètres expérimentaux.

**Terminé lorsque :** chaque fonctionnalité restante a un statut, une décision attendue et un test d’acceptation. Aucun déploiement automatique sur le PCB réel.

### G — Recette finale et endurance · reportées

**Prérequis :** version candidate figée, matériel adapté et accord explicite pour les essais longs.

- [ ] Reprendre la [recette matérielle](TESTS_MATERIEL.md) et distinguer les preuves sur C3 des validations à réaliser sur S3 : alimentation, batterie, autonomie et fonctionnement réel.
- [ ] Prévoir la validation optique indépendante de l’objectif de 100 ms, les configurations à cinq voyants et plusieurs groupes, ainsi que les cas dégradés prévus au cahier des charges.
- [ ] Définir ensemble le budget d’endurance, les scénarios, les critères d’arrêt et les statistiques avant de lancer la campagne. Surveiller redémarrages, erreurs, pertes de liaison et évolution du tas.

**Terminé lorsque :** les critères retenus sont mesurés et les échecs conservés. Toute limite non testée reste explicitement ouverte.

## 4. Règles d’exécution pour limiter le coût

1. Une lecture ciblée par lot. Réutiliser les outils existants et ne remonter que les synthèses, pas les journaux complets.
2. Regrouper les tests automatisés par changement cohérent. Compiler les profils touchés avant tout flash ; ne flasher que si la mesure le justifie.
3. Pour les essais courts : 3 à 5 cycles au maximum par scénario ; pour la latence, une fenêtre de 20 pings par condition. Pas de répétition sans hypothèse nouvelle.
4. Avant toute intervention physique, vérifier identité et disponibilité. Si un groupe est occupé, ne pas le modifier sans accord. À la fin, vérifier l’état du banc et restaurer le réseau du PC.
5. Arrêter le lot si le gain est indémontrable, si une régression apparaît ou si une décision change le comportement attendu. Conserver les échecs et proposer la suite sans élargir le périmètre.

## 5. Format du bilan

Pour chaque lot : **hypothèse → modification ou décision de ne rien changer → mesure avant/après → limites → prochaine décision**. Indiquer carte, profil, effectif et conditions si le matériel a été utilisé. Mettre les résultats détaillés dans le rapport, le dernier point de reprise dans le suivi et cocher ici uniquement les éléments vérifiés.
