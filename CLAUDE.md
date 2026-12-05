# Projet babyphone local (ESP32 + caméra Thingino)

Ce fichier résume les décisions prises, le matériel disponible, l'état d'avancement et les prochaines étapes. Langue de travail : français.

## Suivi (wayfinder)

La conception avance par une carte wayfinder sur les issues GitHub de `stanfear/manchot` :

- carte : issue labellisée `wayfinder:map` ; tickets : sous-issues de la carte, labellisées `wayfinder:research|prototype|grilling|task` ;
- blocage : dépendances natives GitHub (« blocked by », API `issues/{n}/dependencies/blocked_by`) ;
- frontière : sous-issues ouvertes, non assignées, sans bloqueur ouvert ;
- prise d'un ticket : l'assigner à `stanfear` avant tout travail ;
- recherches : branche `research/<nom>` poussée, jamais mergée, pointeur en commentaire du ticket.

## Objectif

Babyphone entièrement local, sans cloud ni téléphone :

- transmission en Wi-Fi, soit via un réseau existant (mode maison), soit sans réseau existant (mode autonome). Vocabulaire du projet : voir `GLOSSARY.md` ;
- unité parent dédiée, portable sur batterie (usage surtout en journée, branchée la nuit si besoin) ;
- vidéo enregistrée et conservée sur un serveur local (NAS) ;
- aucune communication vers internet.

## Architecture retenue

```
Unité bébé
 ├ Caméra Cinnado D1 flashée Thingino (vidéo H.264, RTSP, IR, moteurs, micro intégré)
 └ ESP32 Lolin D32 + micro INMP441 (audio basse latence + détection de niveau / VOX)
        │
        ├─ audio UDP (ou ESP-NOW) ──► Unité parent
        └─ RTSP / snapshots JPEG ──► Unité parent, serveur

Unité parent (batterie)
 └ ESP32 Lolin D32 + MAX98357A + HP 4 Ω 3 W + écran TFT 3,5" tactile + anneau WS2812B + encodeur rotatif

Serveur (mode maison uniquement)
 └ NAS : archivage vidéo (MediaMTX ou go2rtc qui tire le RTSP, ou rsync/rclone)
```

Principes :

- L'audio (ESP32 bébé vers ESP32 parent) est le lien critique et reste indépendant de la caméra : si la caméra plante, l'audio continue.
- Heartbeat entre unités et alarme côté parent en cas de perte de liaison. Alarme batterie faible aussi.
- En mode autonome, c'est la caméra (sur secteur) qui porte l'AP (mode AP de Thingino, canal 1, IP fixe `100.64.1.1`), pas l'unité parent (sur batterie). L'ESP32 bébé et l'ESP32 parent s'y connectent.
- Bascule mode maison / mode autonome : pas automatique dans Thingino, à scripter (essai STA 30 à 60 s puis AP) ou à piloter manuellement. Pas encore testé.
- Unité parent : la vidéo s'affiche via des snapshots JPEG (ou MJPEG basse résolution) décodés avec TJpg_Decoder. Le D32 n'a pas de PSRAM, pas de décodage H.264 possible. Quelques images/s suffisent.

## Matériel disponible (tout reçu)

| Élément | Référence | Notes |
|---|---|---|
| Microcontrôleurs | Lolin D32 (ESP32 classique, sans PSRAM) | plusieurs exemplaires ; chargeur LiPo intégré (~500 mA), connecteur JST PH 2.0, lecture tension batterie sur GPIO35 (pont diviseur) |
| Micro | INMP441 (I2S, 3,3 V) | lot de 5 |
| Ampli | MAX98357A (I2S, classe D, ~3 W sur 4 Ω en 5 V, 2,5 à 5,5 V) | lot de 3 ; broche SD = shutdown, GAIN non connecté = 9 dB |
| Haut-parleurs | Wcawnlt 4 Ω 3 W, connecteur JST PH 2.0 | lot de 2 |
| Écran | « 3.5" 320x480 ILI9341 SPI tactile » (Ulegqin) | annonce incohérente : ILI9341 = 240x320. Contrôleur réel probablement ILI9488 ou ST7796S, à vérifier sur la sérigraphie. Tactile résistif (XPT2046 probable). Vérifier le cavalier J1 / régulateur 3,3 V |
| Batterie | EEMB LiPo 3,7 V 2000 mAh 103454 avec PCM, JST | vérifier la polarité du JST au multimètre avant branchement sur le D32 |
| LEDs | 3 anneaux WS2812B 12 LEDs 50 mm | alimenter sur la tension batterie (pas en 5 V), luminosité limitée à 10-20 % |
| MOSFET | AO3400 (N, marquage A09T) et AO3401 (P, marquage A19T), SOT-23 | lots de 50 |
| Adaptateurs | SOT23-6 / SC70-6 vers DIP (pas 2,54 mm) | utiliser la face SOT23-6 (0,95 mm) |
| Divers | condensateurs électrolytiques (assortiment 0,1 à 1000 µF), résistances 1 kΩ et 100 kΩ, perfboards, barrettes, fil téléphonique monobrin (~0,5 mm) | |
| Encodeur | EC11 avec bouton | déjà en stock |
| Caméra | Cinnado D1 (2K) flashée Thingino | voir section dédiée |
| Autres | Pi Zero W + module caméra, Pi 3 | non utilisés dans l'architecture actuelle |

Pas de vibreur (décidé). Pas d'interrupteur physique : arrêt par deep sleep.

## Câblage prévu

### I2S (indicatif, GPIO réassignables)

| Signal | INMP441 (bébé) | MAX98357A (parent) |
|---|---|---|
| BCLK / SCK | GPIO 26 | GPIO 26 |
| LRCLK / WS | GPIO 25 | GPIO 25 |
| Données | SD → GPIO 33 | DIN ← GPIO 22 |
| Alim | 3,3 V | tension batterie (broche BAT) ou 5 V |
| Autre | L/R → GND | SD (shutdown) sur une GPIO, GAIN non connecté |

À éviter : GPIO de strapping 0, 2, 12, 15 ; GPIO 34 à 39 en entrée seulement.

### Alimentation unité parent

- Condensateur 220 à 470 µF au plus près du MAX98357A (sinon brown-out de l'ESP32 sur les pics du haut-parleur).
- Condensateur 100 µF au plus près de l'anneau WS2812B, résistance série ~330 Ω sur la ligne de données (3 × 1 kΩ en parallèle = 333 Ω).
- Rail commuté (anneau LED + écran) coupé côté + pendant le deep sleep (une WS2812B consomme ~1 mA éteinte) :

```
BAT ──┬──────── S [P AO3401] D ────► + LEDs / TFT
      │              G
     100k            │
      └──────────────┤
                     D [N AO3400]
GPIO ── 1k ──────── G
          100k ↓     S
         GND        GND
```

GPIO haut = rail alimenté ; GPIO bas ou haute impédance (deep sleep) = rail coupé.

- Avant deep sleep : passer les broches SPI et data LED en entrée ou à l'état bas (éviter la réalimentation par les lignes), SD du MAX98357A à la masse, rétroéclairage TFT éteint (souvent pilotable directement par une GPIO en PWM sur les modules à transistor intégré).
- Réveil : bouton de l'encodeur ou T_IRQ du tactile sur une GPIO RTC (ext0/ext1).

Brochage adaptateur SOT23-6 pour un SOT-23 à 3 pattes (marquage lisible de haut en bas) : trou 1 = G, trou 3 = S, trou 5 = D. Trous 2, 4, 6 non utilisés.

### Autonomie estimée unité parent

~150 mA sans écran (environ 12 h), ~250 mA écran allumé (7 à 8 h, sans doute moins avec un rétroéclairage 3,5"). Extinction automatique du rétroéclairage indispensable. Alerte batterie faible vers 3,5 V.

## Caméra : état actuel

- Cinnado D1 (2K) flashée avec Thingino via l'installeur WLTechBlog (carte SD). Installation réussie, portail de configuration OK.
- Connectée en Wi-Fi au réseau de la maison. Réglages recommandés pour le SSID qui l'accueille : 2,4 GHz seul, WPA2 seul, PMF désactivé ou optionnel, 802.11r et BSS Transition désactivés.
- RTSP : `rtsp://root:<mdp>@<host>/ch0` (principal), `/ch1` (basse résolution).
- Mise à jour : `ssh root@<host>` puis `sysupgrade -f` (nécessite internet, réinitialise Wi-Fi et mot de passe root). Si refus lié aux partitions : `fw_setenv enable_updates true`, reboot, relancer. Statut de la mise à jour : à confirmer.
- Point ouvert : latence de plusieurs secondes, y compris dans l'aperçu web. Pistes : passer l'aperçu web en MJPEG ou WebRTC (le mode fMP4/MSE bufferise), vérifier quel streamer tourne (Prudynt-T, Raptor ou timps selon la branche), GOP ~1 s, débit modéré, RSSI côté point d'accès. Côté lecteur : `ffplay -fflags nobuffer -flags low_delay -framedrop rtsp://...` ou `vlc --network-caching=150`.

À faire côté caméra :

- [ ] Vérifier image, micro, vision de nuit, moteurs
- [ ] Confirmer la mise à jour complète
- [ ] Bloquer l'accès internet de la caméra (pare-feu / VLAN IoT), NTP local, désactiver les services inutiles (ONVIF si non utilisé), surveiller le DNS quelques jours
- [ ] Réduire la latence (voir ci-dessus)
- [ ] Tester le mode AP (`wlan configure <ssid> <pass> ap` ou case « AP » de la WebUI, après sauvegarde de `/etc/wpa_supplicant.conf` : la commande l'écrase, identifiants du Wi-Fi maison compris ; redémarrage requis), vérifier RTSP sur `100.64.1.1`. Retour en mode client : `wlan configure` avec les identifiants du Wi-Fi maison, puis redémarrage
- [ ] Trouver l'URL de snapshot JPEG / MJPEG utilisable par l'ESP32 parent

## Prochaines étapes (électronique et firmware)

1. Unité bébé : câbler INMP441 sur un D32, sketch de test (lecture I2S 16 kHz 16 bits mono, calcul du niveau RMS), puis envoi UDP.
2. Unité parent : MAX98357A + haut-parleur, réception UDP et lecture avec jitter buffer, puis heartbeat et alarme de perte de liaison.
3. Choix du transport audio : UDP sur le Wi-Fi (simple, ~256 kbit/s brut) ou ESP-NOW (sans AP, paquets de 250 octets, ADPCM conseillé).
4. Écran : identifier le contrôleur réel, configurer TFT_eSPI (`User_Setup.h`), afficher les snapshots de la caméra.
5. Anneau WS2812B en vumètre, encodeur pour volume / acquittement.
6. Gestion énergie : rail commuté MOSFET, deep sleep, réveil, alerte batterie.
7. Serveur : enregistrement sur le NAS (MediaMTX ou go2rtc tirant le RTSP), rétention (~0,7 Go/h en 720p à 1,5 Mbit/s).
8. Boîtiers.

## Points de vigilance

- Vérifier la polarité de la batterie avant tout branchement.
- Ne pas comprimer la LiPo dans le boîtier, l'éloigner de l'ampli et du régulateur.
- Monobrin (fil téléphonique) pour les liaisons fixes, fil souple pour ce qui bouge (batterie, HP, écran sur couvercle).
- Mot de passe root de la caméra = web + SSH + RTSP : ne pas le committer.
