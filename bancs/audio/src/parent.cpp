// Unité parent : réception, tampon de gigue, lecture sur MAX98357A.
#include <Arduino.h>
#include <driver/i2s.h>
#include <freertos/queue.h>

#include "config.h"
#include "protocole.h"
#include "transport.h"

#define DMA_NB 4
#define DMA_LONG 128
#define NB_CASES 64
#define PAQUETS_AMORCE ((JITTER_MS * 1000 + US_PAR_PAQUET - 1) / US_PAR_PAQUET)

static_assert(PAQUETS_AMORCE < NB_CASES, "JITTER_MS trop grand pour le tampon");

struct Recu {
  uint32_t arrivee_us;
  uint16_t taille;
  uint8_t donnees[sizeof(PaquetAudio)];
};

struct Case {
  uint32_t seq;
  bool valide;
  uint16_t marque;
  int16_t ech[ECH_PAR_PAQUET];
};

static QueueHandle_t g_file;
static Case g_cases[NB_CASES];
static int16_t g_sortie[ECH_PAR_PAQUET * 2];
static volatile uint32_t g_file_pleine = 0;

static void recevoir(const uint8_t* donnees, size_t taille, uint32_t arrivee_us) {
  if (taille != sizeof(PaquetAudio)) return;
  Recu r;
  r.arrivee_us = arrivee_us;
  r.taille = taille;
  memcpy(r.donnees, donnees, taille);
  if (xQueueSend(g_file, &r, 0) != pdTRUE) g_file_pleine++;
}

static void init_ampli() {
  pinMode(PIN_AMP_SD, OUTPUT);
  digitalWrite(PIN_AMP_SD, HIGH);
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = FREQ_ECH;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = DMA_NB;
  cfg.dma_buf_len = DMA_LONG;
  cfg.tx_desc_auto_clear = true;
  i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = PIN_BCLK;
  pins.ws_io_num = PIN_WS;
  pins.data_out_num = PIN_AMP_DIN;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  i2s_set_pin(I2S_NUM_0, &pins);
}

void setup() {
  Serial.begin(921600);
  delay(200);
  Serial.printf("ROLE parent scenario=%s transport=%s bits=%d ech=%d jitter_ms=%d veille=%d\n",
                SCENARIO, TRANSPORT == TRANSPORT_UDP ? "udp" : "espnow", BITS_PAQUET,
                ECH_PAR_PAQUET, JITTER_MS, PARENT_VEILLE_RADIO);
  g_file = xQueueCreate(48, sizeof(Recu));
  init_ampli();
  transport_init(true, recevoir);
  Serial.println("PRET");
}

void loop() {
  static bool initialise = false, demarre = false;
  static uint32_t prochain = 0, plus_haut = 0, plus_haut_stat = 0;
  static uint32_t dernier_recu_ms = 0;
  static int64_t ref_us = 0;
  static uint32_t ref_seq = 0;
  static int64_t ecart_min = INT64_MAX, ecart_max = INT64_MIN;
  static uint32_t recus = 0, manquants = 0, tardifs = 0, reamorces = 0, debordements = 0;
  static uint32_t dernier_stat = millis();

  transport_boucle();

  // 1. Vider la file de réception dans le tampon de gigue.
  Recu r;
  while (xQueueReceive(g_file, &r, 0) == pdTRUE) {
    const PaquetAudio* p = (const PaquetAudio*)r.donnees;
    if (p->entete.magic != MAGIC_AUDIO) continue;
    uint32_t seq = p->entete.seq;
    dernier_recu_ms = millis();
    recus++;
    if (!initialise) {
      initialise = true;
      prochain = seq;
      plus_haut = plus_haut_stat = seq;
      ref_us = r.arrivee_us;
      ref_seq = seq;
    }
    // Gigue : écart entre l'arrivée réelle et l'arrivée nominale.
    int64_t ecart = (int64_t)(uint32_t)(r.arrivee_us - (uint32_t)ref_us) -
                    (int64_t)(seq - ref_seq) * US_PAR_PAQUET;
    if (ecart < ecart_min) ecart_min = ecart;
    if (ecart > ecart_max) ecart_max = ecart;

    if ((int32_t)(seq - prochain) < 0) {
      tardifs++;
      continue;
    }
    if (seq - prochain >= NB_CASES) {
      debordements++;
      prochain = seq - PAQUETS_AMORCE;
    }
    if ((int32_t)(seq - plus_haut) > 0) plus_haut = seq;
    Case& c = g_cases[seq % NB_CASES];
    c.seq = seq;
    c.valide = true;
    c.marque = p->entete.marque;
    for (int i = 0; i < ECH_PAR_PAQUET; i++) {
      int32_t v = (p->entete.bits == 16) ? ((const int16_t*)p->donnees)[i]
                                         : ((int32_t)p->donnees[i] - 128) << 8;
      c.ech[i] = (int16_t)(v * VOLUME_PCT / 100);
    }
  }

  // 2. Amorçage puis lecture au rythme de l'I2S.
  if (initialise && !demarre && (int32_t)(plus_haut - prochain + 1) >= (int32_t)PAQUETS_AMORCE) {
    demarre = true;
  }
  if (demarre && millis() - dernier_recu_ms > 1000) {
    demarre = initialise = false;
    reamorces++;
  }

  bool joue = false;
  if (demarre) {
    Case& c = g_cases[prochain % NB_CASES];
    if (c.valide && c.seq == prochain) {
      for (int i = 0; i < ECH_PAR_PAQUET; i++) g_sortie[2 * i] = g_sortie[2 * i + 1] = c.ech[i];
      if (c.marque != SANS_MARQUE)
        Serial.printf("PLAY seq=%lu idx=%u\n", (unsigned long)prochain, c.marque);
      c.valide = false;
      joue = true;
    } else {
      manquants++;
    }
    prochain++;
  }
  if (!joue) memset(g_sortie, 0, sizeof(g_sortie));
  size_t ecrits = 0;
  i2s_write(I2S_NUM_0, g_sortie, sizeof(g_sortie), &ecrits, portMAX_DELAY);

  // 3. Statistiques chaque seconde.
  if (millis() - dernier_stat >= 1000) {
    dernier_stat = millis();
    int32_t attendus = (int32_t)(plus_haut - plus_haut_stat);
    plus_haut_stat = plus_haut;
    float gigue_ms = (ecart_max > ecart_min) ? (ecart_max - ecart_min) / 1000.0f : 0;
    int32_t tampon = demarre ? (int32_t)(plus_haut - prochain + 1) : 0;
    Serial.printf(
        "STAT recus=%lu attendus=%ld manquants=%lu tardifs=%lu reamorces=%lu debordements=%lu "
        "file_pleine=%lu tampon_ms=%.0f gigue_ms=%.1f rssi=%d\n",
        (unsigned long)recus, (long)attendus, (unsigned long)manquants, (unsigned long)tardifs,
        (unsigned long)reamorces, (unsigned long)debordements, (unsigned long)g_file_pleine,
        tampon * US_PAR_PAQUET / 1000.0f, gigue_ms, transport_rssi());
    recus = manquants = tardifs = reamorces = debordements = 0;
    g_file_pleine = 0;
    ecart_min = INT64_MAX;
    ecart_max = INT64_MIN;
  }
}
