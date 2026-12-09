// NATCOM Data Degrader - bit-exact reference codecs behind a tiny C++ interface.
//   G.726 / G.723 ADPCM (16/24/32/40 kbit/s): Sun Microsystems reference code (public domain), via libsndfile's cleaned-up copy
//   GSM 06.10 full rate: libgsm by Jutta Degener & Carsten Bormann, TU Berlin (BSD-like notice in ref/gsm/COPYRIGHT)
//   LPC-10 (FS-1015, 2400 bit/s): BBN / Netlib reference f2c code (Andy Fingerhut's 1.4 release)
#pragma once
#include <cstdint>

namespace natcom { namespace ref
{
// ---- G.726 family. bits = 2 (16k), 3 (24k), 4 (32k), 5 (40k). Encoder and decoder keep separate state.
void* g726New (int bits);
void  g726Free (void*);
void  g726Reset (void*);
int   g726Encode (void*, int pcm16);          // -> code (bits wide)
int   g726Decode (void*, int code);           // -> pcm16

// ---- GSM 06.10: 160 samples (20 ms @ 8 kHz) <-> 260 bits (packed MSB first in 33 bytes, first nibble = 0xD signature)
void* gsmNew();
void  gsmFree (void*);
void  gsmReset (void*);
void  gsmEncode (void*, const int16_t* in160, uint8_t* out33);
bool  gsmDecode (void*, const uint8_t* in33, int16_t* out160);   // false => frame rejected (bad signature)

// ---- LPC-10: 180 samples (22.5 ms @ 8 kHz) <-> 54 bits (one bit per int32)
void* lpc10EncNew();
void* lpc10DecNew();
void  lpc10EncFree (void*);
void  lpc10DecFree (void*);
void  lpc10EncReset (void*);
void  lpc10DecReset (void*);
void  lpc10Encode (void* enc, const float* in180, int32_t* bits54);   // samples in +-1.0
void  lpc10Decode (void* dec, const int32_t* bits54, float* out180);
}} // namespace
