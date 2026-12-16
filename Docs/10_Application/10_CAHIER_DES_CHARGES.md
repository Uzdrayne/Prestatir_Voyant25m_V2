# Prestatir — Guide illustré et cahier des charges de l’application

**Android · iPhone et iPad · Windows | Édition du 15 décembre 2026 | Proposition de périmètre V1**

Une personne doit pouvoir choisir un voyant, en réunir jusqu’à cinq, préparer une discipline et suivre une partie sans Internet. L’application remplace la navigation dans le portail captif. **Les voyants exécutent et synchronisent la partie ; l’application affiche leur état et transmet les demandes de l’utilisateur.** Elle ne pilote pas les autres voyants un par un.

**Lecture :** suivre les écrans ci-dessous, puis consulter le [contrat WebSocket et HTTP, exemples JSON inclus](07_API_WEB_WEBSOCKET_V1.md) et le [contrat de mise à jour](09_MISE_A_JOUR_OTA.md). Ces annexes sont des copies adaptées au dossier autonome. Les chemins de sources cités dans l’API sont indicatifs ; le dépôt n’est pas nécessaire à la lecture.

**Origine des images :** captures des pages web actuelles dans Chrome avec données simulées, noms et adresses fictifs. Largeur mobile 390 px, pages longues dépliées ; bureau 1 280 × 900 px. Ce ne sont ni des maquettes natives ni des essais matériels. Les écrans illustrent des états indépendants : les réglages personnalisés montrés ne sont pas ceux de la partie Standard 10s.

## 1. Première connexion

**Parcours proposé pour l’application, sans équivalent web avant connexion.** Afficher « Connectez-vous au Wi-Fi du voyant », avec **Ouvrir les réglages Wi-Fi** si le système le permet et **Réessayer**. Expliquer que « sans Internet » est normal. Sur le banc, le réseau ressemble à `Prestatir-test-XXXXXX`. Un seul appareil peut s’y associer à la fois. Ne pas attendre l’ouverture du portail captif.

1. Une fois sur le Wi-Fi, lire `GET http://192.168.4.1/api/status`. Montrer le nom et le suffixe de `self` pour permettre de reconnaître le voyant. L’adresse IP est commune à tous les appareils ; le nom peut être vide ou identique à un autre.
2. Ouvrir une connexion partagée `ws://192.168.4.1/ws`. Après `hello`, attendre `welcome` puis un état complet valide du même démarrage. Distinguer « Connexion », « Connecté » et « Groupe prêt ».
3. Si le voyant est libre, proposer **Mon groupe** ou **Réglages**. Le web crée le groupe automatiquement à l’entrée dans Groupe ; conserver ce comportement uniquement après ce choix, jamais au lancement pour une simple consultation. L’accès direct à la maintenance doit laisser le voyant libre.
4. Si le voyant est maître, retrouver son groupe et proposer **Voir la séance** si nécessaire. S’il est membre, indiquer le maître à rejoindre, sans créer de groupe ni transférer la commande.

En cas d’échec, différencier accès local refusé, voyant sans réponse et version de protocole incompatible. Indiquer une action concrète. Pour diagnostiquer une ouverture lente, mesurer séparément Wi-Fi associé → réponse HTTP → premier état valide → contrôles utilisables.

## 2. Constituer le groupe

![Groupe de deux avec un troisième voyant disponible](captures/01-groupe.png)
![Identification du poste 3 avant ajout](captures/02-ajout.png)
![Trois voyants prêts](captures/03-pret.png)

**Exemple : ajouter Poste 3.** Dans « À proximité », toucher **Ajouter**. Le voyant choisi clignote pendant deux secondes (`identify`). La fiche présente son identité. L’utilisateur peut renouveler le clignotement, annuler sans association ou confirmer **Ajouter au groupe** (`pair`). La confirmation porte sur la MAC affichée, même si la liste change entre-temps.

- Le maître compte pour un. Distinguer dans la liste les voisins libres des appareils occupés ou incompatibles. À cinq, bloquer l’ajout et expliquer la limite.
- Après chaque ajout, attendre le reçu puis l’appartenance effective à `members`. Montrer séparément association, joignabilité et synchronisation. Ne pas masquer un membre qui ne répond plus.
- Toucher un membre permet de l’identifier, de retenter un appairage non confirmé ou de le retirer (`unpair`). Toucher le maître donne accès à ses réglages. Le nom sert uniquement à l’affichage.
- Les tests collectifs `green-on` et `green-off` sont disponibles dans l’API hors série. Leur présence dans une vue de diagnostic native est optionnelle ; ne pas les utiliser pour simuler une partie.

## 3. Choisir et préparer

![Catalogue et sélection standard](captures/05-disciplines.png)
![Personnalisation des durées et répétitions](captures/06-personnalisee.png)
![Récapitulatif avant préparation](captures/07-confirmation.png)

Depuis **Choisir une discipline**, charger `GET /api/disciplines`. Afficher les noms et durées du catalogue, sans liste figée dans l’application. En cas d’échec, offrir **Réessayer**, sans fabriquer de valeurs. Distinguer visuellement la sélection ; changer de ligne n’envoie aucune commande.

| Contrôle web à reprendre | Valeurs utilisateur |
|---|---|
| Rechargement, commun aux deux modes | 5 à 180 s, pas de 5 s ; valeur initiale du catalogue |
| Personnalisée : rouge / vert | 0 à 30 s / 1 à 90 s |
| Personnalisée : répétitions | 1 à 20 |

Ne pas ramener un préréglage de 150 ou 300 s au plafond du mode personnalisé. Convertir les secondes en millisecondes à l’envoi. **Préparer les voyants** ouvre un résumé des valeurs et des appareils concernés. Annuler ne change rien. Si le groupe a changé, demander une nouvelle confirmation. Sinon transmettre `series-prepare` avec les quatre valeurs, jamais le seul nom de la discipline.

## 4. Suivre la partie

![Préparation confirmée, en attente du départ](captures/08-depart.png)
![Rechargement avec décompte et action Passer](captures/09-chargement.png)
![Exemple de confirmation d’arrêt](captures/13-arret.png)

**Prêt n’est pas démarré.** Attendre `prepared` et `preparedConfirmed`, sans incertitude, avec membres appairés, joignables, synchronisés et batteries compatibles. Vérifier à nouveau au clic. **Lancer la partie** émet `series-start` une fois. Afficher l’attente du départ programmé (`scheduled`), puis les phases reçues. Pour revenir avant le départ, annuler la préparation (`series-cancel`) et attendre sa confirmation.

Pendant `reloading`, proposer **Passer le rechargement** seulement si la commande est disponible, le groupe joignable et synchronisé et le temps estimé restant strictement supérieur à 500 ms. Après `series-skip-reload`, attendre la phase renvoyée. **Mettre fin à la partie** ouvre une confirmation avec les appareils concernés. « Continuer la partie » ferme la boîte sans rien envoyer. Après confirmation de `series-stop`, distinguer demande envoyée et arrêt confirmé.

![État rouge et secondes restantes](captures/10-rouge.png)
![État vert et secondes restantes](captures/11-vert.png)
![Fin et choix de la suite](captures/12-fin.png)

Le mot de phase, le nombre de secondes et la répétition courante doivent rester lisibles à distance. Recaler le décompte sur `remainingMs` à chaque état, avec une horloge monotone entre deux messages. À zéro, ne jamais inventer la couleur suivante. En cas de perte de liaison, remplacer immédiatement toute indication de phase potentiellement trompeuse par **Liaison perdue**, figer le dernier temps et le signaler comme ancien.

À la fin, présenter le récapitulatif. **Recommencer** confirme puis prépare les mêmes valeurs sans démarrer. **Changer de discipline** revient au choix ; ne pas dissoudre le groupe. La fermeture d’une vue, le verrouillage du téléphone et la perte du Wi-Fi ne sont pas des commandes d’arrêt.

## 5. Libérer ou résoudre un incident

![Confirmation de libération collective](captures/04-liberation.png)
![Membre injoignable et départ indisponible](captures/16-incident.png)
![Connexion au Wi-Fi d’un membre](captures/17-pilote.png)

| Situation | Réponse attendue |
|---|---|
| Libérer le groupe | Confirmer la portée collective, envoyer `dissolve` hors séance active, vérifier le résultat de chaque cible et le retour à `free`. Ne pas recréer le groupe au rafraîchissement. |
| Membre absent | Nommer l’appareil, indiquer le dernier signal s’il est connu, expliquer le blocage et permettre de réessayer quand l’état le permet. |
| Voyant piloté | Afficher l’identité du maître fournie par `owner`. Aucune prise de contrôle ni demande de libération à distance : cette dernière n’existe pas en V1. |
| Résultat partiel ou `uncertain` | Afficher les appareils non confirmés, ne pas annoncer de succès collectif. Proposer la récupération `series-recover` seulement avec `recoveryAvailable` et confirmation humaine. Aucun redémarrage automatique de partie. |

## 6. Réglages et mise à jour

![Réglages locaux et aperçu](captures/14-reglages.png)
![Choix du paquet signé sur un voyant libre](captures/15-ota.png)

**Réglages.** Modifier le nom local (vide pour effacer, sinon 20 caractères et 60 octets UTF-8 maximum) et chaque luminosité (10 à 100 %, pas de 5). Les cases de couleur commandent un aperçu temporaire, pas une sauvegarde. L’arrêter en quittant la vue ou en arrière-plan. **Annuler** abandonne le brouillon. **Sauvegarder** conserve la révision du début d’édition et attend `settings-result`. En cas de conflit, proposer de relire les valeurs sans écraser silencieusement le brouillon. Les membres utilisent les luminosités du maître pendant la séance sans les enregistrer.

**Mise à jour locale.** Depuis Réglages, terminer l’aperçu et traiter le brouillon avant de continuer. Vérifier que le voyant est libre, inactif et disponible. Afficher identité, profil, version et date UTC. L’utilisateur choisit un paquet signé déjà présent sur son appareil. Refuser un profil différent ou une compilation pas plus récente, même si les noms des fichiers se ressemblent.

Après confirmation, afficher la progression et empêcher le double envoi. Le code HTTP `202` annonce un redémarrage, pas un succès. Si nécessaire, guider la reconnexion Wi-Fi. **Revérifier** relit les métadonnées sans renvoyer le fichier. Confirmer uniquement pour le même `self`, un nouveau `bootId`, le profil, la version et la compilation attendus. Sinon afficher « Mise à jour non confirmée ». Aucune clé privée dans l’application.

## 7. Direction artistique et adaptation

![Référence bureau : groupe centré dans une fenêtre large](captures/18-bureau.png)

Conserver la hiérarchie plutôt que reproduire chaque pixel : état de connexion en haut, titre court, contenu principal, puis actions stables à portée de pouce. Une seule action dominante par étape. Diagnostic replié par défaut. Les messages brefs occupent une zone réservée, sans masquer un bouton ni déplacer la prochaine cible. Les erreurs qui exigent une action restent consultables.

| Élément | Référence web |
|---|---|
| Fond, cartes, séparateurs | `#0E0E0E`, `#1B1B1B`, `#2C2C2B` |
| Texte, bouton principal, texte secondaire | `#E2DED5`, `#CFCAC0`, `#8D8A82` |
| Prêt, attente, erreur | `#2EE66B`, `#FFB020`, `#FF3B30` ; toujours doublés d’un mot ou symbole |
| Typographie | Barlow Condensed 500, 700, 800 ; titres courts en capitales, chiffres tabulaires, très grand décompte |
| Formes | Cartes à liseré d’état, rayon 3 px, action principale pleine, secondaire contour, action destructive explicitement nommée |

**Exigences proposées par plateforme :**

- **Android :** tester le routage local quand les données mobiles restent actives, le bouton Retour, la reprise après veille et le choix du fichier système.
- **iPhone et iPad :** expliquer l’autorisation réseau local et son refus, respecter les zones sûres, tester Fichiers, rotation et fenêtre partagée. Ne pas présumer qu’un socket survit à la suspension.
- **Windows :** fenêtre redimensionnable, souris et clavier, tabulation et focus visibles, Échap annule un dialogue sans valider. Garder une colonne de lecture centrée ; sur grand écran, une synthèse latérale est possible sans dupliquer les commandes.
- **Tous :** français, ressources locales, aucun compte, aucun serveur distant obligatoire. Autoriser HTTP/WS en clair uniquement dans le périmètre local nécessaire. Prévoir des cibles tactiles d’au moins 44 pt sur iOS et 48 dp sur Android. Tester agrandissement du texte et lecteur d’écran ; annoncer les changements de phase, pas chaque seconde.

## 8. Règles de fiabilité communes

1. Un service de connexion partagé, indépendant des vues. Remplacer l’état complet à chaque publication valide. Si `stateAck` est négocié, acquitter la révision exacte. Envoyer le ping JSON toutes les 3 s.
2. Après 3 s sans état neuf, même avec des pongs, invalider les contrôles. Vérifier la fraîcheur juste avant tout envoi. Au retour au premier plan, retrouver une identité et un état valides avant de réactiver les actions.
3. Une demande à la fois. Mémoriser l’intention avant l’envoi. `accepted` signifie « en cours ». Vérifier reçu terminal, résultat global, cibles et état final. Un double appui ne produit jamais deux commandes.
4. Si la réponse manque, consulter le journal via `hello.pending` selon l’annexe API. **Ne jamais rejouer automatiquement.** Si l’identité ou le démarrage a changé, isoler l’ancien contexte. En cas de doute, dire « Résultat inconnu », puis relire l’état.

## 9. Recette à fournir sur chaque plateforme

| Essai | Résultat observable attendu |
|---|---|
| Connexion sans Internet, puis refus d’accès local | Utilisable sans portail ; en cas de refus, explication et chemin pour réessayer. Relever les délais de connexion. |
| Un maître seul, puis trois et cinq voyants, dont deux homonymes | Bonne cible identifiée, compte exact, sixième ajout bloqué. |
| Préparation annulée, double appui, partie complète, nouvelle discipline | Aucun départ à la préparation, une seule commande par intention, groupe conservé. |
| Personnalisée aux bornes, préréglage long, passage près de zéro | Valeurs fidèles, pas de troncature, passage indisponible à 500 ms ou moins. |
| Membre perdu, Wi-Fi coupé, veille, redémarrage ou autre voyant à la même IP | Aucun faux succès ni renvoi automatique. Dernier état périmé clairement distingué. |
| Libération puis retour à la page Groupe | Aucun groupe recréé sans geste volontaire. |
| Aperçu, annulation, conflit entre deux vues, sauvegarde et redémarrage | Aperçu temporaire ; seules les modifications confirmées persistent. |
| OTA incompatible, transfert interrompu, puis mise à jour valide sur banc | Erreur explicite ou résultat à vérifier ; succès uniquement après contrôle du redémarrage. |
| Petit écran, tablette et fenêtre Windows réduite | Aucun bouton caché par un message, aucune action inaccessible au défilement ou au clavier. |

**Livraison proposée :** sources et consignes de compilation, versions installables pour les trois cibles, tests de protocole sur états simulés et compte rendu des essais réels avec OS, appareil, version du firmware et écarts connus. Ces cas sont à exécuter, pas des résultats acquis.

**À valider avant chiffrage :** versions minimales des OS, technologie commune ou native, distribution et signature des applications, éventuelle cible macOS distincte. Hors périmètre V1 : cloud, historique de résultats, changement du protocole radio et transfert de propriété entre utilisateurs.
