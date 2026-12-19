// Module audio : capture INMP441 en I2S et envoi vers l'unité parent.
//
// Mode mire (MODE_MIRE=1, défaut du banc) : le flux envoyé ne contient que du
// silence et une salve à FREQ_MIRE toutes les PERIODE_MIRE_MS. Le micro écoute le
// haut-parleur de l'unité parent, posé à côté, et détecte le retour de la salve.
// La latence de bout en bout (micro, réseau, tampon, haut-parleur) est mesurée sur
// la seule horloge I2S du module audio, à la résolution d'un bloc de détection (5 ms).
// Le flux ne contient pas le son du micro, donc pas de boucle de larsen.
//
// Mode écoute (MODE_MIRE=0) : le flux contient le son du micro (qualité perçue).
#include <Arduino.h>
#include <driver/i2s.h>
#include <math.h>

#include "config.h"
#include "protocole.h"
#include "transport.h"

#define DMA_NB 4
#define DMA_LONG 256

#define ECH_MIRE (DUREE_MIRE_MS * (FREQ_ECH / 1000))
#define ECH_PERIODE (PERIODE_MIRE_MS * (FREQ_ECH / 1000))
#define ECH_RAMPE (2 * (FREQ_ECH / 1000))
#define ECH_FENETRE (FENETRE_MIRE_MS * (FREQ_ECH / 1000))
#define BLOC_GOERTZEL 80  // 5 ms ; FREQ_MIRE doit être un multiple de 200 Hz

static int32_t g_brut[ECH_PAR_PAQUET];
static PaquetAudio g_paquet;

// Index d'échantillon courant, commun au flux envoyé et au micro (même horloge I2S).
static uint32_t g_idx = 0;

// Mire
static uint32_t g_debut_salve = ECH_PERIODE;  // prochaine salve
static bool g_attente = false;                // salve émise, retour pas encore détecté
static uint32_t g_salve_emise = 0;            // index de début de la salve en attente
static uint32_t g_seq_salve = 0;
static float g_bruit_ton = 0;                 // puissance moyenne du ton hors salve

// Goertzel
static const float COEF = 2.0f * cosf(2.0f * PI * FREQ_MIRE / FREQ_ECH);
static float g_s1 = 0, g_s2 = 0, g_energie = 0;
static int g_n_bloc = 0;

static uint32_t g_mesures = 0, g_non_detectees = 0;

static void init_micro() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  cfg.sample_rate = FREQ_ECH;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;  // L/R de l'INMP441 à la masse
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = DMA_NB;
  cfg.dma_buf_len = DMA_LONG;
  i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = PIN_BCLK;
  pins.ws_io_num = PIN_WS;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = PIN_MIC_SD;
  i2s_set_pin(I2S_NUM_0, &pins);
}

// Échantillon synthétique du flux à l'index s (silence ou salve).
[[maybe_unused]] static int16_t echantillon_mire(uint32_t s) {
  if (s < g_debut_salve || s >= g_debut_salve + ECH_MIRE) return 0;
  uint32_t k = s - g_debut_salve;
  float enveloppe = 1.0f;
  if (k < ECH_RAMPE) enveloppe = (float)k / ECH_RAMPE;
  if (k > ECH_MIRE - ECH_RAMPE) enveloppe = (float)(ECH_MIRE - k) / ECH_RAMPE;
  return (int16_t)(AMPLITUDE_MIRE * enveloppe * sinf(2.0f * PI * FREQ_MIRE * k / FREQ_ECH));
}

// Analyse du micro par blocs de 5 ms : détecte le retour de la salve.
[[maybe_unused]] static void analyser_micro(float v, uint32_t s) {
  float s0 = v + COEF * g_s1 - g_s2;
  g_s2 = g_s1;
  g_s1 = s0;
  g_energie += v * v;
  if (++g_n_bloc < BLOC_GOERTZEL) return;

  float puissance = g_s1 * g_s1 + g_s2 * g_s2 - COEF * g_s1 * g_s2;
  // Part du ton dans l'énergie du bloc (1 = ton pur).
  float part = g_energie > 0 ? 2.0f * puissance / (BLOC_GOERTZEL * g_energie) : 0;
  g_s1 = g_s2 = g_energie = 0;
  g_n_bloc = 0;

  uint32_t ecart = s - g_salve_emise;
  if (!g_attente) {
    // Bruit de fond au ton, mesuré loin de toute salve (le retour peut encore jouer).
    if (ecart > ECH_FENETRE) g_bruit_ton = 0.9f * g_bruit_ton + 0.1f * puissance;
    return;
  }
  if (puissance > SEUIL_MIRE_DB_LIN * (g_bruit_ton + 1.0f) && part > 0.5f) {
    // Début du bloc qui contient le retour de la salve.
    float latence_ms = (ecart - (BLOC_GOERTZEL - 1)) * 1000.0f / FREQ_ECH;
    Serial.printf("LATENCE seq=%lu ms=%.1f part=%.2f\n", (unsigned long)g_seq_salve, latence_ms, part);
    g_mesures++;
    g_attente = false;
  } else if (ecart > ECH_FENETRE) {
    Serial.printf("LATENCE seq=%lu non_detectee\n", (unsigned long)g_seq_salve);
    g_non_detectees++;
    g_attente = false;
  }
}

void setup() {
  Serial.begin(921600);
  delay(200);
  Serial.printf("ROLE bebe scenario=%s transport=%s bits=%d ech=%d mire=%d\n", SCENARIO,
                TRANSPORT == TRANSPORT_UDP ? "udp" : "espnow", BITS_PAQUET, ECH_PAR_PAQUET,
                MODE_MIRE);
  init_micro();
  transport_init(false, nullptr);
  Serial.println("PRET");
}

void loop() {
  static uint32_t seq = 0;
  static float x1 = 0, y1 = 0;  // filtre DC du micro
  static uint32_t envoyes = 0, echecs = 0, sans_pair = 0;
  static double somme_carres = 0;
  static uint32_t nb_carres = 0;
  static uint32_t dernier_stat = millis();

  size_t lus = 0;
  i2s_read(I2S_NUM_0, g_brut, sizeof(g_brut), &lus, portMAX_DELAY);
  int n = lus / sizeof(int32_t);

  uint16_t marque = SANS_MARQUE;
  for (int i = 0; i < n; i++, g_idx++) {
    float x = (float)(g_brut[i] >> MIC_SHIFT);
    float y = x - x1 + 0.995f * y1;
    x1 = x;
    y1 = y;
    int32_t micro = (int32_t)y;
    if (micro > 32767) micro = 32767;
    if (micro < -32768) micro = -32768;
    somme_carres += (double)micro * micro;
    nb_carres++;

    int32_t v = micro;
#if MODE_MIRE
    analyser_micro(y, g_idx);
    v = echantillon_mire(g_idx);
    if (g_idx == g_debut_salve) {
      marque = i;
      g_attente = true;
      g_salve_emise = g_idx;
      g_seq_salve = seq;
    }
    if (g_idx == g_debut_salve + ECH_MIRE) g_debut_salve += ECH_PERIODE;
#endif
    if (BITS_PAQUET == 16) {
      ((int16_t*)g_paquet.donnees)[i] = (int16_t)v;
    } else {
      g_paquet.donnees[i] = (uint8_t)((v >> 8) + 128);
    }
  }

  g_paquet.entete = {MAGIC_AUDIO, seq, marque, BITS_PAQUET};
  if (!transport_pair_connu()) {
    sans_pair++;
  } else if (transport_envoyer((const uint8_t*)&g_paquet, sizeof(g_paquet))) {
    envoyes++;
  } else {
    echecs++;
  }
  seq++;

  if (millis() - dernier_stat >= 1000) {
    dernier_stat = millis();
    double rms = nb_carres ? sqrt(somme_carres / nb_carres) : 0;
    double dbfs = rms > 0 ? 20.0 * log10(rms / 32768.0) : -120.0;
    Serial.printf(
        "STAT envoyes=%lu echecs=%lu echecs_radio=%lu sans_pair=%lu mesures=%lu non_detectees=%lu "
        "rms_dbfs=%.1f rssi=%d\n",
        (unsigned long)envoyes, (unsigned long)echecs, (unsigned long)transport_echecs_radio(),
        (unsigned long)sans_pair, (unsigned long)g_mesures, (unsigned long)g_non_detectees, dbfs,
        transport_rssi());
    envoyes = echecs = sans_pair = 0;
    g_mesures = g_non_detectees = 0;
    somme_carres = 0;
    nb_carres = 0;
  }
}
