# Mise à jour Wi-Fi des voyants — version, compilation et signature

**OTA** signifie ici installer une nouvelle application sur **un seul voyant** depuis un téléphone ou un ordinateur connecté à son Wi-Fi. Pas besoin d’Internet, de compte GitHub ni d’application mobile pour l’installation. Le premier firmware contenant cette fonction doit être installé par USB sur chaque ancienne carte.

## Migration USB des C3 de 4 Mo

Les deux profils C3 utilisent [la même table](../partitions/ota_4mb.csv). Chaque application dispose de 2 031 616 octets (1 984 Kio) au lieu de 1 310 720. `app0` commence à `0x10000`, `app1` à `0x200000`. Les pages sont intégrées à l’application : il n’y a plus de partition SPIFFS. Les anciennes données SPIFFS éventuelles ne sont pas conservées. NVS, otadata et coredump gardent leurs emplacements.

**Une fois par carte**, sur alimentation stable et hors groupe, faire un téléversement USB complet du bon profil (`pio run -e <profil> -t upload --upload-port <port>`), sans effacement global. Vérifier que le flash inclut la table à `0x8000`, le sélecteur `boot_app0.bin` à `0xe000` et l’application à `0x10000`. L’ancienne application secondaire n’est plus utilisable. Un paquet Wi-Fi seul ne déplace pas `app1`, même si son profil est accepté.

Après redémarrage, vérifier la MAC, le profil, le build et `capacity: 2031616` sur `GET /api/ota`. Même si cette capacité est déjà correcte, passer de `esp32-c3-devkitm-1` à `c3-test` ou de `esp32-c3-battery` à `c3-pcb` exige un flash USB : le nom du profil est signé.

## Installer une mise à jour

**Développement : `PTOTA002` uniquement.** Flasher une première fois par USB les cartes `PTOTA001`, puis exporter un build ultérieur pour l’essai Wi-Fi. Aucun pont entre formats. L’identité signée combine `custom_ota_product = voyant25m-v2` et le profil PlatformIO exact, qui distingue les variantes matérielles et expérimentales.

1. Copier le fichier `.bin` **signé** du dossier `firmware/<profil>/` sur le téléphone ou le PC avant de quitter Internet. Ne pas utiliser le `firmware.bin` brut de `.pio`.
2. Libérer le groupe, terminer les aperçus et sauvegarder les réglages. Maintenir une alimentation fiable pendant toute l’opération. Pour les essais, préférer une alimentation USB stable.
3. Rejoindre le Wi-Fi du voyant. Ouvrir directement **http://192.168.4.1/ota.html**, ou passer par **Réglages → Mettre à jour ce voyant**. La page Groupe peut créer un groupe automatiquement, la page OTA non.
4. Contrôler la MAC, le produit et le profil. Sélectionner le fichier. Comparer la version et l’heure UTC. La compatibilité affichée ne garantit pas la signature.
5. Appuyer sur **Installer la mise à jour**. Laisser la page ouverte. La barre indique le transfert vers le voyant, pas la validation de l’installation.
6. Attendre le redémarrage. Si le téléphone bascule sur un autre Wi-Fi, rejoindre à nouveau celui du voyant. La page vérifie la même MAC, un nouveau `bootId`, le format, le produit, le profil, la version et le build attendus. **Revérifier l’appareil** relance uniquement la lecture, pas le transfert.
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
firmware/c3-test/Prestatir-voyant25m-v2-c3-test-v0.1.0-20261216T210000Z.bin
```

`20261216T210000Z` = 16 décembre 2026, 21:00 UTC. Vérifier l’heure du PC : le voyant exige un **build strictement plus récent** que celui installé, indépendamment de la version produit. Une correction peut donc être testée sans changer `0.1.0`. Ne pas lancer deux compilations du même profil dans la même seconde. Recompiler d’anciennes sources avec une date nouvelle ne constitue pas une garantie contre une régression fonctionnelle.

La version radio `v9`, la version WebSocket `v:1` et la version produit `0.1.0` sont indépendantes. Une mise à jour OTA ne rend pas compatibles deux protocoles radio différents.

## Compiler et retrouver les fichiers

Le poste initial est déjà configuré. Les scripts [platformio_ota.py](../tools/platformio_ota.py) et [ota_package.py](../tools/ota_package.py) utilisent Python PlatformIO avec `cryptography`. Utiliser **Build** dans PlatformIO ou, depuis la racine sous Windows :

```powershell
$env:PRESTATIR_OTA_PACKAGE = "1"
try { & "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e c3-test }
finally { Remove-Item Env:\PRESTATIR_OTA_PACKAGE }
```

| Profil PlatformIO | Usage |
|---|---|
| `c3-test` | Banc USB, batterie désactivée (par défaut). |
| `c3-pcb` | PCB final ESP32-C3-WROOM-02U, 4 Mo, batterie activée. |

Le chemin du paquet est affiché après `OTA:`. Le dossier `firmware/` est ignoré par Git et distinct du cache de build. Les paquets s’accumulent volontairement. Conserver le fichier exact utilisé pour chaque livraison et archiver les anciens séparément. Un changement de profil, de table de partitions, de chargeur ou de clé de confiance nécessite ici une installation USB. Ne jamais envoyer le paquet OTA au flasheur USB brut.

### Clé de signature

**La clé privée est la capacité de signer des mises à jour acceptées par les voyants.** Le firmware embarque uniquement la clé publique. La clé privée locale d’origine se trouve dans `%USERPROFILE%\.prestatir\ota-signing.pem` et n’est pas chiffrée. Après conversion, le dépôt privé contient `tools/ota-signing-key.pem`, chiffrée avec une phrase de passe d’au moins 16 caractères. La phrase de passe ne doit être ni committée, ni inscrite dans le dépôt, ni envoyée aux utilisateurs.

Pour transformer une flotte existante, depuis la racine du dépôt, exécuter une fois dans un terminal :

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -B tools\ota_package.py --export-public-key
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -B tools\ota_package.py --encrypt-existing-key
```

La première commande exporte uniquement la clé publique DER vers `tools/ota-signing-public.der`, nécessaire pour compiler sans clé privée. La seconde demande deux fois une phrase de passe sans l’afficher (via l’invite sécurisée Windows), lit la clé existante et refuse d’écraser un fichier chiffré déjà présent. Elle ne génère pas une nouvelle clé et ne modifie pas la clé locale d’origine. Ajouter au dépôt `tools/ota-signing-public.der` et `tools/ota-signing-key.pem` (chiffrée), jamais le mot de passe ni la clé locale. Transférer et sauvegarder la phrase de passe via un gestionnaire de mots de passe, séparément du dépôt.

Une fois le fichier chiffré récupéré depuis le dépôt sur chaque PC, un build PlatformIO demande la phrase de passe dans le terminal. Pour un build non interactif, la fournir dans `PRESTATIR_OTA_KEY_PASSWORD` dans l’environnement du processus ; ne jamais écrire la valeur littéralement dans un script versionné. Si le build est lancé depuis un outil qui ne peut pas présenter cette invite, utiliser le terminal intégré avec la commande PlatformIO documentée ci-dessus.

Pour un build avant l’ajout de la clé chiffrée, le script conserve la compatibilité avec la clé locale existante. Si aucune clé ne peut être chargée, le build échoue explicitement plutôt que de changer la clé en silence. En cas de perte simultanée de la clé ou de sa phrase de passe, une nouvelle clé ne sera pas reconnue par les voyants en service ; prévoir leur réinstallation par USB. Une clé en clair dans l’historique Git reste exposée même après suppression du fichier : le caractère privé du dépôt limite les lecteurs, mais ne remplace pas le chiffrement.

### Build de débogage sans paquet OTA

Le paquet `.bin` signé n’est nécessaire que pour une mise à jour par Wi-Fi. Pour déboguer sans saisir la phrase de passe et sans exporter ce paquet, conserver la clé publique versionnée et désactiver la génération pour cette compilation :

```powershell
$env:PRESTATIR_OTA_PACKAGE = "0"
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e c3-test
Remove-Item Env:\PRESTATIR_OTA_PACKAGE
```

Par défaut `custom_ota_package = 0` : seule la clé publique est nécessaire. La variable `PRESTATIR_OTA_PACKAGE` est prioritaire. Seul un export activé charge la clé privée. Le `.bin` brut de `.pio/build` n’est pas un paquet OTA installable. Les anciens exports sont conservés.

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
{"version":"0.1.0","build":"20261216T221154Z","format":"PTOTA002","product":"voyant25m-v2","profile":"c3-test","capacity":2031616,"self":"AC:EB:E6:4B:66:54","bootId":4017280878,"available":true,"active":false}
```

`POST /api/ota` : corps binaire brut, `Content-Type: application/octet-stream`, longueur connue, pas de `multipart/form-data` ni de transfert chunked. En-tête `X-Prestatir-Target: <self>/<bootId>` construit à partir de la lecture précédente. Ce contrôle évite d’installer sur un autre voyant après un changement de réseau ; ce n’est pas un mot de passe.

- `202 {"rebooting":true}` : image sélectionnée ; relire les métadonnées après redémarrage.
- `409 {"error":"busy"}` : appareil indisponible ou autre installation en cours.
- `400 {"error":"..."}` : `target` ou `origin` (contexte), `format`, `profile`, `signature`, `not-newer`, `capacity` (paquet refusé), `flash`, `hash`, `image`, `boot` (échec d’installation). Timeout ou coupure : consulter la version et ne pas renvoyer automatiquement.

`available` indique la dernière décision de la boucle métier. Le serveur reprend le verrou avant écriture et peut encore refuser avec `busy`. `product` indique un produit incompatible (HTTP 400).

### Format `PTOTA002`

| Octets inclus | Contenu |
|---|---|
| 0–7 | ASCII `PTOTA002` |
| 8–39 | Profil PlatformIO ASCII, complété de zéros |
| 40–55 | Version produit ASCII, complétée de zéros |
| 56–71 | UTC ASCII `YYYYMMDDTHHMMSSZ` |
| 72–75 | Taille de l’image seule, entier 32 bits little-endian |
| 76–107 | SHA-256 de l’image, 32 octets |
| 108–139 | Identifiant produit ASCII, complété de zéros |
| 140–211 | Signature ECDSA P-256/SHA-256 des octets 0–139, DER complété de zéros à 72 octets |
| 212–fin | Image applicative PlatformIO inchangée |

## Recette PTOTA002 du 16 décembre 2026

COM7 seul, `esp32-c3-devkitm-1` : amorçage USB `20261216T203638Z`, puis transfert Wi-Fi via l’API du paquet signé `20261216T204805Z` (0.1.0). Signature vérifiée localement et image identique au binaire de compilation. SHA-256 du paquet : `778956cec1fce4e11c5e165a51ead5b4b066fb9f85c8e5fc24820bed5deef337`.

Refus HTTP 400 vérifiés sur des copies modifiées (format v1, produit, profil, signature). Paquet intact accepté (202), nouvelle date et nouveau `bootId` confirmés sur la même MAC. Nom et luminosités 60/60 conservés, voyant libre et série inactive. Réinstallation du même paquet refusée (`not-newer`) sans redémarrage. 16 ressources et 13 alias versionnés vérifiés. Cette recette ne couvre pas le transfert depuis l’interface navigateur ni le PCB S3.

## Recette historique du 15 décembre 2026 (PTOTA001 uniquement)

COM13 uniquement, profil `esp32-c3-clock-trial` : amorçage USB `20261215T142454Z`, puis installation depuis le navigateur du PC par Wi-Fi de `20261215T142531Z`. Nouveau démarrage et version confirmés par la page et l’API. Même MAC, nom vide et niveaux 100/100 inchangés, retour libre et inactif. Les autres cartes n’ont pas été flashées.

Refus constatés : format invalide, autre profil, signature incorrecte, contenu altéré et ancienne image signée. Les 13 ressources HTML/CSS/JS et 11 alias ont été contrôlés après redémarrage. Compilations C3 standard, C3 expérimental et S3 réussies. Les derniers exports ont été comparés à l’image USB et leurs signatures vérifiées.

Essai sur téléphone : build C3 expérimental proposé `20261215T142921Z`. L’utilisateur confirme l’installation, le redémarrage du voyant et l’affichage du message de réussite.

Restent à vérifier séparément : coupure en cours de transfert, refus sous charge et en groupe, conservation de réglages non standard, panne de démarrage et PCB S3. Aucune campagne d’endurance effectuée.
