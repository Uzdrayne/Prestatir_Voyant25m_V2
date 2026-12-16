# Mise à jour Wi-Fi — contrat pour le client

## Installer une mise à jour

1. Copier le fichier `.bin` **signé** du dossier `firmware/<profil>/` sur le téléphone ou le PC avant de quitter Internet. Ne pas utiliser le `firmware.bin` brut de `.pio`.
2. Libérer le groupe, terminer les aperçus et sauvegarder les réglages. Maintenir une alimentation fiable pendant toute l’opération. Pour les essais, préférer une alimentation USB stable.
3. Rejoindre le Wi-Fi du voyant. Ouvrir directement **http://192.168.4.1/ota.html**, ou passer par **Réglages → Mettre à jour ce voyant**. La page Groupe peut créer un groupe automatiquement, la page OTA non.
4. Contrôler la MAC et le profil. Sélectionner le fichier. Comparer la version et l’heure UTC. Le message « Profil compatible » ne signifie pas encore « signature valide ».
5. Appuyer sur **Installer la mise à jour**. Laisser la page ouverte. La barre indique le transfert vers le voyant, pas la validation de l’installation.
6. Attendre le redémarrage. Si le téléphone bascule sur un autre Wi-Fi, rejoindre à nouveau celui du voyant. La page vérifie la même MAC, un nouveau `bootId`, le profil, la version et le build attendus. **Revérifier le voyant** relance uniquement la lecture, pas le transfert.
7. Si le résultat est inconnu, lire la version installée avant toute autre action. Vérifier les réglages. Les autres voyants ne sont pas mis à jour automatiquement.

## Fonctionnement et limites

Le fichier contient un manifeste signé suivi de l’image applicative ESP. Seule la clé publique est compilée dans le voyant. Le serveur contrôle profil, signature ECDSA P-256, date et capacité avant l’écriture. Le transfert se fait par blocs dans la **partition inactive**, sans conserver l’image entière en RAM ni dans un cache HTTP.

Le voyant doit être libre et inactif, sans opération, aperçu, sauvegarde ou incertitude en cours, avec état batterie compatible. Pendant l’écriture, le traitement radio du groupe est suspendu et les commandes web sont refusées. Après vérification SHA-256 du flux et validation ESP-IDF de l’image, le firmware sélectionne la nouvelle partition puis redémarre. L’OTA n’écrit pas la partition des réglages.

- Si le transfert est interrompu **avant la sélection de l’image**, l’ancienne application demeure sélectionnée. La page peut perdre la réponse après la sélection : ne pas déduire un échec d’une déconnexion.
- **Pas de retour automatique garanti** si une image valide démarre mal. Conserver l’accès USB. Le mécanisme ne remplace pas le Secure Boot matériel.
- **Signature uniquement, sans code utilisateur** : toute personne connectée au réseau ouvert et disposant d’un paquet signé plus récent et compatible peut déclencher l’installation. La signature authentifie le fichier, pas la personne ; HTTP n’assure pas la confidentialité. Réaliser la maintenance dans un environnement maîtrisé.

## Contrat HTTP

`GET /api/ota` renvoie la version installée, le profil de build, la capacité en octets de la prochaine partition applicative (hors en-tête du paquet), l’identité et l’état du transfert. `active:false` ne garantit pas que le voyant soit libre : vérifier également `GET /api/status`.

```json
{"version":"0.1.0","build":"20261215T142531Z","profile":"esp32-c3-clock-trial","capacity":1310720,"self":"02:00:00:00:00:01","bootId":610820932,"active":false}
```

`POST /api/ota` : corps binaire brut, `Content-Type: application/octet-stream`, longueur connue, pas de `multipart/form-data` ni de transfert chunked. En-tête `X-Prestatir-Target: <self>/<bootId>` construit à partir de la lecture précédente. Ce contrôle évite d’installer sur un autre voyant après un changement de réseau ; ce n’est pas un mot de passe.

- `202 {"rebooting":true}` : image sélectionnée ; relire les métadonnées après redémarrage.
- `409 {"error":"busy"}` : appareil indisponible ou autre installation en cours.
- `400 {"error":"..."}` : `target` ou `origin` (contexte), `format`, `profile`, `signature`, `not-newer`, `capacity` (paquet refusé), `flash`, `hash`, `image`, `boot` (échec d’installation). Timeout ou coupure : consulter la version et ne pas renvoyer automatiquement.

### Format `PTOTA001`

| Octets inclus | Contenu |
|---|---|
| 0–7 | ASCII `PTOTA001` |
| 8–39 | Profil PlatformIO ASCII, complété de zéros |
| 40–55 | Version produit ASCII, complétée de zéros |
| 56–71 | UTC ASCII `YYYYMMDDTHHMMSSZ` |
| 72–75 | Taille de l’image seule, entier 32 bits little-endian |
| 76–107 | SHA-256 de l’image, 32 octets |
| 108–179 | Signature ECDSA P-256/SHA-256 des octets 0–107, DER complété de zéros à 72 octets |
| 180–fin | Image applicative PlatformIO inchangée |

