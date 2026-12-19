#include "transport.h"

#include <Arduino.h>
#include <AsyncUDP.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "config.h"
#include "protocole.h"
#include "secrets.h"

static bool g_parent = false;
static RecepteurAudio g_recepteur = nullptr;
static volatile bool g_pair_connu = false;
static volatile uint32_t g_echecs_radio = 0;
static uint32_t g_dernier_hello_ms = 0;

static const uint8_t MAC_DIFFUSION[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

#if TRANSPORT == TRANSPORT_UDP
static AsyncUDP g_udp_audio;
static AsyncUDP g_udp_hello;
static IPAddress g_ip_parent;
#else
static uint8_t g_mac_parent[6];
#endif

static void connecter_wifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t debut = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(100);
    if (millis() - debut > 20000) {
      Serial.println("ERREUR wifi_timeout");
      debut = millis();
    }
  }
  // Le module audio est sur secteur : jamais de veille radio.
  WiFi.setSleep(g_parent ? (PARENT_VEILLE_RADIO != 0) : false);
  Serial.printf("WIFI ip=%s canal=%d rssi=%d mac=%s\n", WiFi.localIP().toString().c_str(),
                WiFi.channel(), WiFi.RSSI(), WiFi.macAddress().c_str());
}

#if TRANSPORT == TRANSPORT_ESPNOW
static void ajouter_pair(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t pair = {};
  memcpy(pair.peer_addr, mac, 6);
  pair.channel = 0;  // canal courant (celui du point d'accès)
  pair.ifidx = WIFI_IF_STA;
  pair.encrypt = false;
  esp_now_add_peer(&pair);
}

static void sur_reception_espnow(const uint8_t* mac, const uint8_t* donnees, int taille) {
  uint32_t t = micros();
  if (taille == (int)sizeof(PaquetHello) && ((const PaquetHello*)donnees)->magic == MAGIC_HELLO) {
    if (!g_parent && !g_pair_connu) {
      memcpy(g_mac_parent, mac, 6);
      ajouter_pair(mac);
      g_pair_connu = true;
      Serial.printf("PAIR mac=%02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1], mac[2], mac[3],
                    mac[4], mac[5]);
    }
    return;
  }
  if (g_parent && g_recepteur) g_recepteur(donnees, taille, t);
}

static void sur_envoi_espnow(const uint8_t* mac, esp_now_send_status_t statut) {
  if (statut != ESP_NOW_SEND_SUCCESS && memcmp(mac, MAC_DIFFUSION, 6) != 0) g_echecs_radio++;
}
#endif

void transport_init(bool parent, RecepteurAudio recepteur) {
  g_parent = parent;
  g_recepteur = recepteur;
  connecter_wifi();

#if TRANSPORT == TRANSPORT_UDP
  if (parent) {
    g_udp_audio.listen(PORT_AUDIO);
    g_udp_audio.onPacket([](AsyncUDPPacket p) {
      uint32_t t = micros();
      if (g_recepteur) g_recepteur(p.data(), p.length(), t);
    });
  } else {
    g_udp_hello.listen(PORT_HELLO);
    g_udp_hello.onPacket([](AsyncUDPPacket p) {
      if (p.length() == sizeof(PaquetHello) && ((const PaquetHello*)p.data())->magic == MAGIC_HELLO &&
          !g_pair_connu) {
        g_ip_parent = p.remoteIP();
        g_pair_connu = true;
        Serial.printf("PAIR ip=%s\n", g_ip_parent.toString().c_str());
      }
    });
  }
#else
  if (esp_now_init() != ESP_OK) Serial.println("ERREUR esp_now_init");
#if ESPNOW_MCS0
  if (esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_MCS0_LGI) != ESP_OK)
    Serial.println("ERREUR espnow_rate");
#endif
  esp_now_register_recv_cb(sur_reception_espnow);
  esp_now_register_send_cb(sur_envoi_espnow);
  ajouter_pair(MAC_DIFFUSION);
#endif
}

bool transport_envoyer(const uint8_t* donnees, size_t taille) {
  if (!g_pair_connu) return false;
#if TRANSPORT == TRANSPORT_UDP
  return g_udp_audio.writeTo(donnees, taille, g_ip_parent, PORT_AUDIO) == taille;
#else
  return esp_now_send(g_mac_parent, donnees, taille) == ESP_OK;
#endif
}

void transport_boucle() {
  if (!g_parent) return;
  uint32_t maintenant = millis();
  if (maintenant - g_dernier_hello_ms < 1000) return;
  g_dernier_hello_ms = maintenant;
  PaquetHello hello = {MAGIC_HELLO};
#if TRANSPORT == TRANSPORT_UDP
  g_udp_audio.broadcastTo((uint8_t*)&hello, sizeof(hello), PORT_HELLO);
#else
  esp_now_send(MAC_DIFFUSION, (const uint8_t*)&hello, sizeof(hello));
#endif
}

bool transport_pair_connu() { return g_pair_connu; }
uint32_t transport_echecs_radio() { return g_echecs_radio; }
int transport_rssi() { return WiFi.RSSI(); }
