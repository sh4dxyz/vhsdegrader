// NATCOM Data Degrader - factory programs (modelled on the demo renders on the Telecom page)
#pragma once
#include "Parameters.h"

namespace presets
{
struct Setting { const char* id; float value; };   // value is in real units (choice index, Hz, 0..1 ...)
struct Preset { const char* name; std::vector<Setting> settings; };

inline const std::vector<Preset>& all()
{
    using namespace natcom;
    static const std::vector<Preset> p = {
        { "INIT",                   { {"engine", kDirect}, {"speed", 16}, {"codec", 11}, {"qamany", 0}, {"line", 0.0f}, {"connection", 1.0f}, {"noise", 0.0f}, {"biterr", 0.0f}, {"snap", 0.0f}, {"correction", 0}, {"autoretrain", 0} } },   // transparent: switch things on yourself
        { "CONNECT 14400",          { } },   // plain defaults
        { "VAPOR DIAL-UP",          { {"engine", kV34}, {"speed", 13}, {"order", 4}, {"snap", 0.45f}, {"noise", 0.08f}, {"echo", 0.18f}, {"echocxl", 0.2f}, {"drift", 1.5f}, {"tone", -0.25f}, {"width", 1.4f}, {"connection", 0.9f} } },
        { "PACKET LOSS 33.6K",      { {"engine", kV34}, {"speed", 13}, {"codec", 2}, {"adpcm", 2}, {"connection", 0.42f}, {"biterr", 0.35f}, {"noise", 0.25f}, {"corrupt", 0}, {"autoretrain", 0} } },
        { "4-QAM GRIT",             { {"engine", kV34}, {"order", 0}, {"snap", 1.0f}, {"baud", 0.65f}, {"qamany", 1}, {"mix", 0.85f}, {"punch", 0.35f} } },
        { "2400 BAUD SPY",          { {"engine", kV22bis}, {"speed", 2}, {"codec", 1}, {"source", 0}, {"order", 2}, {"noise", 0.18f} } },
        { "V.32BIS BAD LINE",       { {"engine", kV32bis}, {"speed", 7}, {"codec", 2}, {"adpcm", 0}, {"connection", 0.5f}, {"noise", 0.2f}, {"autoretrain", 1}, {"hiss", 0.2f} } },   // noisy, but above the retrain threshold
        { "1200 BAUD BREAKS",       { {"engine", kBell103}, {"speed", 1}, {"codec", 3}, {"source", 1}, {"order", 0}, {"lowkeep", 120} } },
        { "BIT-ERROR BASS",         { {"engine", kDirect}, {"codec", 3}, {"source", 2}, {"biterr", 0.6f}, {"lowkeep", 90}, {"qamany", 0} } },
        { "OVERDRIVEN CONSTELLATION", { {"engine", kQam}, {"order", 0}, {"snap", 1.0f}, {"baud", 0.8f}, {"source", 2}, {"lowkeep", 70}, {"ingain", 6} } },
        { "PHONE LINE SUB",         { {"engine", kV34}, {"phone", 1}, {"lowkeep", 140}, {"source", 2}, {"noise", 0.1f} } },
        { "RETRAIN MID-PHRASE",     { {"engine", kV32bis}, {"autoretrain", 1}, {"sync", 1}, {"syncdiv", 1}, {"chance", 0.45f}, {"action", 2}, {"connection", 0.75f}, {"eqadapt", 2.5f} } },
        { "ECHO DIVERGE",           { {"engine", kV34}, {"echo", 0.55f}, {"echocxl", 0.9f}, {"drift", 12}, {"jitter", 0.35f}, {"source", 3} } },
        { "SPEAK & SPELL",          { {"engine", kTape}, {"codec", 4}, {"source", 0}, {"model", 0}, {"connection", 0.95f} } },
        { "SAM SINGS YOUR SYNTH",   { {"engine", kV22bis}, {"codec", 5}, {"source", 3}, {"width", 1.3f} } },
        { "ZX TAPE VOCODER",        { {"engine", kTape}, {"codec", 1}, {"model", 0}, {"source", 0}, {"hiss", 0.25f}, {"connection", 0.7f} } },
        { "SCRATCHED DISCMAN",      { {"engine", kDisc}, {"model", 0}, {"connection", 0.45f}, {"impulse", 0.3f}, {"source", 1} } },
        { "BUFFERING... FREEZE",    { {"engine", kStream}, {"model", 4}, {"connection", 0.5f}, {"freeze", 0.4f}, {"conceal", 2}, {"source", 0} } },
        { "LOSING CARRIER",         { {"engine", kV34}, {"connection", 0.25f}, {"autoretrain", 1}, {"weather", 0.5f}, {"conceal", 3}, {"source", 1}, {"sound", 0} } },
        { "STORM ON THE LINE",      { {"engine", kV34}, {"weather", 0.9f}, {"wxspeed", 0.55f}, {"impulse", 0.35f}, {"hiss", 0.25f}, {"connection", 0.55f}, {"drift", 6} } },
        { "FAXED SYNTH",            { {"engine", kFax}, {"model", 2}, {"source", 3}, {"connection", 0.6f}, {"noise", 0.3f}, {"autoretrain", 0} } },
        { "LINE NOISE BED",         { {"engine", kV32bis}, {"noise", 1.0f}, {"hiss", 0.5f}, {"mix", 0.6f} } },
        { "WARM CELL",              { {"engine", kCell}, {"connection", 0.78f}, {"source", 0} } },
        { "SHORTWAVE GHOST",        { {"engine", kRadio}, {"weather", 0.35f}, {"drift", 4}, {"hiss", 0.15f} } },
    };
    // ---- TEST programs (temporary, used to compare engines/codecs against the original's demos). Every one is a clean line: only the engine / codec differs.
    static const std::vector<Setting> clean = { {"connection", 1.0f}, {"noise", 0.0f}, {"biterr", 0.0f}, {"snap", 0.0f}, {"autoretrain", 0}, {"correction", 0}, {"line", 1.0f}, {"qamany", 0} };
    static const std::vector<Setting> direct = { {"engine", kDirect}, {"speed", 16}, {"line", 0.0f} };
    auto make = [&] (const char* name, std::vector<Setting> base, std::vector<Setting> extra)
    {
        std::vector<Setting> v = clean;
        for (auto& b : base) v.push_back (b);
        for (auto& e : extra) v.push_back (e);
        return Preset { name, v };
    };
    static std::vector<Preset> all2;
    if (all2.empty())
    {
        all2 = p;
        all2.push_back (make ("TEST 01 V.32BIS",  {}, { {"engine", kV32bis}, {"speed", 7},  {"codec", 0} }));
        all2.push_back (make ("TEST 02 V.34",     {}, { {"engine", kV34},    {"speed", 13}, {"codec", 0} }));
        all2.push_back (make ("TEST 03 V.90",     {}, { {"engine", kV90},    {"speed", 16}, {"codec", 0} }));
        all2.push_back (make ("TEST 04 BELL103",  {}, { {"engine", kBell103},{"speed", 1},  {"codec", 0} }));
        all2.push_back (make ("TEST 05 V.22BIS",  {}, { {"engine", kV22bis}, {"speed", 2},  {"codec", 0} }));
        all2.push_back (make ("TEST 06 CVSD",     direct, { {"codec", 3} }));
        all2.push_back (make ("TEST 07 G.726 2BIT", direct, { {"codec", 2}, {"adpcm", 0} }));
        all2.push_back (make ("TEST 08 G.726 4BIT", direct, { {"codec", 2}, {"adpcm", 2} }));
        all2.push_back (make ("TEST 09 GSM",      direct, { {"codec", 12} }));
        all2.push_back (make ("TEST 10 LPC-10",   direct, { {"codec", 1} }));
        all2.push_back (make ("TEST 11 OKI",      direct, { {"codec", 6} }));
        all2.push_back (make ("TEST 12 MU-LAW",   direct, { {"codec", 7} }));
        all2.push_back (make ("TEST 13 TAPE",     {}, { {"engine", kTape},   {"codec", 0} }));
        all2.push_back (make ("TEST 14 DISC",     {}, { {"engine", kDisc},   {"codec", 0} }));
        all2.push_back (make ("TEST 15 STREAM",   {}, { {"engine", kStream}, {"codec", 0} }));
        all2.push_back (make ("TEST 16 CELL",     {}, { {"engine", kCell},   {"codec", 0} }));
        all2.push_back (make ("TEST 17 RADIO",    {}, { {"engine", kRadio},  {"codec", 0} }));
    }
    return all2;
}

inline void apply (juce::AudioProcessorValueTreeState& apvts, int index)
{
    const auto& list = all();
    if (index < 0 || index >= (int) list.size()) return;
    // reset to defaults first
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            const auto id = r->paramID;
            if (id == ids::bypass || id == ids::drop || id == ids::hold || id == ids::retrain || id == ids::ingain || id == ids::outgain || id == ids::mix) continue;
            r->setValueNotifyingHost (r->getDefaultValue());
        }
    for (auto& s : list[(size_t) index].settings)
        if (auto* r = apvts.getParameter (s.id))
            r->setValueNotifyingHost (r->convertTo0to1 (s.value));
}
} // namespace presets
