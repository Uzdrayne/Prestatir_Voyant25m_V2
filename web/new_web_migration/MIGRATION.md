# Nouvelle interface Prestatir : migration appliquée

Ce dossier conserve la proposition initiale ; la version active est dans `../`.

## Fichiers concernés
| Fichier | Action |
|---|---|
| `index.html` | **Remplace** l'ancien (page unique : groupe + proximité + test du vert). |
| `devices.js` | **Remplace** l'ancien (tout le rendu, les feuilles, le groupe automatique). |
| `styles.css` | **Remplace** l'ancien (même palette, nouveaux composants). |
| `common.js` | **Remplace** : une seule ligne ajoutée, `command,` dans `window.prestatir`. |
| `connection.js` | Inchangé (copie fournie pour avoir un dossier complet). |
| `test.html`, `test.js` | **Supprimés** ; ils ne sont plus embarqués ni servis. |

## Modifs côté firmware / serveur
- Aucune route dédiée à retirer : le serveur expose les fichiers générés automatiquement depuis `web/`.
- Aucun changement de protocole WebSocket.
- Si les fichiers sont embarqués (LittleFS, tableaux C...), les régénérer.

## Comportement à connaître
- **Groupe automatique** : dès que la connexion radio est prête et que le voyant est libre, la page envoie `create`. Un ajout ou un test demandé pendant cette création est envoyé dès que le voyant devient `leader`. Après une libération volontaire, le groupe n'est pas recréé tant qu'une action ne le nécessite pas ou que la page n'est pas rechargée.
- La création automatique est abandonnée après 12 s sans confirmation, avec un message d'erreur ; une action ultérieure peut la relancer.
- **Toasts** : ils reprennent le texte de `#operation-state` calculé par `common.js`. Les erreurs de `showError` s'affichent dans un bandeau sous l'en-tête.
- **Détail par cible** : dans « Diagnostic et accès » et dans la feuille « Test du vert ».
- **Éléments à garder dans le HTML** : `common.js` exige les ids `access-point`, `connection`, `operation-state`, `operation-targets`, `report-title`, `action-error`.
- **Noms** : inchangés (`api.name`). Les slots affichent le dernier mot du nom (ex. `00C1D2`), à revoir si tu ajoutes un renommage.
- **Tri** : les voyants à proximité sont triés par MAC (ordre stable, pour que les cartes ne bougent pas sous le doigt) ; l'âge de l'annonce se met à jour sur place.
- **Recherche** supprimée (16 voyants max).
- Le bandeau « Prototype » et l'avertissement « ne pas utiliser pour le tir » ont été retirés de l'interface de développement. La feuille « Test du vert » conserve les indications de fonctionnement et de confirmation des sorties.

## À vérifier sur le matériel (non testé avec un vrai voyant)
1. `create` puis `pair` enchaînés : le rôle passe bien à `leader` dans l'état suivant.
2. `identify` envoyé depuis un voyant sans groupe (ouverture de la feuille d'un voyant à proximité).
3. `green-off` n'est proposé qu'au maître.
4. Navigateurs : `<dialog>` (iOS 15.4+) et `popover` (Chrome 114+, Safari 17+). Sans `popover`, le toast reste affiché mais passe derrière les feuilles.
5. Réseau captif : l'affichage a été vérifié sur téléphone via un petit serveur web ; tester aussi dans la fenêtre de connexion automatique du téléphone.
