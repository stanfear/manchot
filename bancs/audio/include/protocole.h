#pragma once
#include <stdint.h>
#include "config.h"

#define MAGIC_AUDIO 0xA0D1
#define MAGIC_HELLO 0x4E11
#define SANS_MARQUE 0xFFFF

struct __attribute__((packed)) EnteteAudio {
  uint16_t magic;
  uint32_t seq;
  uint16_t marque;  // index du début de la salve de mire dans le paquet, ou SANS_MARQUE
  uint16_t bits;   // 8 ou 16
};

struct __attribute__((packed)) PaquetAudio {
  EnteteAudio entete;
  uint8_t donnees[ECH_PAR_PAQUET * OCTETS_ECH];
};

struct __attribute__((packed)) PaquetHello {
  uint16_t magic;
};

static_assert(TRANSPORT != TRANSPORT_ESPNOW || sizeof(PaquetAudio) <= 250,
              "paquet ESP-NOW > 250 octets");
