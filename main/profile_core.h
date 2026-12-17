#pragma once
// Pointer-free, fixed-width little-endian Ahuyama profile. Version 4 is
// deliberately independent of credentials, radio bonds and diagnostic state.
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "waves.h"
#include "behavior_defs.h"
#define DD_MAGIC 0x31445044u
#define DD_LIMIT_MACRO 40
#define DD_EFFECTS 15
#define DD_V1_BYTES 4228
#define DD_V2_BYTES 4368
#define DD_V3_BYTES 7520
#include "display_prefs.h"
#include "energy_prefs.h"
#include "program_bank.h"
static inline bool dd_mode(unsigned id) { return id<DD_EFFECTS && id!=6 && id!=7; }
typedef struct {
    uint16_t keycode, key[MACRO_LEN];
    uint8_t length;
    char name[USER_MACRO_NAME_LEN];
} dd_saved_macro;
typedef struct {
    uint32_t magic, version, bytes, generation;
    uint8_t count, macros, enabled, threshold;
    uint16_t timeout;
    rgb_mode_t led;
    dd_layer layer[MAX_LAYER];
    dd_palette palette[MAX_LAYER];
    dd_saved_macro macro[DD_LIMIT_MACRO];
    // v1 CRC is consumed before migration. v2 originally zeroed these four bytes.
    union { uint32_t old_crc; uint32_t gestures; };
    rgb_mode_t effects[DD_EFFECTS];
    dd_program_bank programs;
    uint8_t behaviors[1024];
    dd_display_settings display;
    dd_energy_settings energy;
    uint32_t crc;
} dd_profile;
_Static_assert(offsetof(dd_profile,effects)==DD_V1_BYTES, "Keep v1 byte layout");
_Static_assert(offsetof(dd_profile,programs)==DD_V2_BYTES-4,"Keep v2 byte layout");
_Static_assert(offsetof(dd_profile,display)==DD_V3_BYTES-4,"Keep v3 byte layout");
_Static_assert(sizeof(dd_profile)==7584, "Update schema and migration");
static inline unsigned dd_program_size(const dd_profile *p,unsigned i)
{
    return p->programs.length[i];
}
static inline uint32_t dd_crc(const dd_profile *p, size_t bytes)
{
    uint32_t crc=UINT32_MAX;
    const unsigned char *data=(const unsigned char *)p;
    for (size_t i=0;i<bytes;i++) {
        crc^=data[i];
        for (int j=0;j<8;j++) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc;
}
static inline void dd_seal(dd_profile *p, uint32_t generation)
{
    p->magic=DD_MAGIC;
    p->version=4;
    p->bytes=sizeof(*p);
    p->generation=generation;
    if (dd_mode(p->led.mode)) p->effects[p->led.mode]=p->led;
    p->crc=dd_crc(p,offsetof(dd_profile,crc));
}
static inline bool dd_usage(int k)
{
    return (k>=4 && k<=164) || (k>=224 && k<=231);
}
static inline int dd_find(const dd_profile *p,const char *id)
{
    for (unsigned i=0;i<p->count;i++)
        if (!strcmp(p->layer[i].uuid_str,id)) return (int)i;
    return -1;
}
static inline int dd_pick(const dd_profile *p,const char *id)
{
    int i=dd_find(p,id);
    if (i>=0 && p->layer[i].active) return i;
    for (i=0;i<p->count;i++) if (p->layer[i].active) return i;
    return -1;
}
static inline bool dd_known(const dd_profile *p,uint16_t k)
{
    if (k<MACRO_BASE_VAL || k>MACRO_HOLD_MAX_VAL) return true;
    for (int i=0;i<p->macros;i++) if (k==p->macro[i].keycode) return true;
    return false;
}
// A portable layer only refers to known built-ins or locally verified chords.
// Device-specific sequences and legacy advanced actions cannot be resolved by ID alone.
static inline bool dd_share_code(const dd_profile *p,uint16_t code,bool needed[DD_LIMIT_MACRO])
{
    if(!code || dd_usage(code) || (code>=168 && code<=174) ||
       (code>=240 && code<=255) || (code>=400 && code<=402) || (code>=420 && code<=426))return true;
    for(int i=0;i<p->macros;i++)if(code==p->macro[i].keycode){
        if(dd_program_size(p,i))return false; // Version 1 shares encode chords only.
        needed[i]=true;
        return true;
    }
    return false;
}
static inline bool dd_share_dependencies(const dd_profile *p,const dd_layer *l,bool needed[DD_LIMIT_MACRO])
{
    for(int i=0;i<p->count;i++)if(!strcmp(l->name,p->layer[i].name))return false;
    for(int i=0;i<MATRIX_ROWS;i++)for(int j=0;j<MATRIX_COLS;j++)
        if(!dd_share_code(p,l->key_map[i][j],needed))return false;
    for(int i=0;i<ENCODER_SIZE;i++)
        if(!dd_share_code(p,l->left_encoder_map[i],needed) ||
           !dd_share_code(p,l->right_encoder_map[i],needed))return false;
    for(int i=0;i<GESTURE_SIZE;i++)if(!dd_share_code(p,l->gesture_map[i],needed))return false;
    return true;
}
static bool dd_behavior_links(const dd_profile *p)
{
    dd_behavior_bank b;
    memcpy(&b,p->behaviors,sizeof b);
    if(!b.tag)return dd_empty_behaviors(p->behaviors);
    if(!dd_valid_bank(&b))return false;
    for(unsigned i=0;i<DD_TD;i++)if(b.dance[i].id)
        for(unsigned j=0;j<6;j++)if(!dd_known(p,b.dance[i].action[j]))return false;
    for(unsigned i=0;i<DD_MT;i++)if(b.dual[i].id && !dd_known(p,b.dual[i].tap))return false;
    for(unsigned i=0;i<DD_LK;i++)if(b.leader[i].len && !dd_known(p,b.leader[i].action))return false;
    return true;
}
static inline bool dd_valid(const dd_profile *p)
{
    if (!dd_display_valid(&p->display) || !dd_energy_valid(&p->energy) ||
        !dd_wave_valid(p->gestures) || p->magic!=DD_MAGIC || p->version!=4 || p->bytes!=sizeof(*p) ||
        p->crc!=dd_crc(p,offsetof(dd_profile,crc)) || !p->count || p->count>MAX_LAYER ||
        p->macros>DD_LIMIT_MACRO || p->enabled>1 || p->threshold<5 ||
        p->threshold>40 || !dd_mode(p->led.mode) ||
        memcmp(&p->led,&p->effects[p->led.mode],sizeof(p->led))) return false;
    for (unsigned i=0;i<DD_EFFECTS;i++) {
        const rgb_mode_t *v=&p->effects[i];
        if (dd_mode(i) && (v->mode!=i || v->brightness>100 || v->S>100 || v->V!=100 || !v->speed)) return false;
    }
    if(!dd_behavior_links(p))return false;
    unsigned pos=0;
    for(unsigned i=0;i<DD_LIMIT_MACRO;i++){
        unsigned n=dd_program_size(p,i);
        if(n && (i>=p->macros || p->macro[i].length || n>DD_PROGRAM_BYTES-pos ||
                 !dd_program_valid(p->programs.data+pos,n)))return false;
        pos+=n;
    }
    for (int i=0;i<p->macros;i++) {
        const dd_saved_macro *m=&p->macro[i];
        if (m->length>MACRO_LEN || !memchr(m->name,0,sizeof m->name) ||
            m->keycode<MACRO_BASE_VAL || m->keycode>MACRO_HOLD_MAX_VAL) return false;
        for (int j=0;j<i;j++) if (p->macro[j].keycode==m->keycode) return false;
        for (int j=0;j<m->length;j++) if (!dd_usage(m->key[j])) return false;
    }
    for (int i=0;i<p->count;i++) {
        const dd_layer *l=&p->layer[i];
        unsigned char active;
        memcpy(&active,&l->active,1);
        if (active>1 || !l->name[0] || !memchr(l->name,0,sizeof l->name) ||
            !l->uuid_str[0] || !memchr(l->uuid_str,0,sizeof l->uuid_str) ||
            dd_find(p,l->uuid_str)!=i) return false;
        for (const char *s=l->uuid_str;*s;s++)
            if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-",*s)) return false;
        for (int r=0;r<MATRIX_ROWS;r++) for (int c=0;c<MATRIX_COLS;c++)
            if (!memchr(l->key_map_names[r][c],0,sizeof l->key_map_names[r][c]) ||
                !dd_known(p,l->key_map[r][c])) return false;
        for (int k=0;k<ENCODER_SIZE;k++)
            if (!dd_known(p,l->left_encoder_map[k]) || !dd_known(p,l->right_encoder_map[k])) return false;
        for (int k=0;k<GESTURE_SIZE;k++)
            if (!dd_known(p,l->gesture_map[k])) return false;
    }
    return dd_pick(p,"")>=0;
}
// Preserve v1 colors and effective peak levels. The two HSV effects used
// to multiply V by a second brightness percentage. No flash write on boot.
static inline bool dd_seed_effects(dd_profile *p)
{
    rgb_mode_t old=p->led;
    if (old.mode>9 || !dd_mode(old.mode) || old.brightness>100 ||
        old.S>100 || old.V>100 || !old.speed) return false;
    memset((uint8_t *)p+offsetof(dd_profile,old_crc),0,sizeof(*p)-offsetof(dd_profile,old_crc));
    for (unsigned i=0;i<DD_EFFECTS;i++) {
        if (!dd_mode(i)) continue;
        rgb_mode_t *v=&p->effects[i];
        *v=old;
        v->mode=i;
        if (i==2 || i==3) v->brightness=(old.brightness*old.V+50)/100;
        v->V=100;
        if (i==1 || i>=10) {
            v->rgb[0]=0; v->rgb[1]=206; v->rgb[2]=255;
            v->speed=128;
        }
    }
    p->led=p->effects[old.mode];
    return true;
}
static inline bool dd_decode(dd_profile *p,size_t n)
{
    if (n==DD_V1_BYTES) {
        if (p->magic!=DD_MAGIC || p->version!=1 || p->bytes!=n ||
            p->old_crc!=dd_crc(p,offsetof(dd_profile,old_crc)) || !dd_seed_effects(p)) return false;
        dd_seal(p,p->generation);
    } else if(n==DD_V2_BYTES || n==DD_V3_BYTES){
        uint32_t crc;
        memcpy(&crc,(uint8_t*)p+n-4,4);
        if(p->magic!=DD_MAGIC || p->version!=(n==DD_V2_BYTES?2:3) || p->bytes!=n || crc!=dd_crc(p,n-4))return false;
        memset((uint8_t*)p+n-4,0,sizeof *p-n+4);
        dd_seal(p,p->generation);
    } else if (n!=sizeof *p) return false;
    return dd_valid(p);
}
// A removed ID must have no assignments. dd_valid verifies every layer.
static inline bool dd_remove_macro(dd_profile *p,unsigned i)
{
    if(i>=p->macros || dd_behavior_uses(p->behaviors,p->macro[i].keycode))return false;
    if(!dd_program_set(&p->programs,i,NULL,0))return false;
    unsigned last=--p->macros;
    memmove(p->macro+i,p->macro+i+1,(last-i)*sizeof *p->macro);
    memset(p->macro+last,0,sizeof *p->macro);
    memmove(p->programs.length+i,p->programs.length+i+1,(last-i)*sizeof(uint16_t));
    p->programs.length[last]=0;
    return true;
}
static inline bool dd_edit(dd_profile *p,const dd_layer *l,const dd_palette *colors,bool create)
{
    int i=dd_find(p,l->uuid_str);
    if (create) {
        if (i>=0 || p->count>=MAX_LAYER) return false;
        i=p->count++;
        dd_display_create(&p->display,i,-1);
    } else if (i<0) return false;
    p->layer[i]=*l;
    p->palette[i]=*colors;
    return dd_pick(p,"")>=0;
}
// The palette belongs to the layer ID. Move the two arrays in lockstep.
static inline bool dd_move(dd_profile *p,const char *id,int to)
{
    int from=dd_find(p,id);
    if(from<0 || to<0 || to>=p->count || from==to)return false;
    dd_display_move(&p->display,from,to);
    dd_layer layer=p->layer[from];
    dd_palette colors=p->palette[from];
    int step=from<to ? 1 : -1;
    for(int i=from;i!=to;i+=step){
        p->layer[i]=p->layer[i+step];
        p->palette[i]=p->palette[i+step];
    }
    p->layer[to]=layer;
    p->palette[to]=colors;
    return true;
}
static inline bool dd_remove(dd_profile *p,const char *id)
{
    int i=dd_find(p,id);
    if (i<0 || p->count<=1) return false;
    dd_display_remove(&p->display,i);
    int tail=--p->count;
    memmove(&p->layer[i],&p->layer[i+1],(tail-i)*sizeof(dd_layer));
    memmove(&p->palette[i],&p->palette[i+1],(tail-i)*sizeof(dd_palette));
    memset(&p->layer[tail],0,sizeof(dd_layer));
    memset(&p->palette[tail],0,sizeof(dd_palette));
    return dd_pick(p,"")>=0;
}
