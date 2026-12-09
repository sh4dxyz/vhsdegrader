#include "RefCodecs.h"
#include <cstdlib>
#include <cstring>

extern "C"
{
void natcom_gsm_reset (void*); void* natcom_g726_new (int); void natcom_g726_free (void*); void natcom_g726_reset (void*); int natcom_g726_encode (void*, int); int natcom_g726_decode (void*, int);
#include "ref/gsm/gsm.h"
#include "ref/lpc10/lpc10.h"
}

namespace natcom { namespace ref
{
void* g726New (int bits) { return natcom_g726_new (bits); }
void g726Free (void* p) { natcom_g726_free (p); }
void g726Reset (void* p) { natcom_g726_reset (p); }
int g726Encode (void* p, int pcm) { return natcom_g726_encode (p, pcm); }
int g726Decode (void* p, int code) { return natcom_g726_decode (p, code); }

struct GsmH { gsm g; };
void* gsmNew() { auto* h = static_cast<GsmH*> (std::calloc (1, sizeof (GsmH))); h->g = gsm_create(); return h; }
void gsmFree (void* p) { auto* h = static_cast<GsmH*> (p); if (h) { if (h->g) gsm_destroy (h->g); std::free (h); } }
void gsmReset (void* p) { natcom_gsm_reset (static_cast<GsmH*> (p)->g); }
void gsmEncode (void* p, const int16_t* in, uint8_t* out) { gsm_encode (static_cast<GsmH*> (p)->g, const_cast<gsm_signal*> (reinterpret_cast<const gsm_signal*> (in)), out); }
bool gsmDecode (void* p, const uint8_t* in, int16_t* out) { return gsm_decode (static_cast<GsmH*> (p)->g, const_cast<gsm_byte*> (in), reinterpret_cast<gsm_signal*> (out)) == 0; }

void* lpc10EncNew() { return create_lpc10_encoder_state(); }
void* lpc10DecNew() { return create_lpc10_decoder_state(); }
void lpc10EncFree (void* p) { std::free (p); }
void lpc10DecFree (void* p) { std::free (p); }
void lpc10EncReset (void* p) { init_lpc10_encoder_state (static_cast<lpc10_encoder_state*> (p)); }
void lpc10DecReset (void* p) { init_lpc10_decoder_state (static_cast<lpc10_decoder_state*> (p)); }
void lpc10Encode (void* e, const float* in, int32_t* bits)
{
    real speech[LPC10_SAMPLES_PER_FRAME]; INT32 b[LPC10_BITS_IN_COMPRESSED_FRAME];
    for (int i = 0; i < LPC10_SAMPLES_PER_FRAME; ++i) speech[i] = in[i];
    lpc10_encode (speech, b, static_cast<lpc10_encoder_state*> (e));
    for (int i = 0; i < LPC10_BITS_IN_COMPRESSED_FRAME; ++i) bits[i] = (int32_t) b[i];
}
void lpc10Decode (void* d, const int32_t* bits, float* out)
{
    real speech[LPC10_SAMPLES_PER_FRAME]; INT32 b[LPC10_BITS_IN_COMPRESSED_FRAME];
    for (int i = 0; i < LPC10_BITS_IN_COMPRESSED_FRAME; ++i) b[i] = bits[i];
    lpc10_decode (b, speech, static_cast<lpc10_decoder_state*> (d));
    for (int i = 0; i < LPC10_SAMPLES_PER_FRAME; ++i) out[i] = speech[i];
}
}} // namespace
