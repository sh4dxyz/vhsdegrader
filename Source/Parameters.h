// NATCOM Data Degrader - parameter definitions
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/Engine.h"

namespace ids
{
#define NATCOM_ID(name, str) static const juce::String name { str };
NATCOM_ID (bypass, "bypass") NATCOM_ID (drop, "drop") NATCOM_ID (hold, "hold")
NATCOM_ID (noise, "noise") NATCOM_ID (biterr, "biterr") NATCOM_ID (snap, "snap") NATCOM_ID (baud, "baud") NATCOM_ID (rotate, "rotate")
NATCOM_ID (order, "order") NATCOM_ID (connection, "connection") NATCOM_ID (mix, "mix")
NATCOM_ID (source, "source") NATCOM_ID (lowkeep, "lowkeep") NATCOM_ID (punch, "punch") NATCOM_ID (band, "band") NATCOM_ID (lohz, "lohz") NATCOM_ID (hihz, "hihz")
NATCOM_ID (engine, "engine") NATCOM_ID (speed, "speed") NATCOM_ID (model, "model") NATCOM_ID (qamany, "qamany")
NATCOM_ID (sync, "sync") NATCOM_ID (syncdiv, "syncdiv") NATCOM_ID (chance, "chance") NATCOM_ID (action, "action") NATCOM_ID (autoretrain, "autoretrain")
NATCOM_ID (sound, "sound") NATCOM_ID (retrain, "retrain")
NATCOM_ID (hiss, "hiss") NATCOM_ID (impulse, "impulse") NATCOM_ID (echo, "echo") NATCOM_ID (echocxl, "echocxl") NATCOM_ID (drift, "drift") NATCOM_ID (jitter, "jitter")
NATCOM_ID (clockppm, "clockppm") NATCOM_ID (line, "line") NATCOM_ID (eqadapt, "eqadapt") NATCOM_ID (monitor, "monitor") NATCOM_ID (weather, "weather") NATCOM_ID (wxspeed, "wxspeed")
NATCOM_ID (ingain, "ingain") NATCOM_ID (outgain, "outgain") NATCOM_ID (conceal, "conceal") NATCOM_ID (freeze, "freeze") NATCOM_ID (dubs, "dubs")
NATCOM_ID (tone, "tone") NATCOM_ID (width, "width")
NATCOM_ID (codec, "codec") NATCOM_ID (adpcm, "adpcm") NATCOM_ID (correction, "correction") NATCOM_ID (locut, "locut") NATCOM_ID (hicut, "hicut")
NATCOM_ID (phone, "phone") NATCOM_ID (corrupt, "corrupt")
#undef NATCOM_ID
} // namespace ids

namespace choices
{
inline const juce::StringArray source   { "VOCAL", "DRUMS", "BASS", "SYNTH", "GUITAR", "MIX" };
inline const juce::StringArray band     { "FULL", "HIGHS", "MIDS", "LOWS" };
inline const juce::StringArray engine   { "BELL103", "V.22BIS", "V.32BIS", "V.34", "V.90", "FAX", "TAPE", "DISC", "STREAM", "CELL", "RADIO", "DIRECT", "QAM" };
inline const juce::StringArray order    { "4", "8PSK", "16", "32", "64", "256" };
inline const juce::StringArray syncdiv  { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" };
inline const juce::StringArray action   { "DROP", "HOLD", "RETRAIN", "STUTTER" };
inline const juce::StringArray sound    { "AUTO", "OFF" };
inline const juce::StringArray conceal  { "AUTO", "MUTE", "REPEAT", "EXTRAP" };
inline const juce::StringArray codec    { "AUTO", "LPC-10", "G.726", "CVSD", "SPEAK&SPELL", "SAM", "OKI", "MU-LAW", "SP-1200", "FAX T.4", "RA144", "CD PCM", "GSM", "MP3", "VOIP" };
inline const juce::StringArray adpcm    { "2", "3", "4", "5" };
inline const juce::StringArray corrupt  { "ALL", "PITCH", "GAIN", "SPECTRUM", "TIMING" };
inline const juce::StringArray speed    { "300", "1200", "2400", "4800", "7200", "9600", "12000", "14400", "19200", "24000", "28800", "31200", "33333", "33600", "40000", "46667", "53333" };
inline const float speedValues[] = { 300, 1200, 2400, 4800, 7200, 9600, 12000, 14400, 19200, 24000, 28800, 31200, 33333, 33600, 40000, 46667, 53333 };
// sub-models per engine (the 'MODEL' selector next to SPEED)
inline const juce::StringArray tapeModels   { "ZX", "C64", "KANSAS CITY", "MSX", "TURBO" };
inline const juce::StringArray discModels   { "DISCMAN 1X", "ESP", "CAR", "CD-ROM 4X", "BOOMBOX" };
inline const juce::StringArray streamModels { "14.4", "28.8", "ISDN", "DSL", "LIVE" };
inline const juce::StringArray faxModels    { "V.27TER", "V.29", "V.17" };
inline const juce::StringArray lineModels   { "STD", "ALT", "WIDE", "NARROW", "LOOP" };
inline const juce::StringArray modelsFor (int engine)
{
    switch (engine) { case natcom::kTape: return tapeModels; case natcom::kDisc: return discModels; case natcom::kStream: return streamModels; case natcom::kFax: return faxModels; default: return {}; }
}
} // namespace choices

namespace pdefs
{
using APVTS = juce::AudioProcessorValueTreeState;
using Layout = APVTS::ParameterLayout;

inline juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return juce::NormalisableRange<float> (lo, hi,
        [lo, hi] (float, float, float v) { return lo * std::pow (hi / lo, v); },
        [lo, hi] (float, float, float v) { return std::log (juce::jlimit (lo, hi, v) / lo) / std::log (hi / lo); },
        [lo, hi] (float, float, float v) { return juce::jlimit (lo, hi, v); });
}

inline Layout createLayout()
{
    Layout l;
    auto pid = [] (const juce::String& s) { return juce::ParameterID { s, 1 }; };
    auto pct = [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; };
    auto addF = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def, std::function<juce::String (float, int)> fmt = nullptr)
    {
        juce::AudioParameterFloatAttributes a; if (fmt) a = a.withStringFromValueFunction (fmt);
        l.add (std::make_unique<juce::AudioParameterFloat> (pid (id), name, juce::NormalisableRange<float> (lo, hi), def, a));
    };
    auto addB = [&] (const juce::String& id, const juce::String& name, bool def, bool automatable = true)
    {
        juce::AudioParameterBoolAttributes a; a = a.withAutomatable (automatable);
        l.add (std::make_unique<juce::AudioParameterBool> (pid (id), name, def, a));
    };
    auto addC = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    { l.add (std::make_unique<juce::AudioParameterChoice> (pid (id), name, items, def)); };

    addB (ids::bypass, "Bypass", false); addB (ids::drop, "Drop", false); addB (ids::hold, "Hold Line", false);
    // NOISE / BIT ERR default to 0: the original adds no extra noise or raw bit errors by default (its V.90 render at 50 % is bit-identical to the clean one)
    addF (ids::noise, "Noise", 0, 1, 0.0f, pct); addF (ids::biterr, "Bit Err", 0, 1, 0.0f, pct); addF (ids::snap, "Snap", 0, 1, 0.70f, pct);
    addF (ids::baud, "Baud", 0, 1, 0.5f, pct); addF (ids::rotate, "Rotate", -1, 1, 0.0f);
    addC (ids::order, "Order", choices::order, 4);
    // CONNECTION defaults to 100 % (CLEAN), like the original's comparison
    addF (ids::connection, "Connection", 0, 1, 1.0f, pct); addF (ids::mix, "Mix", 0, 1, 1.0f, pct);

    addC (ids::source, "Source", choices::source, 5);
    addF (ids::lowkeep, "Low Keep", 0, 400, 0, [] (float v, int) { return v < 1.0f ? juce::String ("OFF") : juce::String (juce::roundToInt (v)) + " HZ"; });
    addF (ids::punch, "Punch", 0, 1, 0, pct);
    addC (ids::band, "Band", choices::band, 0);
    l.add (std::make_unique<juce::AudioParameterFloat> (pid (ids::lohz), "Lo Hz", logRange (20.0f, 2000.0f), 20.0f));
    l.add (std::make_unique<juce::AudioParameterFloat> (pid (ids::hihz), "Hi Hz", logRange (2000.0f, 20000.0f), 20000.0f));

    addC (ids::engine, "Engine", choices::engine, natcom::kV32bis);
    addC (ids::speed, "Speed", choices::speed, 7);
    l.add (std::make_unique<juce::AudioParameterInt> (pid (ids::model), "Model", 0, 4, 0));
    addB (ids::qamany, "QAM On Any Engine", false);

    addB (ids::sync, "Sync", false); addC (ids::syncdiv, "Sync Division", choices::syncdiv, 3);
    addF (ids::chance, "Chance", 0, 1, 0.5f, pct); addC (ids::action, "Action", choices::action, 0);
    addB (ids::autoretrain, "Auto Retrain", true); addC (ids::sound, "Sound", choices::sound, 0);
    addB (ids::retrain, "Retrain", false, false);

    addF (ids::hiss, "Hiss", 0, 1, 0, pct); addF (ids::impulse, "Impulse", 0, 1, 0, pct); addF (ids::echo, "Echo", 0, 1, 0, pct);
    addF (ids::echocxl, "Echo Cancel", 0, 1, 1, pct); addF (ids::drift, "Drift Hz", -50, 50, 0, [] (float v, int) { return juce::String (v, 1); });
    addF (ids::jitter, "Jitter", 0, 1, 0, [] (float v, int) { return juce::String (v * 10.0f, 1); });
    addF (ids::clockppm, "Clock PPM", -2000, 2000, 0, [] (float v, int) { return juce::String (juce::roundToInt (v)); });
    addF (ids::line, "Line", 0, 1, 1, pct);
    addF (ids::eqadapt, "EQ Adapt", 0.25f, 4.0f, 1.0f, [] (float v, int) { return juce::String (v, 2) + "x"; });
    addF (ids::monitor, "Monitor", 0, 1, 0, pct); addF (ids::weather, "Weather", 0, 1, 0, pct); addF (ids::wxspeed, "WX Speed", 0, 1, 0.3f, pct);

    addF (ids::ingain, "In Gain", -24, 24, 0, [] (float v, int) { return juce::String (v, 1) + "DB"; });
    addF (ids::outgain, "Out Gain", -24, 24, 0, [] (float v, int) { return juce::String (v, 1) + "DB"; });
    addC (ids::conceal, "Conceal", choices::conceal, 0); addF (ids::freeze, "Freeze", 0, 1, 0.66f, [] (float v, int) { return juce::String (juce::roundToInt (30.0f * std::pow (33.33f, v))) + " MS"; });   // HOLD LINE loop length, 30 ms .. 1 s (~300 ms by default)
    l.add (std::make_unique<juce::AudioParameterInt> (pid (ids::dubs), "Dubs", 1, 4, 1));
    addF (ids::tone, "Tone", -1, 1, 0); addF (ids::width, "Width", 0, 2, 1, [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; });

    addC (ids::codec, "Codec", choices::codec, 0); addC (ids::adpcm, "ADPCM Bits", choices::adpcm, 2); addB (ids::correction, "Correction", true);   // on by default, like the original (its UI shows [X] CORRECTION)
    l.add (std::make_unique<juce::AudioParameterFloat> (pid (ids::locut), "Lo Cut", logRange (20.0f, 2000.0f), 20.0f));
    l.add (std::make_unique<juce::AudioParameterFloat> (pid (ids::hicut), "Hi Cut", logRange (2000.0f, 20000.0f), 20000.0f));
    addB (ids::phone, "Phone", false); addC (ids::corrupt, "Corrupt", choices::corrupt, 0);
    return l;
}

// reads the current APVTS values into the DSP parameter block (lock-free)
struct Reader
{
    explicit Reader (APVTS& a) : apvts (a)
    {
        const juce::String all[] = { ids::bypass, ids::drop, ids::hold, ids::noise, ids::biterr, ids::snap, ids::baud, ids::rotate, ids::order, ids::connection, ids::mix,
            ids::source, ids::lowkeep, ids::punch, ids::band, ids::lohz, ids::hihz, ids::engine, ids::speed, ids::model, ids::qamany, ids::sync, ids::syncdiv, ids::chance,
            ids::action, ids::autoretrain, ids::sound, ids::retrain, ids::hiss, ids::impulse, ids::echo, ids::echocxl, ids::drift, ids::jitter, ids::clockppm, ids::line,
            ids::eqadapt, ids::monitor, ids::weather, ids::wxspeed, ids::ingain, ids::outgain, ids::conceal, ids::freeze, ids::dubs, ids::tone, ids::width,
            ids::codec, ids::adpcm, ids::correction, ids::locut, ids::hicut, ids::phone, ids::corrupt };
        for (auto& s : all) raw[s] = a.getRawParameterValue (s);
    }
    float f (const juce::String& id) const { return raw.at (id)->load(); }
    int i (const juce::String& id) const { return (int) std::lround (raw.at (id)->load()); }
    bool b (const juce::String& id) const { return raw.at (id)->load() > 0.5f; }

    natcom::Params read() const
    {
        natcom::Params p;
        p.bypass = b (ids::bypass); p.drop = b (ids::drop); p.hold = b (ids::hold);
        p.noise = f (ids::noise); p.bitErr = f (ids::biterr); p.snap = f (ids::snap); p.baud = f (ids::baud); p.rotate = f (ids::rotate); p.order = i (ids::order);
        p.connection = f (ids::connection); p.mix = f (ids::mix);
        p.source = i (ids::source); p.lowKeep = f (ids::lowkeep); p.punch = f (ids::punch); p.loHz = f (ids::lohz); p.hiHz = f (ids::hihz);
        p.engine = i (ids::engine);
        p.speed = choices::speedValues[juce::jlimit (0, (int) choices::speed.size() - 1, i (ids::speed))];
        p.model = i (ids::model); p.qamAny = b (ids::qamany);
        p.sync = b (ids::sync); p.syncDiv = i (ids::syncdiv); p.chance = f (ids::chance); p.action = i (ids::action); p.autoRetrain = b (ids::autoretrain);
        p.sound = i (ids::sound) == 0; p.retrain = b (ids::retrain);
        p.hiss = f (ids::hiss); p.impulse = f (ids::impulse); p.echo = f (ids::echo); p.echoCxl = f (ids::echocxl); p.drift = f (ids::drift); p.jitter = f (ids::jitter);
        p.clockPpm = f (ids::clockppm); p.line = f (ids::line); p.eqAdapt = f (ids::eqadapt); p.monitor = f (ids::monitor); p.weather = f (ids::weather); p.wxSpeed = f (ids::wxspeed);
        p.inGainDb = f (ids::ingain); p.outGainDb = f (ids::outgain); p.conceal = i (ids::conceal); p.freeze = f (ids::freeze); p.dubs = i (ids::dubs);
        p.tone = f (ids::tone); p.width = f (ids::width);
        p.codec = i (ids::codec); p.adpcmBits = 2 + i (ids::adpcm); p.correction = b (ids::correction); p.loCut = f (ids::locut); p.hiCut = f (ids::hicut);
        p.phone = b (ids::phone); p.corrupt = i (ids::corrupt);
        return p;
    }
    APVTS& apvts;
    std::map<juce::String, std::atomic<float>*> raw;
};
} // namespace pdefs
