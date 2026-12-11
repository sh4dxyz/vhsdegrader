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
    // Names "CATEGORY: NAME" are grouped in sub-menus by the editor; the host sees the full name.
    static const std::vector<Preset> p = {
        { "INIT",                   { {"engine", kDirect}, {"speed", 16}, {"codec", 11}, {"qamany", 0}, {"line", 0.0f}, {"connection", 1.0f}, {"noise", 0.0f}, {"biterr", 0.0f}, {"snap", 0.0f}, {"correction", 0}, {"autoretrain", 0} } },   // transparent: switch things on yourself
        { "CONNECT 14400",          { } },   // plain defaults

        // ---- DRUMS
        { "DRUMS: PACKET LOSS 33.6K",   { {"engine", kV34}, {"speed", 13}, {"codec", 2}, {"adpcm", 0}, {"source", 1}, {"connection", 0.45f}, {"noise", 0.35f}, {"corrupt", 4}, {"autoretrain", 0}, {"punch", 0.25f} } },
        { "DRUMS: 4-QAM GRIT",          { {"engine", kV34}, {"speed", 13}, {"qamany", 1}, {"order", 0}, {"snap", 0.85f}, {"baud", 0.65f}, {"source", 1}, {"lowkeep", 70} } },
        { "DRUMS: 1200 BAUD BREAKS",    { {"engine", kV22bis}, {"speed", 1}, {"codec", 2}, {"adpcm", 1}, {"source", 1}, {"sync", 1}, {"syncdiv", 3}, {"chance", 0.35f}, {"action", 3}, {"autoretrain", 0} } },
        { "DRUMS: SP-1200 LINE",        { {"engine", kDirect}, {"speed", 7}, {"codec", 8}, {"source", 1}, {"biterr", 0.12f}, {"corrupt", 2}, {"punch", 0.35f} } },
        { "DRUMS: SCRATCHED DISCMAN",   { {"engine", kDisc}, {"model", 0}, {"source", 1}, {"connection", 0.45f}, {"impulse", 0.3f}, {"conceal", 2} } },

        // ---- VOCALS
        { "VOCALS: 2400 BAUD SPY",      { {"engine", kV22bis}, {"speed", 2}, {"source", 0}, {"noise", 0.05f} } },
        { "VOCALS: TELEPHONE GHOST",    { {"engine", kCell}, {"source", 0}, {"connection", 0.55f}, {"corrupt", 1}, {"echo", 0.25f}, {"echocxl", 0.3f}, {"phone", 1} } },
        { "VOCALS: THERMAL PAPER VOX",  { {"engine", kFax}, {"model", 2}, {"source", 0}, {"connection", 0.7f}, {"conceal", 2}, {"autoretrain", 0} } },
        { "VOCALS: SPEAK & SPELL",      { {"engine", kTape}, {"model", 0}, {"source", 0}, {"connection", 0.9f} } },
        { "VOCALS: ROBOT ON HOLD",      { {"engine", kCell}, {"codec", 1}, {"source", 0}, {"connection", 0.55f}, {"corrupt", 1}, {"conceal", 2}, {"sync", 1}, {"syncdiv", 3}, {"chance", 0.25f}, {"action", 1} } },

        // ---- SYNTHS
        { "SYNTHS: V.34 SHIMMER",       { {"engine", kV34}, {"speed", 13}, {"source", 3}, {"connection", 0.7f}, {"drift", 3.5f}, {"jitter", 0.15f}, {"corrupt", 3}, {"weather", 0.8f}, {"wxspeed", 0.5f}, {"noise", 0.15f}, {"autoretrain", 0}, {"width", 1.3f} } },
        { "SYNTHS: 8-PSK WARBLE",       { {"engine", kV32bis}, {"speed", 7}, {"source", 3}, {"qamany", 1}, {"order", 1}, {"snap", 0.6f}, {"rotate", 0.25f}, {"drift", 2.0f} } },
        { "SYNTHS: ECHO DIVERGE",       { {"engine", kV34}, {"speed", 13}, {"source", 3}, {"connection", 0.8f}, {"echo", 0.55f}, {"echocxl", 0.15f}, {"eqadapt", 0.4f} } },
        { "SYNTHS: SAM SINGS YOUR SYNTH", { {"engine", kDirect}, {"speed", 7}, {"codec", 5}, {"source", 3} } },
        { "SYNTHS: MP3-ERA SMEAR",      { {"engine", kStream}, {"model", 1}, {"codec", 13}, {"source", 3}, {"connection", 0.55f}, {"conceal", 3}, {"jitter", 0.2f} } },
        { "SYNTHS: VAPOR DIAL-UP",      { {"engine", kV34}, {"speed", 13}, {"order", 4}, {"snap", 0.45f}, {"noise", 0.08f}, {"echo", 0.18f}, {"echocxl", 0.2f}, {"drift", 1.5f}, {"tone", -0.25f}, {"width", 1.4f}, {"connection", 0.9f} } },

        // ---- BASS (LOW KEEP keeps the sub clean)
        { "BASS: PHONE LINE SUB",       { {"engine", kV34}, {"speed", 13}, {"phone", 1}, {"lowkeep", 140}, {"source", 2} } },
        { "BASS: CVSD GROWL",           { {"engine", kDirect}, {"speed", 7}, {"codec", 3}, {"source", 2}, {"biterr", 0.3f}, {"lowkeep", 60} } },
        { "BASS: LINNDRUM MU-LAW",      { {"engine", kDirect}, {"speed", 7}, {"codec", 7}, {"source", 2}, {"dubs", 2}, {"punch", 0.2f} } },
        { "BASS: GAIN-PUMPED CELL",     { {"engine", kCell}, {"source", 2}, {"connection", 0.5f}, {"corrupt", 2}, {"lowkeep", 90} } },

        // ---- TRANSITIONS
        { "TRANSITIONS: LOSING CARRIER",  { {"engine", kV34}, {"speed", 13}, {"connection", 0.25f}, {"autoretrain", 1}, {"weather", 0.5f}, {"conceal", 3}, {"sound", 1} } },
        { "TRANSITIONS: STORM ON THE LINE", { {"engine", kV34}, {"speed", 13}, {"weather", 0.9f}, {"wxspeed", 0.55f}, {"impulse", 0.35f}, {"hiss", 0.25f}, {"connection", 0.55f}, {"drift", 6.0f} } },
        { "TRANSITIONS: BUFFERING... FREEZE", { {"engine", kStream}, {"model", 4}, {"connection", 0.5f}, {"freeze", 0.4f}, {"conceal", 2}, {"sync", 1}, {"syncdiv", 2}, {"chance", 0.3f}, {"action", 1} } },
        { "TRANSITIONS: BEAT-SYNCED DROPS", { {"engine", kV32bis}, {"speed", 7}, {"sync", 1}, {"syncdiv", 2}, {"chance", 0.5f}, {"action", 0}, {"conceal", 1} } },
        { "TRANSITIONS: RETRAIN MID-PHRASE", { {"engine", kV32bis}, {"speed", 7}, {"autoretrain", 1}, {"sync", 1}, {"syncdiv", 1}, {"chance", 0.45f}, {"action", 2}, {"connection", 0.75f}, {"eqadapt", 2.5f} } },

        // ---- EXPERIMENTAL
        { "EXPERIMENTAL: TIMING SLIPS",   { {"engine", kCell}, {"connection", 0.35f}, {"corrupt", 4}, {"clockppm", 600.0f}, {"jitter", 0.25f} } },
        { "EXPERIMENTAL: GAIN STORM",     { {"engine", kRadio}, {"connection", 0.4f}, {"corrupt", 2}, {"weather", 0.6f}, {"wxspeed", 0.5f} } },
        { "EXPERIMENTAL: SPECTRAL FAX",   { {"engine", kFax}, {"model", 1}, {"connection", 0.45f}, {"corrupt", 3}, {"autoretrain", 0} } },
        { "EXPERIMENTAL: SHORTWAVE GHOST", { {"engine", kRadio}, {"weather", 0.35f}, {"drift", 4.0f}, {"hiss", 0.15f} } },
        { "EXPERIMENTAL: TAPE DUB DECAY", { {"engine", kTape}, {"model", 1}, {"dubs", 3}, {"connection", 0.6f}, {"tone", -0.3f} } },
        { "EXPERIMENTAL: LINE NOISE BED", { {"engine", kV32bis}, {"speed", 7}, {"noise", 1.0f}, {"hiss", 0.5f}, {"mix", 0.6f}, {"autoretrain", 0} } },
    };
    // ---- CLASSIC: one engine / codec per program on a clean line (the reference set used to match the original's demos)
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
        all2.assign (p.begin(), p.begin() + 2);   // INIT, CONNECT 14400, then CLASSIC before every other category
        all2.push_back (make ("CLASSIC: V.32BIS",  {}, { {"engine", kV32bis}, {"speed", 7},  {"codec", 0} }));
        all2.push_back (make ("CLASSIC: V.34",     {}, { {"engine", kV34},    {"speed", 13}, {"codec", 0} }));
        all2.push_back (make ("CLASSIC: V.90",     {}, { {"engine", kV90},    {"speed", 16}, {"codec", 0} }));
        all2.push_back (make ("CLASSIC: BELL103",  {}, { {"engine", kBell103},{"speed", 1},  {"codec", 0} }));
        all2.push_back (make ("CLASSIC: V.22BIS",  {}, { {"engine", kV22bis}, {"speed", 2},  {"codec", 0} }));
        all2.push_back (make ("CLASSIC: CVSD",     direct, { {"codec", 3} }));
        all2.push_back (make ("CLASSIC: G.726 2BIT", direct, { {"codec", 2}, {"adpcm", 0} }));
        all2.push_back (make ("CLASSIC: G.726 4BIT", direct, { {"codec", 2}, {"adpcm", 2} }));
        all2.push_back (make ("CLASSIC: GSM",      direct, { {"codec", 12} }));
        all2.push_back (make ("CLASSIC: LPC-10",   direct, { {"codec", 1} }));
        all2.push_back (make ("CLASSIC: OKI",      direct, { {"codec", 6} }));
        all2.push_back (make ("CLASSIC: MU-LAW",   direct, { {"codec", 7} }));
        all2.push_back (make ("CLASSIC: TAPE",     {}, { {"engine", kTape},   {"codec", 0} }));
        all2.push_back (make ("CLASSIC: DISC",     {}, { {"engine", kDisc},   {"codec", 0} }));
        all2.push_back (make ("CLASSIC: STREAM",   {}, { {"engine", kStream}, {"codec", 0} }));
        all2.push_back (make ("CLASSIC: CELL",     {}, { {"engine", kCell},   {"codec", 0} }));
        all2.push_back (make ("CLASSIC: RADIO",    {}, { {"engine", kRadio},  {"codec", 0} }));
        all2.insert (all2.end(), p.begin() + 2, p.end());   // DRUMS, VOCALS ... EXPERIMENTAL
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
            if (id == ids::bypass || id == ids::drop || id == ids::hold || id == ids::retrain || id == ids::ingain || id == ids::outgain) continue;   // MIX back to 100 % wet unless the program sets it
            r->setValueNotifyingHost (r->getDefaultValue());
        }
    for (auto& s : list[(size_t) index].settings)
        if (auto* r = apvts.getParameter (s.id))
            r->setValueNotifyingHost (r->convertTo0to1 (s.value));
}
} // namespace presets
