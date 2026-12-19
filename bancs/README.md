# Bancs de test

Code jetable qui produit les mesures dont les décisions de la carte wayfinder ont besoin. Cette branche `bancs` n'est jamais mergée dans `main`, mais elle est conservée : elle servira à refaire les tests si une V2 change le matériel.

## Banc audio (`audio/`)

Ticket : [Banc audio INMP441 vers MAX98357A en UDP sur le Wi-Fi maison](https://github.com/stanfear/manchot/issues/5).

### Principe : mesure par mire

Le module audio n'envoie que du silence et, toutes les 1,5 s, une salve de 40 ms à 2 kHz. L'unité parent la rejoue sur son haut-parleur, posé à côté du micro. Le module audio détecte le retour de la salve au micro et en déduit la latence de bout en bout (micro, réseau, tampon de gigue, DMA, haut-parleur), mesurée sur sa seule horloge I2S, à 5 ms près. Le flux ne contient pas le son du micro : pas de larsen.

L'unité parent compte chaque seconde les paquets reçus, perdus, tardifs, les trous de lecture et la gigue d'arrivée. Tout remonte par les ports série, sans intervention.

### Câblage

| Module audio (D32 n°1) | | Unité parent (D32 n°2) | |
|---|---|---|---|
| INMP441 VDD | 3V3 | MAX98357A VIN | 5V (USB) |
| INMP441 GND | GND | MAX98357A GND | GND |
| INMP441 SCK | GPIO 26 | MAX98357A BCLK | GPIO 26 |
| INMP441 WS | GPIO 25 | MAX98357A LRC | GPIO 25 |
| INMP441 SD | GPIO 33 | MAX98357A DIN | GPIO 22 |
| INMP441 L/R | GND | MAX98357A SD | GPIO 21 |
| | | MAX98357A GAIN | non connecté |
| | | Haut-parleur | sorties + / - |

Condensateur de 220 à 470 µF entre VIN et GND, au plus près du MAX98357A. Haut-parleur à 10 à 30 cm du micro, orienté vers lui.

### Procédure

```bash
cd bancs/audio
cp include/secrets.exemple.h include/secrets.h   # puis renseigner SSID et mot de passe
python3 outils/banc.py ports                      # repérer les deux ports
python3 outils/banc.py lancer --bebe /dev/ttyUSB0 --parent /dev/ttyUSB1
```

Le script enchaîne cinq scénarios (UDP avec ou sans veille radio du parent, ESP-NOW 8 bits avec ou sans veille, ESP-NOW 16 bits à MCS0), d'une minute chacun par défaut, et écrit les journaux et `rapport.md` dans `resultats/<horodatage>/`. Options : `--scenarios`, `--duree`, `--jitter` (tampon de gigue en ms), `--sans-flash`.

`python3 outils/banc.py ecoute --bebe ... --parent ...` flashe un mode où le son du micro est transmis, pour juger la qualité à l'oreille (éloigner les cartes).

### Limites

- Le test d'éloignement n'est pas couvert : les deux cartes restent branchées au PC.
- La détection arrondit la latence au bloc de 5 ms supérieur, et peut ajouter un bloc si la salve commence en fin de bloc.
- La gigue mesurée inclut celle de la tâche de réception de l'ESP32.
