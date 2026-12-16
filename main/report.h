#pragma once
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
// Press-time snapshots avoid looking up a different layer on release.
// All inputs contribute to one report. A transient tap overlays held keys.
// See ccraddock/DeepDeck.Ahuyama.fw cdfdbe2 for the original design.
typedef struct { uint16_t code[MACRO_LEN]; uint8_t length; } dd_chord;
typedef struct { dd_chord slot[MATRIX_ROWS * MATRIX_COLS]; } dd_held;
static inline dd_chord dd_resolve(uint16_t action, dd_macros_lst_t macros)
{
    dd_chord result = {0};
    if (action >= MACRO_BASE_VAL && action <= MACRO_HOLD_MAX_VAL)
        result.length = macro_snapshot(macros, action, result.code);
    else if ((action >= 4 && action <= 0xa4) || (action >= 0xe0 && action <= 0xe7))
    {
        result.code[0] = action;
        result.length = 1;
    }
    return result;
}
static inline bool dd_compose(const dd_held *held, const dd_chord *tap, uint8_t out[REPORT_LEN])
{
    size_t next = 2;
    bool complete = true;
    memset(out, 0, REPORT_LEN);
    for (size_t p = 0; p <= MATRIX_ROWS * MATRIX_COLS; p++)
    {
        const dd_chord *part = p == MATRIX_ROWS * MATRIX_COLS ? tap : &held->slot[p];
        if (!part) break;
        for (size_t j = 0; j < part->length; ++j)
        {
            uint16_t k = part->code[j];
            if (!k) break;
            if (k >= 0xe0 && k <= 0xe7)
                out[0] |= 1u << (k - 0xe0);
            else if (k < 4 || k > 0xa4)
                complete = false;
            else if (!memchr(out + 2, k, next - 2))
            {
                if (next < REPORT_LEN && next < 20)
                    out[next++] = k;
                else
                    complete = false;
            }
        }
    }
    return complete;
}
