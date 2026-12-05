# Point d'accès en mode autonome : caméra Thingino ou SoftAP ESP32

Recherche pour l'issue #2. Question : quelles sont les capacités réelles des deux candidats au rôle de point d'accès en mode autonome, la caméra Cinnado D1 sous Thingino et le SoftAP de l'ESP32 classique (Lolin D32, sans PSRAM) du module audio ?

Date de la recherche : 2026-12-05. Les liens vers le code pointent sur des commits figés :

- Thingino : `themactep/thingino-firmware` @ `38ec4f7` ;
- ESP-IDF : `espressif/esp-idf` @ `c5e7775` ;
- arduino-esp32 : `espressif/arduino-esp32` @ `6793dff` ;
- pilote Wi-Fi AltoBeam utilisé par Thingino : `gtxaspec/atbm-wifi` @ `f9af3cd`.

Convention : **[Fait]** = lu dans une source primaire citée ; **[Estimation]** = déduction ou calcul de ma part, non vérifié sur le matériel.

## Résumé

| Critère | AP Thingino (caméra) | SoftAP ESP32 (module audio) |
|---|---|---|
| Clients max | 14 (limite du pilote ATBM), bail DHCP 16 | 15 (ESP-IDF 5.x), 4 par défaut en Arduino |
| Isolation entre clients | Non par défaut | Non (relais assuré par l'AP, source secondaire) |
| Canal | Figé à 1 (2412 MHz) dans le script | Au choix (1 par défaut en Arduino) |
| Sécurité | WPA2-PSK CCMP | WPA2-PSK |
| Retour en mode client | Réécriture de `/etc/wpa_supplicant.conf` puis reboot ; les identifiants client sont écrasés | Logiciel, à la volée |
| Débit pour la vidéo | Pas un relais : la caméra émet directement vers les clients | Vidéo relayée : deux passages radio, buffers sans PSRAM |
| Points faibles connus | Régression AP corrigée en août 2026 ; débit montant de l'atbm6031 bloqué à MCS1 (issue ouverte) | Économie d'énergie AP partielle (pas de cache multicast) ; charge CPU et RAM partagée avec I2S |

[Estimation] Les faits penchent vers la caméra comme porteur de l'AP : elle est sur secteur, elle émet la vidéo sans relais, et elle accepte largement les deux ESP32. Le SoftAP ESP32 reste techniquement possible mais fait transiter la vidéo par le module audio, ce qui va à l'encontre du principe « l'audio reste indépendant de la caméra ». Les points à valider sur le matériel sont listés en fin de document.

## 1. Point d'accès Thingino (caméra Cinnado D1)

### Matériel concerné

- [Fait] Thingino propose plusieurs profils Cinnado D1. Les profils 2K (capteur SC2336 ou SC2331) utilisent une puce Wi-Fi AltoBeam : `cinnado_d1_t31l_sc2336_atbm6031`, `cinnado_d1_t31l_sc2336_atbm6031x`, `cinnado_d1_t23n_sc2336_atbm6012bx`, `cinnado_d1_t23n_sc2331_atbm6012bx`. Le profil 3K est `cinnado_d1_3k_t41nq_sc5336_atbm6132u`. ([configs/cameras](https://github.com/themactep/thingino-firmware/tree/38ec4f7549c010b1ad583146463a44b31b813511/configs/cameras))
- [Fait] Le profil `cinnado_d1_t31l_sc2336_atbm6031` active `BR2_PACKAGE_WIFI_ATBM6031=y`. ([defconfig](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/configs/cameras/cinnado_d1_t31l_sc2336_atbm6031/cinnado_d1_t31l_sc2336_atbm6031_defconfig))
- À vérifier : quel profil exact est flashé sur notre caméra (`/etc/os-release` ou page d'info de la WebUI). La suite suppose une puce ATBM ; le pilote `atbm-wifi` est commun à ces variantes.

### Mécanisme

- [Fait] Le mode AP n'utilise pas hostapd mais `wpa_supplicant` en mode AP (`mode=2`). Le script de démarrage choisit le mode AP si `/etc/wpa_supplicant.conf` contient `mode=2`. ([S38wpa_supplicant.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/S38wpa_supplicant.in))
- [Fait] Ce fichier est écrit par `wlan configure <ssid> <pass> ap`, appelé aussi par la WebUI (case « AP » de la page réseau) et par le portail de configuration. ([wlan.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/wlan.in), [json-config-network.cgi](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/thingino-webui/files/www/x/json-config-network.cgi), [api.cgi](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/api.cgi))
- [Fait] La configuration AP générée : `frequency=2412`, `key_mgmt=WPA-PSK`, `proto=RSN`, `pairwise=CCMP`, `group=CCMP`. La documentation le confirme : « soft access point on channel 1 (2412 MHz) using WPA2-PSK/CCMP ». ([wlan.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/wlan.in), [docs/thingino/wlan.md](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/docs/thingino/wlan.md))
- [Fait] Au démarrage en AP, le script attribue `100.64.1.1/24` à l'interface, lance `udhcpd` (plage `100.64.1.1` à `100.64.1.254`, `max_leases 16`) et `dnsd` (résolution de `<hostname>.local`). Le réseau filaire et le reste de la pile réseau sont sautés (`S40network` sort tôt si `/run/wlan_ap_mode` existe). ([S38wpa_supplicant.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/S38wpa_supplicant.in), [udhcpd-ap.conf](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/udhcpd-ap.conf), [S40network](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/overlay/etc/init.d/S40network))
- [Fait] Le chemin `fw_setenv wlanap_enabled true` noté dans CLAUDE.md ne correspond plus au code actuel : la bascule passe par `wlan configure ... ap` ou la WebUI, et l'état est lu dans `/etc/wpa_supplicant.conf` et `/etc/thingino.json` (`wlan_ap.enabled`). Aucune occurrence de `wlanap_enabled` dans les variables d'environnement U-Boot n'a été trouvée dans le dépôt.

### Nombre de clients

- [Fait] Le pilote ATBM définit `#define ATBMWIFI_MAX_STA_IN_AP_MODE (14)`. ([hal_apollo/apollo.h](https://github.com/gtxaspec/atbm-wifi/blob/f9af3cdab1e9034c4df275d9aad4fd1cf84a782b/hal_apollo/apollo.h))
- [Fait] Côté `wpa_supplicant`, la limite par défaut est `DEFAULT_MAX_NUM_STA 128`, réduite à la limite annoncée par le pilote si elle est plus basse. ([wpa_supplicant/ap.c](https://w1.fi/cgit/hostap/plain/wpa_supplicant/ap.c), [wpa_supplicant/config.h](https://w1.fi/cgit/hostap/plain/wpa_supplicant/config.h))
- [Fait] Le serveur DHCP accepte 16 baux. ([udhcpd-ap.conf](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/udhcpd-ap.conf))
- [Estimation] Limite effective 14 clients. Il nous en faut 2 (module audio, unité parent), 3 avec un téléphone de dépannage.

### Isolation entre clients

- [Fait] Dans `wpa_supplicant`, l'isolation AP vient de `p2p_intra_bss` (défaut 1, donc pas d'isolation) ou de l'option globale `ap_isolate` (défaut 0). ([ap.c](https://w1.fi/cgit/hostap/plain/wpa_supplicant/ap.c), [config.h](https://w1.fi/cgit/hostap/plain/wpa_supplicant/config.h))
- [Fait] La configuration générée par Thingino ne positionne pas `ap_isolate`. ([wlan.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/wlan.in))
- [Fait] Le pilote ATBM embarque sa propre copie de mac80211, qui relaie les trames entre stations sauf si le drapeau `IEEE80211_SDATA_DONT_BRIDGE_PACKETS` est posé (posé uniquement quand l'isolation AP est demandée). ([hal_apollo/mac80211/rx.c](https://github.com/gtxaspec/atbm-wifi/blob/f9af3cdab1e9034c4df275d9aad4fd1cf84a782b/hal_apollo/mac80211/rx.c), [cfg.c](https://github.com/gtxaspec/atbm-wifi/blob/f9af3cdab1e9034c4df275d9aad4fd1cf84a782b/hal_apollo/mac80211/cfg.c))
- [Estimation] Le module audio et l'unité parent doivent donc pouvoir se parler en UDP unicast via l'AP de la caméra. À confirmer par un test (ping entre les deux ESP32). Chaque paquet audio fait deux passages radio (module audio vers caméra, caméra vers unité parent).

### Canal

- [Fait] Canal 1 en dur (`frequency=2412`) dans la configuration générée. ([wlan.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/wlan.in))
- [Estimation] Modifiable à la main en éditant `/etc/wpa_supplicant.conf` après coup (la ligne `frequency=` est lue telle quelle par `wpa_supplicant`), mais toute nouvelle passe de `wlan configure` ou de la WebUI remettra 2412.

### Stabilité

- [Fait] Issue #928 « Cinnado D1, web server does not respond in AP mode » (décembre 2025), fermée en mars 2026 ; réponse d'un mainteneur : « AP mode has been largely rewritten ». ([#928](https://github.com/themactep/thingino-firmware/issues/928))
- [Fait] Issue #1517 (août 2026) : avec `wpa_supplicant` 2.12, le portail AP ne montait plus sur l'atbm6031 (« Failed to start AP functionality », `NL80211_CMD_REGISTER_FRAME` non supporté). Corrigé le même jour en activant `CONFIG_ATBM_FUNC_P2P_ENABLE` dans le pilote ; atbm6062cu restait non corrigé. Le correctif se voit dans le paquet du pilote. ([#1517](https://github.com/themactep/thingino-firmware/issues/1517), [wifi-atbm6031.mk](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi-atbm6031/wifi-atbm6031.mk))
- [Fait] Issue #1915 ouverte (novembre 2026) : sur atbm6031, en mode client, le débit montant reste bloqué à 13 Mbit/s (HT MCS1) même avec un bon signal, ce qui consomme beaucoup de temps d'antenne ; contournement en cours d'étude (`iwpriv wlan0 fwcmd lmac_max_rate,650`, désauthentification). Non testé en mode AP. ([#1915](https://github.com/themactep/thingino-firmware/issues/1915))
- [Fait] Notre caméra a déjà fait monter le portail de configuration, qui utilise le même mécanisme `wpa_supplicant mode=2` (ouvert, sans WPA). (CLAUDE.md, [S38wpa_supplicant.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/S38wpa_supplicant.in))
- [Estimation] Pas de retour d'expérience trouvé sur un AP Thingino tenu plusieurs jours. Un test d'endurance (24 h et plus, RTSP + audio UDP) est nécessaire.

### Retour en mode client

- [Fait] `wlan configure` réécrit `/etc/wpa_supplicant.conf` entièrement : passer en AP écrase le SSID et la clé du réseau maison, et repasser en client exige de les ressaisir. Un redémarrage est requis (« A device reboot is required after changing Wi-Fi credentials »). ([wlan.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/wlan.in), [docs/thingino/wlan.md](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/docs/thingino/wlan.md))
- [Fait] Aucune bascule automatique client vers AP n'existe dans le code : le mode est décidé une fois au démarrage, d'après le contenu du fichier. ([S38wpa_supplicant.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/S38wpa_supplicant.in))
- [Fait] Le minuteur de 600 s (`timeout()`) ne concerne que le portail de configuration. ([S38wpa_supplicant.in](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/wifi/files/S38wpa_supplicant.in))
- [Fait] En AP, la caméra n'a pas de source NTP ; la WebUI propose une synchronisation de l'heure depuis le navigateur dans ce mode. ([json-sync-time.cgi](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/package/thingino-webui/files/www/x/json-sync-time.cgi), [S49ntpd](https://github.com/themactep/thingino-firmware/blob/38ec4f7549c010b1ad583146463a44b31b813511/overlay/etc/init.d/S49ntpd))
- [Estimation] Un script de bascule devra garder deux copies du fichier (client et AP) dans `/etc` (overlay persistant) et copier la bonne avant `S38wpa_supplicant restart` ou un reboot.

## 2. SoftAP de l'ESP32 (module audio)

### Nombre de clients

- [Fait] ESP-IDF : `ESP_WIFI_MAX_CONN_NUM` vaut 15 pour l'ESP32 (4 pour l'ESP32-C2). ([esp_wifi_types_native.h](https://github.com/espressif/esp-idf/blob/c5e77756710dae3ffa794b3c55698470e3c7d686/components/esp_wifi/include/local/esp_wifi_types_native.h))
- [Fait] Le SoftAP et ESP-NOW partagent les clés de chiffrement matérielles : `max_connection` est réduit si `CONFIG_ESP_WIFI_ESPNOW_MAX_ENCRYPT_NUM` est élevé (défaut 7 pour l'ESP32). ([overview.rst](https://github.com/espressif/esp-idf/blob/c5e77756710dae3ffa794b3c55698470e3c7d686/docs/en/api-guides/wifi-driver/overview.rst), [esp_wifi/Kconfig](https://github.com/espressif/esp-idf/blob/c5e77756710dae3ffa794b3c55698470e3c7d686/components/esp_wifi/Kconfig))
- [Fait] Arduino : `WiFi.softAP(ssid, pass, channel = 1, ssid_hidden = 0, max_connection = 4, ...)`. La valeur est transmise telle quelle à ESP-IDF (le commentaire « 1 - 4 » du code est périmé par rapport à la limite IDF). ([WiFiAP.h](https://github.com/espressif/arduino-esp32/blob/6793dff02773fcccce2faee1296a8ac8c451be9e/libraries/WiFi/src/WiFiAP.h), [WiFiAP.cpp](https://github.com/espressif/arduino-esp32/blob/6793dff02773fcccce2faee1296a8ac8c451be9e/libraries/WiFi/src/WiFiAP.cpp), [AP.cpp](https://github.com/espressif/arduino-esp32/blob/6793dff02773fcccce2faee1296a8ac8c451be9e/libraries/WiFi/src/AP.cpp), [doc wifi.rst](https://github.com/espressif/arduino-esp32/blob/6793dff02773fcccce2faee1296a8ac8c451be9e/docs/en/libraries/wifi.rst))
- Remarque : les anciennes versions d'ESP-IDF (4.x, cœur Arduino 2.x) annonçaient 10 ; non revérifié ici.

### Communication entre clients et débit pour la vidéo

- [Fait] Débits ESP32 publiés par Espressif (exemple iperf, une seule connexion) : en air, UDP 30 Mbit/s, TCP 20 Mbit/s ; en boîte blindée, UDP RX 85 / TX 75 Mbit/s, TCP RX 65 / TX 75 Mbit/s. Avec la configuration « Default », TCP TX 44,2 / RX 40,5 Mbit/s. Ces mesures sont faites en station face à un routeur, pas en SoftAP relais. ([wifi-performance-and-power-save](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/wifi-driver/wifi-performance-and-power-save.html))
- [Fait] Les buffers Wi-Fi dynamiques (1,6 Ko chacun) partagent le tas avec l'application et lwIP ; Espressif indique qu'épuiser le tas est « very dangerous ». La configuration iperf ne laisse que 37,1 Ko libres. (même page)
- [Non vérifié, source secondaire] Une réponse attribuée à Espressif sur le forum esp32.com indique que la communication station vers station dépend du relais par l'AP et qu'aucune API ne permet de désactiver ce relais. Le fil n'a pas pu être lu (protection anti-robot) ; aucune source primaire (doc ou code) trouvée.
- [Estimation] Si le module audio porte l'AP, le flux RTSP de la caméra (~1,5 Mbit/s) et les snapshots vers l'unité parent passent par lui : deux passages radio, et chaque trame transite par les buffers d'un ESP32 sans PSRAM. Le débit brut reste loin des limites publiées, mais le relais vidéo ajoute de la charge CPU et RAM sur l'appareil qui fait la capture I2S, et un plantage ou une saturation du module audio couperait à la fois l'audio et la vidéo.

### Canal

- [Fait] Canal au choix dans `softAP()` (1 à 13, défaut 1). ([WiFiAP.cpp](https://github.com/espressif/arduino-esp32/blob/6793dff02773fcccce2faee1296a8ac8c451be9e/libraries/WiFi/src/WiFiAP.cpp))
- [Fait] ESP-NOW émet sur le canal courant ; un pair doit être sur le même canal que l'appareil local. ([esp_now.rst](https://github.com/espressif/esp-idf/blob/c5e77756710dae3ffa794b3c55698470e3c7d686/docs/en/api-reference/network/esp_now.rst))

### Économie d'énergie (impact sur l'unité parent sur batterie)

- [Fait] « ESP32 AP does not support all of the power-saving feature defined in Wi-Fi specification » : l'AP met en cache l'unicast pour les stations en veille mais pas le multicast, d'où des pertes multicast possibles. Le modem-sleep ne fonctionne qu'en mode station. ([wifi-performance-and-power-save](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/wifi-driver/wifi-performance-and-power-save.html))
- [Estimation] Sans incidence si l'audio est en UDP unicast. À garder en tête si on utilise du multicast ou mDNS pour la découverte.

### Cohabitation avec la capture I2S et l'envoi audio

- [Fait] La tâche Wi-Fi est épinglée par défaut sur le cœur 0 (`ESP_WIFI_TASK_PINNED_TO_CORE_0`) ; en Arduino, `setup()` et `loop()` tournent par défaut sur le cœur 1. ([esp_wifi/Kconfig](https://github.com/espressif/esp-idf/blob/c5e77756710dae3ffa794b3c55698470e3c7d686/components/esp_wifi/Kconfig), [arduino-esp32 Kconfig.projbuild](https://github.com/espressif/arduino-esp32/blob/6793dff02773fcccce2faee1296a8ac8c451be9e/Kconfig.projbuild))
- [Estimation] La capture I2S en DMA (16 kHz, 16 bits, mono = 256 kbit/s) charge peu le CPU ; le risque principal en SoftAP vient de la mémoire (buffers Wi-Fi + relais vidéo + buffers DMA I2S, sans PSRAM) et de la latence ajoutée quand la tâche Wi-Fi est occupée par le relais. Aucune source primaire trouvée sur un cas SoftAP + I2S ; à mesurer (tas libre minimal, pertes de paquets audio) avant de retenir cette option.

### Stabilité

- [Non vérifié, source secondaire] Issue esp-idf #5029 : avec plusieurs stations, la déconnexion de l'une laissait les autres apparemment connectées sans trafic ; correctif annoncé « under review ». Ancienne, non relue ici. ([#5029](https://github.com/espressif/esp-idf/issues/5029))

## 3. Points à valider sur le matériel

1. Identifier le profil Thingino exact de la caméra et la puce Wi-Fi (atbm6031 ou atbm6012bx).
2. Passer la caméra en AP (`wlan configure <ssid> <pass> ap`, après sauvegarde de `/etc/wpa_supplicant.conf`), connecter deux ESP32, vérifier qu'ils se pingent et qu'un flux UDP audio passe sans perte.
3. Vérifier RTSP et snapshot JPEG sur `100.64.1.1` depuis un client de l'AP.
4. Mesurer le débit montant de la caméra en AP (symptôme MCS1 de l'issue #1915).
5. Test d'endurance 24 h en AP avec audio + vidéo.
6. Écrire et tester le script de bascule client / AP (deux copies du fichier de configuration).
