# Mise à jour Wi-Fi des voyants — version, compilation et signature

**OTA** signifie ici installer une nouvelle application sur **un seul voyant** depuis un téléphone ou un ordinateur connecté à son Wi-Fi. Pas besoin d’Internet, de compte GitHub ni d’application mobile pour l’installation. Le premier firmware contenant cette fonction doit être installé par USB sur chaque ancienne carte.

## Installer une mise à jour

1. Copier le fichier `.bin` **signé** du dossier `firmware/<profil>/` sur le téléphone ou le PC avant de quitter Internet. Ne pas utiliser le `firmware.bin` brut de `.pio`.
2. Libérer le groupe, terminer les aperçus et sauvegarder les réglages. Maintenir une alimentation fiable pendant toute l’opération. Pour les essais, préférer une alimentation USB stable.
3. Rejoindre le Wi-Fi du voyant. Ouvrir directement **http://192.168.4.1/ota.html**, ou passer par **Réglages → Mettre à jour ce voyant**. La page Groupe peut créer un groupe automatiquement, la page OTA non.
4. Contrôler la MAC et le profil. Sélectionner le fichier. Comparer la version et l’heure UTC. Le message « Profil compatible » ne signifie pas encore « signature valide ».
5. Appuyer sur **Installer la mise à jour**. Laisser la page ouverte. La barre indique le transfert vers le voyant, pas la validation de l’installation.
6. Attendre le redémarrage. Si le téléphone bascule sur un autre Wi-Fi, rejoindre à nouveau celui du voyant. La page vérifie la même MAC, un nouveau `bootId`, le profil, la version et le build attendus. **Revérifier le voyant** relance uniquement la lecture, pas le transfert.
7. Si le résultat est inconnu, lire la version installée avant toute autre action. Vérifier les réglages. Les autres voyants ne sont pas mis à jour automatiquement.

## Quel numéro choisir ?

La version produit est `custom_version` dans la section `[env]` de [platformio.ini](../platformio.ini). La modifier une seule fois lorsqu’on décide de publier une nouvelle version, pas à chaque essai.

| Exemple | Quand l’utiliser |
|---|---|
| `0.1.0` | Premier prototype avec OTA. |
| `0.1.1` | Correctif compatible, par exemple une erreur d’affichage. |
| `0.2.0` | Nouvelle fonctionnalité pendant le développement. |
| `1.0.0` | Première version déclarée stable après validation. |
| `2.0.0` | Exemple d’évolution incompatible après stabilisation. |

Le build est daté automatiquement en UTC au début de la compilation. Exemple :

```text
firmware/esp32-c3-clock-trial/Prestatir-esp32-c3-clock-trial-v0.1.0-20261215T142921Z.bin
```

`20261215T142921Z` = 15 décembre 2026, 14:29:21 UTC. Vérifier l’heure du PC : le voyant exige un **build strictement plus récent** que celui installé, indépendamment de la version produit. Une correction peut donc être testée sans changer `0.1.0`. Ne pas lancer deux compilations du même profil dans la même seconde. Recompiler d’anciennes sources avec une date nouvelle ne constitue pas une garantie contre une régression fonctionnelle.

La version radio `v9`, la version WebSocket `v:1` et la version produit `0.1.0` sont indépendantes. Une mise à jour OTA ne rend pas compatibles deux protocoles radio différents.

## Compiler et retrouver les fichiers

Le poste initial est déjà configuré. Les scripts [platformio_ota.py](../tools/platformio_ota.py) et [ota_package.py](../tools/ota_package.py) utilisent Python PlatformIO avec `cryptography`. Utiliser **Build** dans PlatformIO ou, depuis la racine sous Windows :

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e esp32-c3-clock-trial
```

| Profil PlatformIO | Usage |
|---|---|
| `esp32-c3-clock-trial` | COM13 du banc lors de la recette, diagnostics et cadence expérimentale. |
| `esp32-c3-devkitm-1` | C3 standard ; non interchangeable avec le profil précédent en OTA. |
| `esp32s3n16r8` | PCB cible S3. Compilation vérifiée seulement ; batterie toujours désactivée dans la configuration commune actuelle. |

Le chemin du paquet est affiché après `OTA:`. Le dossier `firmware/` est ignoré par Git et distinct du cache de build. Les paquets s’accumulent volontairement. Conserver le fichier exact utilisé pour chaque livraison et archiver les anciens séparément. Un changement de profil, de table de partitions, de chargeur ou de clé de confiance nécessite ici une installation USB. Ne jamais envoyer le paquet OTA au flasheur USB brut.

### Clé de signature

**Sauvegarde indispensable :** sur ce poste Windows, la clé privée se trouve dans `%USERPROFILE%\.prestatir\ota-signing.pem`. Elle n’est ni intégrée au firmware ni stockée dans le dépôt. Le fichier local n’est pas chiffré ; protéger le compte Windows et conserver une copie de secours chiffrée hors du PC. Ne jamais publier cette clé, la joindre à une release ou la transmettre aux utilisateurs.

Pour changer de PC, restaurer la même clé à cet emplacement **avant** de compiler. Si elle manque, le build échoue explicitement au lieu de changer de clé en silence. Seul un poste autorisé à signer doit la détenir. En cas de perte sans sauvegarde, une nouvelle clé ne sera pas reconnue par les voyants en service ; prévoir leur réinstallation par USB.

Uniquement pour une **nouvelle flotte indépendante**, sans clé existante :

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -B tools\ota_package.py --init-key
```

Le script refuse d’écraser un fichier existant. Vérifier les droits du fichier sur tout nouveau PC. Pour les tests logiciels, les tests de signature créent une clé temporaire en mémoire.

### GitHub

GitHub ne choisit pas la version. Une fois la version validée, le principe est de conserver les sources dans un commit, marquer ce commit par un **tag** tel que `v0.1.0`, puis créer une **Release** GitHub portant ce tag. Joindre le ou les paquets signés effectivement testés et décrire les profils concernés. Une recompilation produit une autre date : publier le fichier testé, pas une reconstruction non vérifiée. Aucun tag, commit ou envoi GitHub n’est automatique ici.

## Fonctionnement et limites

Le fichier contient un manifeste signé suivi de l’image applicative ESP. Seule la clé publique est compilée dans le voyant. Le serveur contrôle profil, signature ECDSA P-256, date et capacité avant l’écriture. Le transfert se fait par blocs dans la **partition inactive**, sans conserver l’image entière en RAM ni dans un cache HTTP.

Le voyant doit être libre et inactif, sans opération, aperçu, sauvegarde ou incertitude en cours, avec état batterie compatible. Pendant l’écriture, le traitement radio du groupe est suspendu et les commandes web sont refusées. Après vérification SHA-256 du flux et validation ESP-IDF de l’image, le firmware sélectionne la nouvelle partition puis redémarre. L’OTA n’écrit pas la partition des réglages.

- Si le transfert est interrompu **avant la sélection de l’image**, l’ancienne application demeure sélectionnée. La page peut perdre la réponse après la sélection : ne pas déduire un échec d’une déconnexion.
- **Pas de retour automatique garanti** si une image valide démarre mal. Conserver l’accès USB. Le mécanisme ne remplace pas le Secure Boot matériel.
- **Signature uniquement, sans code utilisateur** : toute personne connectée au réseau ouvert et disposant d’un paquet signé plus récent et compatible peut déclencher l’installation. La signature authentifie le fichier, pas la personne ; HTTP n’assure pas la confidentialité. Réaliser la maintenance dans un environnement maîtrisé.

## Contrat HTTP

`GET /api/ota` renvoie la version installée, le profil de build, la capacité en octets de la prochaine partition applicative (hors en-tête du paquet), l’identité et l’état du transfert. `active:false` ne garantit pas que le voyant soit libre : vérifier également `GET /api/status`.

```json
{"version":"0.1.0","build":"20261215T142531Z","profile":"esp32-c3-clock-trial","capacity":1310720,"self":"E4:B3:23:C2:51:E8","bootId":610820932,"active":false}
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

## Recette du 15 décembre 2026

COM13 uniquement, profil `esp32-c3-clock-trial` : amorçage USB `20261215T142454Z`, puis installation depuis le navigateur du PC par Wi-Fi de `20261215T142531Z`. Nouveau démarrage et version confirmés par la page et l’API. Même MAC, nom vide et niveaux 100/100 inchangés, retour libre et inactif. Les autres cartes n’ont pas été flashées.

Refus constatés : format invalide, autre profil, signature incorrecte, contenu altéré et ancienne image signée. Les 13 ressources HTML/CSS/JS et 11 alias ont été contrôlés après redémarrage. Compilations C3 standard, C3 expérimental et S3 réussies. Les derniers exports ont été comparés à l’image USB et leurs signatures vérifiées.

Essai sur téléphone : build C3 expérimental proposé `20261215T142921Z`. L’utilisateur confirme l’installation, le redémarrage du voyant et l’affichage du message de réussite.

Restent à vérifier séparément : coupure en cours de transfert, refus sous charge et en groupe, conservation de réglages non standard, panne de démarrage et PCB S3. Aucune campagne d’endurance effectuée.
