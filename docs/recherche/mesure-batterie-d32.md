# Mesure de la batterie sur le Lolin D32 : précision et seuil d'alarme

Recherche pour l'issue #13. Question : que vaut la mesure de tension batterie du Lolin D32 (pont diviseur sur GPIO35, ADC de l'ESP32), et quel seuil d'alarme batterie faible retenir pour l'unité parent ?

Convention de lecture : chaque point est marqué [Fait] (sourcé, source citée) ou [Estimation] (calcul ou raisonnement à partir des faits, ou ordre de grandeur non sourcé, à valider par la mesure).

## Résumé

- Le D32 mesure la batterie via un pont 100 kΩ / 100 kΩ sur GPIO35 (ADC1, canal 7), sans condensateur sur le nœud. Rapport 1/2 : 3,0 à 4,2 V batterie donnent 1,5 à 2,1 V sur la broche, ce qui impose l'atténuation 12 dB (11 dB).
- Après calibration eFuse, Espressif garantit ±60 mV à la broche en 12 dB, soit ±120 mV sur la tension batterie, avant même la tolérance des résistances (non indiquée sur le schéma).
- Une calibration par carte contre un multimètre ramène l'erreur à quelques dizaines de mV [Estimation]. Sans elle, 3,5 V affiché peut correspondre à 3,38 à 3,62 V réels.
- Pendant la charge USB, le transistor Q1 isole la batterie de la charge et GPIO35 lit la tension imposée par le chargeur (jusqu'à 4,2 V) : la mesure ne renseigne pas sur l'état de charge, et le D32 n'expose pas de signal « USB présent » sur une GPIO.
- Planchers matériels : coupure PCM de la batterie à 3,0 ± 0,1 V ; l'ESP32 décroche sous ~3,1 à 3,3 V batterie (régulateur en dropout). Le seuil de 3,5 V du CLAUDE.md est cohérent, avec une marge de l'ordre de 0,2 à 0,3 V et sans doute 30 à 60 min d'autonomie restante [Estimation]. Proposition : pré-alarme 3,6 V, alarme 3,5 V, arrêt propre 3,3 V, à caler par une décharge réelle.

## 1. Le circuit de mesure du D32

Source : schéma officiel Lolin D32 V1.0.0, daté 2018-04-08 ([sch_d32_v1.0.0.pdf](https://github.com/wemos/docs/blob/master/docs/en/_static/files/sch_d32_v1.0.0.pdf), dépôt `wemos/docs`). Le site wemos.cc n'était pas joignable au moment de la recherche ; le dépôt GitHub contient les mêmes sources de documentation.

- **[Fait]** Bloc « Battery » : le nœud VBAT (borne + du connecteur PH-2 P1) passe par R12 = 100 kΩ vers IO35, et R17 = 100 kΩ relie IO35 à la masse. Aucun condensateur sur IO35. Tolérance des résistances non indiquée.
- **[Fait]** Chargeur U5 = TP4054, R7 (PROG) = 2 kΩ. La page produit annonce « Lithium battery interface, 500mA Max charging current » ([d32.rst](https://github.com/wemos/docs/blob/master/docs/en/d32/d32.rst)).
- **[Fait]** Bloc « Power » : Q1 = CJ2301 (MOSFET P) entre VBAT et VIN, grille reliée à VBUS et tirée à la masse par R5 = 100 kΩ ; VBUS alimente VIN via la diode Schottky D2 (B5819). VIN alimente le régulateur U2 = ME6211 (3,3 V).
- **[Fait]** GPIO35 = ADC1_CH7, entrée seule (ESP32 Series Datasheet v5.3, tableau des broches, « GPIO35, ADC1_CH7, RTC_GPIO5 »). Étant sur ADC1, la mesure reste possible avec le Wi-Fi actif ; seul ADC2 est partagé avec le Wi-Fi ([ESP-IDF, ADC oneshot](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/adc/adc_oneshot.html) : « ADC2 is also used by Wi-Fi »).
- **[Estimation]** Le pont consomme en permanence V/200 kΩ, soit ~21 µA à 4,2 V, y compris en deep sleep. Négligeable devant 2000 mAh (plusieurs années).
- **[Estimation]** Impédance de source vue par l'ADC : 50 kΩ (100 k // 100 k). Sans condensateur, le condensateur d'échantillonnage interne peut ne pas se recharger complètement entre deux conversions, d'où erreur et bruit. Espressif recommande un condensateur de découplage de 100 nF sur l'entrée ([ESP-IDF, ADC calibration](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/adc/adc_calibration.html)) ; les chiffres DNL/INL du datasheet sont donnés avec ce condensateur externe de 100 nF. Avec 50 kΩ et 100 nF, constante de temps 5 ms, sans gêne pour une tension batterie.

## 2. Précision de l'ADC de l'ESP32

Sources : ESP32 Series Datasheet v5.3, section 4.9.1 et tableaux 4-3 / 4-4 ([PDF](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf)) ; ESP-IDF ADC calibration ; code source `esp_adc/esp32/adc_cali_line_fitting.c` d'ESP-IDF (branche master).

- **[Fait]** Sans calibration : « By default, there are ±6% differences in measured results between chips. »
- **[Fait]** Référence interne nominale 1100 mV, réelle entre 1000 et 1200 mV selon les puces (doc ESP-IDF calibration).
- **[Fait]** Non-linéarité (tableau 4-3, Wi-Fi et Bluetooth coupés, 100 nF externe, 25 °C) : DNL ±7 LSB, INL ±12 LSB. Le datasheet précise qu'en atténuation 3 (12 dB), au-delà d'un code brut de ~3000 (~2450 mV), la précision se dégrade.
- **[Fait]** Erreur totale après calibration par la Vref eFuse (tableau 4-4) :

| Atténuation | Plage effective | Erreur totale |
|---|---|---|
| 0 dB | 100 à 950 mV | ±23 mV |
| 2,5 dB | 100 à 1250 mV | ±30 mV |
| 6 dB | 150 à 1750 mV | ±40 mV |
| 12 dB (11 dB) | 150 à 2450 mV | ±60 mV |

- **[Fait]** Schéma de calibration sur ESP32 classique : line fitting uniquement. Le driver utilise dans l'ordre les valeurs « Two Point » de l'eFuse si présentes, sinon la Vref eFuse, sinon une `default_vref` fournie par l'application ; si aucune eFuse n'est gravée et que `default_vref` vaut 0, la création échoue (« default vref didn't set ») (`adc_cali_line_fitting.c`). En 12 dB, une table de correction (LUT) est appliquée en plus si `CONFIG_ADC_CALI_LUT_ENABLE`.
- **[Fait]** Arduino-esp32 : `analogReadMilliVolts()` crée un schéma line fitting avec l'atténuation courante, par défaut `ADC_11db`, sans `default_vref` (`cores/esp32/esp32-hal-adc.c`, commit `6793dff`). Il dépend donc des eFuses de la puce.
- **[Fait]** « The ESP32 ADC is sensitive to noise » ; Espressif conseille le multi-échantillonnage (exemple à 64 échantillons) et le 100 nF (doc ESP-IDF calibration).

Application au D32 :

- **[Estimation]** Batterie 3,0 à 4,2 V, broche 1,5 à 2,1 V : au-delà de la plage 6 dB (1750 mV), donc 12 dB obligatoire, dans la zone effective (< 2450 mV), hors de la zone dégradée.
- **[Estimation]** Erreur ADC seule après calibration eFuse : ±60 mV à la broche, soit ±120 mV sur la batterie (rapport 2).
- **[Estimation]** Erreur du pont : avec des résistances à 1 %, rapport juste à ±1 % environ (±40 mV à 4 V) ; à 5 %, jusqu'à ±5 % (±200 mV). La tolérance réelle n'est pas documentée.
- **[Estimation]** Après calibration par carte (gain et offset relevés en 2 points au multimètre, par exemple 3,6 V et 4,1 V, sur alimentation de labo ou batterie), il reste surtout l'INL et le bruit : ±12 LSB à ~0,8 mV/LSB, soit ~±10 mV broche, ~±20 mV batterie, auxquels s'ajoutent la dérive en température et le bruit Wi-Fi atténué par moyennage. Ordre de grandeur visé : ±20 à 30 mV.
- **[Estimation]** Vérifier la présence des eFuses sur chaque carte : `espefuse.py --port ... adc_info` ou `adc_cali_scheme_line_fitting_check_efuse()`.

## 3. Effet de la charge en cours

- **[Fait]** TP4054 : tension de fin de charge 4,2 V (VFLOAT 4,158 à 4,242 V), courant 1000/RPROG soit 500 mA (465 à 535 mA) avec RPROG = 2 kΩ, fin de charge quand le courant tombe à 1/10 de la consigne, précharge sous ~2,9 V (datasheet TP4054, Nanjing Top Power ASIC, [copie Digi-Key](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/6128/TP4054-5272.pdf)).
- **[Estimation, d'après le schéma]** USB branché : la grille de Q1 est à VBUS, Q1 est bloqué, VIN est alimenté par VBUS via D2, et la batterie n'alimente plus l'ESP32. GPIO35 lit alors la tension de la borne batterie pendant la charge : en phase courant constant, tension de cellule + I × R interne (avec ~140 mΩ cellule + PCM et 500 mA, environ +70 mV), puis 4,2 V en phase tension constante. La lecture surestime donc l'état de charge et ne sert pas de jauge pendant la charge.
- **[Estimation]** Le D32 ne relie pas VBUS ni la sortie CHRG du TP4054 à une GPIO (la LED de charge est câblée seule). Pour savoir si l'USB est présent, il faut ajouter un fil : VBUS (broche 15 de JP1) vers une GPIO d'entrée (par exemple GPIO34, 36 ou 39) via un pont, par exemple 200 kΩ (2 × 100 kΩ en série) / 100 kΩ, soit ~1,67 V pour 5 V, lu en ADC ou en numérique. Le firmware inhibe alors l'alarme batterie faible tant que l'USB est présent.
- **[Estimation]** Le CLAUDE.md prévoit d'alimenter le MAX98357A et le rail commuté (LEDs, écran) sur BAT, c'est-à-dire côté batterie de Q1. Pendant la charge, ces charges prennent leur courant sur les 500 mA du TP4054 : charge plus lente, et si elles dépassent ~50 mA (C/10), le chargeur ne termine jamais et reste en tension constante à 4,2 V. Sans danger, mais la LED « charge terminée » ne s'allumera pas écran allumé.

## 4. Batterie EEMB LP103454 et courbe de décharge

Source : EEMB, « Polymer Li-ion Battery Specification » LP103454-PCM-LD, document ZJQM-RD-SPC-A0904, version 0.0, 2015-03-30 ([copie hébergée par manualzilla](https://manualzilla.com/doc/5834667/eemb-co.--ltd-specification) ; la page produit [eemb.com](https://www.eemb.com/product-207) renvoyait une erreur 500). Copie tierce d'un document ancien : à confirmer sur l'étiquette et auprès d'EEMB si la référence exacte diffère.

- **[Fait]** 3,7 V nominal, 2000 mAh nominal (1900 mAh min), charge 4,200 ± 0,020 V, fin de charge 40 mA, charge standard 0,2 C, max 1 C ; décharge standard 0,2 C, max continu 2 C ; tension de coupure de décharge 2,750 V.
- **[Fait]** Impédance interne ≤ 70 mΩ (1 kHz, 50 % de charge) ; résistance de boucle du PCM ≤ 70 mΩ.
- **[Fait]** PCM : surcharge 4,28 ± 0,05 V ; surdécharge (coupure) 3,0 ± 0,1 V, réarmement 3,5 ± 0,1 V ; courant limite 1 A continu, 2 A crête 3 s ; consommation propre 3 µA typ., 7 µA max.
- **[Fait]** La spécification ne donne pas de courbe tension/capacité, seulement des critères (≥ 4,5 h à 0,2 C jusqu'à 2,75 V après 28 jours de stockage, ≥ 800 cycles). Aucune courbe de décharge EEMB pour ce modèle n'a été trouvée en source primaire.
- **[Estimation]** Charge de l'unité parent : 150 à 250 mA (CLAUDE.md), soit 0,075 à 0,125 C, régime doux. Chute ohmique : 0,25 A × (70 + 70 mΩ + connectique) ≈ 35 à 50 mV. La courbe sous charge suit donc la tension à vide à quelques dizaines de mV près.
- **[Estimation, connaissance générale de la chimie LiCoO2 / polymère, non sourcée ici]** Allure attendue à ~0,1 C : descente rapide de 4,2 à ~3,9 V, plateau lent de ~3,9 à ~3,65 V sur la majeure partie de la capacité, puis genou vers 3,6 à 3,5 V et chute rapide sous 3,4 V. À 3,5 V sous charge, il resterait de l'ordre de 5 à 10 % de la capacité, soit ~100 à 200 mAh, environ 30 à 60 min à 200 mA. Ces valeurs sont à remplacer par une décharge mesurée (section 6).

## 5. Planchers matériels côté D32

- **[Fait]** ME6211C33 (Microne, datasheet V22) : dropout typique 120 mV à 100 mA, 260 mV à 200 mA ; consommation propre 30 µA typ., 60 µA max ([copie chipdip](https://static.chipdip.ru/lib/463/DOC043463792.pdf)).
- **[Fait]** ESP32 : alimentation recommandée 3,0 V min pour les puces avec flash 3,3 V (datasheet v5.3, tableau 5-2, note 2 ; le module WROOM-32 utilise une flash 3,3 V). Consommation Wi-Fi en émission 802.11b 240 mA typ. (tableau 5-4, mesuré à 50 % de cycle), réception 95 à 100 mA.
- **[Estimation]** Le rail 3,3 V reste régulé tant que VBAT > 3,3 V + dropout, soit ~3,42 V à 100 mA et ~3,56 V à 200 mA. Sous ces valeurs, le 3,3 V suit VBAT moins le dropout. L'ESP32 reste dans sa plage tant que VBAT dépasse ~3,12 à 3,26 V (3,0 V + dropout) ; marge supplémentaire jusqu'au détecteur de brown-out, mais hors spécification.
- **[Estimation]** Le PCM coupe à 3,0 ± 0,1 V : il ne doit jamais être atteint en usage normal ; l'ESP32 serait de toute façon tombé avant. Après coupure PCM, la batterie ne se réarme qu'à 3,5 V, donc il faut recharger.
- **[Estimation]** Les crêtes de courant du haut-parleur (MAX98357A sur BAT) et du Wi-Fi font chuter VBAT de quelques dizaines de mV pendant quelques ms. Une mesure isolée prise pendant une crête peut déclencher une fausse alarme.

## 6. Seuil d'alarme : recommandation

Le seuil de 3,5 V du CLAUDE.md est cohérent avec les faits ci-dessus : au-dessus du décrochage de l'ESP32 (~3,1 à 3,3 V) et de la coupure PCM (3,0 V), dans le genou de la courbe. Les points suivants sont des propositions [Estimation], à valider par la mesure :

| Niveau | Tension filtrée (batterie, sous charge) | Action |
|---|---|---|
| Pré-alarme | 3,6 V | indication visuelle (anneau, écran), pas de son |
| Alarme | 3,5 V | alarme sonore à acquitter (au sens du GLOSSARY) |
| Arrêt | 3,3 V | dernier message, coupure du rail commuté, deep sleep |

Conditions pour que ces seuils aient un sens :

1. Calibrer chaque carte en 2 points au multimètre et stocker gain et offset en NVS. Sans cela, l'incertitude de ±120 mV (et plus avec des résistances à 5 %) mange l'essentiel de la marge entre 3,5 V et le décrochage.
2. Ajouter 100 nF entre GPIO35 et la masse.
3. Moyenner (64 échantillons par lecture) et filtrer dans le temps (médiane ou moyenne glissante sur 30 à 60 s), idéalement en mesurant hors son et hors émission ; déclencher l'alarme après N lectures consécutives sous le seuil, avec une hystérésis de ~50 mV pour le retour.
4. Inhiber l'alarme quand l'USB est présent (fil VBUS vers une GPIO, section 3), la mesure n'étant pas représentative pendant la charge.
5. Caler les seuils par une décharge complète réelle : unité parent dans sa configuration d'usage (Wi-Fi, audio, écran selon le cas), journal de la tension filtrée chaque minute de 4,2 V jusqu'à l'arrêt, en notant l'heure de décrochage. On place ensuite l'alarme pour garantir une durée restante voulue (par exemple 30 min) plutôt qu'une tension fixe.

## Points non résolus

- Tolérance réelle de R12 et R17 sur le D32 (non indiquée sur le schéma) : à mesurer.
- Présence des eFuses Vref / Two Point sur les puces des D32 disponibles.
- Courbe de décharge réelle de l'EEMB LP103454 sous la charge de l'unité parent (aucune courbe constructeur trouvée).
- Comportement exact de Q1 (CJ2301) en tension de grille intermédiaire, non étudié ici.

## Sources

- Lolin D32 V1.0.0, schéma : https://github.com/wemos/docs/blob/master/docs/en/_static/files/sch_d32_v1.0.0.pdf
- Lolin D32, page produit (source RST) : https://github.com/wemos/docs/blob/master/docs/en/d32/d32.rst
- ESP32 Series Datasheet v5.3 : https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf
- ESP-IDF, ADC calibration : https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/adc/adc_calibration.html
- ESP-IDF, ADC oneshot : https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/adc/adc_oneshot.html
- ESP-IDF, `adc_cali_line_fitting.c` : https://github.com/espressif/esp-idf/blob/master/components/esp_adc/esp32/adc_cali_line_fitting.c
- arduino-esp32, `esp32-hal-adc.c` : https://github.com/espressif/arduino-esp32/blob/master/cores/esp32/esp32-hal-adc.c
- TP4054, datasheet (Nanjing Top Power ASIC) : https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/6128/TP4054-5272.pdf
- ME6211, datasheet Microne V22 : https://static.chipdip.ru/lib/463/DOC043463792.pdf
- EEMB LP103454-PCM-LD, spécification 2015 (copie tierce) : https://manualzilla.com/doc/5834667/eemb-co.--ltd-specification
