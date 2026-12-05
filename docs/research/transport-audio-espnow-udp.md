# ESP-NOW ou UDP pour un flux audio 16 kHz entre deux ESP32 : faits

Ticket : stanfear/manchot#4. Recherche du 2026-12-05.

Question : quels faits documentés ou mesurés existent pour transporter un flux audio mono 16 kHz entre deux ESP32 classiques (Lolin D32), en ESP-NOW d'une part et en UDP sur Wi-Fi d'autre part ?

Convention : chaque ligne est marquée **[Fait]** (sourcé, source citée) ou **[Estimation]** (calcul ou raisonnement de notre part, non mesuré). Rien ici n'a été mesuré sur notre matériel.

## Besoin à transporter

- [Estimation] PCM 16 kHz, 16 bits, mono : 16 000 × 16 = 256 kbit/s de charge utile, hors en-têtes.
- [Estimation] PCM 8 bits (choix du projet atomic14, voir plus bas) : 128 kbit/s.
- [Estimation] IMA ADPCM 4 bits : 64 kbit/s.

## ESP-NOW

### Taille de paquet

- [Fait] v1.0 : 250 octets max par paquet (`ESP_NOW_MAX_DATA_LEN`). v2.0 : 1470 octets max (`ESP_NOW_MAX_DATA_LEN_V2`). Source : [ESP-IDF, API ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html), [esp_now.h](https://github.com/espressif/esp-idf/blob/master/components/esp_wifi/include/esp_now.h).
- [Fait] v2.0 est disponible à partir d'ESP-IDF v5.4. Les v5.4 et v5.4.1 annonçaient 1490 octets, corrigé à 1470 à partir de v5.4.2. Source : [FAQ Espressif ESP-NOW](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/esp-now.html). La doc ESP-IDF v5.3 ne mentionne que 250 octets ([v5.3](https://docs.espressif.com/projects/esp-idf/en/v5.3/esp32/api-reference/network/esp_now.html)), la v5.4 mentionne 1470 ([release-v5.4](https://docs.espressif.com/projects/esp-idf/en/release-v5.4/esp32/api-reference/network/esp_now.html)).
- [Fait] Un appareil v2.0 reçoit les paquets v1.0 et v2.0. Un appareil v1.0 ne reçoit un paquet v2.0 que s'il fait 250 octets ou moins ; au-delà il est tronqué ou rejeté selon la version d'IDF. Source : [esp_now.h](https://github.com/espressif/esp-idf/blob/master/components/esp_wifi/include/esp_now.h).
- [Fait] arduino-esp32 3.3.x est basé sur ESP-IDF v5.5.x (par ex. « 3.3.13 based on ESP-IDF v5.5.6+ »). Source : [releases arduino-esp32](https://github.com/espressif/arduino-esp32/releases). [Estimation] v2.0 (1470 octets) est donc accessible depuis l'Arduino Core 3.3 sur ESP32 classique, à condition que les deux unités tournent sur un core assez récent.
- [Fait] Incohérence documentaire : le commentaire de `esp_now_send` indique toujours une longueur « less than ESP_NOW_MAX_DATA_LEN » (250). À vérifier au banc. Source : [esp_now.h](https://github.com/espressif/esp-idf/blob/master/components/esp_wifi/include/esp_now.h).
- [Estimation] En PCM 16 bits : 250 octets = 125 échantillons = 7,8 ms d'audio, soit 128 paquets/s. 1470 octets = 735 échantillons = 46 ms, soit environ 22 paquets/s.

### Débit

- [Fait] Débit PHY par défaut : 1 Mbit/s. Source : [ESP-IDF, API ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html).
- [Fait] Débit utile mesuré par Espressif sur ESP32-DevKitC V4 au débit par défaut : environ 214 kbit/s en environnement ouvert, environ 555 kbit/s en boîte blindée. Source : [FAQ Espressif ESP-NOW](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/esp-now.html). Mesure avec des paquets v1.0 (250 octets) d'après le contexte de la FAQ, non précisé explicitement.
- [Fait] Le débit PHY se règle par pair avec `esp_now_set_peer_rate_config()` (après `esp_wifi_start()`, `esp_now_init()`, `esp_now_add_peer()`). L'ancienne API `esp_wifi_config_espnow_rate()` est supprimée en ESP-IDF v6.0. Source : [FAQ Espressif ESP-NOW](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/esp-now.html).
- [Estimation] À 1 Mbit/s et en air libre, 214 kbit/s ne suffit pas pour du PCM 16 bits (256 kbit/s). Il faut soit monter le débit PHY (au prix de la portée), soit compresser (PCM 8 bits à 128 kbit/s, ou ADPCM à 64 kbit/s, qui laisse de la marge pour le heartbeat et les retransmissions).

### Fiabilité, acquittement

- [Fait] Le callback d'envoi renvoie `ESP_NOW_SEND_SUCCESS` si la trame est reçue au niveau MAC ; « It is not guaranteed that application layer can receive the data ». La doc recommande un ACK applicatif, une retransmission sur timeout et un numéro de séquence. Source : [ESP-IDF, API ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html).
- [Fait] Il est recommandé d'attendre le callback avant l'envoi suivant ; `ESP_ERR_ESPNOW_NO_MEM` signale une saturation. Le callback tourne dans une tâche Wi-Fi haute priorité. Source : idem.
- [Fait] Maximum 20 pairs, dont 17 chiffrés au plus (7 par défaut, réglable). Chiffrement CCMP par pair ; pas de chiffrement en broadcast. Source : idem.
- [Estimation] En unicast, la trame bénéficie de l'acquittement et des retransmissions MAC 802.11 ; en broadcast (choix d'atomic14), il n'y a pas d'ACK MAC, donc les pertes ne sont pas rattrapées. Comportement 802.11 général, non retrouvé explicitement dans la doc Espressif.

### Latence

- [Fait] Aucune valeur chiffrée dans les sources primaires consultées. Le guide du composant esp-now dit seulement « the response speed is in milliseconds ». Source : [esp-now User Guide](https://github.com/espressif/esp-now/blob/master/User_Guide.md).
- [Estimation] La latence de bout en bout sera dominée par la taille du paquet (8 à 46 ms selon v1/v2) et par le jitter buffer côté parent, pas par le temps d'antenne.

### Portée

- [Fait] Aucune valeur en mètres dans la doc ESP-IDF, la FAQ ou le guide esp-now. Le guide esp-now affirme une liaison stable « even the devices are separated by walls even floors », sans mesure. Source : [esp-now User Guide](https://github.com/espressif/esp-now/blob/master/User_Guide.md).
- [Fait] Le chiffre souvent cité d'environ 220 m (conditions idéales) vient d'un tutoriel Arduino, pas d'Espressif. Source secondaire : [Arduino, ESP-NOW sur Nano ESP32](https://docs.arduino.cc/tutorials/nano-esp32/esp-now).
- [Estimation] En intérieur sur 1 à 2 murs, la portée ne devrait pas être limitante à 1 Mbit/s (modulation la plus robuste) ; elle diminue si on monte le débit PHY. À mesurer sur place avec le D32 (antenne PCB).

### Cohabitation avec une connexion Wi-Fi active

- [Fait] ESP-NOW et Wi-Fi station fonctionnent simultanément, mais « the channel of ESP-NOW must be the same as that of the connected AP », et l'appareil ne peut pas changer de canal une fois connecté. Source : [FAQ Espressif ESP-NOW](https://docs.espressif.com/projects/esp-faq/en/latest/application-solution/esp-now.html).
- [Fait] Le canal d'un pair vaut 0 (canal courant) ou doit être égal au canal de l'appareil local. L'interface station ou softAP doit être active avant l'envoi. Source : [ESP-IDF, API ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html).
- [Fait] La mise en veille n'est supportée qu'en mode station ; `esp_now_set_wake_window()` règle la fenêtre de réception (par défaut, réception permanente). Hors fenêtre, les données sont perdues. Source : idem et FAQ.
- [Estimation] Conséquence pour le projet : en mode maison, si une unité est connectée au Wi-Fi maison pour lire les snapshots de la caméra, ESP-NOW est contraint au canal choisi par le point d'accès, qui peut changer (canal automatique, roaming entre AP). Il faudra fixer le canal 2,4 GHz côté point d'accès ou gérer la resynchronisation. En mode autonome, même contrainte avec le canal de l'AP Thingino.

## UDP sur Wi-Fi

### Débit

- [Fait] Débit iperf ESP32 classique, meilleurs résultats Espressif : UDP RX 30 Mbit/s et UDP TX 30 Mbit/s en air libre (85 et 75 Mbit/s en boîte blindée). Source : [ESP-IDF, Wi-Fi Performance and Power Save](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/wifi-driver/wifi-performance-and-power-save.html).
- [Estimation] 256 kbit/s représentent moins de 1 % de ce débit : pas de compression nécessaire en UDP. Un paquet de 1436 octets (valeur d'atomic14) porte 718 échantillons 16 bits, soit environ 45 ms.

### Latence et veille

- [Fait] Par défaut, la station est en `WIFI_PS_MIN_MODEM` : elle se réveille à chaque DTIM, et « the delay in receiving Wi-Fi data may be the same as the DTIM cycle ». `esp_wifi_set_ps(WIFI_PS_NONE)` « minimizes the delay in receiving Wi-Fi data in real time » au prix de la consommation. Source : [ESP-IDF, Wi-Fi Performance and Power Save](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-guides/wifi-driver/wifi-performance-and-power-save.html).
- [Estimation] Avec un DTIM de 1 et un intervalle de beacon de ~100 ms (valeurs courantes, à vérifier sur le point d'accès), le modem sleep ajoute jusqu'à ~100 ms de gigue en réception. Pour l'unité parent sur batterie, c'est un arbitrage autonomie contre latence à mesurer.
- [Estimation] En mode infrastructure, une trame entre deux stations transite par l'AP : deux passages radio, et une dépendance à la qualité du Wi-Fi maison (ou de l'AP Thingino en mode autonome). Le lien audio dépend alors d'un équipement tiers, ce qui va contre le principe « l'audio reste indépendant de la caméra » en mode autonome.

### Pertes

- [Fait] Aucune mesure de taux de perte UDP publiée par Espressif dans les pages consultées.
- [Estimation] UDP n'offre ni retransmission ni ordre ; un numéro de séquence et un jitter buffer sont nécessaires, comme pour ESP-NOW.

## Retours de projets open source

### atomic14 / esp32-walkie-talkie

Source : [github.com/atomic14/esp32-walkie-talkie](https://github.com/atomic14/esp32-walkie-talkie), commit `bd357bc`.

- [Fait] Transport au choix UDP broadcast ou ESP-NOW (`#define USE_ESP_NOW` dans `src/config.h`), « So the Walkie-Talkie will even work without a WiFi network! ».
- [Fait] `SAMPLE_RATE 16000`, micro I2S (INMP441 cité), sortie I2S vers HP 4 Ω : même chaîne matérielle que le projet.
- [Fait] Les échantillons sont réduits à 8 bits non signés avant envoi (`(sample + 32768) >> 8` dans `lib/transport/src/Transport.cpp`), soit 128 kbit/s.
- [Fait] ESP-NOW : paquets de 250 octets (`MAX_ESP_NOW_PACKET_SIZE`), envoi en broadcast (`FF:FF:FF:FF:FF:FF`), canal fixé par `ESP_NOW_WIFI_CHANNEL 1` via `esp_wifi_set_channel` (`lib/transport/src/EspNowTransport.cpp`).
- [Fait] UDP : paquets de 1436 octets (`MAX_UDP_SIZE`), envoi en broadcast (`lib/transport/src/UdpTransport.cpp`). Wi-Fi en `WIFI_PS_NONE` (`src/Application.cpp`).
- [Fait] Tampon de réception `OutputBuffer(300 * 16)` = 4800 échantillons, soit 300 ms à 16 kHz (`src/Application.cpp`).
- [Fait] Le README ne publie aucune mesure de latence, de perte ou de portée.
- [Estimation] Le choix 8 bits + 250 octets tient dans les ~214 kbit/s mesurés par Espressif à 1 Mbit/s ; cela confirme que du PCM 16 bits brut en ESP-NOW v1 au débit par défaut serait à la limite.

## Synthèse

| Critère | ESP-NOW | UDP sur Wi-Fi |
|---|---|---|
| Paquet max | 250 o (v1), 1470 o (v2, IDF ≥ 5.4) [Fait] | ~1436 o utiles par datagramme sans fragmentation [Fait, atomic14] |
| Débit utile | ~214 kbit/s air libre à 1 Mbit/s PHY, réglable [Fait] | ~30 Mbit/s air libre [Fait] |
| PCM 16 bits 256 kbit/s | Non au débit par défaut sans compression ou débit PHY plus haut [Estimation] | Oui, large marge [Estimation] |
| Dépendance à un AP | Aucune, mais canal imposé par l'AP si une station est connectée [Fait] | Oui (Wi-Fi maison ou AP Thingino) [Estimation] |
| Latence | Non chiffrée par Espressif [Fait] | Gigue jusqu'au cycle DTIM si modem sleep [Fait] |
| Portée intérieure | Non chiffrée par Espressif [Fait] | Celle du réseau Wi-Fi [Estimation] |

## Points ouverts à mesurer au banc

1. Débit et taux de perte ESP-NOW unicast entre deux D32, en v1 (250 o) puis v2 (1470 o) sur Arduino Core 3.3, au débit 1 Mbit/s puis à un débit supérieur.
2. Comportement réel de `esp_now_send` au-delà de 250 octets (incohérence de doc).
3. Portée en intérieur dans le logement (nombre de murs, étage), RSSI relevé.
4. Gigue UDP en `WIFI_PS_MIN_MODEM` contre `WIFI_PS_NONE`, et consommation associée côté unité parent.
5. Coexistence ESP-NOW et station connectée au Wi-Fi maison : stabilité si l'AP change de canal.
6. Le mode Wi-Fi Long Range (LR) d'Espressif n'a pas été documenté ici : les pages ESP-IDF consultées n'en parlent pas. À rechercher séparément si la portée pose problème.
