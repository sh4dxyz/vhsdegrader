/* Allocation-free reset of a libgsm state (the library itself only offers create/destroy). */
#include <string.h>
#include "private.h"
#include "gsm.h"
void natcom_gsm_reset (gsm g)
{
    memset ((char*) g, 0, sizeof (struct gsm_state));
    g->nrp = 40;
}
