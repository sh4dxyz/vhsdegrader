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
g++ -O2 -std=c++17 -o dsp_test tests/dsp_test.cpp && ./dsp_test out [sampleRate]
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
