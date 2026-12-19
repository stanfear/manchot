#pragma once

// Configuration du banc audio. Les valeurs par défaut ci-dessous sont
// surchargées par include/config_banc.h, généré par outils/banc.py.
#if __has_include("config_banc.h")
#include "config_banc.h"
#endif

#define TRANSPORT_UDP 0
#define TRANSPORT_ESPNOW 1

#ifndef SCENARIO
#define SCENARIO "defaut"
#endif
#ifndef TRANSPORT
#define TRANSPORT TRANSPORT_UDP
#endif
// ESP-NOW : 8 bits (240 échantillons par paquet) ou 16 bits (120 échantillons).
#ifndef ESPNOW_BITS
#define ESPNOW_BITS 8
#endif
// 1 : force le débit radio ESP-NOW à MCS0 (6,5 Mbit/s) au lieu de 1 Mbit/s.
#ifndef ESPNOW_MCS0
#define ESPNOW_MCS0 0
#endif
// 1 : veille radio par défaut sur l'unité parent (modem sleep), 0 : désactivée.
#ifndef PARENT_VEILLE_RADIO
#define PARENT_VEILLE_RADIO 1
#endif
// Profondeur du tampon de gigue côté parent.
#ifndef JITTER_MS
#define JITTER_MS 200
#endif
// Décalage des échantillons 32 bits de l'INMP441 vers 16 bits.
#ifndef MIC_SHIFT
#define MIC_SHIFT 14
#endif
// Mire de latence (voir src/bebe.cpp).
#ifndef MODE_MIRE
#define MODE_MIRE 1
#endif
#ifndef FREQ_MIRE
#define FREQ_MIRE 2000  // multiple de 200 Hz (bloc de détection de 80 échantillons)
#endif
#ifndef DUREE_MIRE_MS
#define DUREE_MIRE_MS 40
#endif
#ifndef PERIODE_MIRE_MS
#define PERIODE_MIRE_MS 1500
#endif
// Délai maximal d'attente du retour de la salve.
#ifndef FENETRE_MIRE_MS
#define FENETRE_MIRE_MS 800
#endif
#ifndef AMPLITUDE_MIRE
#define AMPLITUDE_MIRE 12000
#endif
// Rapport de puissance (linéaire) entre la salve reçue et le bruit au ton : 100 = 20 dB.
#ifndef SEUIL_MIRE_DB_LIN
#define SEUIL_MIRE_DB_LIN 100.0f
#endif
#ifndef VOLUME_PCT
#define VOLUME_PCT 50
#endif

#define FREQ_ECH 16000
#define US_PAR_ECH (1000000.0f / FREQ_ECH)

#if TRANSPORT == TRANSPORT_UDP
#define BITS_PAQUET 16
#define ECH_PAR_PAQUET 256
#else
#define BITS_PAQUET ESPNOW_BITS
#define ECH_PAR_PAQUET (ESPNOW_BITS == 8 ? 240 : 120)
#endif
#define OCTETS_ECH (BITS_PAQUET / 8)
#define US_PAR_PAQUET ((uint32_t)(ECH_PAR_PAQUET * US_PAR_ECH))

// Broches (CLAUDE.md, câblage indicatif).
#define PIN_BCLK 26
#define PIN_WS 25
#define PIN_MIC_SD 33
#define PIN_AMP_DIN 22
#define PIN_AMP_SD 21

#define PORT_AUDIO 4210
#define PORT_HELLO 4211
