# Unité bébé sur ESP32 avec caméra USB déportée : faisabilité et qualité d'image

Ticket : stanfear/manchot#18. Recherche du 2026-12-14.

Question : une unité bébé construite sur une seule carte ESP32 peut-elle remplacer la caméra Thingino en gérant à la fois une caméra USB déportée (câble de 1 à 2 m), le micro INMP441 en I2S et le Wi-Fi (point d'accès compris en mode autonome) ? Candidats : ESP32-S3 et ESP32-P4 accompagné d'un ESP32-C6.

Convention : chaque ligne est marquée **[Fait]** (sourcé, source citée) ou **[Estimation]** (calcul ou raisonnement de notre part, non mesuré). Rien ici n'a été mesuré sur notre matériel.

## Synthèse

- ESP32-S3 : faisable pour un flux MJPEG basse résolution (ordre de grandeur 320x240 à 640x480, 10 à 15 images/s), à condition de trouver une webcam qui expose un mode Full Speed utilisable. L'image est nettement en dessous de la Cinnado 2K, pas de H.264, archivage en MJPEG seulement. Le point bloquant n'est pas le CPU mais la compatibilité Full Speed des webcams du commerce, qui sont presque toutes High Speed.
- ESP32-P4 + C6 : faisable sur le papier avec une bonne qualité (USB High Speed, encodeur H.264 matériel 1080p30, décodeur/encodeur JPEG matériel, RTSP dans l'écosystème ESP-ADF). Mais pile logicielle jeune (correctifs UVC encore en cours en 2026), Wi-Fi déporté sur un second SoC via ESP-Hosted, et intégration plus lourde (deux firmwares, carte plus grosse).
- Dans les deux cas, le principe du projet « l'audio reste indépendant de la caméra » est perdu si tout tourne sur une seule puce : un blocage du pilote USB ou de la pile vidéo peut emporter l'audio. [Estimation]
- Le D32 parent ne peut décoder les trames MJPEG des webcams qu'après réinjection d'une table de Huffman (DHT) si la caméra l'omet. Voir plus bas.

## Pilote UVC Espressif

### Composants

- [Fait] L'ancien composant `usb_stream` (esp-iot-solution) n'est plus maintenu : « Please use usb_host_uvc and usb_host_uac instead ». Source : [usb_stream, esp-iot-solution](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_host/usb_stream.html).
- [Fait] `espressif/usb_host_uvc` v2.6.1 (décembre 2026) cible esp32s2, esp32s3, esp32p4, esp32h4, esp32s31. Fonctions annoncées : transferts isochrones et bulk, plusieurs flux, buffers de trame en PSRAM, négociation de format, changement de résolution dynamique. Source : [registre de composants](https://components.espressif.com/components/espressif/usb_host_uvc), [README](https://github.com/espressif/esp-usb/tree/master/host/class/uvc/usb_host_uvc).
- [Fait] Formats déclarés dans l'API : MJPEG, YUY2, H.264, H.265, NV12. Source : [uvc_host.h](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/include/usb/uvc_host.h).
- [Fait] Le composant `esp_video` expose une caméra USB UVC comme `/dev/video40` (V4L2) sur ESP32-P4, ESP32-S3 et ESP32-S31, au-dessus de `usb_host_uvc`. Source : [README esp_video](https://github.com/espressif/esp-video-components/tree/master/esp_video).

### Maturité

- [Fait] Le support ESP32-P4 date de la v1.0.3 (mars 2024). Corrections récentes : sélection des endpoints isochrones haute bande passante (2.4.2, mars 2026), flux isochrones sans trame dus au setting alternatif haute bande passante (2.6.1, décembre 2026), reconstruction de trames pour caméras qui n'envoient jamais le flag EOF (2.5.2), caméras bulk non conformes en haute résolution (2.5.1), contrôle SOI contre les trames MJPEG corrompues (2.4.1). Source : [CHANGELOG usb_host_uvc](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/CHANGELOG.md).
- [Estimation] Le pilote fonctionne mais la compatibilité dépend fortement de la caméra : une bonne partie des corrections de 2025-2026 visent des webcams non conformes à la spécification UVC. Le chemin High Speed isochrone (celui du P4) est le plus récemment corrigé.
- [Fait] Espressif ne publie aucune liste de webcams testées dans la documentation du composant (README, FAQ, notes d'architecture). Sources : [FAQ](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/docs/FAQ.md), [arch_notes](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/docs/arch_notes.md).

## ESP32-S3 : USB Full Speed

### Contrôleur et bande passante

- [Fait] ESP32-S2 et ESP32-S3 : USB 2.0 Full Speed (12 Mbit/s) uniquement. ESP32-P4 : USB 2.0 High Speed (480 Mbit/s). Source : [FAQ Espressif, Camera application](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/camera-application.html).
- [Fait] Hôte USB ESP32-S3 : périphériques Full Speed et Low Speed, 8 canaux hôte. Source : [ESP-USB, USB Host ESP32-S3](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_host.html).
- [Fait] Limite de taille de paquet isochrone (MPS) ramenée de 600 à 596 octets sur les cibles Full Speed. Source : [CHANGELOG 2.2.0](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/CHANGELOG.md).
- [Fait] Contraintes publiées par Espressif pour la caméra : compatible USB 1.1 Full Speed, sortie MJPEG ; en isochrone MPS de 512 octets au plus et moins de 4 Mbit/s (500 Ko/s) ; en bulk moins de 8,8 Mbit/s (1100 Ko/s). Cibles testées : 800x480 à 15 images/s en bulk, 480x320 à 15 images/s en isochrone. Sources : [usb_stream](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_host/usb_stream.html), [ESP-Techpedia, USB camera solution](https://docs.espressif.com/projects/esp-techpedia/en/latest/esp-friends/solution-introduction/camera/usb-camera-solution.html).
- [Fait] Page « USB Host Solution » : résolution max en Full Speed 480x800 à 15 images/s, en High Speed 3840x2160 à 30 images/s ; une caméra Full Speed doit être raccordée à une interface Full Speed. Source : [esp-iot-solution, USB Host Solution](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_overview/usb_host_solutions.html).
- [Estimation] 4 Mbit/s en isochrone à 15 images/s laisse environ 33 Ko par trame : suffisant pour du 640x480 MJPEG en qualité moyenne (la FAQ du pilote donne 60 Ko pour du VGA à un taux de compression 15:1, donc il faut plutôt viser 10 images/s ou une compression plus forte), large pour du 320x240.

### Compatibilité des webcams avec un hôte Full Speed (point bloquant)

- [Fait] Un rapport d'erreur « EP MPS (1023) exceeds supported limit (600) » sur ESP32-S3 avec un périphérique isochrone montre le cas typique d'un appareil dont l'endpoint dépasse la limite FIFO du S3. Source : [esp-iot-solution#615](https://github.com/espressif/esp-iot-solution/issues/615).
- [Estimation] La plupart des webcams récentes sont des appareils USB 2.0 High Speed. Branchées sur un hôte Full Speed, elles doivent se replier sur leurs descripteurs Full Speed ; beaucoup n'y exposent que des modes MJPEG basse résolution, ou des MPS isochrones supérieures à 596 octets, ou rien d'utilisable. Il faut donc vérifier chaque modèle (descripteurs Full Speed lus via un hub USB 1.1 sur PC, ou directement sur le S3).
- [Estimation] Une webcam en mode bulk (rare) contourne la limite isochrone et monte vers 8,8 Mbit/s.

### Mémoire et cohabitation

- [Fait] ESP32-S3 : 2 cœurs Xtensa LX7 à 240 MHz, 512 Ko de SRAM, PSRAM externe supportée, Wi-Fi 2,4 GHz 802.11 b/g/n. Source : [page produit ESP32-S3](https://www.espressif.com/en/products/socs/esp32-s3).
- [Fait] Le pilote alloue les buffers de trame avec `heap_caps_malloc()` selon `frame_heap_caps`, recommande un triple buffering (URB et trames) et permet de fixer une taille de trame inférieure au `dwMaxVideoFrameSize` annoncé, souvent surdimensionné. Sources : [arch_notes](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/docs/arch_notes.md), [FAQ](https://github.com/espressif/esp-usb/blob/master/host/class/uvc/usb_host_uvc/docs/FAQ.md).
- [Fait] L'exemple `usb_camera_mic_spk` (P4, S2, S3, S31) fait tourner sur une seule puce la caméra UVC, l'audio USB et un serveur web en point d'accès Wi-Fi (SoftAP) avec aperçu MJPEG. Source : [README de l'exemple](https://github.com/espressif/esp-iot-solution/tree/master/examples/usb/host/usb_camera_mic_spk).
- [Estimation] En 640x480 MJPEG, 3 trames de 60 à 100 Ko ne tiennent pas confortablement dans la SRAM interne à côté du Wi-Fi : une carte S3 avec PSRAM (8 Mo, courant sur les cartes du commerce) est nécessaire. Le passage d'une trame MJPEG telle quelle vers le réseau ne demande pas de décodage, donc peu de CPU ; la capture I2S 16 kHz et l'envoi audio UDP sont légers. Le goulot sera la bande passante Wi-Fi partagée et les interruptions USB, pas le calcul.
- [Fait] ESP32-S3 : pas d'encodage H.264/H.265 matériel ; un encodage logiciel réduit la cadence. Source : [FAQ Espressif, Camera application](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/camera-application.html).

## ESP32-P4 + ESP32-C6 : USB High Speed

### Puce

- [Fait] ESP32-P4 : 2 cœurs RISC-V jusqu'à 400 MHz, 768 Ko de SRAM, PSRAM externe, USB OTG 2.0 High Speed, encodeur H.264 jusqu'à 1080p à 30 images/s, MIPI-CSI avec ISP. Pas de radio intégrée : le Wi-Fi passe par une puce compagnon (ESP32-C/S) en SPI, SDIO ou UART via ESP-Hosted ou ESP-AT. Source : [page produit ESP32-P4](https://www.espressif.com/en/products/socs/esp32-p4).
- [Fait] Deux contrôleurs USB 2.0 OTG (un High Speed, un Full Speed), 16 canaux hôte sur le contrôleur HS ; endpoints isochrones haute bande passante pris en charge ; pas de Transaction Translator dans un hub externe (un appareil Full Speed derrière un hub sur l'hôte HS ne fonctionne pas). Source : [ESP-USB, USB Host ESP32-P4](https://docs.espressif.com/projects/esp-usb/en/latest/esp32p4/usb_host.html).
- [Fait] `esp_video` sur P4 : encodeur H.264 matériel (`/dev/video11`, entrée YUV420), encodeur JPEG matériel (`/dev/video10`) et décodeur JPEG matériel (`/dev/video12`). Source : [README esp_video](https://github.com/espressif/esp-video-components/tree/master/esp_video).
- [Fait] Les variantes ESP32-P4NRW16 et NRW32 (PSRAM 16 ou 32 Mo intégrée au boîtier) de révision v1.3 passent en fin de vie au profit des variantes « X » en révision v3.x. Source : [PCN202600801 Espressif](https://documentation.espressif.com/en/PCN202600801_ESP32-P4_Chip_Revision_v3.2_Upgrade_Chip_Revision_v1.3_Demand_Collection_and_EOL_Plan_Description.html).

### Chaîne vidéo possible

- [Estimation] Webcam MJPEG 1080p ou 720p en High Speed, décodage JPEG matériel vers YUV420, puis deux sorties : H.264 matériel pour l'archivage (RTSP) et JPEG matériel redimensionné (320x240 ou 480x320) pour l'unité parent. Une webcam qui sort directement du H.264 (format UVC déclaré par le pilote) éviterait le transcodage, au prix de ne plus disposer de JPEG sans décodage.
- [Fait] L'exemple `rtsp_cli` d'ESP-ADF fournit un serveur RTSP (`rtsp://<ip>:554/live`) en H.264 ou MJPEG sur ESP32-P4, ESP32-S3 et ESP32-S31 ; la caméra y est vue comme une source V4L2. Pas de mention explicite d'une caméra USB dans l'exemple. Source : [adf_examples, rtsp_cli](https://components.espressif.com/components/espressif/adf_examples/versions/0.2.7/examples/rtsp_cli).
- [Fait] Côté S3, Espressif cite environ 20 images/s en 720p MJPEG pour un flux RTSP avec caméra DVP (pas USB). Source : [FAQ Espressif, Camera application](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/camera-application.html).

### Wi-Fi via le C6

- [Fait] ESP-Hosted-MCU : hôte ESP32-P4 démontré avec un co-processeur ESP32-C6 ; transports SDIO, SPI, UART ; point d'accès (SoftAP) et AP+STA documentés ; branche 3.x recommandée pour un nouveau design. Source : [README esp-hosted-mcu](https://github.com/espressif/esp-hosted-mcu).
- [Fait] Mesures d'un utilisateur sur une carte P4+C6 : environ 30 Mbit/s en TCP et 40 Mbit/s en UDP unidirectionnels. Source : [esp-hosted-mcu#112](https://github.com/espressif/esp-hosted-mcu/issues/112). Un autre rapport signale des associations instables et des pertes de paquets SDIO sur P4+C6. Source : [esphome#10956](https://github.com/esphome/esphome/issues/10956).
- [Estimation] Le débit suffit largement (H.264 à 1,5 Mbit/s plus JPEG basse résolution plus audio 256 kbit/s), mais le C6 est un second firmware à maintenir et à mettre à jour, et un point de défaillance de plus.

## Modules caméra USB avec vision de nuit

- [Fait] Arducam B0205 : capteur OV2710 1/2,7", MJPEG 1080p à 30 images/s et YUY2 640x480 à 30 images/s, filtre IR-cut commuté automatiquement, 6 LEDs 850 nm, 5 V USB, 370 mA max, carte 38x38 mm, câble 1 m, UVC. Produit marqué « Discontinued », Arducam renvoie vers le B0506. Source : [page produit Arducam B0205](https://www.arducam.com/product/b0205-arducam-1080p-day-night-vision-usb-camera-module-for-computer-2mp-automatic-ir-cut-switching-all-day-image-usb2-0-webcam-board-with-ir-leds/).
- [Fait] Aucune fiche fabricant trouvée pour les modules ELP IR-cut ; les annonces revendeurs donnent des valeurs incohérentes (6 à 24 LEDs, 150 mA pour un module AR0130 sans LEDs). Non retenu comme source.
- [Estimation] Ces modules sont des appareils High Speed. Rien ne garantit leur mode Full Speed : ils conviennent au P4, à vérifier pour le S3.
- [Estimation] Budget 5 V : 370 mA caméra (LEDs IR allumées) plus 150 à 300 mA pour la carte ESP32 en Wi-Fi, soit 0,5 à 0,7 A ; l'unité bébé reste donc sur secteur. Le port USB hôte de la carte doit fournir ce courant (certaines cartes S3 n'alimentent pas le VBUS du connecteur USB).
- [Estimation] Câble de 1 à 2 m : dans la norme USB 2.0 (5 m max). La tête caméra de 38x38 mm avec LEDs est fixable séparément, la carte ESP32 restant dans le boîtier.

## Sortie vers l'unité parent (D32) et l'archivage

- [Fait] TJpgDec (utilisé par TJpg_Decoder, version R0.03) ne décode que le JPEG baseline (SOF0), en 4:4:4, 4:2:0 ou 4:2:2, avec mise à l'échelle 1/2, 1/4, 1/8 ; il renvoie `JDR_FMT1` si aucune table de Huffman (DHT) n'a été chargée avant le SOS, et `JDR_FMT3` pour un JPEG progressif. Source : [tjpgd.c dans TJpg_Decoder](https://github.com/Bodmer/TJpg_Decoder/blob/master/src/tjpgd.c) (fonction `jd_prepare`).
- [Estimation] Beaucoup de webcams omettent le segment DHT dans leurs trames MJPEG (tables standard de l'annexe K implicites). Il faudra soit les réinjecter côté unité bébé (insertion d'un DHT standard après le SOI, peu coûteux), soit côté D32. Sur P4, un réencodage JPEG matériel produit un JPEG complet.
- [Estimation] Une trame 640x480 décodée en 1/2 donne 320x240, adapté à l'écran 480x320 de l'unité parent. Sur S3, l'unité bébé peut relayer les trames de la caméra sans décodage ; sur P4, elle peut produire un JPEG à la taille exacte de l'écran.
- [Estimation] Archivage : S3 seulement en MJPEG (HTTP multipart ou RTSP MJPEG), environ 4 Mbit/s au maximum, donc 1,8 Go/h, contre environ 0,7 Go/h en H.264 720p à 1,5 Mbit/s (chiffre de CLAUDE.md). P4 en H.264 via RTSP, compatible avec MediaMTX ou go2rtc côté serveur.

## I2S et audio

- [Estimation] Les deux puces ont des contrôleurs I2S gérés par le pilote ESP-IDF standard ; un INMP441 à 16 kHz représente une charge négligeable. Le risque est la priorité des tâches : la tâche audio (capture et envoi UDP) doit passer avant la vidéo, et une saturation Wi-Fi par la vidéo peut retarder les paquets audio. À mesurer.

## Encombrement et coût indicatifs

- [Estimation] Carte ESP32-S3 avec PSRAM 8 Mo et port USB hôte : 10 à 25 EUR (cartes type XIAO ESP32S3 de 21x17,5 mm sans connecteur USB-A, ou carte ESP32-S3-USB-OTG d'Espressif avec port USB-A). Module caméra IR UVC : 25 à 45 EUR.
- [Estimation] Carte ESP32-P4 avec C6 intégré (Function EV Board d'Espressif ou cartes tierces type P4 + C6) : 20 à 60 EUR selon le format, dimensions de l'ordre de 50x50 mm à 100x100 mm pour les cartes d'évaluation.
- [Estimation] À comparer à la Cinnado D1 déjà possédée (caméra 2K, IR, moteurs, H.264, RTSP, mode AP), qui reste devant en qualité d'image et en maturité logicielle ; la solution ESP32 gagne en souplesse de placement de la tête caméra et en contrôle total du firmware, mais perd les moteurs pan/tilt.

## Points à tester sur le matériel

1. Webcam candidate sur PC : lire les descripteurs en High Speed et en Full Speed (via un hub USB 1.1 ou `lsusb -v` en mode Full Speed forcé) ; noter formats, résolutions, cadences et MPS isochrone en Full Speed.
2. ESP32-S3 + `usb_host_uvc` : énumération de la webcam, MJPEG 320x240 puis 640x480, cadence réellement obtenue, taux de trames corrompues.
3. Présence du segment DHT dans les trames MJPEG ; décodage par TJpg_Decoder sur le D32 avec et sans réinjection.
4. Cohabitation sur S3 : vidéo + capture I2S INMP441 + envoi audio UDP + Wi-Fi en STA puis en SoftAP ; mesurer gigue et pertes audio sous charge vidéo, mémoire libre (interne et PSRAM), charge CPU par cœur.
5. Robustesse : débrancher et rebrancher la caméra, provoquer une erreur USB, vérifier que l'audio continue.
6. Consommation sur le 5 V : caméra LEDs IR éteintes et allumées, carte en Wi-Fi ; vérifier que le port hôte alimente bien VBUS.
7. Qualité de nuit : image IR à 1,5 à 2 m du lit, comparée à la Cinnado D1.
8. ESP32-P4 + C6 (si le S3 ne suffit pas) : énumération High Speed, chaîne décodage JPEG puis H.264, serveur RTSP lu par MediaMTX ou go2rtc, stabilité du lien SDIO avec le C6 et du SoftAP sur plusieurs heures.
9. Latence bout en bout (caméra vers écran parent), à comparer à la latence de plusieurs secondes constatée sur la Cinnado.
