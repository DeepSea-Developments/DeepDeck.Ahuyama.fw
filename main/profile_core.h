#pragma once
// Pointer-free, fixed-width little-endian Ahuyama profile. Version 1 is
// deliberately independent of credentials, radio bonds and diagnostic state.
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#define DD_MAGIC 0x31445044u
#define DD_LIMIT_MACRO 40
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
    uint32_t crc;
} dd_profile;
_Static_assert(sizeof(dd_profile)==4228, "Change the schema and migrate existing backups");
static inline uint32_t dd_checksum(const dd_profile *p)
{
    uint32_t crc=UINT32_MAX;
    const unsigned char *data=(const unsigned char *)p;
    for (size_t i=0;i<offsetof(dd_profile,crc);i++) {
        crc^=data[i];
        for (int j=0;j<8;j++) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    return ~crc;
}
static inline void dd_seal(dd_profile *p, uint32_t generation)
{
    p->magic=DD_MAGIC;
    p->version=1;
    p->bytes=sizeof(*p);
    p->generation=generation;
    p->crc=dd_checksum(p);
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
static inline bool dd_valid(const dd_profile *p)
{
    if (p->magic!=DD_MAGIC || p->version!=1 || p->bytes!=sizeof(*p) ||
        p->crc!=dd_checksum(p) || !p->count || p->count>MAX_LAYER ||
        p->macros>DD_LIMIT_MACRO || p->enabled>1 || p->threshold<5 ||
        p->threshold>40 || p->led.brightness>100 || p->led.S>100 ||
        p->led.V>100 || !p->led.speed ||
        (p->led.mode>5 && p->led.mode!=8 && p->led.mode!=9)) return false;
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
static inline bool dd_edit(dd_profile *p,const dd_layer *l,const dd_palette *colors,bool create)
{
    int i=dd_find(p,l->uuid_str);
    if (create) {
        if (i>=0 || p->count>=MAX_LAYER) return false;
        i=p->count++;
    } else if (i<0) return false;
    p->layer[i]=*l;
    p->palette[i]=*colors;
    return dd_pick(p,"")>=0;
}
static inline bool dd_remove(dd_profile *p,const char *id)
{
    int i=dd_find(p,id);
    if (i<0 || p->count<=1) return false;
    int tail=--p->count;
    memmove(&p->layer[i],&p->layer[i+1],(tail-i)*sizeof(dd_layer));
    memmove(&p->palette[i],&p->palette[i+1],(tail-i)*sizeof(dd_palette));
    memset(&p->layer[tail],0,sizeof(dd_layer));
    memset(&p->palette[tail],0,sizeof(dd_palette));
    return dd_pick(p,"")>=0;
}
