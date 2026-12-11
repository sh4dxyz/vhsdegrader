// NATCOM Data Degrader - main DSP engine (no JUCE dependency)
#pragma once
#include <atomic>
#include "Codecs.h"

namespace natcom
{
//==============================================================================
// Enumerations shared with the UI
enum Engines { kBell103 = 0, kV22bis, kV32bis, kV34, kV90, kFax, kTape, kDisc, kStream, kCell, kRadio, kDirect, kQam, kNumEngines };
enum Actions { kActDrop = 0, kActHold, kActRetrain, kActStutter };
enum Conceal { kConcAuto = 0, kConcMute, kConcRepeat, kConcExtrap };
enum Corrupt { kCorAll = 0, kCorPitch, kCorGain, kCorSpectrum, kCorTiming };
enum State { kOnline = 0, kLost = 1, kRetrain = 2 };

struct EngineInfo { const char* name; const char* sub; float rate; int codec; float lo, hi; int adpcmBits; bool modem; };
inline const EngineInfo& engineInfo (int i)
{
    static const EngineInfo t[kNumEngines] = {
        { "BELL103",  "FSK 300",       8000.0f, kCvsd,       40.0f, 1300.0f, 4, true  },
        { "V.22BIS",  "QAM 2400",      8000.0f, kLpc10,      45.0f, 3300.0f, 4, true  },
        { "V.32BIS",  "TCM 14400",     8000.0f, kG726,       45.0f, 3250.0f, 2, true  },
        { "V.34",     "TCM 33600",     8000.0f, kG726,       40.0f, 3850.0f, 4, true  },
        { "V.90",     "PCM 53333",    16000.0f, kMuLaw,      40.0f, 6700.0f, 4, true  },
        { "FAX",      "V.17 T.4",     24000.0f, kFaxT4,      40.0f, 11500.0f, 4, true  },
        { "TAPE",     "CASSETTE",     16000.0f, kSpeakSpell, 80.0f, 6100.0f, 4, false },
        { "DISC",     "CD PCM",       44100.0f, kCdPcm,      10.0f, 22000.0f, 4, false },
        { "STREAM",   "RA 14.4",      11025.0f, kRa144,      45.0f, 4800.0f, 4, false },
        { "CELL",     "GSM FR",        8000.0f, kGsm,        40.0f, 3500.0f, 4, false },
        { "RADIO",    "HF AM",         8000.0f, kMuLaw,     280.0f, 3000.0f, 4, false },
        { "DIRECT",   "CODEC",        16000.0f, kG726,       10.0f, 9500.0f, 4, false },
        { "QAM",      "GRID",          8000.0f, kCdPcm,      45.0f, 3900.0f, 4, true  },
    };
    return t[std::max (0, std::min (kNumEngines - 1, i))];
}
// Speeds offered by each engine (bit/s) and the fixed symbol rates of the real standards
inline int validSpeeds (int engine, const float*& list)
{
    static const float bell[] = { 300, 1200, 2400, 4800 }, v22[] = { 1200, 2400 }, v32[] = { 4800, 7200, 9600, 12000, 14400 },
                       v34[] = { 24000, 28800, 31200, 33600 }, v90[] = { 33333, 40000, 46667, 53333 },   // the original offers 46667 (steps of 6667)
                       all[] = { 300, 1200, 2400, 4800, 7200, 9600, 12000, 14400, 19200, 24000, 28800, 31200, 33333, 33600, 40000, 46667, 53333 };
    switch (engine)
    {
        case kBell103: list = bell; return 4;
        case kV22bis:  list = v22;  return 2;
        case kV32bis:  list = v32;  return 5;
        case kV34:     list = v34;  return 4;
        case kV90:     list = v90;  return 4;
        default:       list = all;  return 17;
    }
}
inline float nearestValidSpeed (int engine, float bps)
{
    const float* l = nullptr; const int n = validSpeeds (engine, l);
    float best = l[0];
    for (int i = 1; i < n; ++i) if (std::fabs (l[i] - bps) < std::fabs (best - bps)) best = l[i];
    return best;
}
inline float engineSymbolRate (int engine, float bps, int model, int bitsPerSymbol)
{
    switch (engine)
    {
        case kBell103: return 300.0f;                                   // FSK, 300 baud (1070/1270 Hz and 2025/2225 Hz)
        case kV22bis:  return 600.0f;                                   // 600 symbols/s, carriers 1200 / 2400 Hz
        case kV32bis:  return 2400.0f;                                  // 2400 symbols/s on 1800 Hz
        case kV34:     return bps <= 19200.0f ? 2400.0f : (bps <= 24000.0f ? 2743.0f : (bps <= 31200.0f ? 3200.0f : 3429.0f));
        case kV90:     return bps > 33600.0f ? 8000.0f : 3429.0f;       // PCM downstream: 8000 codes/s
        case kFax:     { static const float fx[3] = { 1600.0f, 2400.0f, 2400.0f }; return fx[std::max (0, std::min (2, model))]; }   // V.27ter / V.29 / V.17
        default:       return bps / (float) bitsPerSymbol;
    }
}
// Does the SPEED control change the sound with these settings? (the UI greys it out when it does not)
//  - QAM engine, or QAM ON ANY ENGINE on an engine whose symbol rate follows the speed: yes
//  - DIRECT: yes, unless the codec runs at its own fixed rate (SP-1200, FAX T.4, RA144, MP3, VOIP); CD PCM switches to the host rate at full speed
//  - V.34: yes (symbol rate 2400..3429 baud shapes the line noise)
//  - BELL103 / V.22BIS / V.32BIS / FAX: fixed symbol rates; V.90: its PCM noise does not depend on speed; media engines: speed unused
inline bool speedAudible (int engine, int codecSel, bool qamAny)
{
    const bool fixedBaud = engine == kBell103 || engine == kV22bis || engine == kV32bis || engine == kFax;
    if (engine == kQam || (qamAny && ! fixedBaud)) return true;
    if (engine == kDirect)
    {
        const int c = codecSel == kAuto ? engineInfo (kDirect).codec : codecSel;
        return codecForcedRate (c) <= 0.0f || c == kCdPcm;
    }
    return engine == kV34;
}

// SOURCE: tells the processor what kind of material it is chewing, so the sub-bass / transients are treated sensibly.
// These are the *automatic* LOW KEEP (Hz) and PUNCH amounts used while the manual LOW KEEP / PUNCH controls are at OFF / 0.
inline float sourceKeepHz (int src) { static const float k[6] = { 0.0f, 0.0f, 110.0f, 0.0f, 70.0f, 0.0f }; return k[std::max (0, std::min (5, src))]; }   // VOCAL DRUMS BASS SYNTH GUITAR MIX
inline float sourcePunch  (int src) { static const float k[6] = { 0.0f, 0.30f, 0.10f, 0.0f, 0.10f, 0.0f }; return k[std::max (0, std::min (5, src))]; }
// The constellation the I/Q view shows, like the original: the real one of the engine at its speed (V.32BIS 14400 = 128-point cross ...),
// or the ORDER lattice when the QAM stage runs. kind: 0 = square / cross QAM, 1 = 8-PSK, 2 = 4-PSK (DPSK), 3 = 2-tone FSK
inline void displayLatticeRaw (int engine, float bps, int orderIdx, bool qamStage, int& L, int& corner, int& kind)
{
    L = 8; corner = 0; kind = 0;
    auto byOrder = [&] (int o) { if (o == 1) { kind = 1; return; } static const int Ls[6] = { 2, 8, 4, 6, 8, 16 }; L = Ls[std::max (0, std::min (5, o))]; corner = L == 6 ? 1 : 0; };
    if (qamStage) { byOrder (orderIdx); return; }
    switch (engine)
    {
        case 0:  kind = 3; return;                                                   // BELL103: FSK
        case 1:  if (bps < 2000.0f) kind = 2; else L = 4; return;                    // V.22BIS: DPSK 1200 / 16-QAM 2400
        case 2: case 5:                                                              // V.32BIS, FAX (V.17): TCM cross constellations
            if (bps >= 14400.0f) { L = 12; corner = 2; } else if (bps >= 12000.0f) L = 8; else if (bps >= 9600.0f) { L = 6; corner = 1; }
            else if (bps >= 7200.0f) L = 4; else kind = 2;
            return;
        case 3:  L = 16; corner = 3; return;                                         // V.34: large shell-mapped constellation
        case 4:  L = 16; return;                                                     // V.90
        default: byOrder (orderIdx); return;
    }
}
// One look for every program: the big V.34 cross (16 x 16 minus 3x3 corners) whatever the engine. Only the circular / 2-tone modems (BELL103,
// V.22BIS at 1200) keep their own shape. With the QAM stage on, the grid follows the ORDER knob (square grids shown as crosses, corners cut).
inline void displayLattice (int engine, float bps, int orderIdx, bool qamStage, int& L, int& corner, int& kind)
{
    displayLatticeRaw (engine, bps, orderIdx, qamStage, L, corner, kind);
    if (qamStage) { if (kind == 0 && corner == 0 && L >= 4) corner = std::max (1, (L * 3 + 8) / 16); return; }
    if (engine == kBell103 || (engine == kV22bis && bps < 2000.0f)) return;
    L = 16; corner = 3; kind = 0;
}
inline int orderLevels (int idx) { static const int L[6] = { 2, 8, 4, 6, 8, 16 }; return L[std::max (0, std::min (5, idx))]; }
inline int orderBits (int idx) { static const int B[6] = { 2, 3, 4, 5, 6, 8 }; return B[std::max (0, std::min (5, idx))]; }
inline int orderM (int idx) { static const int M[6] = { 4, 8, 16, 32, 64, 256 }; return M[std::max (0, std::min (5, idx))]; }

//==============================================================================
struct Params
{
    bool bypass = false, drop = false, hold = false;
    float noise = 0.0f, bitErr = 0.0f, snap = 0.7f, baud = 0.5f, rotate = 0.0f;
    int order = 4;
    float connection = 1.0f, mix = 1.0f;
    int source = 5; float lowKeep = 0.0f, punch = 0.0f, loHz = 20.0f, hiHz = 20000.0f;
    int engine = kV32bis; float speed = 14400.0f; bool qamAny = false; int model = 0;
    bool sync = false; int syncDiv = 3; float chance = 0.5f; int action = kActDrop; bool autoRetrain = true, sound = true, retrain = false;
    float hiss = 0, impulse = 0, echo = 0, echoCxl = 1.0f, drift = 0, jitter = 0, clockPpm = 0, line = 1.0f, eqAdapt = 1.0f, monitor = 0, weather = 0, wxSpeed = 0.3f;
    float inGainDb = 0, outGainDb = 0; int conceal = kConcAuto; float freeze = 0.66f; int dubs = 1; float tone = 0, width = 1.0f, vapor = 0.0f;
    int codec = kAuto, adpcmBits = 4; bool correction = true; float loCut = 20.0f, hiCut = 20000.0f; bool phone = false; int corrupt = kCorAll;
};

struct HostInfo { double bpm = 120.0; double ppq = 0.0; bool hasPpq = false; bool playing = false; };

//==============================================================================
struct Telemetry
{
    static constexpr int kConst = 384, kWave = 1024, kSeg = 96;
    std::atomic<float> retrainProgress { 0.0f }, snr { 40.0f }, ber { 0.0f }, evm { 0.0f }, baud { 2400.0f }, inDb { -90.0f }, outDb { -90.0f }, latencyMs { 0.0f }, storm { 0.0f };
    std::atomic<uint32_t> procTick { 0 };   // counts processed blocks: the editor sees whether audio is running at all
    std::atomic<int> state { kOnline }, leds { 0 }, constW { 0 }, waveW { 0 }, segW { 0 }, errFlash { 0 }, stallFlash { 0 }, modOrder { 4 }, engineShown { kV32bis }, codecShown { kG726 };
    std::atomic<uint32_t> onlineSeconds { 0 }, retrains { 0 }, slips { 0 };
    static constexpr int kSpec = 48;
    float constI[kConst] {}, constQ[kConst] {}, constA[kConst] {}, wave[kWave] {}, spec[kSpec] {};   // constA: music level carried by each shown symbol (0..1)
    std::atomic<int> latL { 12 }, latCorner { 2 }, latKind { 0 };   // lattice shown on I/Q: L x L grid minus corner blocks; kind 0 = QAM, 1 = 8-PSK, 2 = 4-PSK, 3 = FSK
    uint8_t seg[kSeg] {}, segLvl[kSeg] {};   // segLvl: packet peak level, 0..255 over -60..0 dBFS
};

//==============================================================================
struct Shared
{
    Rng rng { 0xC0FFEEu };
    // lorenz weather
    double lx = 1.0, ly = 1.0, lz = 1.0;
    float stormLevel = 0.0f;       // 0..1
    float snrDb = 40.0f, audSnrDb = 40.0f, berCodec = 0.0f, berTheory = 0.0f;
    int state = kOnline;
    int lostRemain = 0, retrainRemain = 0, retrainTotal = 1, dropRemain = 0, holdRemain = 0, cooldown = 0, failedRetrains = 0;
    bool holdShort = false, grainRequest = false, prevRetrainParam = false;
    float baudHz = 2400.0f;
    int levels = 8; bool psk = false;
    int dispL = 12, dispCorner = 2, dispKind = 0;   // the modem's real constellation, for the I/Q view
    float driftHz = 0, rotateRad = 0, snap = 0;
    float pitchMod = 0;           // fractional pitch/timing modulation applied to tx clock
    float wowPhase = 0, flutPhase = 0;
    float conn = 0.8f;
    float noiseSigmaScale = 0;
    // sync clock
    double ppq = 0; long long lastStep = -1;
    double internalPpq = 0;
    uint64_t onlineSamples = 0;
    float hsPhase = 0, hsPhase2 = 0, hsNoise = 0, hsDpsk = 0;
    float pitchBurst = 0, gainNow = 1.0f, specFreq = 1000.0f, specGainDb = 0.0f;
    int slipPending = 0;
};

//==============================================================================
struct ModemRx
{
    Hilbert hilS; HilbertLong hil; Cascade<2> pre; Biquad lpI, lpQ;
    float env = 0.05f, symPhase = 0.0f, heldI = 0, heldQ = 0, theta = 0;
    float evmErr = 0, evmRef = 1.0e-6f;
    Rng rng { 0xBADC0DEu };
    uint64_t symbols = 0, symErrors = 0;
    float lastBaud = -1.0f;
    void reset() { hilS.reset(); hil.reset(); pre.reset(); lpI.reset(); lpQ.reset(); env = 0.05f; symPhase = 0; heldI = heldQ = 0; lastBaud = -1.0f; }
};

struct DecisionPoint { float i, q; int ki, kq; };

inline DecisionPoint decide (float vi, float vq, int levels, bool psk)
{
    DecisionPoint d {};
    if (psk)
    {
        const float step = kTwoPi / 8.0f;
        const float ang = std::atan2 (vq, vi);
        const int k = (int) std::lrintf (ang / step);
        const float r = 0.35f + 0.65f * std::min (1.0f, std::sqrt (vi * vi + vq * vq));
        d.ki = k; d.kq = 0; d.i = r * std::cos ((float) k * step); d.q = r * std::sin ((float) k * step);
        return d;
    }
    const float h = (float) (levels - 1) * 0.5f;
    int ki = (int) std::lrintf ((vi + 1.0f) * h), kq = (int) std::lrintf ((vq + 1.0f) * h);
    ki = std::max (0, std::min (levels - 1, ki)); kq = std::max (0, std::min (levels - 1, kq));
    if (levels == 6 && (ki == 0 || ki == 5) && (kq == 0 || kq == 5)) kq = kq == 0 ? 1 : 4;   // 32-QAM cross
    d.ki = ki; d.kq = kq; d.i = (float) ki / h - 1.0f; d.q = (float) kq / h - 1.0f;
    return d;
}

inline float qfunc (float x) { return 0.5f * std::erfc (x * 0.70710678f); }
inline float theoreticalBer (float snrDb, int orderIdx)
{
    const float snr = std::pow (10.0f, snrDb * 0.1f);
    const float M = (float) orderM (orderIdx), bits = (float) orderBits (orderIdx);
    float p = (4.0f / bits) * (1.0f - 1.0f / std::sqrt (M)) * qfunc (std::sqrt (3.0f * snr / (M - 1.0f)));
    return clampf (p, 0.0f, 0.5f);
}

//==============================================================================
struct MediaFx
{
    DelayLine ring;
    float gain = 1.0f, lp = 0.0f;
    int eventRemain = 0, loopLen = 0, loopPos = 0, repeats = 0, mode = 0;
    float fadePhase = 0, buzz = 0;
    Rng rng { 0xFACEu };
    void init (int size) { ring.init (size); }
};

//==============================================================================
struct Channel
{
    // front end
    LR4 lpHi, lpLo, lpKeep;
    DelayLine dry, clean;
    float punchFast = 0, punchSlow = 0;
    // sample-rate conversion
    Cascade<4> aa, recon; Fir reconFir;
    float txPhase = 0, rxPhase = 0, prevIn = 0, prevY = 0, curY = 0, lastPop = 0;
    Biquad v90Hp, v90Bp;   // V.90 downstream PCM noise shaping
    int burstRemain = 0;  // V.90 error burst (host samples)
    float humPhase = 0.0f, humDrift = 0.0f;   // RADIO mains hum
    float rxHist[7] {};   // inverse-sinc^2 pre-compensation of the linear interpolator (codec rate)
    std::vector<float> fifo; int fifoR = 0, fifoW = 0, fifoCount = 0;
    // codec
    std::unique_ptr<Codec> codecs[kNumCodecs][4];
    ErrorModel em;
    // modem + line
    ModemRx modem, modemHost;
    DelayLine echo; OnePole hissHp; Cascade<4> lineLp; LinHp lineHpLin; Biquad lineHp2; Cascade<2> lineHp4;
    float click = 0, jitterLp = 0;
    MediaFx media;
    // host-rate post
    Cascade<2> locutF, hicutF; Cascade<4> phoneHp, phoneLp;
    Biquad vaporLp;
    DelayLine chorus, dubEcho; OnePole echoLp, toneLp, toneLp2;
    // conceal / hold
    std::vector<float> grain; int grainLen = 0, grainPos = 0;   // grainLen: captured length; the loop plays its last grainLoop samples
    int grainLoop = 0, grainStart = 0, grainTail = 0, jumpSrc = 0, jumpLeft = 0; bool grainFollow = false;   // jump*: short cross-fade when FREEZE moves the loop   // grainFollow: HOLD LINE loop that follows FREEZE live
    DelayLine wetHist;
    float wetGain = 1.0f, holdGain = 0.0f, concealAmp = 1.0f;
    float monLp = 0;
    float dryMs = 0, wetMs = 0, keepGain = 1.0f;
    int slipDup = 0; Biquad spec; float specCache = 0; float dubPrev[4] {};
};

//==============================================================================
class Engine
{
public:
    Telemetry tele;

    void prepare (double sampleRate)
    {
        prepared = true;
        fs = (float) sampleRate;
        berSmooth = 0.0f;
        for (int c = 0; c < 2; ++c)
        {
            auto& ch = chan[c];
            const int dl = (int) (0.5f * fs) + 8;
            ch.dry.init (dl); ch.clean.init (dl); ch.wetHist.init ((int) (1.2f * fs));
            ch.fifo.assign (8192, 0.0f);
            ch.chorus.init ((int) (0.03f * fs) + 8);
            ch.dubEcho.init ((int) (0.5f * fs));
            ch.grain.assign ((size_t) (1.0f * fs) + 64, 0.0f);
            ch.echo.init ((int) (0.5f * 44100.0f) + 8);
            ch.media.init ((int) (0.5f * 44100.0f) + 8);
            for (int k = 0; k < kNumCodecs; ++k)
                for (int d = 0; d < 4; ++d) ch.codecs[k][d] = makeCodec (k);
            ch.em.rng = Rng (1000u + (uint32_t) c * 7919u);
            ch.modem.rng = Rng (5000u + (uint32_t) c * 104729u);
            ch.media.rng = Rng (77u + (uint32_t) c * 3571u);
        }
        for (auto& ch : chan) { ch.modemHost.lpI.lowpass (fs, 3500.0f, 0.6f); ch.modemHost.lpQ.lowpass (fs, 3500.0f, 0.6f); }
        for (int b = 0; b < Telemetry::kSpec; ++b) { specBp[b].bandpass (fs, 100.0f * std::pow (60.0f, (float) b / 47.0f), 7.0f); specEnv[b] = 0.0f; }
        shared.rng = Rng (0xC0FFEEu);
        hsHp1.highpass (fs, 300.0f); hsHp2.highpass (fs, 300.0f); hsLp1.lowpass (fs, 3400.0f); hsLp2.lowpass (fs, 3400.0f); hsLpW1.lowpass (fs, 6000.0f); hsLpW2.lowpass (fs, 6000.0f);
        cachedEngine = -1; cachedCodec = -1; cachedFc = -1; cachedBand = -1;
        smoothIn = smoothOut = smoothMix = 1.0f; smoothBypass = 0.0f;
        reset();
    }

    void reset()
    {
        for (auto& ch : chan)
        {
            ch.dry.clear(); ch.clean.clear(); ch.wetHist.clear(); ch.echo.clear(); ch.media.ring.clear(); ch.chorus.clear(); ch.dubEcho.clear();
            ch.lpHi.reset(); ch.lpLo.reset(); ch.lpKeep.reset(); ch.aa.reset(); ch.recon.reset(); ch.lineLp.reset(); ch.lineHp2.reset(); ch.lineHp4.reset(); ch.lineHpLin.reset();
            ch.modem.reset(); ch.modemHost.reset(); ch.txPhase = ch.rxPhase = 0; ch.prevIn = ch.prevY = ch.curY = ch.lastPop = 0; ch.fifoCount = ch.fifoR = ch.fifoW = 0;
            ch.locutF.reset(); ch.hicutF.reset(); ch.phoneHp.reset(); ch.phoneLp.reset(); ch.vaporLp.reset();
            ch.wetGain = 1; ch.holdGain = 0; ch.grainLen = 0; ch.grainPos = 0;
            for (auto& row : ch.codecs) for (auto& c : row) if (c) c->reset();
        }
        shared.state = kOnline; shared.lostRemain = shared.retrainRemain = shared.dropRemain = shared.holdRemain = 0;
        cachedEngine = -1;
    }

    int latencySamples() const { return (int) std::lrintf (latHost); }

    void process (float* L, float* R, int n, const Params& p, const HostInfo& host)
    {
        if (! prepared) return;   // a host may call process before prepareToPlay: pass the audio through untouched
        configure (p);
        float* io[2] = { L, R };
        float inPeak = 0, outPeak = 0;
        const float bpm = (float) std::max (20.0, host.bpm);
        for (int i = 0; i < n; ++i)
        {
            if ((ctrl++ & 31) == 0) control (p, host, 32.0f);
            clockStep (p, host, bpm, i);
            smoothIn += 0.002f * (dbToLin (p.inGainDb) - smoothIn);
            smoothOut += 0.002f * (dbToLin (p.outGainDb) - smoothOut);
            smoothMix += 0.002f * (p.mix - smoothMix);
            smoothBypass += 0.004f * ((p.bypass ? 1.0f : 0.0f) - smoothBypass);
            dryDelay += 0.0008f * (latHost - dryDelay);

            float wetOut[2], dryOut[2];
            const float hs = handshakeSample (p);
            for (int c = 0; c < 2; ++c)
            {
                const float raw = sanitize (io[c][i]);
                const float x = raw * smoothIn;
                inPeak = std::max (inPeak, std::fabs (x));
                wetOut[c] = processChannel (chan[c], c, x, p, hs, dryOut[c]);
            }
            for (int c = 0; c < 2; ++c)
            {
                auto& ch = chan[c];
                ch.dryMs += 0.0003f * (dryOut[c] * dryOut[c] - ch.dryMs); ch.wetMs += 0.0003f * (wetOut[c] * wetOut[c] - ch.wetMs);
                // level guard: keeps the wet near the dry; on FAX / V.90 wrecked data may get louder (the original reaches ~+5 dB at 10 %), capped near +6 dB
                const bool loudErr = engine == kFax || engine == kV90;
                const float tgt = (ch.wetMs > ch.dryMs * (loudErr ? 4.0f : 1.5f) + 1.0e-8f) ? clampf ((loudErr ? 2.0f : 1.2f) * std::sqrt (ch.dryMs / (ch.wetMs + 1.0e-12f)), 0.05f, 1.0f) : 1.0f;
                ch.keepGain += (tgt - ch.keepGain) * (tgt < ch.keepGain ? 0.004f : 0.0004f);
                wetOut[c] *= ch.keepGain;
            }
            // stereo post: width & tone & mix
            const float mix = smoothMix;
            float o[2];
            for (int c = 0; c < 2; ++c)
            {
                float w = wetOut[c];
                o[c] = dryOut[c] * (1.0f - mix) + w * mix;
            }
            if (std::fabs (p.width - 1.0f) > 0.001f)
            {
                const float m = 0.5f * (o[0] + o[1]), s = 0.5f * (o[0] - o[1]) * p.width;
                o[0] = m + s; o[1] = m - s;
            }
            for (int c = 0; c < 2; ++c)
            {
                float v = o[c];
                if (std::fabs (p.tone) > 0.001f)
                {
                    const float lo = chan[c].toneLp.lp (v), hi = v - lo;
                    v = lo * dbToLin (-7.0f * p.tone) + hi * dbToLin (7.0f * p.tone);
                }
                v *= smoothOut;
                {   // output safety limiter: knee at 0.95 so the reconstruction filter's normal overshoot (after the codec-rate saturation) passes untouched
                    const float a = std::fabs (v); if (a > 0.95f) v = (v < 0 ? -1.0f : 1.0f) * (0.95f + 0.05f * std::tanh ((a - 0.95f) / 0.05f));
                }
                // bypass crossfade against the unprocessed input
                v = lerpf (v, sanitize (io[c][i]), smoothBypass);
                outPeak = std::max (outPeak, std::fabs (v)); segPeak = std::max (segPeak, std::fabs (v));
                io[c][i] = v;
            }
            {   // 48-band log spectrum of the output (100 Hz .. 6 kHz) for the TERRAIN view
                const float mono = 0.5f * (io[0][i] + io[1][i]);
                for (int b = 0; b < Telemetry::kSpec; ++b) { const float y = specBp[b].tick (mono); specEnv[b] += 0.0025f * (std::fabs (y) - specEnv[b]); }
            }
            if ((waveDiv++ & 7) == 0)
            {
                const int w = tele.waveW.load (std::memory_order_relaxed);
                tele.wave[w] = 0.5f * (io[0][i] + io[1][i]);
                tele.waveW.store ((w + 1) % Telemetry::kWave, std::memory_order_relaxed);
            }
        }
        for (int b = 0; b < Telemetry::kSpec; ++b) tele.spec[b] = specEnv[b];
        tele.procTick.fetch_add (1, std::memory_order_relaxed);
        const float dbIn = 20.0f * std::log10 (inPeak + 1.0e-6f), dbOut = 20.0f * std::log10 (outPeak + 1.0e-6f);
        tele.inDb.store (std::max (dbIn, tele.inDb.load() - 1.5f)); tele.outDb.store (std::max (dbOut, tele.outDb.load() - 1.5f));
    }

private:
    float fs = 44100.0f; bool prepared = false;
    Channel chan[2];
    Shared shared;
    int ctrl = 0, waveDiv = 0;
    float smoothIn = 1, smoothOut = 1, smoothMix = 1, smoothBypass = 0, dryDelay = 0, latHost = 0;
    // cached configuration
    int cachedModel = -1, cachedEngine = -1, cachedCodec = -1, cachedBand = -1, cachedDubs = -1, cachedLine = -1, cachedPhone = -1, cachedSrc = -1, cachedBits = -1;
    float cachedFc = -1, cachedLoCut = -1, cachedHiCut = -1, cachedLowKeep = -1, cachedLo = -1, cachedHi = -1, cachedVapor = -1, cachedLineAmt = -1;
    // runtime derived
    int engine = kV32bis, codecId = kG726, dubs = 1, fifoPrefill = 64, fifoLimit = 128;
    float fc = 8000.0f, txStep = 0.18f, rxStep = 0.18f;
    float effPunch = 0.0f, echoConv = 0.0f; bool lineBypass = false, lastQamStage = false;
    int cachedLineModel = -1; float modelHi = 3700.0f, evtScale = 1.0f;
    float echoGain = 0, echoDelay = 0.2f, hissAmt = 0, impRate = 0, impAmp = 0;
    bool modemOn = true, qamStage = false, bandActive = false, keepActive = false, vaporOn = false;
    float effLo = 20, effHi = 20000;
    float v90Amt = 0.0f, v90Levels = 16.0f, berMargin = 20.0f, lineAmtNow = 1.0f, tapeDrive = 1.0f; bool linHpOn = false;
    float vaporCh = 0, wowLfo = 0, wowLfo2 = 0, retrainAmp = 0;
    float evmSmooth = 0.02f, berSmooth = 0,   /* berSmooth: shown BER with the original's slow recovery */ berWindowBits = 0, berWindowErr = 0;
    uint64_t lastBits[2] = {}, lastFlips[2] = {};
    Biquad specBp[Telemetry::kSpec]; float specEnv[Telemetry::kSpec] {};
    int segCounter = 0, segErr = 0, errFlashCtr = 0; float segPeak = 0.0f;
    uint32_t onlineAccum = 0;

    //--------------------------------------------------------------------------
    void configure (const Params& p)
    {
        engine = std::max (0, std::min (kNumEngines - 1, p.engine));
        const EngineInfo& ei = engineInfo (engine);
        codecId = p.codec == kAuto ? ei.codec : p.codec;
        if (p.codec == kAuto && engine == kQam) codecId = kCdPcm;
        float rate = ei.rate;
        if (engine == kDirect)
        {   // measured: at the default speed (14400) the original's DIRECT edge sits near 9.5 kHz (codec ~22 kHz); at full speed it is full band
            const float sp = std::max (300.0f, p.speed);
            rate = sp <= 14400.0f ? 4000.0f * std::pow (22050.0f / 4000.0f, std::log (sp / 300.0f) / std::log (14400.0f / 300.0f))
                                  : 22050.0f * std::pow (std::max (22050.0f, fs) / 22050.0f, clampf (std::log (sp / 14400.0f) / std::log (53333.0f / 14400.0f), 0.0f, 1.0f));
        }
        if (engine == kStream) { static const float sr[5] = { 8000.0f, 11025.0f, 16000.0f, 22050.0f, 11025.0f }; rate = sr[std::max (0, std::min (4, p.model))]; }
        const float forced = (p.codec != kAuto || engine == kDirect) ? codecForcedRate (codecId) : codecForcedRate (codecId);
        const bool directFull = engine == kDirect && p.speed >= 53000.0f;   // full speed: the host rate, any codec (the original's CVSD demo is full band)
        if (directFull) rate = fs;
        if (engine == kDisc && codecId == kCdPcm) rate = fs;         // CD path: full band, no resampling
        if (forced > 0.0f && engine != kQam && !directFull && !(engine == kDisc && codecId == kCdPcm) && !(engine == kDisc && codecId == kCdPcm)) rate = forced;
        fc = std::min (rate, fs);
        dubs = std::max (1, std::min (4, p.dubs));
        const int bits = p.codec == kAuto ? ei.adpcmBits : p.adpcmBits;
        qamStage = (engine == kQam || p.qamAny);
        const bool changed = (engine != cachedEngine) || (engine == kStream && p.model != cachedModel) || (codecId != cachedCodec) || std::fabs (fc - cachedFc) > 0.5f || p.source != cachedSrc || bits != cachedBits;
        if (changed)
        {
            cachedEngine = engine; cachedModel = p.model; cachedCodec = codecId; cachedFc = fc; cachedSrc = p.source; cachedBits = bits;
            cachedLineAmt = -1.0f;   // force the line filters to be rebuilt for the new engine / rate
            for (auto& ch : chan)
            {
                for (int d = 0; d < 4; ++d)
                {
                    auto& c = ch.codecs[codecId][d];
                    c->prepare (fc); c->reset(); c->setBits (bits); c->setSource (p.source);
                }
                ch.aa.lowpass (fs, std::min (0.485f * fc, 0.46f * fs)); ch.recon.lowpass (fs, std::min (0.485f * fc, 0.46f * fs));
                if (fc < fs * 0.92f) ch.reconFir.design (fs, std::min (0.53f * fc, 0.46f * fs), 401); else ch.reconFir.design (fs, 0.46f * fs, 3);
                ch.v90Hp.highpass (fc, std::min (2400.0f, 0.45f * fc)); ch.v90Bp.bandpass (fc, std::min (4600.0f, 0.45f * fc), 1.4f); ch.v90Hp.reset(); ch.v90Bp.reset();
                linHpOn = ei.lo > 30.0f && engine != kRadio; if (linHpOn) ch.lineHpLin.design (fc, ei.lo);
                ch.aa.reset (); ch.recon.reset(); ch.fifoCount = 0; ch.fifoR = ch.fifoW = 0;
                ch.modem.reset(); ch.modemHost.reset(); ch.media.ring.clear(); ch.echo.clear(); ch.media.eventRemain = 0;
                ch.lastPop = 0; ch.prevY = ch.curY = 0; for (auto& v : ch.rxHist) v = 0.0f;
            }
            fifoPrefill = std::max (3, (int) (0.002f * fc)); fifoLimit = fifoPrefill * 3 + 8;
            for (auto& ch : chan) { for (int i = 0; i < fifoPrefill; ++i) { ch.fifo[(size_t) ch.fifoW] = 0; ch.fifoW = (ch.fifoW + 1) & 8191; } ch.fifoCount = fifoPrefill; }
            modemOn = ei.modem || p.qamAny;
            if (engine == kDirect && !p.qamAny) modemOn = false;
            int codecLat = chan[0].codecs[codecId][0]->latency() * dubs + (linHpOn ? chan[0].lineHpLin.delay() : 0);
            const float latCodec = ((float) codecLat + (float) fifoPrefill + 2.0f) / fc;
            latHost = latCodec * fs + (fc < fs * 0.92f ? (float) chan[0].reconFir.delay() + 3.8f / fc * fs : 0.0f) + (modemOn ? (qamStage ? (float) HilbertLong::D : (float) Hilbert::D / fc * fs) : 0.0f);
            tele.engineShown.store (engine); tele.codecShown.store (codecId);
            for (auto& a : tele.constA) a = 0.0f;   // new engine: drop the previous one's symbols from the I/Q view
            tele.latencyMs.store (latCodec * 1000.0f);
        }
        const bool qa = ei.modem || p.qamAny;
        const bool mo = (engine == kDirect && !p.qamAny) ? false : qa;
        if (mo != modemOn || qamStage != lastQamStage) { modemOn = mo; lastQamStage = qamStage; changedLatency (p); }
        // dubs may change latency
        if (dubs != cachedDubs) { cachedDubs = dubs; changedLatency (p); }
    }

    void changedLatency (const Params&)
    {
        const int codecLat = chan[0].codecs[codecId][0]->latency() * dubs + (linHpOn ? chan[0].lineHpLin.delay() : 0);
        const float latCodec = ((float) codecLat + (float) fifoPrefill + 2.0f) / fc;
        latHost = latCodec * fs + (fc < fs * 0.92f ? (float) chan[0].reconFir.delay() + 3.8f / fc * fs : 0.0f) + (modemOn ? (qamStage ? (float) HilbertLong::D : (float) Hilbert::D / fc * fs) : 0.0f);
        tele.latencyMs.store (latHost / fs * 1000.0f);
    }

    //--------------------------------------------------------------------------
    // control-rate update (every 32 samples)
    void control (const Params& p, const HostInfo&, float blockSamples)
    {
        Shared& S = shared;
        const float dt = blockSamples / fs;
        // Lorenz weather
        {
            const double h = (0.002 + 0.06 * p.wxSpeed * p.wxSpeed) * (double) dt * 60.0;
            for (int k = 0; k < 2; ++k)
            {
                const double dx = 10.0 * (S.ly - S.lx), dy = S.lx * (28.0 - S.lz) - S.ly, dz = S.lx * S.ly - 8.0 / 3.0 * S.lz;
                S.lx += dx * h * 0.5; S.ly += dy * h * 0.5; S.lz += dz * h * 0.5;
            }
            const float v = clampf ((float) (S.lx / 18.0), -1.0f, 1.0f);
            const float target = clampf (0.5f + 0.5f * v, 0.0f, 1.0f);
            S.stormLevel += 0.05f * (target * target - S.stormLevel);
        }
        const float storm = p.weather * S.stormLevel;
        tele.storm.store (storm);
        S.conn = p.connection;
        // SNR model, measured on the original's comparison renders (CLEAN line, CONNECTION 100 / 50 / 25 / 10 %): the audible line noise follows the
        // signal at about -(SNR - 2) dB and grows smoothly (SNR ~ 46 / 15 / 10.5 / 7 dB); the line stays clean near 100 %.
        // Bit errors only appear well below that (the modem's margin): the original never falls off an error cliff at the default settings.
        {
            const float c = clampf (p.connection, 0.0f, 1.0f), hi = std::max (0.0f, (c - 0.5f) / 0.5f);
            static const float snrOff[kNumEngines] = { 2.0f, 0.0f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 4.0f };
            const float snr = 3.2f + 18.2f * std::pow (c, 0.65f) + 25.0f * hi * hi + snrOff[engine] - p.noise * 34.0f - storm * 16.0f - p.jitter * 5.0f;
            S.snrDb = clampf (snr, -5.0f, 60.0f);
        }
        // V.90 is digital downstream: no analogue noise, but its errors come sooner (bursts at 25 %, broken at 10 %)
        berMargin = engine == kV90 ? 10.0f : 20.0f;
        S.audSnrDb = S.snrDb + ((engine == kV90 || engine == kFax) ? 30.0f : 0.0f);   // digital payloads: no analogue hiss on the audio (FAX: measured, lines are either intact or wrecked)
        S.berTheory = theoreticalBer (S.snrDb + berMargin, p.order);
        float berLine = S.berTheory + storm * storm * 0.01f;
        float berExtra = std::pow (p.bitErr, 2.3f) * 0.09f;
        if (!modemOn) { {   // media engines: errors grow smoothly as the connection drops (per-engine amount, measured on the original)
            static const float kE[kNumEngines] = { 0, 0, 0, 0, 0, 0.01f, 0.002f, 0.0004f, 0.006f, 0.05f, 0.02f, 0.01f, 0.01f };
            static const float gE[kNumEngines] = { 1, 1, 1, 1, 1, 1.5f, 1.5f, 1.0f, 1.5f, 4.3f, 1.5f, 1.5f, 1.5f };
            berLine = kE[engine] * std::pow (1.0f - clampf (p.connection, 0.0f, 1.0f), gE[engine]);
            if (engine == kTape) berLine = 0.004f * std::max (0.0f, 0.5f - clampf (p.connection, 0.0f, 1.0f)) / 0.5f;   // measured: the original's tape is untouched down to 50 %
          } berExtra = std::pow (p.bitErr, 2.0f) * 0.12f; }
        if (engine == kFax)   // scan lines wrecked: the signal stays intact ~59 / 38 / 30 % of the time at 50 / 25 / 10 % (measured), growing smoothly
            berLine = 0.0162f * (1.0f - clampf (p.connection, 0.0f, 1.0f)) + storm * storm * 0.01f;
        berLine = clampf (berLine, 0.0f, 0.3f); berExtra = clampf (berExtra, 0.0f, 0.3f);
        const float berTot = clampf (berLine + berExtra, 0.0f, 0.3f);
        S.berCodec = berTot;
        // BIT ERR = extra RAW bit errors straight into the codec bitstream, always (nothing corrects them).
        // Errors caused by the line itself go through the link layer / CORRUPT routing:
        //   CORRECTION on  -> a decent line is corrected: each error event becomes a short stall (repeat + resync); a bad line (> ~2% BER) overwhelms it
        //   CORRUPT = ALL  -> raw bit errors inside the codec bitstream
        //   CORRUPT = PITCH / GAIN / SPECTRUM / TIMING -> every line-error event damages only that aspect of the signal
        // CORRECTION (error-correcting link layer) only exists on the analogue data modems. Media damage, V.90 bursts and FAX lines go
        // through it, as on the original (its renders are made with CORRECTION on and stay damaged at 50 / 25 / 10 %)
        const bool linkLayer = engine == kBell103 || engine == kV22bis || engine == kV32bis || engine == kV34;
        const float pCorr = (p.correction && linkLayer) ? clampf (1.0f - berLine / 0.02f, 0.0f, 1.0f) : 0.0f;
        const bool rawBits = p.corrupt == kCorAll;
        for (auto& ch : chan) ch.em.ber = berExtra + (rawBits ? berLine * (1.0f - pCorr) : 0.0f);
        if (engine == kV90 && rawBits)
        {   // V.90 errors come in bursts (measured: at 25 % most of the signal is untouched, a few loud bursts; at 10 % it is mostly broken).
            // Each channel has its own bursts; inside one, the PCM codes are badly hit.
            const float lineB = berLine * (1.0f - pCorr);
            const float duty = clampf (0.18f * std::pow (lineB / 5.7e-3f, 2.0f), 0.0f, 0.92f);
            for (auto& ch : chan)
            {
                if (ch.burstRemain > 0) { ch.burstRemain -= (int) blockSamples; ch.em.ber = berExtra + 0.5f; }
                else
                {
                    ch.em.ber = berExtra;
                    const float meanLen = 0.075f, startRate = duty / ((1.0f - duty) * meanLen);
                    if (S.rng.uni() < startRate * dt) ch.burstRemain = (int) ((0.03f + 0.09f * S.rng.uni()) * fs);
                }
            }
        }
        {
            const float eventsPerSec = std::min (40.0f, berLine * 4.0f * fc / 6.0f);
            if (S.rng.uni() < eventsPerSec * dt && (pCorr > 0.0f || !rawBits))
            {
                errFlashCtr = (int) (0.09f * fs / blockSamples);
                if (S.rng.uni() < pCorr)
                {
                    S.holdRemain = std::max (S.holdRemain, (int) ((0.02f + 0.06f * S.rng.uni()) * fs)); S.holdShort = true; S.grainRequest = true;
                    tele.stallFlash.store ((int) (0.12f * fs / blockSamples));
                }
                else if (!rawBits) switch (p.corrupt)
                {
                    case kCorPitch:    S.pitchBurst = (S.rng.uni() < 0.5f ? -1.0f : 1.0f) * (0.02f + 0.06f * S.rng.uni()); break;
                    case kCorGain:     S.gainNow = S.rng.uni() < 0.5f ? 0.12f + 0.3f * S.rng.uni() : 1.8f + 1.4f * S.rng.uni(); break;
                    case kCorSpectrum: S.specFreq = 250.0f * std::pow (12.0f, S.rng.uni()); S.specGainDb = (S.rng.uni() < 0.5f ? -1.0f : 1.0f) * (12.0f + 10.0f * S.rng.uni()); break;
                    case kCorTiming:   S.slipPending = (S.rng.uni() < 0.5f ? 1 : -1) * (6 + (int) (50.0f * S.rng.uni())); for (auto& ch : chan) ch.slipDup += S.slipPending; break;
                    default: break;
                }
            }
            S.pitchBurst *= std::exp (-dt / 0.08f);
            S.gainNow += (1.0f - S.gainNow) * (1.0f - std::exp (-dt / 0.05f));
            S.specGainDb *= std::exp (-dt / 0.12f);
            if (std::fabs (S.specGainDb) > 0.25f) for (auto& ch : chan) ch.spec.peaking (fs, S.specFreq, 3.0f, S.specGainDb);
            if (tele.stallFlash.load() > 0) tele.stallFlash.store (tele.stallFlash.load() - 1);
        }
        // (FREEZE only sets the HOLD LINE loop length, like the original; no hidden random freezes)

        // symbol rate
        const float baudScale = std::pow (4.0f, p.baud - 0.5f);
        const int bpsym = orderBits (p.order);
        const float bps = (engine <= kV90) ? nearestValidSpeed (engine, p.speed) : p.speed;
        S.baudHz = clampf (engineSymbolRate (engine, bps, p.model, bpsym) * baudScale, 100.0f, 0.46f * (qamStage ? fs : fc));
        S.levels = orderLevels (p.order); S.psk = p.order == 1;
        displayLattice (engine, bps, p.order, qamStage, S.dispL, S.dispCorner, S.dispKind);
        tele.latL.store (S.dispL); tele.latCorner.store (S.dispCorner); tele.latKind.store (S.dispKind);
        if (engine == kV90)
            v90Amt = 7.0f;   // measured level of the shaped PCM noise (kept the same at every speed: no data says otherwise)
        else v90Amt = 0.0f;
        // The constellation quantiser only colours the audio when the stage is switched on (QAM engine, or QAM ON ANY ENGINE);
        // otherwise the modem engines stay clean, as on the original, and only the line noise acts on the signal.
        S.snap = (engine == kQam || p.qamAny) ? p.snap : 0.0f;
        S.rotateRad = p.rotate * kPi;
        S.driftHz = p.drift + (p.weather > 0 ? storm * 25.0f * std::sin (S.wowPhase * 0.37f) : 0.0f);

        // pitch / timing modulation for the tx clock (tape wow/flutter, clock slip, jitter, weather)
        S.wowPhase += kTwoPi * 0.55f * dt; if (S.wowPhase > kTwoPi * 1000) S.wowPhase -= kTwoPi * 1000;
        S.flutPhase += kTwoPi * 6.3f * dt; if (S.flutPhase > kTwoPi * 1000) S.flutPhase -= kTwoPi * 1000;
        float mod = p.clockPpm * 1.0e-6f;
        if (engine == kTape) mod += (0.0035f * std::sin (S.wowPhase) + 0.0009f * std::sin (S.flutPhase)) * (0.4f + 0.6f * std::max (0.0f, 0.5f - clampf (p.connection, 0.0f, 1.0f)) / 0.5f);   // steady down to 50 % (measured: the 50 % render matches the clean one)
        if (engine == kDisc) mod += 0.0f;
        mod += p.jitter * 0.004f * S.rng.bi();
        mod += storm * 0.01f * std::sin (S.wowPhase * 2.3f) + S.pitchBurst;
        S.pitchMod = mod;
        txStep = fc / fs * (1.0f + S.pitchMod);
        rxStep = fc / fs;

        // line parameters
        const float conv = clampf (1.0f - std::fabs (p.drift) / 20.0f - p.jitter * 2.0f - storm * 0.6f, 0.0f, 1.0f);
        // the canceller learns the echo path: it converges within a few seconds (faster with EQ ADAPT) and un-learns when the line moves (drift / jitter / storms)
        const float tau = 4.0f / clampf (p.eqAdapt, 0.25f, 4.0f);
        echoConv += (conv - echoConv) * (1.0f - std::exp (-dt / (conv > echoConv ? tau : 0.6f)));
        echoGain = p.echo * std::max (0.12f, 1.0f - p.echoCxl * echoConv);
        echoDelay = (0.11f + 0.14f * (1.0f - p.line * 0.5f)) * fc;
        hissAmt = std::pow (p.hiss, 1.4f) * 0.1f + (engine == kRadio ? 0.012f * (1.0f - p.connection) : 0.0f);
        impRate = (p.impulse * p.impulse * 40.0f + storm * p.impulse * 60.0f + (engine == kDisc ? (1.0f - p.connection) * 0.6f : 0.0f)) / fc;
        impAmp = std::sqrt (p.impulse) * 0.7f;
        // update line filters when needed
        const float lineAmt = clampf (p.line, 0.0f, 1.0f);
        lineBypass = lineAmt < 0.004f;
        lineAmtNow = lineAmt;
        { const float b = std::max (0.0f, 0.5f - clampf (p.connection, 0.0f, 1.0f)) / 0.5f; tapeDrive = engine == kTape ? 1.0f + 0.6f * std::pow (b, 1.5f) : 1.0f; }
        const EngineInfo& ei = engineInfo (engine);
        {
            const int mdl = std::max (0, std::min (4, p.model));
            static const float tapeHi[5] = { 6100, 6000, 3200, 5000, 9000 }, tapeEv[5] = { 1.0f, 1.5f, 1.2f, 1.2f, 0.8f };
            static const float discHi[5] = { 22000, 22000, 12000, 14000, 9000 }, discEv[5] = { 1.0f, 0.3f, 0.6f, 2.0f, 1.0f };
            static const float strHi[5] = { 3400, 4800, 6000, 8500, 4800 }, strEv[5] = { 1.2f, 1.0f, 0.7f, 0.4f, 2.0f };
            modelHi = ei.hi; evtScale = 1.0f;
            if (engine == kTape)   { modelHi = tapeHi[mdl]; evtScale = tapeEv[mdl]; }
            if (engine == kDisc)   { modelHi = discHi[mdl]; evtScale = discEv[mdl]; }
            if (engine == kStream) { modelHi = strHi[mdl];  evtScale = strEv[mdl]; }
        }
        if (std::fabs (lineAmt - cachedLineAmt) > 0.004f || engine != cachedLine || p.model != cachedLineModel)
        {
            cachedLineAmt = lineAmt; cachedLine = engine; cachedLineModel = p.model;
            const float hiEng = std::min (modelHi, 0.49f * fc), loEng = ei.lo;
            const float top = 0.49f * fc;
            const float hiEff = lerpf (top, std::min (hiEng, top), lineAmt), loEff = lerpf (12.0f, loEng, lineAmt);
            const bool firBand = fc < fs * 0.92f;
            for (auto& ch : chan)
            {
                ch.lineHp2.highpass (fc, loEff); ch.lineHp4.highpass (fc, loEff);
                if (firBand) { ch.lineLp.lowpass (fc, 0.49f * fc); ch.reconFir.design (fs, std::min (hiEff, 0.46f * fs), 401); }   // steep linear-phase edge at the engine bandwidth
                else ch.lineLp.lowpass (fc, hiEff);
            }
        }
        // band split / low keep
        const float keepHz = p.lowKeep > 0.5f ? p.lowKeep : sourceKeepHz (p.source);
        effPunch = std::max (p.punch, sourcePunch (p.source));
        const float lo = std::max (p.loHz, keepHz), hi = p.hiHz;
        bandActive = (lo > 26.0f) || (hi < 19000.0f);
        if (std::fabs (lo - cachedLo) > 0.5f || std::fabs (hi - cachedHi) > 1.0f)
        {
            cachedLo = lo; cachedHi = hi; effLo = lo; effHi = hi;
            for (auto& ch : chan) { ch.lpLo.set (fs, std::max (20.0f, lo)); ch.lpHi.set (fs, std::min (hi, 0.45f * fs)); }
        }
        // user filters
        if (std::fabs (p.loCut - cachedLoCut) > 0.5f || std::fabs (p.hiCut - cachedHiCut) > 1.0f || (int) p.phone != cachedPhone)
        {
            cachedLoCut = p.loCut; cachedHiCut = p.hiCut; cachedPhone = (int) p.phone;
            for (auto& ch : chan)
            {
                ch.locutF.highpass (fs, std::max (10.0f, p.loCut)); ch.hicutF.lowpass (fs, std::min (p.hiCut, 0.45f * fs));
                ch.phoneHp.highpass (fs, 300.0f); ch.phoneLp.lowpass (fs, 3400.0f);
            }
        }
        if (std::fabs (p.vapor - cachedVapor) > 0.003f)
        {
            cachedVapor = p.vapor;
            for (auto& ch : chan) ch.vaporLp.lowpass (fs, lerpf (20000.0f, 2300.0f, p.vapor), 0.62f);
            for (auto& ch : chan) { ch.echoLp.setCutoff (fs, 1800.0f); ch.toneLp.setCutoff (fs, 900.0f); ch.toneLp2.setCutoff (fs, 220.0f); }
        }
        vaporOn = p.vapor > 0.003f;
        vaporCh = p.vapor;

        // ------------ modem state machine (control rate)
        const int blk = (int) blockSamples;
        if (p.retrain && !S.prevRetrainParam) startRetrain (p);
        S.prevRetrainParam = p.retrain;
        if (S.lostRemain > 0) { S.lostRemain -= blk; if (S.lostRemain <= 0) startRetrain (p); }
        if (S.retrainRemain > 0) { S.retrainRemain -= blk; if (S.retrainRemain <= 0) { S.retrainRemain = 0; S.cooldown = (int) (1.2f * fs * (float) (1 << std::min (S.failedRetrains, 4))); } }   // backoff: 1.2, 2.4, 4.8, 9.6, 19 s
        if (S.dropRemain > 0) S.dropRemain -= blk;
        if (S.holdRemain > 0) S.holdRemain -= blk;
        if (S.cooldown > 0) S.cooldown -= blk;
        if (p.autoRetrain && S.state == kOnline && S.cooldown <= 0 && modemOn)
        {
            const float need = 8.0f + 3.2f * (float) orderBits (p.order);
            // retrain only on a line that is degraded but recoverable; a dead line (far below the threshold) never connects, so no retrain loop
            // retrain only when the line itself is failing (same margin for every engine)
            // like a real modem on a poor line: each retrain that does not fix it doubles the wait before the next one (no endless handshake loop);
            // the count resets once the line is good again
            if (S.snrDb + 20.0f < need && S.snrDb + 20.0f > need - 14.0f) { S.lostRemain = (int) (0.12f * fs); S.cooldown = (int) (0.5f * fs); ++S.failedRetrains; }
            else if (S.snrDb + 20.0f >= need) S.failedRetrains = 0;
        }
        // random line failures when not synced
        if (!p.sync)
        {
            // the original never drops out at the default settings down to 10 %: random failures only on an almost dead line
            const float dead = clampf ((0.15f - p.connection) / 0.15f, 0.0f, 1.0f);
            const float rate = dead * dead * 2.5f * p.chance;
            if (S.rng.uni() < rate * dt) triggerAction (p, 0.25f);
        }
        S.state = (S.lostRemain > 0) ? kLost : (S.retrainRemain > 0 ? kRetrain : kOnline);
        tele.state.store (S.state);
        tele.retrainProgress.store (S.state == kRetrain ? 1.0f - (float) S.retrainRemain / (float) std::max (1, S.retrainTotal) : (S.state == kOnline ? 1.0f : 0.0f));
        if (S.state == kRetrain)
        {   // like the original during training: SNR collapses (about -2 dB) and climbs back as the equaliser converges, EVM ~10 %
            const float pr = 1.0f - (float) S.retrainRemain / (float) std::max (1, S.retrainTotal);
            tele.snr.store (-2.0f + 9.0f * pr); tele.evm.store (0.11f - 0.01f * pr);
        }
        else tele.snr.store (tele.snr.load() + 0.2f * (measuredSnr - tele.snr.load()));
        tele.baud.store (S.baudHz); tele.modOrder.store (p.order);

        // measured BER/EVM telemetry
        {
            uint64_t bt = 0, bf = 0;
            for (int c = 0; c < 2; ++c) { bt += chan[c].em.bitsTotal - lastBits[c]; bf += chan[c].em.bitsFlipped - lastFlips[c]; lastBits[c] = chan[c].em.bitsTotal; lastFlips[c] = chan[c].em.bitsFlipped; }
            berWindowBits = berWindowBits * 0.995f + (float) bt; berWindowErr = berWindowErr * 0.995f + (float) bf;
            const float berMeasured = (berWindowBits > 100.0f ? berWindowErr / berWindowBits : 0.0f) + (rawBits ? 0.0f : berLine * (1.0f - pCorr));
            // shown BER: on a modem, the raw line BER at this SNR (like the original's readout); the audio itself is calibrated separately
            float berShown = berMeasured;
            if (modemOn)
            {   // raw line BER of the shown constellation at the shown SNR (the original reads ~2.4E-3 at 24 dB on the 128-point cross)
                const int L = std::max (2, S.dispL), cn = S.dispCorner;
                const float M = S.dispKind == 1 ? 8.0f : S.dispKind == 2 ? 4.0f : S.dispKind == 3 ? 2.0f : (float) (L * L - 4 * cn * cn);
                const float snrLin = std::pow (10.0f, tele.snr.load() * 0.1f), bitsPer = std::max (1.0f, std::log2 (M));
                berShown = std::max (berMeasured, clampf ((4.0f / bitsPer) * (1.0f - 1.0f / std::sqrt (M)) * qfunc (std::sqrt (3.0f * snrLin / (M - 1.0f))), 0.0f, 0.5f));
            }
            // like the original (seen on its videos): the readout jumps up at once but recovers slowly, about 1.3 decades per second (back to CLEAN ~4.5 s after the line recovers), so
            // after the line comes back the status steps down BAD LINE -> DEGRADED -> NOISY -> GOOD -> CLEAN on its own (no retrain needed)
            if (berShown >= berSmooth) berSmooth = berShown;
            else berSmooth = std::max (berShown, berSmooth * std::pow (10.0f, -1.3f * dt));
            if (berSmooth < 1.0e-9f) berSmooth = 0.0f;
            tele.ber.store (berSmooth);
            if (bf > 0) errFlashCtr = (int) (0.09f * fs / blockSamples);
            else if (errFlashCtr > 0) --errFlashCtr;
            tele.errFlash.store (errFlashCtr);
        }
        // segment timeline
        segCounter += blk; if (bf_any()) segErr = 1;
        if (segCounter >= (int) (0.02f * fs))
        {
            segCounter = 0;
            const int w = tele.segW.load();
            // 0 = packet carried audio, 1 = errors, 2 = line lost / dropped, 3 = idle (nothing to send: silence)
            tele.seg[w] = (uint8_t) (S.state != kOnline || p.drop ? 2 : (segErr ? 1 : (segPeak < 1.0e-3f ? 3 : 0)));
            tele.segLvl[w] = (uint8_t) clampf ((20.0f * std::log10 (segPeak + 1.0e-6f) + 60.0f) / 60.0f * 255.0f, 0.0f, 255.0f);
            tele.segW.store ((w + 1) % Telemetry::kSeg); segErr = 0; segPeak = 0.0f;
        }
        // LEDs
        int leds = 0;
        const bool online = S.state == kOnline && !p.drop;
        if (S.state == kRetrain) leds |= 1;                  // HS
        if (online) leds |= 2 | 4;                           // AA CD
        if (S.state != kLost) leds |= 8;                     // OH
        if (online && tele.inDb.load() > -50.0f) leds |= 16; // RD
        if (online && tele.outDb.load() > -50.0f) leds |= 32;// SD
        leds |= 64;                                           // TR
        if (online && p.correction) leds |= 128;             // EC
        leds |= 256;                                          // MR
        tele.leds.store (leds);
        if (online) { onlineAccum += (uint32_t) blk; if (onlineAccum >= (uint32_t) fs) { onlineAccum -= (uint32_t) fs; tele.onlineSeconds.store (tele.onlineSeconds.load() + 1); } }
        else if (S.state == kLost) tele.onlineSeconds.store (0);
    }
    float measuredSnr = 40.0f;
    bool bf_any() { return errFlashCtr > 0; }

    void startRetrain (const Params& p)
    {
        Shared& S = shared;
        const float speedFactor = 0.75f + 0.5f * clampf (p.speed / 56000.0f, 0.0f, 1.0f);
        const float secs = clampf (0.97f * speedFactor / clampf (p.eqAdapt, 0.25f, 4.0f), 0.3f, 4.0f);   // the original's retrain lasts ~0.85 s
        S.retrainTotal = std::max (1, (int) (secs * fs)); S.retrainRemain = S.retrainTotal; S.lostRemain = 0; echoConv = 0.0f;
        tele.retrains.store (tele.retrains.load() + 1);
        tele.onlineSeconds.store (0); onlineAccum = 0;
        for (auto& ch : chan) ch.em.rng.s ^= 0x5A5A5A5u;
    }

    void triggerAction (const Params& p, float lenSecs)
    {
        Shared& S = shared;
        switch (p.action)
        {
            case kActDrop:    S.dropRemain = std::max (S.dropRemain, (int) (std::max (0.03f, lenSecs) * fs)); break;
            case kActHold:    S.holdRemain = (int) (std::max (0.05f, lenSecs) * fs); S.holdShort = false; S.grainRequest = true; break;
            case kActRetrain: startRetrain (p); break;
            case kActStutter: S.holdRemain = (int) (std::max (0.05f, lenSecs) * fs); S.holdShort = true; S.grainRequest = true; break;
            default: break;
        }
    }

    void clockStep (const Params& p, const HostInfo& host, float bpm, int sampleInBlock)
    {
        Shared& S = shared;
        const double beatsPerSample = (double) bpm / 60.0 / (double) fs;
        double pos;
        if (host.hasPpq && host.playing) pos = host.ppq + (double) sampleInBlock * beatsPerSample;
        else { S.internalPpq += beatsPerSample; pos = S.internalPpq; }
        if (!p.sync) return;
        const double beatsPerDiv = 4.0 / std::pow (2.0, (double) std::max (0, std::min (5, p.syncDiv)));
        const long long step = (long long) std::floor (pos / beatsPerDiv);
        if (step != S.lastStep)
        {
            if (S.lastStep != -1 && S.rng.uni() < p.chance) triggerAction (p, (float) (beatsPerDiv * 60.0 / bpm * 0.5));
            S.lastStep = step;
        }
    }

    //--------------------------------------------------------------------------
    float handshakeSample (const Params& p)
    {
        // Retrain sound measured on the original (screen recording of a manual RETRAIN): about 0.85 s in all
        //  - 0.17 s line probe: a 600 Hz tone with odd harmonics (600 / 1800 / 3000 / 4200 / 5400 Hz at 0 / -13 / -6 / -21 / -29 dB), ~ -24 dBFS
        //  - then training (scrambled data = band-limited noise): 300..6000 Hz at ~ -26 dBFS for 0.1 s, then 300..3400 Hz at ~ -30 dBFS
        Shared& S = shared;
        if (S.state != kRetrain || !p.sound) return 0.0f;
        const float tsec = (float) (S.retrainTotal - S.retrainRemain) / fs, total = (float) S.retrainTotal / fs;
        float s = 0.0f;
        if (tsec < 0.17f)
        {
            S.hsPhase += kTwoPi * 600.0f / fs; if (S.hsPhase > kTwoPi) S.hsPhase -= kTwoPi;
            const float ph = S.hsPhase, ramp = std::min (1.0f, std::min (tsec, 0.17f - tsec) / 0.005f);
            s = 0.089f * ramp * (std::sin (ph) + 0.22f * std::sin (3.0f * ph) + 0.5f * std::sin (5.0f * ph) + 0.09f * std::sin (7.0f * ph) + 0.035f * std::sin (9.0f * ph));
        }
        else
        {
            const float n = hsHp2.tick (hsHp1.tick (S.rng.gauss()));
            const float tt = tsec - 0.17f, fade = std::min (1.0f, (total - tsec) / 0.03f);
            const float wide = hsLpW2.tick (hsLpW1.tick (n)), narrow = hsLp2.tick (hsLp1.tick (n));
            const float x = tt < 0.1f ? 0.10f * wide : 0.083f * narrow;
            s = x * std::max (0.0f, fade);
        }
        return s;
    }
    int hsLastDpsk = -1;
    Biquad hsHp1, hsHp2, hsLp1, hsLp2, hsLpW1, hsLpW2;

    //--------------------------------------------------------------------------
    float processChannel (Channel& ch, int ci, float x, const Params& p, float hs, float& dryOut)
    {
        Shared& S = shared;
        // ---------- dry/clean path (delayed to match wet latency)
        ch.dry.push (x);
        const float dryD = ch.dry.read (std::max (0.0f, dryDelay));
        dryOut = dryD;

        // ---------- band split
        float proc = x, cleanPart = 0.0f;
        if (bandActive)
        {
            const float lowC = effLo > 26.0f ? ch.lpLo.tick (x) : 0.0f;
            const float hiLp = effHi < 19000.0f ? ch.lpHi.tick (x) : x;
            cleanPart = lowC + (x - hiLp);
            proc = x - cleanPart;
        }
        ch.clean.push (cleanPart);

        // ---------- transmit: anti-alias + decimate to codec rate
        const float xf = (fc < fs * 0.92f) ? ch.aa.tick (proc) : proc;
        const float prev = ch.prevIn; ch.prevIn = xf;
        float P = ch.txPhase + txStep;
        float te = (1.0f - ch.txPhase) / std::max (txStep, 1.0e-6f);
        int guard = 0;
        while (P >= 1.0f && guard++ < 8)
        {
            const float v = prev + (xf - prev) * clampf (te, 0.0f, 1.0f);
            const float y = codecStage (ch, ci, v, p);
            if (ch.slipDup < 0) { ++ch.slipDup; }                                   // timing error: sample dropped
            else
            {
                int copies = 1; if (ch.slipDup > 0) { copies += std::min (ch.slipDup, 64); ch.slipDup = 0; }   // timing error: sample repeated
                for (int cpy = 0; cpy < copies && ch.fifoCount < 8190; ++cpy) { ch.fifo[(size_t) ch.fifoW] = y; ch.fifoW = (ch.fifoW + 1) & 8191; ++ch.fifoCount; }
            }
            P -= 1.0f; te += 1.0f / std::max (txStep, 1.0e-6f);
        }
        ch.txPhase = P;

        // ---------- receive at nominal clock (slips happen when clocks disagree)
        ch.rxPhase += rxStep;
        while (ch.rxPhase >= 1.0f)
        {
            ch.rxPhase -= 1.0f;
            ch.prevY = ch.curY;
            if (ch.fifoCount > fifoLimit) { ch.fifoR = (ch.fifoR + 1) & 8191; --ch.fifoCount; if (ci == 0) tele.slips.fetch_add (1, std::memory_order_relaxed); }   // overflow: a sample is skipped
            if (ch.fifoCount > 0) { ch.lastPop = ch.fifo[(size_t) ch.fifoR]; ch.fifoR = (ch.fifoR + 1) & 8191; --ch.fifoCount; }
            else if (ci == 0) tele.slips.fetch_add (1, std::memory_order_relaxed);                                                                                 // underrun: a sample is repeated
            if (fc < fs * 0.92f)
            {   // the linear interpolator below has a sinc^2 (f / fc) response (-4 dB at 0.375 fc): this 7-tap FIR undoes it to 0.45 fc (+-0.25 dB),
                // so the engines stay flat up to their band edge as on the original
                for (int k = 6; k > 0; --k) ch.rxHist[k] = ch.rxHist[k - 1];
                ch.rxHist[0] = ch.lastPop;
                ch.curY = 1.3714547f * ch.rxHist[3] - 0.2438569f * (ch.rxHist[2] + ch.rxHist[4]) + 0.0818522f * (ch.rxHist[1] + ch.rxHist[5]) - 0.0342513f * (ch.rxHist[0] + ch.rxHist[6]);
            }
            else ch.curY = ch.lastPop;
        }
        float y = ch.prevY + (ch.curY - ch.prevY) * ch.rxPhase;
        if (fc < fs * 0.92f) y = ch.reconFir.tick (y);
        // constellation stage: audio-rate, full host bandwidth, after the engine's band edge (its harmonics extend above the modem band, as on the original)
        if (modemOn && qamStage) y = modemTick (ch, ci, y, p, fs, true);

        // ---------- wet = received + untouched band, then concealment / hold
        const float cleanD = ch.clean.read (std::max (0.0f, dryDelay));   // band that LOW KEEP / BAND leave untouched
        float wet = y;
        ch.wetHist.push (wet);
        wet = concealAndHold (ch, ci, wet, p);
        wet *= S.gainNow;
        if (std::fabs (S.specGainDb) > 0.25f) wet = ch.spec.tick (wet);
        wet += hs;

        // punch: let dry transients through
        if (effPunch > 0.001f)
        {
            const float a = std::fabs (x);
            ch.punchFast += 0.25f * (a - ch.punchFast); ch.punchSlow += 0.003f * (a - ch.punchSlow);
            const float g = clampf ((ch.punchFast - ch.punchSlow * 1.2f) / (ch.punchSlow + 0.02f), 0.0f, 1.0f) * effPunch;
            wet = wet * (1.0f - g) + dryD * g;
        }

        // ---------- user filters
        if (p.loCut > 21.0f) wet = ch.locutF.tick (wet);
        if (p.hiCut < 19900.0f) wet = ch.hicutF.tick (wet);
        if (p.phone) wet = ch.phoneLp.tick (ch.phoneHp.tick (wet));

        wet += cleanD;

        // ---------- monitor (listen to what the line took away)
        if (p.monitor > 0.001f) wet = wet * (1.0f - p.monitor) + (dryD - wet) * p.monitor * 1.0f;

        // ---------- vapor voicing
        if (vaporOn) wet = vapor (ch, ci, wet);
        return sanitize (wet);
    }

    float vapor (Channel& ch, int ci, float x)
    {
        // Tape-style vaporwave voicing: slow wow + flutter (vibrato), dark low-passed tone, warm saturation, dark feedback echo
        const float v = vaporCh;
        const float t = (float) (vaporT += 1.0 / fs);
        const float wow = std::sin (kTwoPi * ((ci ? 0.37f : 0.29f) * t + (ci ? 0.25f : 0.0f)));
        const float flut = std::sin (kTwoPi * (ci ? 5.9f : 5.3f) * t);
        const float dly = (0.012f + (0.0055f * wow + 0.0007f * flut) * v) * fs;
        ch.chorus.push (x);
        const float d = ch.chorus.read (dly);
        float y = x * (1.0f - 0.55f * v) + d * (0.55f * v);
        y = ch.vaporLp.tick (y);
        y += 0.22f * v * ch.toneLp2.lp (y);                    // low-end warmth
        const float drive = 1.0f + 1.3f * v;
        y = std::tanh (y * drive) / std::tanh (drive);
        const float ed = (ci ? 0.41f : 0.34f) * fs;
        const float e = ch.dubEcho.read (ed);
        ch.dubEcho.push (y + ch.echoLp.lp (e) * 0.45f);
        return y + e * 0.38f * v;
    }
    double vaporT = 0;

    //--------------------------------------------------------------------------
    float concealAndHold (Channel& ch, int ci, float wet, const Params& p)
    {
        Shared& S = shared;
        const bool lost = S.lostRemain > 0 || S.retrainRemain > 0 || S.dropRemain > 0 || p.drop;
        const bool holdOn = (S.holdRemain > 0 || p.hold) && !lost;
        const float stepG = 1.0f / (0.004f * fs);
        const float tgtLive = (lost || holdOn) ? 0.0f : 1.0f;
        const bool wasLive = ch.wetGain > 0.98f;
        if (!lost && !holdOn) ch.wetGain = std::min (1.0f, ch.wetGain + stepG); else ch.wetGain = std::max (0.0f, ch.wetGain - stepG);
        (void) tgtLive;
        // capture a grain when leaving live state
        const bool entering = (lost || holdOn) && wasLive && ch.grainLen == 0;
        const bool restartHold = holdOn && S.grainRequest;
        // HOLD LINE loop length from FREEZE (30 ms .. 1 s), read again at every pass so the knob acts live while holding
        const float holdLen = 0.03f * std::pow (33.33f, clampf (p.freeze, 0.0f, 1.0f)) * fs;
        const bool shortHold = S.holdShort && S.holdRemain > 0 && !p.hold;   // automatic stutter: fixed 30 ms grain
        if (entering || restartHold)
        {
            if (holdOn && !shortHold) captureGrain (ch, (int) ch.grain.size() - 1, (int) holdLen, true);   // keep the last second, loop its tail
            else { const int len = (int) ((holdOn ? 0.03f : 0.045f) * fs); captureGrain (ch, len, len, false); }
            if (ci == 1 && restartHold) S.grainRequest = false;
            ch.concealAmp = 1.0f;
        }
        if (!lost && !holdOn && ch.wetGain >= 1.0f) { ch.grainLen = 0; }
        float conc = 0.0f;
        if (ch.grainLen > 0 && ch.wetGain < 1.0f)
        {
            // the loop is always the most recent part of the capture ([grainStart, grainLen)); its end cross-fades into its start
            if (ch.grainFollow && holdOn && !shortHold && ch.jumpLeft == 0 && ch.grainPos < ch.grainTail
                && std::abs ((int) holdLen - ch.grainLoop) > std::max (16, ch.grainLoop / 100))
            {   // FREEZE moved while holding: apply it now (not only at the next pass); if the play position falls outside the new loop, jump to its start with a 4 ms cross-fade
                ch.grainLoop = (int) holdLen;
                const int newStart = ch.grainLen - std::max (32, std::min (ch.grainLen, ch.grainLoop));
                if (ch.grainPos < newStart) { ch.jumpSrc = ch.grainPos; ch.jumpLeft = std::max (8, (int) (0.004f * fs)); ch.grainPos = newStart; }
                setGrainLoop (ch);
            }
            float s = ch.grain[(size_t) ch.grainPos];
            if (ch.jumpLeft > 0)
            {
                const float g = (float) ch.jumpLeft / (float) std::max (8, (int) (0.004f * fs));
                s = s * (1.0f - g) + ch.grain[(size_t) std::min (ch.grainLen - 1, ch.jumpSrc)] * g;
                ++ch.jumpSrc; --ch.jumpLeft;
            }
            if (ch.grainPos >= ch.grainTail)
            {
                const int xf = std::max (1, ch.grainLen - ch.grainTail), k = ch.grainPos - ch.grainTail;
                const float t = (float) k / (float) xf;
                s = s * (1.0f - t) + ch.grain[(size_t) std::min (ch.grainLen - 1, ch.grainStart + k)] * t;
            }
            if (++ch.grainPos >= ch.grainLen)
            {
                ch.grainPos = std::min (ch.grainLen - 1, ch.grainStart + (ch.grainLen - ch.grainTail));   // continue after the faded-in start
                setGrainLoop (ch);
            }
            int mode = p.conceal;
            if (holdOn) mode = kConcRepeat;
            if (mode == kConcAuto) mode = kConcExtrap;
            if (mode == kConcMute) s = 0.0f;
            else if (mode == kConcExtrap) { ch.concealAmp *= (1.0f - 1.0f / (0.25f * fs)); s *= ch.concealAmp; }
            conc = s;
        }
        else if (ch.wetGain < 1.0f && p.conceal == kConcMute) conc = 0.0f;
        return wet * ch.wetGain + conc * (1.0f - ch.wetGain);
    }

    void captureGrain (Channel& ch, int len, int loop, bool follow)
    {
        len = std::max (32, std::min ((int) ch.grain.size() - 1, len));
        for (int i = 0; i < len; ++i) ch.grain[(size_t) i] = ch.wetHist.readInt (len - 1 - i);
        ch.grainLen = len; ch.grainLoop = loop; ch.grainFollow = follow; ch.jumpLeft = 0;
        ch.grainPos = len - std::max (32, std::min (len, loop));   // play from the start of the loop
        setGrainLoop (ch);
    }

    // loop = the last grainLoop samples of the capture; cross-fade over 1/6 of it (never starting behind the play position)
    static void setGrainLoop (Channel& ch)
    {
        const int L = std::max (32, std::min (ch.grainLen, ch.grainLoop));
        ch.grainStart = ch.grainLen - L;
        ch.grainTail = std::max (std::min (ch.grainPos, ch.grainLen - 1), ch.grainLen - std::max (8, L / 6));
    }

    //--------------------------------------------------------------------------
    // everything that happens at codec rate
    float codecStage (Channel& ch, int ci, float v, const Params& p)
    {
        Shared& S = shared;
        float y = v;
        float pcmNoise = 0.0f;
        if (engine == kV90 && v90Amt > 0.0f)
        {   // V.90 downstream: the server sends a sparse subset of the mu-law codes and shapes the spectrum, so the quantisation
            // error is coarse, follows the signal level and sits in the upper band (2.5..6.7 kHz, peak near 5 kHz) - measured on the original
            const float a = clampf (std::fabs (v), 0.0f, 1.0f), c = std::log1p (255.0f * a) / std::log (256.0f);
            const float qc = (std::floor (c * v90Levels) + 0.5f) / v90Levels;
            const float e = (v < 0.0f ? -1.0f : 1.0f) * (std::expm1 (qc * std::log (256.0f)) / 255.0f) - v;
            pcmNoise = ch.v90Bp.tick (ch.v90Hp.tick (e)) * v90Amt;
        }
        for (int d = 0; d < dubs; ++d)
        {
            if (d > 0) { const float prevIn = ch.dubPrev[d]; ch.dubPrev[d] = y; y = 0.62f * y + 0.38f * prevIn; y *= 0.985f; }   // misaligned re-encode: fractional offset + slight loss
            y = ch.codecs[codecId][d]->tick (y, ch.em);
        }
        y += pcmNoise;
        // TAPE runs hotter into saturation as the connection drops (measured: louder, more upper harmonics on loud passages only)
        if (engine == kTape && tapeDrive > 1.001f) y = std::tanh (y * tapeDrive * 1.5f) * (1.0f / 1.5f);   // + measured tilt (mids ~2 dB up vs the low end)
        if (modemOn && !qamStage) y = modemTick (ch, ci, y, p, fc, false);   // line noise only (stays inside the engine band)
        else if (!modemOn && ci == 0) (void) modemTick (ch, ci, y, p, fc, false);   // no modem: the I/Q view and SNR / EVM readouts still follow the audio (display only, sound untouched)
        y = lineTick (ch, ci, y, p);
        // overloads saturate here, at the codec rate, so their products stay inside the engine band (the output clipper would spray them up to 24 kHz)
        return 0.78f * softClip (y * (1.0f / 0.78f));
    }

    float modemTick (Channel& ch, int ci, float x, const Params& p, float rate, bool host)
    {
        // Measured on the original's demo renders: modem engines keep the whole band (flat to the Nyquist of the engine), so the audio path is NOT
        // sampled and low-passed at the symbol rate. The constellation stage works on the analytic signal (I/Q): at every symbol instant the received
        // point is compared with the grid (plus line noise) and the resulting error vector is held until the next symbol and added to the audio.
        Shared& S = shared;
        ModemRx& m = host ? ch.modemHost : ch.modem;
        float I, Q; if (host) m.hil.tick (x, I, Q); else m.hilS.tick (x, I, Q);
        const float mag = std::sqrt (I * I + Q * Q);
        const float rel = std::exp (-1.0f / (0.09f * rate));
        m.env = mag > m.env ? m.env + 0.25f * (mag - m.env) : m.env * rel;
        const float scale = std::max (m.env, 0.012f) * 1.08f;
        m.symPhase += S.baudHz / rate;
        if (m.symPhase >= 1.0f)
        {
            m.symPhase -= 1.0f;
            const float zi = clampf (I / scale, -1.2f, 1.2f), zq = clampf (Q / scale, -1.2f, 1.2f);
            const float varAxis = S.psk ? 0.30f : ((float) S.levels + 1.0f) / (3.0f * (float) (S.levels - 1));
            const float sigma = std::sqrt (varAxis) * std::pow (10.0f, -S.audSnrDb / 20.0f);
            const float ni = zi + sigma * m.rng.gauss(), nq = zq + sigma * m.rng.gauss();
            const DecisionPoint tx = decide (zi, zq, S.levels, S.psk), rx = decide (ni, nq, S.levels, S.psk);
            ++m.symbols; if (tx.ki != rx.ki || tx.kq != rx.kq) ++m.symErrors;
            const float ei = ni - zi, eq = nq - zq;   // channel noise only (the audio itself is not on the grid)
            // EVM against the constellation's own power (like a modem measuring its carrier): it depends on the line, not on the music,
            // so silence or quiet passages do not read as a noisy line
            m.evmErr += 0.02f * ((ei * ei + eq * eq) - m.evmErr);
            m.evmRef = 2.0f * varAxis;
            const float outI = ni * (1.0f - S.snap) + rx.i * S.snap, outQ = nq * (1.0f - S.snap) + rx.q * S.snap;
            m.heldI = (outI - zi) * scale; m.heldQ = (outQ - zq) * scale;   // error vector, held until the next symbol
            if (ci == 0 && host == qamStage)
            {
                const float evm = std::sqrt (m.evmErr / std::max (m.evmRef, 1.0e-4f));
                measuredSnr = clampf (-20.0f * std::log10 (std::max (evm, 1.0e-4f)), 0.0f, 60.0f);
                if (S.state != kRetrain) tele.evm.store (evm);
                const int w = tele.constW.load (std::memory_order_relaxed);
                // display like the original: the decided grid point plus the channel noise (symbols sit on the lattice on a clean line and
                // spread as it degrades); the raw cloud only while retraining
                const bool training = S.state == kRetrain;
                // a modem carries scrambled data: the shown symbols cover the whole lattice evenly (as on the original), with this line's noise
                float gI = 0.0f, gQ = 0.0f;
                const uint32_t rr = m.rng.next();
                if (S.dispKind == 1) { const float ang = (float) (rr % 8u) * (kPi / 4.0f); gI = 0.9f * std::cos (ang); gQ = 0.9f * std::sin (ang); }
                else if (S.dispKind == 2) { const float ang = kPi * 0.25f + (float) (rr % 4u) * (kPi * 0.5f); gI = 0.9f * std::cos (ang); gQ = 0.9f * std::sin (ang); }
                else if (S.dispKind == 3) { gI = (rr & 1u) ? 0.7f : -0.7f; gQ = 0.0f; }
                else
                {
                    const int L = std::max (2, S.dispL), cn = S.dispCorner; int a, b2; uint32_t r2 = rr;
                    do { a = (int) (r2 % (uint32_t) L); b2 = (int) ((r2 / (uint32_t) L) % (uint32_t) L); r2 = m.rng.next(); }
                    while (cn > 0 && (a < cn || a >= L - cn) && (b2 < cn || b2 >= L - cn));
                    gI = (float) a * 2.0f / (float) (L - 1) - 1.0f; gQ = (float) b2 * 2.0f / (float) (L - 1) - 1.0f;
                }
                // the shown cloud spreads with the line noise, enlarged so that it still reads on the dense 16 x 16 lattice (lattice spacing 0.13):
                // clean = sharp points, ~15 dB = a few cells, ~8 dB and below = the whole disc; wrapped inside the disc so nothing piles up on a border
                float dI = gI + ei * 3.2f, dQ = gQ + eq * 3.2f;
                if (training) { dI = ni; dQ = nq; }
                else { const float rr2 = std::sqrt (dI * dI + dQ * dQ), lim = 1.15f; if (rr2 > lim) { const float t = std::fmod (rr2, 2.0f * lim), k = (t < lim ? t : 2.0f * lim - t) / rr2; dI *= k; dQ *= k; } }   // beyond the disc: mirrored back in (a filled cloud, not a ring or a hot spot)
                tele.constI[w] = clampf (dI, -1.3f, 1.3f); tele.constQ[w] = clampf (dQ, -1.3f, 1.3f);
                tele.constA[w] = clampf ((20.0f * std::log10 (m.env + 1.0e-6f) + 42.0f) / 36.0f, 0.0f, 1.0f);   // lit by the music
                tele.constW.store ((w + 1) % Telemetry::kConst, std::memory_order_relaxed);
            }
        }
        // at host rate the stepped error vector is smoothed: the original's constellation harmonics fall off steadily above the modem band
        const float rI = I + (host ? m.lpI.tick (m.heldI) : m.heldI), rQ = Q + (host ? m.lpQ.tick (m.heldQ) : m.heldQ);
        m.theta += kTwoPi * S.driftHz / rate; if (m.theta > kPi) m.theta -= kTwoPi; else if (m.theta < -kPi) m.theta += kTwoPi;
        const float ang = m.theta + S.rotateRad;
        if (std::fabs (ang) < 1.0e-5f) return rI;
        return rI * std::cos (ang) - rQ * std::sin (ang);
    }

    float lineTick (Channel& ch, int ci, float x, const Params& p)
    {
        Shared& S = shared;
        float y = x;
        // echo
        ch.echo.push (y);
        if (echoGain > 0.002f)
        {
            const float e = ch.echo.read (echoDelay);
            y += e * echoGain * 0.9f;
            ch.echo.buf[(size_t) ((ch.echo.w - 1) & ch.echo.mask)] += e * echoGain * 0.5f;   // feedback
        }
        // hiss
        if (hissAmt > 1.0e-5f) y += ch.hissHp.hp (S.rng.gauss()) * hissAmt;
        // impulse noise / crackle
        if (impRate > 0.0f)
        {
            if (S.rng.uni() < impRate) ch.click = (0.25f + 0.75f * S.rng.uni()) * (S.rng.uni() < 0.5f ? -1.0f : 1.0f) * impAmp;
            y += ch.click; ch.click *= 0.55f;
        }
        y = mediaTick (ch, ci, y, p);
        // line filter
        // line low edge: linear phase (the music keeps its waveform, as on the original: a minimum-phase 4th-order high-pass turned
        // bass-heavy material upside down against the dry); its latency is fixed per engine, LINE only fades it in
        if (linHpOn) y = ch.lineHpLin.tick (y, lineAmtNow);
        else if (!lineBypass) y = engine == kRadio ? ch.lineHp4.tick (y) : ch.lineHp2.tick (y);   // RADIO: minimum phase like the original (its render is inverted against the dry)
        if (!lineBypass) y = ch.lineLp.tick (y);
        if (engine == kRadio)
        {   // receiver mains hum, measured on the original: 100.0 Hz at about -35 dBFS (+ 200 / 300 Hz at -13 / -21 dB), weaker and drifting as the
            // connection drops (-38 dBFS at 50 %, -45 at 10 %); added after the line filter, like the receiver's own power supply
            const float c = clampf (p.connection, 0.0f, 1.0f), bad = 1.0f - c;
            ch.humDrift += kTwoPi * 0.07f / fc; if (ch.humDrift > kTwoPi) ch.humDrift -= kTwoPi;
            ch.humPhase += kTwoPi * (100.0f + 0.8f * bad * bad * std::sin (ch.humDrift)) / fc; if (ch.humPhase > kTwoPi) ch.humPhase -= kTwoPi;
            y += 0.0178f * std::sqrt (c) * (std::sin (ch.humPhase) + 0.22f * std::sin (2.0f * ch.humPhase) + 0.09f * std::sin (3.0f * ch.humPhase));
        }
        return y;
    }

    float mediaTick (Channel& ch, int ci, float x, const Params& p)
    {
        Shared& S = shared;
        MediaFx& m = ch.media;
        const float bad = 1.0f - clampf (p.connection, 0.0f, 1.0f);
        const float storm = tele.storm.load (std::memory_order_relaxed);
        static const float evtEng[kNumEngines] = { 1, 1, 1, 1, 1, 1, 1, 0.15f, 0.2f, 1, 1, 1, 1 };   // measured: the original's disc / stream glitch less often
        const float rateScale = (bad * bad * 1.6f + storm * 2.0f + p.bitErr * p.bitErr * 2.0f) * evtScale * evtEng[engine] / fc;
        float y = x;
        switch (engine)
        {
            case kTape:
            {   // oxide dropouts
                if (m.eventRemain <= 0 && m.rng.uni() < rateScale * 0.6f) m.eventRemain = (int) ((0.02f + 0.07f * m.rng.uni()) * fc);
                const float tg = m.eventRemain > 0 ? 0.12f : 1.0f;
                if (m.eventRemain > 0) --m.eventRemain;
                m.gain += (tg - m.gain) * 0.01f;
                y = x * m.gain; m.lp += 0.35f * (y - m.lp); y = lerpf (y, m.lp, 1.0f - m.gain);
                y += ch.hissHp.hp (m.rng.gauss()) * 0.004f * (0.3f + bad);
                break;
            }
            case kDisc:
            {   // stuck loops (skips)
                if (m.eventRemain <= 0 && m.rng.uni() < rateScale * 0.45f)
                { m.loopLen = (int) ((0.012f + 0.09f * m.rng.uni()) * fc); m.repeats = 2 + (int) (m.rng.uni() * 6.0f); m.eventRemain = m.loopLen * m.repeats; m.loopPos = 0; }
                if (m.eventRemain > 0)
                {
                    --m.eventRemain;
                    y = m.ring.readInt (std::max (0, m.loopLen - 1));   // output is fed back => stuck loop
                    ++m.loopPos;
                }
                break;
            }
            case kStream:
            {   // buffering: freeze or lose packets
                if (m.eventRemain <= 0 && m.rng.uni() < rateScale * 0.5f)
                { m.mode = m.rng.uni() < 0.55f ? 0 : 1; m.loopLen = (int) (0.02f * fc); m.eventRemain = (int) ((m.mode == 0 ? 0.2f + 0.7f * m.rng.uni() : 0.02f + 0.06f * m.rng.uni()) * fc); m.loopPos = 0; }
                if (m.eventRemain > 0)
                {
                    --m.eventRemain;
                    if (m.mode == 0) y = m.ring.readInt (std::max (0, m.loopLen - 1)) * 0.96f; else y = 0.0f;
                }
                break;
            }
            case kCell:
            {   // TDMA buzz + dropped bursts
                m.buzz += kTwoPi * 217.0f / fc; if (m.buzz > kTwoPi) m.buzz -= kTwoPi;
                y += std::sin (m.buzz) * 0.004f * (0.2f + bad * 2.0f) * (std::sin (m.buzz * 0.25f) > 0 ? 1.0f : 0.0f);
                if (m.eventRemain <= 0 && m.rng.uni() < rateScale * 0.7f) m.eventRemain = (int) (0.02f * fc * (1.0f + std::floor (m.rng.uni() * 3.0f)));
                if (m.eventRemain > 0) { --m.eventRemain; y *= 0.0f; }
                break;
            }
            case kRadio:
            {   // fading + heterodyne whistle + static
                m.fadePhase += kTwoPi * (0.3f + 3.0f * storm) / fc;
                const float fade = 1.0f - (0.8f * bad + 0.5f * storm) * (0.5f + 0.5f * std::sin (m.fadePhase + 2.0f * std::sin (m.fadePhase * 0.31f)));
                y = x * clampf (fade, 0.05f, 1.0f);
                m.buzz += kTwoPi * (1180.0f + 120.0f * std::sin (m.fadePhase * 0.2f)) / fc; if (m.buzz > kTwoPi) m.buzz -= kTwoPi;
                y += std::sin (m.buzz) * 0.01f * (bad + storm);
                break;
            }
            default: break;
        }
        m.ring.push (y);
        return y;
    }
};
} // namespace natcom
