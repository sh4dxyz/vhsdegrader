/* C glue so the C++ side never has to include the (C-only) Sun headers. */
#include <stdlib.h>
#include "g72x.h"
#include "g72x_priv.h"

typedef struct { G72x_STATE enc, dec; int bits; } natcom_g726_t;

void natcom_g726_reset (void* p)
{
    natcom_g726_t* s = (natcom_g726_t*) p;
    private_init_state (&s->enc);
    private_init_state (&s->dec);
}
void* natcom_g726_new (int bits)
{
    natcom_g726_t* s = (natcom_g726_t*) calloc (1, sizeof (natcom_g726_t));
    s->bits = bits < 2 ? 2 : (bits > 5 ? 5 : bits);
    natcom_g726_reset (s);
    return s;
}
void natcom_g726_free (void* p) { free (p); }
int natcom_g726_encode (void* p, int pcm)
{
    natcom_g726_t* s = (natcom_g726_t*) p;
    switch (s->bits) { case 2: return g723_16_encoder (pcm, &s->enc); case 3: return g723_24_encoder (pcm, &s->enc); case 5: return g723_40_encoder (pcm, &s->enc); default: return g721_encoder (pcm, &s->enc); }
}
int natcom_g726_decode (void* p, int code)
{
    natcom_g726_t* s = (natcom_g726_t*) p;
    switch (s->bits) { case 2: return g723_16_decoder (code, &s->dec); case 3: return g723_24_decoder (code, &s->dec); case 5: return g723_40_decoder (code, &s->dec); default: return g721_decoder (code, &s->dec); }
}
