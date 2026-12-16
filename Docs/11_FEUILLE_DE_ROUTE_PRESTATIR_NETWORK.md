# Reprise du 17 décembre 2026 — Prestatir Network

**Commencer par le lot 6.2 : mutualiser les deux scripts OTA du voyant.** Le premier
objectif est de compiler `c3-test` et `c3-pcb` depuis le socle, sans script Python
propre au voyant, sans signature et sans modifier les clés existantes.

Ordre proposé : **6.2 OTA → 6.3 batterie → 7.2 à 7.6 web → validation sur un projet neuf**.
Les cases ci-dessous indiquent le travail restant, pas des fonctionnalités déjà livrées.

## État de départ au 16 décembre au soir

- Le [voyant](../platformio.ini) utilise [Prestatir Network](../../Prestatir_Network/README.md)
  par `symlink://../Prestatir_Network`. Travailler sur les deux dépôts ensemble.
- COM3 et COM7 : dernier flash `c3-test`, build `20261216T221154Z`. Les nettoyages
  de `GroupRadio` et `HardwareSettings` ont ensuite été compilés et testés sur PC,
  **pas reflashés**.
- PCB final : ESP32-C3-WROOM-02U, 4 Mo, débranché en fin de session. Dernier flash
  sur COM12 : `esp32-c3-battery`, build `20261216T220557Z`. La nouvelle table est
  déjà installée, mais le passage au profil `c3-pcb` exige encore un **flash USB**.
  Vérifier le port et la MAC à la reconnexion. Le S3 reste une cible du socle uniquement.
- Les deux [partitions OTA](../partitions/ota_4mb.csv) font chacune 2 031 616 octets.
  Le démarrage USB et la capacité annoncée sont vérifiés, pas encore l’aller-retour
  Wi-Fi signé sur cette nouvelle table.
- [Historique des extractions](10_SUITE_PRESTATIR_NETWORK.md) ·
  [résultats et limites](01_SUIVI_AVANCEMENT.md) ·
  [guide développeur](../../Prestatir_Network/Docs/Utilisation/00_Demarrage.md).

## Lot 6.2 — Finaliser l’OTA commune

Le format `PTOTA002`, l’installateur et la page OTA sont déjà communs. Il reste
à déplacer la gestion des clés et à automatiser le chargement du script de build.

### Architecture cible proposée

```text
Prestatir_Network/
├── src/
│   └── Ota/
├── tools/
│   ├── embed_web.py
│   ├── platformio_web.py
│   ├── platformio_ota.py
│   ├── ota_format.py
│   └── ota_keys.py             ← gestion générique, aucune clé du produit
└── Docs/Utilisation/

Prestatir_Voyant25m_V2/
├── src/
├── web/
├── partitions/ota_4mb.csv
├── keys/ota-signing-public.der ← clé publique du voyant
└── platformio.ini
```

**Le socle fournit les outils, pas les clés.** Chaque produit conserve sa propre
identité et sa propre paire de clés. Cible proposée : clé privée chiffrée dans
un stockage sécurisé hors des dépôts, phrase de passe séparée. Préserver la paire
existante du voyant. Ne rien supprimer ni régénérer pendant la migration.

### Première passe, sans matériel

1. [ ] Comparer les adaptateurs actuels du voyant
   ([chargement](../tools/platformio_ota.py), [gestion des clés](../tools/ota_package.py))
   au [configurateur commun](../../Prestatir_Network/tools/platformio_ota.py)
   et au [chargement web](../../Prestatir_Network/tools/platformio_web.py).
   Vérifier à quel moment PlatformIO doit générer les en-têtes et enregistrer les dépendances.
2. [ ] Extraire `ota_keys.py`. Résoudre les chemins à partir du projet consommateur,
   jamais du dossier de la bibliothèque. Vérifier la correspondance avec la clé publique
   déjà embarquée avant de basculer. Documenter sauvegarde et restauration.
3. [ ] Déclencher la configuration OTA une seule fois si `custom_ota_product` est
   défini. Sans cette option, le capteur doit compiler sans clé ni page OTA.
   Conserver la priorité de `PRESTATIR_OTA_PACKAGE` sur `custom_ota_package`.
4. [ ] Adapter les tests et la [documentation OTA](09_MISE_A_JOUR_OTA.md).
   Retirer les anciens scripts et `extra_scripts` du voyant seulement après validation.
   Vérifier le contenu résiduel de `tools` avant d’envisager sa suppression.

Configuration OTA visée dans le produit, en complément du profil et du portail :

```ini
custom_network_web = web
custom_ota_product = voyant25m-v2
custom_version = 0.1.0
custom_ota_package = 0
```

Point de départ depuis le terminal PlatformIO du voyant :

```powershell
$env:PRESTATIR_OTA_PACKAGE = "0"
pio run -e c3-test -e c3-pcb
pio run -d ..\Prestatir_Network
```

**Critère de sortie logiciel :** deux compilations successives sans accès à la clé
privée ni export signé, date réellement présente dans chaque image, profils distincts
et tests de signature avec clés temporaires. Le projet sans OTA compile également.

### Recette matérielle, dès que les cartes sont disponibles

- [ ] Sur un C3 de test libre, utiliser deux exports signés explicitement demandés,
  du même profil et de dates croissantes. Vérifier `app0 → app1 → app0`, le nouveau
  `bootId`, la capacité, la MAC et les réglages après chaque redémarrage.
- [ ] Vérifier le refus d’un autre produit, d’un mauvais profil et d’un ancien build.
- [ ] Recharger le PCB, vérifier l’alimentation et le flasher en USB avec `c3-pcb`.
  Contrôler `/api/ota` et la batterie avant de tester un paquet signé `c3-pcb`.
  Ne pas attendre la disponibilité du PCB pour avancer sur les tests logiciels.

## Lot 6.3 — Extraire la gestion batterie avant la suite du web

Point de départ : [BatteryMonitor](../src/Hardware/BatteryMonitor.cpp) et
[acquisition dans Application](../src/App/Application.cpp). Pour un produit LiPo 1S,
viser une configuration par **broche ADC** et **facteur de reconstruction facultatif**
(`Vbatterie / Vadc`, 2 par défaut). Aucun nom d’API n’est encore figé.

- [ ] Extraire acquisition périodique, filtrage, estimation indicative, états,
  délais, décision de veille et données de diagnostic. Garder la logique de calcul
  testable sans Arduino.
- [ ] Conserver un mode explicitement désactivé sur USB. Ne jamais interpréter une
  mesure absente ou invalide comme 0 %. Laisser au produit les alertes LED et la
  préparation de ses périphériques à la veille.
- [ ] Tester les seuils, les délais, le débordement de `millis()`, un autre diviseur
  et la télémétrie locale et distante. Comparer au multimètre sur PCB. Tester les
  seuils sur alimentation réglable, sans décharger volontairement une cellule.
- [ ] Ajouter un exemple compilable au guide d’utilisation. À la fin, le dossier
  matériel du voyant devrait se limiter à `HardwareSettings.h` et `.cpp`.

## Lot 7 — Reprendre le web, sans refaire le travail livré

Le client WebSocket (7.1) et la lecture HTTP commune sont déjà intégrés.
Suivre le [plan détaillé](../../Prestatir_Network/Docs/PLAN_LOT_7_WEB.md) :

| Ordre | Travail restant | Vérification |
|---|---|---|
| 7.2 | Terminer la séparation des validations et du stockage de session. | Reconnexion sans double exécution, réglages propres au produit. |
| 7.3 | Extraire styles, boutons et panneaux communs. | Comparer mobile et bureau, mesurer le poids embarqué. |
| 7.4 | Mutualiser connexion, notifications, voisins, diagnostic et batterie. | Fonctionnement aussi sans batterie ni groupe. |
| 7.5 | Regrouper les réponses HTTP, l’identité et les instantanés C++. | Schémas JSON préservés, pas de lecture concurrente d’état mutable. |
| 7.6 | Recette intégrée voyant et capteur. | Pages, ressources, WebSocket, reprise, radio et retour à l’état libre. |

## Validation finale du socle

- [ ] Rejouer le [tutoriel cinq voies](../../Prestatir_Network/Docs/Utilisation/02_Cinq_voies.md)
  depuis un projet vide, puis tester une dépendance Git figée au lieu du lien local.
- [ ] Mettre à jour le guide développeur au fil de chaque lot. Ne mutualiser les
  traces radio que si un second produit en partage réellement le besoin.
