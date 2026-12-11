# Kit de calibration NATCOM ↔ Tapechild Telecom

But : comparer, avec des mesures, le son de l'original et celui de NATCOM sur **exactement le même signal**.

## Fichier d'entrée
`NATCOM_calibration_input.wav` (44,1 kHz, stéréo, 30,5 s) contient, séparés par 0,5 s de silence :
1. bruit rose 4 s – 2. balayage sinusoïdal 20 Hz → 20 kHz 6 s – 3. boucle de batterie 8 s – 4. voix synthétique 6 s – 5. notes de basse 4 s.

## Marche à suivre (dans le DAW)
1. Importer le WAV sur une piste stéréo. Mettre **Telecom (original)** en insert, **sans autre effet**.
2. Pour chaque passe ci-dessous : recharger le programme **CONNECT 14400** (tous les réglages d'origine), appliquer **uniquement** les changements indiqués, puis **bouncer/exporter** la piste en WAV 44,1 kHz (16 ou 24 bits), de 0 s à 31 s.
3. Nommer chaque export comme indiqué (ex. `01_v32bis_clean.wav`) et me les envoyer.

| Fichier | Réglages (le reste = programme CONNECT 14400) |
|---|---|
| `00_dry.wav` | plugin en **BYPASS** (sert à mesurer la latence et le niveau) |
| `01_v32bis_clean.wav` | CONNECTION **100 % (CLEAN)** |
| `02_v32bis_conn50.wav` | CONNECTION à **50 %** |
| `03_v32bis_noise100.wav` | CONNECTION 100 %, NOISE **100 %** |
| `04_v34_clean.wav` | moteur **V.34**, 33600 BPS, CODEC AUTO, CONNECTION 100 % |
| `05_v90_clean.wav` | moteur **V.90**, **46667** BPS, CODEC AUTO, CONNECTION 100 % |
| `06_bell103_clean.wav` | moteur **BELL103**, 1200, CODEC AUTO, CONNECTION 100 % |
| `07_direct_cvsd.wav` | moteur **DIRECT**, CODEC **CVSD**, CONNECTION 100 % |
| `08_direct_g726_2bit.wav` | moteur **DIRECT**, CODEC **G.726**, ADPCM **2**, CONNECTION 100 % |
| `09_qam64_snap100.wav` | moteur **V.32BIS**, CONSTELLATION activé, ORDER **64**, SNAP **100 %**, CONNECTION 100 % |

Notez aussi, pour chaque passe, ce que l'écran affiche (SNR, BER, EVM, SYMBOL RATE) : une capture d'écran suffit.

## Ce que je mesure ensuite
Réponse en fréquence (fréquence de coupure exacte), niveau et gain, latence, plancher de bruit, distorsion et grain des codecs, comportement du bruit quand la ligne se dégrade. J'ajuste NATCOM pour que les mesures coïncident.
