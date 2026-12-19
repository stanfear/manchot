#!/usr/bin/env python3
"""Pilotage du banc audio par les ports série des deux cartes.

Pour chaque scénario : génère include/config_banc.h, flashe le module audio et
l'unité parent, redémarre les deux cartes, attend la liaison, mesure pendant
--duree secondes, puis écrit les journaux bruts et un rapport Markdown dans
resultats/<horodatage>/.

  python3 outils/banc.py ports
  python3 outils/banc.py lancer --bebe /dev/ttyUSB0 --parent /dev/ttyUSB1
  python3 outils/banc.py lancer --bebe ... --parent ... --scenarios udp_veille --duree 120
  python3 outils/banc.py ecoute --bebe ... --parent ...   # son du micro, écoute libre
"""
import argparse
import re
import statistics
import subprocess
import sys
import threading
import time
from datetime import datetime
from pathlib import Path

import serial
from serial.tools import list_ports

PROJET = Path(__file__).resolve().parent.parent
VITESSE = 921600

SCENARIOS = {
    "udp_veille": {"TRANSPORT": "TRANSPORT_UDP", "PARENT_VEILLE_RADIO": 1},
    "udp_sans_veille": {"TRANSPORT": "TRANSPORT_UDP", "PARENT_VEILLE_RADIO": 0},
    "espnow8_sans_veille": {"TRANSPORT": "TRANSPORT_ESPNOW", "ESPNOW_BITS": 8, "PARENT_VEILLE_RADIO": 0},
    "espnow8_veille": {"TRANSPORT": "TRANSPORT_ESPNOW", "ESPNOW_BITS": 8, "PARENT_VEILLE_RADIO": 1},
    "espnow16_mcs0": {"TRANSPORT": "TRANSPORT_ESPNOW", "ESPNOW_BITS": 16, "ESPNOW_MCS0": 1,
                      "PARENT_VEILLE_RADIO": 0},
}
ECOUTE = {"TRANSPORT": "TRANSPORT_UDP", "PARENT_VEILLE_RADIO": 1, "MODE_MIRE": 0}

CLE_VALEUR = re.compile(r"(\w+)=(-?[\d.]+)")


class Lecteur(threading.Thread):
    """Lit un port série en tâche de fond et horodate chaque ligne."""

    def __init__(self, port, role):
        super().__init__(daemon=True)
        self.role = role
        self.serie = serial.Serial(port, VITESSE, timeout=0.2)
        self.lignes = []  # (t, texte)
        self.actif = True

    def redemarrer(self):
        # Circuit d'auto-reset : RTS bas tire EN à la masse.
        self.serie.dtr = False
        self.serie.rts = True
        time.sleep(0.1)
        self.serie.rts = False

    def run(self):
        tampon = b""
        while self.actif:
            tampon += self.serie.read(4096)
            while b"\n" in tampon:
                brut, tampon = tampon.split(b"\n", 1)
                texte = brut.decode("utf-8", "replace").strip()
                if texte:
                    self.lignes.append((time.monotonic(), texte))

    def arreter(self):
        self.actif = False
        self.join(1)
        self.serie.close()

    def attendre(self, motif, delai):
        fin = time.monotonic() + delai
        while time.monotonic() < fin:
            if any(motif in l for _, l in self.lignes):
                return True
            time.sleep(0.1)
        return False


def verifier_secrets():
    secrets = PROJET / "include" / "secrets.h"
    if not secrets.exists() or "mon-ssid" in secrets.read_text():
        sys.exit("include/secrets.h absent ou non rempli (voir include/secrets.exemple.h).")


def ecrire_config(nom, valeurs, jitter):
    lignes = ["#pragma once", f'#define SCENARIO "{nom}"', f"#define JITTER_MS {jitter}"]
    lignes += [f"#define {cle} {val}" for cle, val in valeurs.items()]
    (PROJET / "include" / "config_banc.h").write_text("\n".join(lignes) + "\n")


def flasher(env, port):
    print(f"  flash {env} sur {port}")
    r = subprocess.run(["pio", "run", "-d", str(PROJET), "-e", env, "-t", "upload",
                        "--upload-port", port], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout[-3000:], r.stderr[-3000:])
        sys.exit(f"échec du flash {env}")


def valeurs(lignes, prefixe):
    """Liste de dicts clé=valeur pour les lignes commençant par prefixe."""
    out = []
    for _, l in lignes:
        if l.startswith(prefixe):
            out.append({k: float(v) for k, v in CLE_VALEUR.findall(l)})
    return out


def centile(donnees, p):
    if not donnees:
        return float("nan")
    s = sorted(donnees)
    return s[min(len(s) - 1, int(round(p / 100 * (len(s) - 1))))]


def analyser(nom, bebe, parent, debut):
    lb = [x for x in bebe.lignes if x[0] >= debut]
    lp = [x for x in parent.lignes if x[0] >= debut]
    lat = [v["ms"] for v in valeurs(lb, "LATENCE") if "ms" in v]
    non_det = sum(1 for _, l in lb if l.startswith("LATENCE") and "non_detectee" in l)
    sp = valeurs(lp, "STAT")
    sb = valeurs(lb, "STAT")
    somme = lambda st, k: sum(s.get(k, 0) for s in st)
    attendus = somme(sp, "attendus")
    recus = somme(sp, "recus")
    joues_ou_manques = recus + somme(sp, "manquants")
    gigues = [s["gigue_ms"] for s in sp if "gigue_ms" in s]
    return {
        "scenario": nom,
        "salves": len(lat) + non_det,
        "non_detectees": non_det,
        "lat_min": min(lat) if lat else float("nan"),
        "lat_med": statistics.median(lat) if lat else float("nan"),
        "lat_p95": centile(lat, 95),
        "lat_max": max(lat) if lat else float("nan"),
        "perte_pct": 100 * (1 - recus / attendus) if attendus else float("nan"),
        "manquants_pct": 100 * somme(sp, "manquants") / joues_ou_manques if joues_ou_manques else float("nan"),
        "tardifs": somme(sp, "tardifs"),
        "reamorces": somme(sp, "reamorces"),
        "gigue_moy": statistics.mean(gigues) if gigues else float("nan"),
        "gigue_max": max(gigues) if gigues else float("nan"),
        "echecs_envoi": somme(sb, "echecs"),
        "echecs_radio": somme(sb, "echecs_radio"),
        "rssi_parent": statistics.mean([s["rssi"] for s in sp if "rssi" in s]) if sp else float("nan"),
    }


def executer(nom, cfg, args, dossier):
    print(f"\n== {nom}")
    ecrire_config(nom, cfg, args.jitter)
    if not args.sans_flash:
        flasher("bebe", args.bebe)
        flasher("parent", args.parent)
    bebe, parent = Lecteur(args.bebe, "bebe"), Lecteur(args.parent, "parent")
    bebe.start()
    parent.start()
    try:
        parent.redemarrer()
        bebe.redemarrer()
        if not (parent.attendre("PRET", 40) and bebe.attendre("PAIR", 40)):
            print("  liaison non établie (voir journaux)")
            return None
        time.sleep(3)  # amorçage du tampon de gigue
        debut = time.monotonic()
        print(f"  mesure pendant {args.duree} s")
        time.sleep(args.duree)
        return analyser(nom, bebe, parent, debut)
    finally:
        bebe.arreter()
        parent.arreter()
        for lec in (bebe, parent):
            (dossier / f"{nom}-{lec.role}.log").write_text(
                "\n".join(f"{t:.3f} {l}" for t, l in lec.lignes) + "\n")


def rapport(resultats, args, dossier):
    entete = ("| Scénario | Salves (non détectées) | Latence min / méd / p95 / max (ms) | Pertes réseau | "
              "Trous de lecture | Tardifs | Réamorçages | Gigue moy / max (ms) | Échecs envoi / radio | RSSI parent |")
    lignes = [f"# Banc audio : {datetime.now():%Y-%m-%d %H:%M}", "",
              f"Durée par scénario : {args.duree} s. Tampon de gigue : {args.jitter} ms.", "",
              entete, "|" + "---|" * 10]
    for r in resultats:
        lignes.append(
            f"| {r['scenario']} | {r['salves']} ({r['non_detectees']}) | "
            f"{r['lat_min']:.0f} / {r['lat_med']:.0f} / {r['lat_p95']:.0f} / {r['lat_max']:.0f} | "
            f"{r['perte_pct']:.2f} % | {r['manquants_pct']:.2f} % | {r['tardifs']:.0f} | {r['reamorces']:.0f} | "
            f"{r['gigue_moy']:.1f} / {r['gigue_max']:.1f} | {r['echecs_envoi']:.0f} / {r['echecs_radio']:.0f} | "
            f"{r['rssi_parent']:.0f} dBm |")
    texte = "\n".join(lignes) + "\n"
    (dossier / "rapport.md").write_text(texte)
    print("\n" + texte)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sous = ap.add_subparsers(dest="cmd", required=True)
    sous.add_parser("ports")
    for nom in ("lancer", "ecoute"):
        p = sous.add_parser(nom)
        p.add_argument("--bebe", required=True)
        p.add_argument("--parent", required=True)
        p.add_argument("--jitter", type=int, default=200)
        p.add_argument("--sans-flash", action="store_true")
        if nom == "lancer":
            p.add_argument("--scenarios", default=",".join(SCENARIOS))
            p.add_argument("--duree", type=int, default=60)
    args = ap.parse_args()

    if args.cmd == "ports":
        for p in list_ports.comports():
            if p.hwid == "n/a":
                continue
            print(f"{p.device}\t{p.description}\t{p.serial_number or ''}")
        return

    verifier_secrets()
    if args.cmd == "ecoute":
        ecrire_config("ecoute", ECOUTE, args.jitter)
        if not args.sans_flash:
            flasher("bebe", args.bebe)
            flasher("parent", args.parent)
        print("Son du micro transmis au haut-parleur. Éloigner les deux cartes (larsen). Ctrl+C pour arrêter.")
        return

    dossier = PROJET / "resultats" / datetime.now().strftime("%Y%m%d-%H%M%S")
    dossier.mkdir(parents=True)
    resultats = []
    for nom in args.scenarios.split(","):
        r = executer(nom, SCENARIOS[nom], args, dossier)
        if r:
            resultats.append(r)
    rapport(resultats, args, dossier)
    print(f"Journaux et rapport : {dossier}")


if __name__ == "__main__":
    main()
