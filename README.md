# NATCOM Data Degrader

Effet audio (VST3 / AU / Standalone) de dégradation « télécom » : l'audio est encodé par de vrais codecs historiques,
envoyé à travers des modems / médias émulés, puis décodé — les erreurs de transmission *sont* le son.
Interface inspirée du panneau Tapechild Telecom (mêmes sections, mêmes paramètres, mêmes moteurs), en **violet / magenta**
(4 palettes : VAPOR GRID, SUNSET FAX, ANSI BBS, ICE LINE) avec un voicing « vaporwave » (paramètre **VAPOR**).

## Contenu
- `Source/DSP/` – moteur DSP pur C++17 (aucune dépendance JUCE) : `Primitives.h`, `Codecs.h`, `Engine.h`
- `Source/` – plugin JUCE (processeur, paramètres, presets, interface)
- `tests/dsp_test.cpp` – test hors-ligne : 13 moteurs × 14 codecs, stress aléatoire, 22 kHz → 192 kHz, écrit des WAV
- `.github/workflows/build.yml` – compile Windows / macOS / Linux et publie les VST3 en artefacts

## Compiler le plugin
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target NATCOM_VST3 NATCOM_Standalone   # + NATCOM_AU sur macOS
```
JUCE 8.0.4 est téléchargé automatiquement. Le `.vst3` est dans `build/NATCOM_artefacts/Release/VST3/`.
Sans machine locale : pousser le dépôt sur GitHub, l'action *Build NATCOM Data Degrader* fournit les binaires des 3 OS.

## Test DSP seul
```
sh tests/build_test.sh gcc g++ && ./out/dsp_test out [sampleRate]
```

## Moteurs (13) et codecs (14 + AUTO)
LINES : BELL103, V.22BIS, V.32BIS, V.34, V.90, FAX — MEDIA : TAPE, DISC, STREAM, CELL, RADIO — BASE : DIRECT, QAM.
Codecs : LPC-10, G.726 ADPCM (2-5 bits), CVSD, SPEAK&SPELL, SAM, OKI ADPCM, MU-LAW, SP-1200, FAX T.4, RA144, CD PCM, GSM FR, MP3-era, VOIP.
Chaque codec injecte les erreurs *au niveau des bits* (BIT ERR + BER théorique du SNR de la ligne + météo).

## Chaîne de traitement
`SOURCE (bande / LOW KEEP / PUNCH)` → décimation → `CODEC (×DUBS)` → `MODEM I/Q (QAM/8-PSK, SNAP, BAUD, ROTATE, DRIFT, bruit)`
→ `LIGNE (écho + annulateur, hiss, impulsions, jitter, ppm, médias : dropouts bande, sauts de disque, buffering, fading radio…)`
→ ré-échantillonnage (glissements d'horloge réels) → `RETRAIN / DROP / HOLD LINE / SYNC (tempo hôte) + CONCEAL` → `VAPOR / TONE / WIDTH` → MIX.
Météo : attracteur de Lorenz (pas de LFO bouclé).

## Latence
Les codecs à trames (LPC, GSM, MP3, VOIP…) ajoutent une latence au signal « wet » ; le signal sec est automatiquement aligné
à l'intérieur du plugin (le MIX reste cohérent). La valeur est affichée par `Telemetry::latencyMs`.

## Fidélité des codecs
| Codec | Implémentation |
|---|---|
| G.726 / G.723 ADPCM 16-24-32-40 kbit/s | **Référence Sun (ITU)** – `Source/DSP/ref/g72x`, états encodeur/décodeur séparés, erreurs sur le vrai code |
| GSM FR (06.10) | **libgsm** (TU Berlin) – 260 bits/trame, erreurs sur les bits réels |
| LPC-10 (FS-1015) | **Code de référence LPC-10 1.4** – trames de 54 bits, erreurs sur les bits réels |
| MU-LAW (G.711) | Table exacte G.711 |
| OKI ADPCM | IMA/OKI exact (table MSM5205) |
| CVSD | Delta-modulation à pente variable (3 bits identiques → pas plus grand) |
| CD PCM / SP-1200 | PCM 16 bits / 12 bits |
| VOIP | G.711 par paquets de 20 ms + dissimulation de perte |
| SPEAK&SPELL / SAM / RA144 / FAX T.4 / MP3-era | **Approximations** (vocodeur LPC, RPE-LPC, 1 bit à diffusion d'erreur, STFT) |
