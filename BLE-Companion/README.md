# BLE-Companion — pont Bluetooth LE entre le téléphone et les cartes

Appli Android qui envoie la **position GPS du téléphone** aux cartes BikeCopilot (T4, Waveshare C6…) par Bluetooth LE.
C'est l'équivalent « Bluetooth » de SensorServer (qui passe par le Wi-Fi). Pensée pour s'étendre à d'autres usages : le protocole est un standard commun défini dans [`../common/ble/PROTOCOL.md`](../common/ble/PROTOCOL.md).

> **État : première version écrite sans pouvoir la compiler** (le SDK Android n'est pas accessible là où elle a été écrite). Le protocole, lui, est testé (voir plus bas). Attends-toi à corriger quelques erreurs de compilation à la première ouverture dans Android Studio.

## Ce que fait l'appli

1. Tu appuies sur **Démarrer** ; Android demande les permissions (Bluetooth, position).
2. Un service de fond lit le GPS (1 point/s), cherche les cartes qui annoncent le service BikeCopilot, s'y connecte, puis leur écrit chaque position.
3. L'écran montre le GPS courant et l'état de chaque carte (● prête, ◌ connexion, ○ perdue, ✕ incompatible).

### Lieux, destination et traces GPX (protocole v1.1)

- **Partager un lieu** depuis Google Maps, OsmAnd, Organic Maps… (« Partager » → *Envoyer au compteur*) : l'appli trouve la position (elle suit les liens courts `maps.app.goo.gl`, et géocode l'adresse en dernier recours) puis propose **Y aller maintenant**, **Ajouter aux lieux** ou les deux.
- **Lieux et traces** (bouton de l'écran principal) : la liste des lieux (16 au plus) est envoyée à chaque carte connectée, qui la propose dans sa liste « Destination ». *Y aller*, *▲* (ordre), *✕*.
- **Traces GPX** : *Importer un GPX…* ou partager un fichier `.gpx` vers l'appli, puis *Envoyer* : la trace est copiée sur la carte SD de la carte (`/routes/`), vérifiée (CRC), puis suivie tout de suite.
- Une destination ou une trace demandée alors qu'aucune carte n'est connectée est envoyée à la prochaine qui se connecte.
- La carte répond aux envois de fichiers sur la caractéristique *Event* (FILE_ACK) ; l'état s'affiche sous chaque carte.
- **Wi-Fi du compteur** : envoie le réseau Wi-Fi (nom pré-rempli avec celui du téléphone, mot de passe) aux cartes qui l'utilisent (ONX2432G028 : mises à jour, mode Transfert). La carte n'accepte le réseau que si le téléphone est appairé (liaison chiffrée).

## Comment ça s'organise (le B.A.-BA d'un projet Android)

| Fichier | Rôle |
|---|---|
| `settings.gradle.kts`, `build.gradle.kts`, `app/build.gradle.kts` | **Gradle**, l'outil de compilation : quels modules, quelles versions, quelles bibliothèques. `minSdk 26` = Android 8 minimum. |
| `app/src/main/AndroidManifest.xml` | La carte d'identité de l'appli : écrans, services, **permissions** qu'elle peut demander. |
| `app/src/main/java/…/MainActivity.kt` | L'**écran** (une *Activity*). Elle ne travaille pas : elle démarre/arrête le service et affiche son état. |
| `app/src/main/res/layout/activity_main.xml` | L'aspect de l'écran, en XML (bouton + trois zones de texte). |
| `app/src/main/java/…/BridgeService.kt` | Le **pont** : un *service de premier plan* (il survit écran éteint, avec une notification permanente). Gère GPS, scan, connexions GATT, envois. |
| `app/src/main/java/…/proto/BikeProto.kt` | Le **protocole** : UUID, encodage des messages (position, destination, lieux, fichiers), lecture de *Device Info* et des réponses. Pur Kotlin, sans Android : testable sur PC. |
| `app/src/main/java/…/proto/GeoParse.kt` | Trouver une position dans un partage (`geo:`, liens de cartes, coordonnées dans le texte). Pur Kotlin, testé. |
| `app/src/main/java/…/PlaceResolver.kt` | Suit les liens courts et géocode les adresses (réseau). |
| `app/src/main/java/…/Store.kt` | Lieux (préférences) et traces GPX importées (fichiers de l'appli). |
| `app/src/main/java/…/PlacesActivity.kt`, `ShareActivity.kt` | Écran « Lieux et traces » ; écran qui reçoit les partages. |
| `app/src/main/java/…/Bridge.kt` | Le pont entre service et écran : un `StateFlow` (variable observable) que l'écran écoute. |
| `app/src/main/java/…/Permissions.kt` | Quelles permissions demander selon la version d'Android. |
| `app/src/test/…/BikeProtoTest.kt` | Test du protocole (mêmes vecteurs que le test C++ de `common/`). |

Quelques notions qui reviennent :
- **Activity / Service** : l'Activity vit tant que l'écran est affiché ; le Service continue en arrière-plan. D'où le découpage.
- **Callbacks** : le Bluetooth est asynchrone. On demande (« connecte-toi »), et Android appelle plus tard une méthode `on…` (`onConnectionStateChange`, `onServicesDiscovered`…). `BridgeService.Link` suit la séquence connexion → MTU → services → *Device Info* → prêt.
- **GATT** : le BLE organise les données en *services* contenant des *caractéristiques* (des « cases » lisibles/écrivables, repérées par un UUID). Ici : un service BikeCopilot avec *Device Info* (lecture) et *Feed* (écriture).
- **Permissions** : sans elles, ou avec le Bluetooth/GPS coupé, rien ne démarre ; c'est la source d'erreurs n° 1 en BLE.

## Compiler et installer

1. Installer [Android Studio](https://developer.android.com/studio).
2. *File → Open…* et choisir ce dossier `BLE-Companion` (pas la racine du dépôt). Android Studio télécharge Gradle et le SDK, puis « synchronise ». Si des versions sont proposées à la mise à jour (plugin Android, Kotlin…), accepter.
3. Sur le téléphone : activer le *mode développeur* et le *débogage USB* (Paramètres → À propos → toucher 7 fois le numéro de build), brancher en USB.
4. Bouton ▶ (*Run*). L'appli s'installe et se lance.

Pour lancer seulement le test du protocole : `./gradlew test` (ou clic droit sur `BikeProtoTest` → *Run*). Le fichier `gradlew` n'est pas versionné ; Android Studio le génère, sinon `gradle wrapper` dans ce dossier.

### Notifications, appels, favoris (protocole v1.2)

Bouton **Téléphone** de l'écran principal :
- **Accès aux notifications** (réglage Android, une fois) : messages (SMS, WhatsApp, Signal…) et appels manqués envoyés aux cartes ; option *Toutes les applis*. Les notifications permanentes (musique, navigation) et les résumés de groupe sont ignorés, une notification republiée à l'identique aussi (30 s).
- **Appels** (permissions *Téléphone*) : l'état (sonnerie, en ligne, fin) et le nom de l'appelant (lu dans la notification d'appel) vont aux cartes ; la carte peut **décrocher**, **refuser / raccrocher** (Android 9 minimum) et **appeler un favori**.
- **Favoris** : jusqu'à 8 contacts choisis dans le carnet (l'appli ne lit que le numéro choisi, sans permission « contacts »), envoyés à chaque connexion.

### Guidage et batterie (protocole v1.3)

- **Guidage Google Maps** (écran Téléphone, avec l'accès aux notifications) : la notification de navigation de Maps est lue (distance, rue ou consigne, arrivée) et sa flèche est réduite en image 32 × 32 noir et blanc pour la carte. Si rien n'arrive : désactiver les « Live Updates » de Maps dans les réglages de notifications de l'appli Maps.
- **Batterie du téléphone** : envoyée à chaque connexion et à chaque changement.

### Musique (protocole v1.4)

Avec l'accès aux notifications, l'appli suit le lecteur actif du téléphone (sessions média d'Android : Spotify, YouTube Music, Deezer, podcasts…) : titre, artiste, lecture/pause sont envoyés aux cartes, qui peuvent mettre en pause, relancer, passer au morceau suivant ou précédent.

### Météo (protocole v1.5)

L'appli interroge [Open-Meteo](https://open-meteo.com/) (gratuit, sans clé) pour la position du téléphone toutes les 15 minutes environ, et pour la destination quand une carte la demande ; elle envoie un résumé (température, ciel, vent, rafales, pluie des prochaines heures). Interrupteur dans l'écran Téléphone.

### Appairage Bluetooth (CYD, ONX2432G028)

À la connexion, la carte demande l'appairage : Android affiche sa demande, tu tapes le code à 6 chiffres affiché par la carte, une seule fois (le téléphone et la carte se retiennent). La liaison est alors chiffrée (LE Secure Connections, protégée contre l'interception). Sans appairage tout fonctionne, sauf l'envoi du réseau Wi-Fi ; avec « Appairage obligatoire » (liste *Téléphone* de la carte), plus rien n'est accepté sans. L'état (« appairée ») s'affiche sous chaque carte.

## Tester sans carte

L'appli gratuite **nRF Connect for Mobile** (sur un second téléphone) sait jouer le rôle d'une carte : créer un serveur GATT avec le service `0a2b0001-ec15-422d-8e42-7dfd3f9bff50`, ses caractéristiques *Device Info* (valeur `01 00 02 01 01`) et *Feed* (écriture sans réponse), et l'annoncer. Les messages reçus dans *Feed* se lisent en hexadécimal et se comparent aux vecteurs de [`PROTOCOL.md`](../common/ble/PROTOCOL.md).

## Limites connues de cette version

- Une seule connexion en cours d'établissement à la fois ; pas de nouvelle tentative si une connexion se bloque (Android la fait tomber de lui-même au bout d'une trentaine de secondes, puis le scan reprend).
- Si le Bluetooth ou le GPS est coupé pendant le fonctionnement, rien n'est signalé : arrêter puis redémarrer.
- Textes de l'interface en dur (français), pas de thème personnalisé.
- Les positions sont écrites « sans réponse » : on ne sait pas si la carte a bien reçu chaque position (le reste est écrit avec réponse).
