# Babyphone local

Babyphone entièrement local : une unité près du bébé transmet le son à une unité portée par le parent, sans cloud ni téléphone.

## Unités

**Unité bébé** :
Ensemble placé dans la chambre, qui capte le son du bébé et l'envoie à l'unité parent.
_Éviter_ : émetteur, station bébé, œuf

**Module audio** :
Appareil de l'unité bébé, distinct de la caméra, qui capte le son de la chambre.
_Éviter_ : ESP32 bébé, micro

**Unité parent** :
Appareil portable sur batterie qui restitue le son de l'unité bébé et signale les alarmes.
_Éviter_ : récepteur, moniteur

## Modes

**Mode maison** :
Fonctionnement où les unités rejoignent le Wi-Fi existant du domicile.
_Éviter_ : mode client, mode STA

**Mode autonome** :
Fonctionnement sans réseau existant, où le système fournit lui-même la liaison entre les unités.
_Éviter_ : mode AP, mode nomade

## Événements

**Activité** :
Son détecté côté bébé au-dessus du seuil ; c'est le fonctionnement normal, sans acquittement.
_Éviter_ : alerte, alarme bruit

**Alarme** :
Signal de défaillance du système (perte de liaison, batterie faible), sonore et à acquitter.
_Éviter_ : alerte, notification
