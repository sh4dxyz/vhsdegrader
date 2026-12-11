// Generates calibration/NATCOM_calibration_input.wav: a known test signal to run through the ORIGINAL plugin and ours with identical settings.
// Segments (44.1 kHz, stereo, 16 bit): 1) pink noise 4 s  2) log sweep 20 Hz..20 kHz 6 s  3) drum loop 8 s  4) voice-like 6 s  5) bass notes 4 s  (each separated by 0.5 s of silence)
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
static uint32_t rs = 12345u;
static float rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float) (rs >> 8) / 16777216.0f * 2.0f - 1.0f; }
int main (int argc, char** argv)
{
    const int sr = 44100; const float pi = 3.14159265f;
    std::vector<float> x;
    auto silence = [&] (float s) { x.insert (x.end(), (size_t) (s * sr), 0.0f); };
    // 1) pink noise (Paul Kellet filter), 4 s, -18 dBFS rms
    { float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0; for (int i = 0; i < 4 * sr; ++i) { const float w = rnd(); b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f; b2 = 0.96900f * b2 + w * 0.1538520f; b3 = 0.86650f * b3 + w * 0.3104856f; b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f; const float p = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f; b6 = w * 0.115926f; x.push_back (p * 0.05f); } }
    silence (0.5f);
    // 2) logarithmic sine sweep
    { const double f0 = 20.0, f1 = 20000.0, T = 6.0; const double L = T / std::log (f1 / f0); for (int i = 0; i < (int) (T * sr); ++i) { const double t = (double) i / sr; const double ph = 2.0 * pi * f0 * L * (std::exp (t / L) - 1.0); x.push_back (0.25f * (float) std::sin (ph)); } }
    silence (0.5f);
    // 3) drum loop 100 bpm: kick, snare, hats
    { const int n = 8 * sr; const float beat = 0.6f; for (int i = 0; i < n; ++i) { const float t = (float) i / sr; const float bt = std::fmod (t, beat * 4.0f); float v = 0; for (int k = 0; k < 4; ++k) { const float tk = bt - beat * (float) k; if (tk < 0 || tk > 0.45f) continue; if (k == 0 || k == 2) { const float fr = 48 + 130 * std::exp (-tk * 28.0f); v += std::sin (2 * pi * fr * tk) * std::exp (-tk * 8.0f) * 0.9f; } else v += (rnd() * 0.45f + std::sin (2 * pi * 185 * tk) * 0.5f) * std::exp (-tk * 20.0f) * 0.7f; } const float th = std::fmod (t, beat * 0.5f); v += rnd() * std::exp (-th * 80.0f) * 0.22f; x.push_back (0.8f * v); } }
    silence (0.5f);
    // 4) voice-like: glottal pulses through formants, syllables, vibrato
    { float ph = 0, y1[3] = {}, y2[3] = {}; const float fc[3] = { 650, 1100, 2600 }, q[3] = { 6, 8, 10 };
      for (int i = 0; i < 6 * sr; ++i) { const float t = (float) i / sr; const float env = std::pow (std::max (0.0f, std::sin (2 * pi * 2.6f * t)), 2.0f); const float f = 125.0f * (1 + 0.02f * std::sin (2 * pi * 5.2f * t) + 0.08f * std::sin (2 * pi * 0.6f * t)); ph += f / sr; if (ph >= 1) ph -= 1; const float g = (ph < 0.4f ? std::sin (pi * ph / 0.4f) : 0.0f) * 2.0f - 0.6f; float o = 0; for (int k = 0; k < 3; ++k) { const float w = 2 * pi * fc[k] / sr, a = std::sin (w) / (2 * q[k]), c = std::cos (w); const float b0 = a, a0 = 1 + a, a1 = -2 * c, a2 = 1 - a; const float yy = (b0 * g - b0 * y2[k] * 0 - a1 * y1[k] - a2 * y2[k]) / a0; y2[k] = y1[k]; y1[k] = yy; o += yy * (k == 0 ? 3.0f : (k == 1 ? 2.0f : 1.5f)); } x.push_back (0.35f * env * o); } }
    silence (0.5f);
    // 5) bass notes (sine + 2nd harmonic): 41 Hz, 55 Hz, 73 Hz, 98 Hz, 1 s each
    { const float nf[4] = { 41.2f, 55.0f, 73.4f, 98.0f }; for (int k = 0; k < 4; ++k) for (int i = 0; i < sr; ++i) { const float t = (float) i / sr; const float e = std::min (1.0f, t * 40.0f) * std::exp (-t * 1.2f); x.push_back (0.7f * e * (std::sin (2 * pi * nf[k] * t) + 0.35f * std::sin (4 * pi * nf[k] * t))); } }
    silence (0.5f);
    float pk = 0; for (float v : x) pk = std::fmax (pk, std::fabs (v)); const float g = 0.89f / pk;   // peak at -1 dBFS
    FILE* f = fopen (argc > 1 ? argv[1] : "calibration/NATCOM_calibration_input.wav", "wb"); if (!f) return 1;
    const uint32_t n = (uint32_t) x.size(), data = n * 4, riff = 36 + data, fmtLen = 16, br = sr * 4; const uint16_t pcm = 1, ch = 2, al = 4, bits = 16; const uint32_t srr = sr;
    fwrite ("RIFF", 1, 4, f); fwrite (&riff, 4, 1, f); fwrite ("WAVEfmt ", 1, 8, f); fwrite (&fmtLen, 4, 1, f); fwrite (&pcm, 2, 1, f); fwrite (&ch, 2, 1, f); fwrite (&srr, 4, 1, f); fwrite (&br, 4, 1, f); fwrite (&al, 2, 1, f); fwrite (&bits, 2, 1, f); fwrite ("data", 1, 4, f); fwrite (&data, 4, 1, f);
    for (float v : x) { const int16_t s = (int16_t) std::lrintf (v * g * 32767.0f); fwrite (&s, 2, 1, f); fwrite (&s, 2, 1, f); }
    fclose (f); printf ("%.1f s written\n", (double) n / sr); return 0;
}
