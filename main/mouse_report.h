#pragma once
#include <stdint.h>
#include <string.h>
#include "key_definitions.h"

// Report ID 1 in Report Protocol. The ID lives in the GATT report reference.
enum { DD_MOUSE_BYTES=5, DD_MOUSE_TAP=MATRIX_ROWS*MATRIX_COLS };
typedef struct {
    uint8_t held[DD_MOUSE_TAP]; // Press-time mask per key, independent of layer changes.
    uint8_t step;               // Zero selects the default after reset.
} dd_mouse;

static inline uint8_t dd_mouse_buttons(const dd_mouse *state)
{
    uint8_t buttons=0;
    for(unsigned i=0;i<DD_MOUSE_TAP;i++)buttons|=state->held[i];
    return buttons;
}

// Matrix keys send action on press, zero on release. Encoders and gestures
// send one event at DD_MOUSE_TAP. A tap returns both edges as one transaction.
static inline unsigned dd_mouse_event(dd_mouse *state, unsigned pos, uint16_t action,
                                      uint8_t reports[2][DD_MOUSE_BYTES])
{
    if(pos>DD_MOUSE_TAP)return 0;
    if(action>=KC_MS_ACCEL0 && action<=KC_MS_ACCEL2){
        static const uint8_t steps[]={4,15,48};
        state->step=steps[action-KC_MS_ACCEL0];
        return 0;
    }
    if(!action && (pos==DD_MOUSE_TAP || !state->held[pos]))return 0;
    memset(reports,0,2*DD_MOUSE_BYTES);
    uint8_t *r=reports[0];
    r[0]=dd_mouse_buttons(state);
    if(!action || (action>=KC_MS_BTN1 && action<=KC_MS_BTN5)){
        uint8_t mask=action ? 1u<<(action-KC_MS_BTN1) : 0;
        if(pos==DD_MOUSE_TAP){
            if(r[0]&mask)return 0; // A tap cannot release a physical hold.
            reports[1][0]=r[0];
            r[0]|=mask;
            return 2;
        }
        state->held[pos]=mask;
        uint8_t after=dd_mouse_buttons(state);
        if(r[0]==after)return 0;
        r[0]=after;
        return 1;
    }
    int step=state->step ? state->step : 15;
    switch(action){
        case KC_MS_UP:      r[2]=-step;break;
        case KC_MS_DOWN:    r[2]= step;break;
        case KC_MS_LEFT:    r[1]=-step;break;
        case KC_MS_RIGHT:   r[1]= step;break;
        case KC_MS_WH_UP:   r[3]= 1;break;
        case KC_MS_WH_DOWN: r[3]=-1;break;
        case KC_MS_WH_LEFT: r[4]=-1;break;
        case KC_MS_WH_RIGHT:r[4]= 1;break;
        default:return 0;
    }
    return 1;
}
