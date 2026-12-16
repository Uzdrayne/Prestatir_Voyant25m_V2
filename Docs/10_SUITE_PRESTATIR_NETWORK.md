# Suite du projet : développer Prestatir Network

**Prochaine étape : extraire le point d’accès Wi-Fi du voyant dans la bibliothèque**, puis l’importer ici et vérifier que le voyant fonctionne toujours sans routeur.

## À lire dans l’ordre

Les liens supposent que le dépôt `Prestatir_Network` se trouve à côté de celui du voyant.

1. [Synthèse](../../Prestatir_Network/Docs/SYNTHESE_PROJET.md) — objectifs et rôles du socle et des appareils.
2. [Faisabilité, section 8](../../Prestatir_Network/Docs/FAISABILITE_SOCLE_COMMUN.md) — étapes et critères de validation.
3. [Inventaire](../../Prestatir_Network/Docs/INVENTAIRE_EXTRACTION.md) — fichiers à extraire ou à conserver dans le voyant.
4. [Plan du lot 2](../../Prestatir_Network/Docs/PLAN_LOT_2_WEBSOCKET_ESPNOW.md) — commandes, états et événements communs aux différents appareils.

**Ordre de développement :** Wi-Fi → WebSocket et ESP-NOW → synchronisation → pages web → OTA.
Prévoir dès le lot 2 le futur mode STA où l’application coordonnera directement les appareils, sans l’implémenter pour l’instant.
