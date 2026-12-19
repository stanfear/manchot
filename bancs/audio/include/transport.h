#pragma once
#include <stddef.h>
#include <stdint.h>

// Transport commun aux deux rôles. Le parent annonce sa présence (HELLO) chaque
// seconde ; le module audio apprend ainsi son adresse et lui envoie l'audio en unicast.

typedef void (*RecepteurAudio)(const uint8_t* donnees, size_t taille, uint32_t arrivee_us);

// Connecte le Wi-Fi maison et prépare UDP ou ESP-NOW. Bloque jusqu'à la connexion.
void transport_init(bool parent, RecepteurAudio recepteur);
// Module audio : envoie un paquet. Retourne false si le parent n'est pas encore connu
// ou si l'envoi échoue immédiatement.
bool transport_envoyer(const uint8_t* donnees, size_t taille);
// À appeler régulièrement : le parent y émet ses HELLO.
void transport_boucle();
bool transport_pair_connu();
// Échecs d'acquittement radio (ESP-NOW uniquement), compteur cumulé.
uint32_t transport_echecs_radio();
int transport_rssi();
