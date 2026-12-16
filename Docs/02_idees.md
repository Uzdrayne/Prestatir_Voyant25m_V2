1/
notification si niveau de batterie faible
faire un popup de indiqué le voyant concerné (ajouter un bouton pour identifier le voyant peu etre ? )
que faire une fois le popup validé pour pas qu'il reaparaisse toutes les secondes ?

2/
Mise à jour OTA ?
avoir une page web capable de mettre à jour le firmware ? 
quand on copile le projet sortir dans un dossier le firmware ? 
j'ai jamais fait donc aucunes idées de la complexité de mise en place

Avis (4 décembre 2026) : faisable, complexité moyenne (environ une journée de travail), rien n'est codé.
- Place : le pourcentage de flash affiché est celui d'UNE zone de firmware, pas de toute la flash. Les tables de partitions par défaut ont déjà 2 zones identiques (app0 / app1) + otadata : le nouveau firmware s'écrit directement dans la zone inactive, sans passer par la RAM (écriture par petits morceaux), puis le voyant redémarre dessus.
- Carte de test (ESP32-C3, 4 Mo) : zone de 1,25 Mo, firmware à 1 108 640 octets (environ 85 %), marge d'environ 200 Ko.
- Vrai voyant (env esp32s3n16r8, 16 Mo, default_16MB.csv) : zones de 6,5 Mo, firmware à 1 061 773 octets (16,2 %), marge d'environ 5,4 Mo : la place n'est plus un sujet. Seule la compilation a été vérifiée, pas le comportement sur la carte S3.
- Un voyant à la fois (voulu) : chaque voyant reçoit le fichier par son propre Wi-Fi. Comme le protocole radio change parfois (v7, v8, v9...), il faut mettre à jour tous les voyants d'un groupe avant de rejouer ensemble.
- Le fichier à envoyer est le firmware.bin produit par PlatformIO (environ 1,1 Mo), à choisir depuis le téléphone (bloc « Bientôt disponible » déjà présent dans la page Réglages). Envoi estimé à quelques dizaines de secondes.
- Point sensible : sécurité. Le Wi-Fi des voyants est ouvert et sans authentification : il faudra au minimum un code d'accès, idéalement une signature du firmware.
- Retour arrière : si le nouveau firmware ne démarre pas, le PCB final a un port USB relié à l'ESP32, donc un flasheur USB Windows peut toujours rattraper la situation. Un retour automatique à l'ancien firmware serait un confort : à vérifier si le bootloader d'Arduino-ESP32 l'active.
- Garde-fous : pas de série en cours, batterie suffisante, vérification de la taille et de l'en-tête du fichier, ne pas couper l'alimentation pendant l'envoi.
- Première fois : le premier firmware contenant le code OTA doit être flashé par USB. Un changement de table de partitions se fait aussi par USB, pas par OTA.
- Sortir le firmware à la compilation : possible avec un script PlatformIO (copie de firmware.bin, par exemple avec la version dans le nom, vers un dossier dédié).

3/
## Mode réseau Wi-Fi existant (idée future)

Permettre à un ou plusieurs voyants, et à terme aux autres appareils
Prestatir, de rejoindre un réseau Wi-Fi existant en mode station (STA).
L'utilisateur ouvre une application dédiée sur son PC ou téléphone connecté
au même réseau. **L'application devient le coordinateur** : elle découvre les
appareils, ouvre une connexion directe à chacun, constitue le groupe et collecte
les résultats. Aucun voyant ne doit relayer les commandes vers les autres.
Ni ESP-NOW ni un serveur distant ne sont nécessaires dans ce scénario.

Le mode autonome reste disponible sans routeur : le client se connecte au
point d'accès d'un voyant maître, qui coordonne les membres par ESP-NOW.
Le choix du mode et les règles de transition restent à définir.

### À prévoir dans le socle commun

- Séparer les mécanismes de découverte, de groupe et de synchronisation du
  transport, pour pouvoir utiliser ESP-NOW ou un transport sur réseau IP.
- Tester d'abord une connexion WebSocket par appareil depuis l'application.
  N'envisager UDP pour certains échanges que si les mesures le justifient.
- Programmer les échéances sur chaque appareil, plutôt que compter sur
  l'envoi simultané des ordres par le PC ou le téléphone. Définir la conduite
  à tenir si l'application est suspendue ou si un autre coordinateur se présente.
- Adapter les échanges de synchronisation au transport retenu et réutiliser
  les calculs d'horloge existants lorsque c'est pertinent. Mesurer les délais,
  leur variation et la précision réelle sur le réseau et les cartes : un
  départ simultané n'est pas garanti par le seul choix de WebSocket.
- Prévoir la découverte sur le réseau local, l'identité et la compatibilité
  des appareils, la gestion des groupes, les confirmations, déconnexions et
  reconnexions. Étudier notamment mDNS ou une autre méthode de découverte.
- Définir la configuration et la protection des identifiants Wi-Fi, ainsi que
  les autorisations d'accès aux appareils et aux commandes sur le réseau.
- Prendre en compte les réseaux qui isolent les clients ou limitent les
  communications de découverte : être connecté au même Wi-Fi ne garantit
  pas que les appareils puissent se joindre.

Évolution future, non implémentée : le mode autonome reste prioritaire.