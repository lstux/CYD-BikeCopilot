# Protocole BLE BikeCopilot — version 1.5

Standard commun entre l'appli Android [BLE-Companion](../../BLE-Companion/README.md) et les cartes (T4, Waveshare C6, CYD…).
Les cartes ne font que **s'annoncer et recevoir** ; le téléphone est le *central* : il scanne, se connecte, et écrit.

Implémentation de référence côté carte : [`../src/ble_proto.h`](../src/ble_proto.h) (UUID, décodage). Côté carte, la liaison est dans [`../src/blelink.h`](../src/blelink.h), utilisée par la [T4](../../Lilygo-T4/README.md) (environnement `dashboard-ble`), la [CYD](../../CYD/README.md) et l'[ONX2432G028](../../ONX2432G028/README.md).
Test : `g++ -std=c++17 -I common/src common/tools/ble_proto_test.cpp -o /tmp/ble_proto_test && /tmp/ble_proto_test`.

## Rôles

| Rôle | Qui | Ce qu'il fait |
|---|---|---|
| Central | le téléphone | scanne le service BikeCopilot, se connecte (plusieurs cartes possibles), lit *Device Info*, écrit dans *Feed* |
| Périphérique | la carte | annonce le service, expose 3 caractéristiques, traite ce qu'on écrit dans *Feed* |

## Service et caractéristiques

Toutes les valeurs sont dans la même famille d'UUID 128 bits : `0a2b00NN-ec15-422d-8e42-7dfd3f9bff50`.

| NN | Nom | UUID | Propriétés | Sens | Contenu |
|---|---|---|---|---|---|
| 01 | **Service BikeCopilot** | `0a2b0001-ec15-422d-8e42-7dfd3f9bff50` | — | — | à mettre dans l'annonce (advertising) pour que le téléphone filtre le scan |
| 02 | **Device Info** | `0a2b0002-ec15-422d-8e42-7dfd3f9bff50` | Read | carte → téléphone | version du protocole, type de carte, liste des messages acceptés |
| 03 | **Feed** | `0a2b0003-ec15-422d-8e42-7dfd3f9bff50` | Write (avec ou sans réponse) | téléphone → carte | messages (voir plus bas) |
| 04 | **Event** | `0a2b0004-ec15-422d-8e42-7dfd3f9bff50` | Notify | carte → téléphone | réponses de la carte (v1.1 : `FILE_ACK`) ; le téléphone s'abonne (descripteur `2902`) à la connexion |

Le nom GAP de la carte (affiché dans l'appli) est libre, par exemple `BikeCopilot-T4`. Le téléphone **ne se fie pas au nom** : seul l'UUID du service compte.

## Règles générales

- **Little-endian** partout (natif ESP32 et Android).
- **MTU** : le téléphone demande 247 octets juste après la connexion. Une carte doit accepter au minimum des écritures de **22 octets** (MTU ≥ 25, car l'en-tête ATT prend 3 octets). En dessous, le téléphone affiche « carte incompatible ».
- **Une écriture = un message.** Pas de fragmentation : un fichier est envoyé en plusieurs messages `FILE_DATA`.
- **Avec ou sans réponse** : les positions (`GPS_FIX`) sont écrites *sans réponse* (une perdue n'est pas grave) ; tout le reste *avec réponse*, ce qui règle aussi le débit d'un envoi de fichier (la carte répond quand elle a de la place).
- **Compatibilité future : on ne fait qu'*ajouter* à la fin.** Un récepteur lit les champs qu'il connaît d'après la longueur annoncée et **ignore les octets en trop**. Si le message est plus court que prévu (ancienne appli), les champs manquants valent « inconnu ». Un champ existant ne change jamais de sens ni de taille ; si c'est indispensable, on change de numéro de type.
- **Pas de sécurité en v1** (pas d'appairage, aucune donnée secrète n'est échangée). Piste ultérieure : liaison (bonding) + refus d'une 2ᵉ connexion centrale.

## Format d'un message (écrit dans *Feed*)

| Octet | Contenu |
|---|---|
| 0 | `type` (voir registre) |
| 1 | `len` : nombre d'octets de charge utile qui suivent |
| 2… | charge utile (`len` octets) |

### Registre des types

| Type | Sens | Nom | État |
|---|---|---|---|
| `0x00` | — | réservé | — |
| `0x01` | téléphone → carte | **GPS_FIX** | défini (v1) |
| `0x02` | téléphone → carte | **DEST** (aller à un point : latitude, longitude, nom) | défini (v1.1) |
| `0x03` | téléphone → carte | TIME (heure, fuseau) | prévu |
| `0x04` | téléphone → carte | **PLACE** (un lieu de la liste du téléphone) | défini (v1.1) |
| `0x05` | téléphone → carte | **FILE_BEGIN** (début d'un fichier : trace GPX…) | défini (v1.1) |
| `0x06` | téléphone → carte | **FILE_DATA** (morceau de fichier) | défini (v1.1) |
| `0x07` | téléphone → carte | **FILE_END** (fin de fichier) | défini (v1.1) |
| `0x08` | téléphone → carte | **WIFI** (réseau Wi-Fi de la carte : nom, mot de passe) | défini (v1.1) |
| `0x09` | téléphone → carte | **NOTIFY** (notification : appli, expéditeur, texte) | défini (v1.2) |
| `0x0A` | téléphone → carte | **CALL** (état de l'appel : rien, sonnerie, en ligne ; interlocuteur) | défini (v1.2) |
| `0x0B` | téléphone → carte | **CONTACT** (un contact favori) | défini (v1.2) |
| `0x0C` | téléphone → carte | **NAV** (guidage : distance, consigne, arrivée) | défini (v1.3) |
| `0x0D` | téléphone → carte | **NAV_ICON** (flèche du guidage, 32 × 32 points) | défini (v1.3) |
| `0x0E` | téléphone → carte | **PHONE_STATUS** (batterie du téléphone) | défini (v1.3) |
| `0x0F` | téléphone → carte | **MEDIA** (musique : état, appli, titre, artiste) | défini (v1.4) |
| `0x10` | téléphone → carte | **WEATHER** (météo ici ou à destination) | défini (v1.5) |
| `0x11`–`0x3F` | téléphone → carte | libres | libre |
| `0x40` | carte → téléphone | **FILE_ACK** (résultat d'un envoi de fichier, sur *Event*) | défini (v1.1) |
| `0x41` | carte → téléphone | **WIFI_ACK** (réseau enregistré, sur *Event*) | défini (v1.1) |
| `0x42` | carte → téléphone | **CALL_ACTION** (décrocher, refuser/raccrocher, appeler un favori, sur *Event*) | défini (v1.2) |
| `0x43` | carte → téléphone | **MEDIA_ACTION** (lecture/pause, suivant, précédent, sur *Event*) | défini (v1.4) |
| `0x44` | carte → téléphone | **WEATHER_REQ** (météo demandée en un point, sur *Event*) | défini (v1.5) |
| `0x45` | carte → téléphone | **PAIR_REQUIRED** (message ignoré : appairage obligatoire, sur *Event*) | défini (v1.5) |
| `0x46`–`0x7F` | carte → téléphone | libres (messages d'*Event*) | libre |
| `0x80`–`0xFF` | — | expérimental, propre à un projet (non standardisé) | libre |

Un type inconnu est **ignoré** sans erreur (et la connexion reste ouverte).

## `0x01` GPS_FIX — position du téléphone

Charge utile v1 : **20 octets** (message complet : 22 octets).

| Offset | Taille | Type | Champ | Unité / codage | « Inconnu » |
|---|---|---|---|---|---|
| 0 | 4 | int32 | `lat` | degrés × 10⁷ | — (message sans position = ne pas l'envoyer) |
| 4 | 4 | int32 | `lon` | degrés × 10⁷ | — |
| 8 | 2 | uint16 | `speed` | 0,1 km/h | `0xFFFF` |
| 10 | 2 | uint16 | `course` | 0,1 °, 0 = nord, sens horaire (0…3599) | `0xFFFF` |
| 12 | 2 | int16 | `alt` | mètres au-dessus du niveau de la mer | `-32768` (`0x8000`) |
| 14 | 1 | uint8 | `acc` | précision horizontale, mètres (rayon à 68 %) | `255` |
| 15 | 1 | uint8 | `sats` | satellites utilisés | `0` |
| 16 | 4 | uint32 | `utc` | secondes Unix UTC (GPS, pas l'horloge du téléphone si possible) | `0` |

### Rythme et péremption
- Le téléphone envoie **une position par seconde** tant qu'il en reçoit une nouvelle (jamais plus vite : la carte n'en a pas besoin).
- Côté carte, la `Fix` passe à `valid = false` si aucun message n'est arrivé depuis **5 s** (connexion perdue, tunnel…).
- Une position que le téléphone sait périmée n'est pas envoyée : le silence suffit.

### Correspondance avec la `Fix` de `common/src/fix.h`
| `Fix` | Source |
|---|---|
| `lat`, `lon` | `lat`/`lon` ÷ 10⁷ |
| `kmh`, `speedValid` | `speed` ÷ 10 ; valide si ≠ `0xFFFF` |
| `course`, `courseValid` | `course` ÷ 10 ; valide si ≠ `0xFFFF` |
| `alt`, `altValid` | `alt` ; valide si ≠ `-32768` |
| `sats` | `sats` |
| `hdop`, `hdopValid` | `acc` ÷ 5 (approximation : précision ≈ HDOP × 5 m) ; valide si `acc` ≠ 255 |
| `hour`…`day`, `timeValid`, `dateValid` | `utc` décomposé en UTC ; valide si ≠ 0 |
| `seq` | incrémenté à chaque message reçu |
| `valid` | `true` à la réception, `false` après 5 s de silence |

## Noms (v1.1)

Les noms (lieux, fichiers) sont en **UTF-8, 32 octets au plus**, coupés sans casser un caractère, sans retour à la ligne.
Ils sont placés à la fin du message : leur longueur se déduit de `len`.

## `0x02` DEST — aller à un point

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 4 | int32 | `lat`, degrés × 10⁷ |
| 4 | 4 | int32 | `lon`, degrés × 10⁷ |
| 8 | 0–32 | UTF-8 | `name` (facultatif) |

La carte en fait sa destination (« point ») et affiche la page Direction.

## `0x04` PLACE — liste des lieux du téléphone

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | `index` (0 … `count` − 1) |
| 1 | 1 | uint8 | `count` : nombre de lieux ; **0 = liste vide** (message de 2 octets) |
| 2 | 8 + nom | — | comme DEST |

Le téléphone envoie toute sa liste, dans l'ordre, à chaque connexion et à chaque changement. La carte la remplace à la réception du dernier lieu (`index = count − 1`) et la garde en mémoire (16 lieux au plus).

## Fichiers : `0x05` FILE_BEGIN, `0x06` FILE_DATA, `0x07` FILE_END, `0x40` FILE_ACK

Pour envoyer une **trace GPX** (rangée par la carte dans `/routes/<nom>.gpx` sur sa carte SD). Écritures **avec réponse**.

FILE_BEGIN :

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | `id` : numéro du transfert (repris dans les messages suivants) |
| 1 | 1 | uint8 | `kind` : `1` = trace GPX |
| 2 | 4 | uint32 | `size` : taille totale (1 Mo au plus) |
| 6 | 4 | uint32 | `crc` : CRC-32 du fichier (celui de zlib / `java.util.zip.CRC32`) |
| 10 | 0–32 | UTF-8 | `name` : nom du fichier ; la carte garde lettres, chiffres, `-` et `_` (le reste devient `_`) et ajoute `.gpx` |

FILE_DATA : `id` (uint8), `offset` (uint32, position du morceau), puis les octets jusqu'à la fin du message.
Les morceaux arrivent dans l'ordre ; avec une MTU de 247, 237 octets par morceau.

FILE_END : `id` (uint8). La carte vérifie la taille et le CRC, puis répond sur *Event* :

| Offset | Taille | Champ |
|---|---|---|
| 0 | 1 | `0x40` |
| 1 | 1 | `2` (longueur) |
| 2 | 1 | `id` |
| 3 | 1 | `status` : `0` reçu, `1` pas de carte SD, `2` CRC faux, `3` écriture impossible, `4` trop gros, `5` morceau inattendu |

Une erreur détectée dès FILE_BEGIN (pas de SD, trop gros) est répondue tout de suite. Un fichier n'est mis en place (renommé) qu'une fois vérifié : un envoi interrompu ne remplace pas une trace existante.
La carte suit la nouvelle trace et affiche la carte.

## `0x08` WIFI — réseau Wi-Fi de la carte

Pour les cartes qui utilisent le Wi-Fi (mises à jour, mode Transfert : ONX2432G028).

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | `ssidLen` : 1 … 32 |
| 1 | `ssidLen` | octets | nom du réseau |
| 1 + `ssidLen` | 0 … 64 | octets | mot de passe (jusqu'à la fin du message ; vide = réseau ouvert) |

La carte l'enregistre et répond sur *Event* `41 01 00`. Réponse `41 01 02` : refusé, la liaison n'est pas chiffrée (voir « Sécurité »). Le réseau n'est accepté que sur une liaison chiffrée.

Vecteur : réseau « Mais », mot de passe « secret » : `08 0b 04 4d 61 69 73 73 65 63 72 65 74`.

## Téléphone (v1.2) : `0x09` NOTIFY, `0x0A` CALL, `0x0B` CONTACT, `0x42` CALL_ACTION

Le son reste sur le téléphone (ou le casque appairé au téléphone) : la carte affiche et sert de télécommande.
Champs « texte » en UTF-8, coupés proprement (jamais au milieu d'un caractère) à la taille indiquée.

### NOTIFY — une notification

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 2 | uint16 | `id` (même valeur pour une notification mise à jour) |
| 2 | 1 | uint8 | nature : `1` message, `2` autre appli, `3` appel manqué |
| 3 | 1 + n | longueur + octets | appli (20 octets au plus) |
| … | 1 + n | longueur + octets | expéditeur ou titre (32 au plus) |
| … | 0 … 120 | octets | texte (jusqu'à la fin du message) |

La carte garde les 10 dernières, affiche un bandeau 7 s et un compteur « non lues » dans la barre d'état.

### CALL — état de l'appel

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | `0` aucun appel, `1` sonnerie, `2` en ligne (ou appel sortant) |
| 1 | 0 … 32 | octets | nom ou numéro de l'interlocuteur (jusqu'à la fin ; vide = inconnu) |

Renvoyé à chaque changement d'état, à la connexion d'une carte si un appel est en cours, et quand le nom devient connu.

### CONTACT — contacts favoris

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | `index` (0 …) |
| 1 | 1 | uint8 | `count` : taille de la liste (`0` : liste vide, rien d'autre) |
| 2 | 1 + n | longueur + octets | nom (24 au plus) |
| … | 1 … 20 | octets | numéro (jusqu'à la fin) |

Comme PLACE : la liste n'est remplacée qu'à la réception du dernier élément. 8 favoris au plus, gardés par la carte.

### CALL_ACTION — demande de la carte (*Event*)

`42 02 <action> <index>` : action `1` décrocher, `2` refuser ou raccrocher, `3` appeler le favori n° `index`.
Le téléphone exécute (permissions Android : `ANSWER_PHONE_CALLS`, `CALL_PHONE`) et renvoie un CALL quand l'état change.

## Guidage et téléphone (v1.3) : `0x0C` NAV, `0x0D` NAV_ICON, `0x0E` PHONE_STATUS

Le guidage vient de la notification permanente de Google Maps (lue par l'appli) ; la flèche est l'image de la
notification, réduite en noir et blanc, et envoyée telle quelle : la carte n'a pas à reconnaître les manœuvres.

### NAV

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | `1` guidage en cours, `0` fin du guidage (rien d'autre) |
| 1 | 2 | uint16 | n° de la flèche (`0` : aucune ; sinon celle du dernier NAV_ICON de ce n°) |
| 3 | 1 + n | longueur + octets | distance du prochain virage (« 200 m », 12 au plus) |
| … | 1 + n | longueur + octets | consigne ou rue (64 au plus) |
| … | 0 … 40 | octets | ligne d'arrivée (jusqu'à la fin) |

La carte affiche la page de guidage (page Direction) ; ailleurs, flèche et distance dans la barre d'état.
Le guidage s'arrête sur NAV `0`, ou si le téléphone se déconnecte. NAV n'est renvoyé que si quelque chose change.

### NAV_ICON

`n° (uint16, non nul)`, `côté (32)`, puis 128 octets : lignes de haut en bas, 4 octets par ligne, bit de poids fort à
gauche, `1` = point allumé. Envoyé avant le NAV qui l'utilise, une fois par carte et par flèche (le n° est un
condensé de l'image). Message de 133 octets : MTU de 136 au moins, sinon le téléphone envoie NAV avec le n° `0`.

### PHONE_STATUS

`batterie (0 … 100, 255 inconnue)`, `drapeaux (bit 0 : en charge)`. Envoyé à la connexion et à chaque changement.

## Musique (v1.4) : `0x0F` MEDIA, `0x43` MEDIA_ACTION

MEDIA : `état` (`0` rien, `1` pause, `2` lecture ; rien d'autre si `0`), appli (longueur + octets, 20 au plus),
titre (longueur + octets, 48 au plus), artiste (jusqu'à la fin, 40 au plus). Envoyé à la connexion et à chaque
changement (morceau, lecture/pause). Le téléphone suit le lecteur actif (sessions média d'Android).

MEDIA_ACTION (*Event*) : `43 01 <action>` : `1` lecture/pause, `2` suivant, `3` précédent. Le téléphone répond par
un MEDIA quand l'état change.

## Météo (v1.5) : `0x10` WEATHER, `0x44` WEATHER_REQ

Le téléphone interroge Open-Meteo (conditions actuelles, pluie des 6 heures à venir) et résume pour la carte.

| Offset | Taille | Type | Champ |
|---|---|---|---|
| 0 | 1 | uint8 | lieu : `0` ici (position du téléphone), `1` destination (réponse à WEATHER_REQ) |
| 1 | 2 | int16 | température, 0,1 °C |
| 3 | 1 | uint8 | code météo OMM (0 clair … 61 pluie … 95 orage) |
| 4 | 1 | uint8 | vent moyen à 10 m, km/h |
| 5 | 1 | uint8 | rafales, km/h |
| 6 | 2 | uint16 | direction d'où vient le vent, ° (0 = du nord) |
| 8 | 1 | uint8 | probabilité de pluie maximale sur 3 h, % (`255` inconnue) |
| 9 | 1 | uint8 | heures avant la pluie (`0` il pleut, `255` pas de pluie dans les 6 h) |
| 10 | 1 | uint8 | réservé (`0`) |

« Ici » est envoyé à la connexion (si récent) puis toutes les 15 min environ. La carte juge une météo périmée après 90 min.

WEATHER_REQ (*Event*) : `44 08 <lat int32 1e-7°> <lon int32 1e-7°>` ; la carte le demande quand sa destination change
(plus de 1 km) et toutes les 20 min ; le téléphone répond par un WEATHER lieu `1`.

## Sécurité : appairage

Les cartes à écran (CYD, ONX2432G028) demandent l'appairage à chaque connexion (*Security Request*) : LE Secure
Connections, protection contre l'interception par code (la carte affiche 6 chiffres, le téléphone les saisit),
clés gardées des deux côtés. Un téléphone déjà appairé chiffre la liaison sans rien demander.

- WIFI n'est accepté que sur une liaison chiffrée (sinon WIFI_ACK `2`).
- Option de la carte « Appairage obligatoire » : sans chiffrement, toute écriture dans *Feed* est ignorée et la carte
  envoie PAIR_REQUIRED `45 00` (au plus toutes les 5 s). L'appli lance alors l'appairage.
- La carte peut oublier tous les téléphones (il faut aussi « oublier » la carte dans les réglages Bluetooth du téléphone).

## `Device Info` (lecture)

| Offset | Taille | Champ |
|---|---|---|
| 0 | 1 | version majeure du protocole (`1`) |
| 1 | 1 | version mineure (`5`) |
| 2 | 1 | type de carte : `0` inconnu, `1` CYD, `2` Lilygo T4 v1.3, `3` Waveshare C6 1.47″, `4` Open Nextion ONX2432G028, `255` autre |
| 3 | 1 | `n` : nombre de types de message acceptés dans *Feed* |
| 4… | `n` | liste des types acceptés (ex. `01` pour GPS_FIX ; la CYD : `01 02 04 05 06 07 09 0a 0b 0c 0d 0e 0f 10` ; l'ONX2432G028 : la même liste suivie de `08`) |

Le téléphone n'envoie à une carte que les types qu'elle déclare. Une version **majeure** différente de celle que connaît l'appli → l'appli ne se connecte pas et le dit.

## Vecteurs de test

Message GPS_FIX complet (22 octets) pour : lat 48,8566°, lon 2,3522°, 23,4 km/h, cap 187,5°, 35 m, précision 6 m, 12 satellites, 2026-10-21 10:35:07 UTC.

```
01 14 f0 ec 1e 1d d0 ea 66 01 ea 00 53 07 23 00 06 0c 5b 95 d8 6a
```

Même position, tout le reste inconnu :

```
01 14 f0 ec 1e 1d d0 ea 66 01 ff ff ff ff 00 80 ff 00 00 00 00 00
```

v1.1 — DEST « Tour Eiffel » (même position) :

```
02 13 f0 ec 1e 1d d0 ea 66 01 54 6f 75 72 20 45 69 66 66 65 6c
```

PLACE 2ᵉ sur 3 « Boulot » : `04 10 01 03 f0 ec 1e 1d d0 ea 66 01 42 6f 75 6c 6f 74` ; liste vide : `04 02 00 00`.

FILE_BEGIN n° 7, trace de 10 000 octets, CRC `cbf43926` (celui de « 123456789 »), « Loire » :
`05 0f 07 01 10 27 00 00 26 39 f4 cb 4c 6f 69 72 65` ; FILE_DATA n° 7 à la position 16, « abc » : `06 08 07 10 00 00 00 61 62 63` ; FILE_END : `07 01 07` ; FILE_ACK « CRC faux » : `40 02 07 02`.

v1.2 — NOTIFY n° `0x1234`, message, « Messages », « Léa », « On se retrouve à 18h ? » :
`09 28 34 12 01 08 4d 65 73 73 61 67 65 73 04 4c c3 a9 61 4f 6e 20 73 65 20 72 65 74 72 6f 75 76 65 20 c3 a0 20 31 38 68 20 3f` ;
CALL sonnerie « Léa » : `0a 05 01 4c c3 a9 61` ; fin d'appel : `0a 01 00` ;
CONTACT 1ᵉʳ sur 2 « Maman » +33612345678 : `0b 14 00 02 05 4d 61 6d 61 6e 2b 33 33 36 31 32 33 34 35 36 37 38` ; liste vide : `0b 02 00 00` ;
CALL_ACTION « appeler le favori n° 1 » : `42 02 03 01`.

v1.3 — NAV n° `0x0102`, « 200 m », « Rue Haute », « 22:30 » :
`0c 18 01 02 01 05 32 30 30 20 6d 09 52 75 65 20 48 61 75 74 65 32 32 3a 33 30` ; fin : `0c 01 00` ;
NAV_ICON n° `0x0102` (point en haut à gauche) : `0d 83 02 01 20 80 00 … 00` (133 octets) ;
PHONE_STATUS 54 %, en charge : `0e 02 36 01`.

v1.4 — MEDIA lecture, « Spotify », « Hey Jude », « The Beatles » :
`0f 1d 02 07 53 70 6f 74 69 66 79 08 48 65 79 20 4a 75 64 65 54 68 65 20 42 65 61 74 6c 65 73` ; rien : `0f 01 00` ;
MEDIA_ACTION « suivant » : `43 01 02`.

v1.5 — WEATHER ici, −2,5 °C, code 61, vent 18 km/h, rafales 32, du 225°, pluie 80 % dans 1 h :
`10 0b 00 e7 ff 3d 12 20 e1 00 50 01 00` ; WEATHER_REQ (même position que GPS_FIX) : `44 08 f0 ec 1e 1d d0 ea 66 01`.

Ces vecteurs sont repris tels quels dans le test C++ (`common/tools/ble_proto_test.cpp`) et dans le test Kotlin de l'appli.
