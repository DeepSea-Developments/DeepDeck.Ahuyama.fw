#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

// The profile owns a fixed 1024-byte field. IDs survive slot reorder and may
// be sparse on migrated decks. Positions are zero-based nibbles, never strings.
enum { DD_TD=10, DD_MT=15, DD_LK=15, DD_BEHAVIOR_TAG=0xB301, DD_LEADER=701 };
typedef struct {
    uint16_t ms,action[6];
    uint8_t count[6],id;
    char name[13];
} dd_dance;
typedef struct {
    uint16_t ms,tap,hold;
    uint8_t id;
    char name[13];
} dd_dual;
typedef struct {
    uint16_t action;
    char name[13];
    uint8_t len,path[5],reserved;
} dd_sequence;
typedef struct {
    uint16_t tag,timeout;
    dd_dance dance[DD_TD];
    dd_dual dual[DD_MT];
    dd_sequence leader[DD_LK];
} dd_behavior_bank;
_Static_assert(sizeof(dd_behavior_bank)==974,"Keep behavior layout stable");

static inline uint8_t dd_step(const dd_sequence *s,unsigned n)
{
    return (s->path[n/2]>>((n%2)*4))&15;
}
static inline void dd_add_step(dd_sequence *s,unsigned pos)
{
    unsigned n=s->len++;
    s->path[n/2]|=(pos&15)<<((n%2)*4);
}
static inline bool dd_behavior_hid(unsigned k)
{
    return (k>=4 && k<=164) || (k>=224 && k<=231);
}
static inline bool dd_behavior_action(unsigned k)
{
    return dd_behavior_hid(k) || (k>=168 && k<=174) || (k>=500 && k<=600);
}
static inline bool dd_behavior_name(const char *name)
{
    if(!*name || !memchr(name,0,13))return false;
    for(;*name;name++)if((unsigned char)*name<32)return false;
    return true;
}
static inline bool dd_valid_bank(const dd_behavior_bank *b)
{
    if(b->tag!=DD_BEHAVIOR_TAG || b->timeout<300 || b->timeout>5000)return false;
    for(unsigned i=0;i<DD_TD;i++){
        const dd_dance *d=b->dance+i;
        if(!d->id)continue;
        if(!dd_behavior_name(d->name) || d->id>50 || d->ms<100 || d->ms>1000 || !d->count[0])return false;
        for(unsigned j=0;j<i;j++)if(b->dance[j].id==d->id)return false;
        for(unsigned k=0;k<6;k++){
            if(!d->count[k]){if(d->action[k])return false;continue;}
            if(!dd_behavior_action(d->action[k]))return false;
            for(unsigned j=0;j<k;j++)if(d->count[j]==d->count[k])return false;
        }
    }
    for(unsigned i=0;i<DD_MT;i++){
        const dd_dual *m=b->dual+i;
        if(!m->id)continue;
        if(!dd_behavior_name(m->name) || m->id>50 || m->ms<100 || m->ms>1500 ||
           !dd_behavior_action(m->tap) || !dd_behavior_hid(m->hold))return false;
        for(unsigned j=0;j<i;j++)if(b->dual[j].id==m->id)return false;
    }
    for(unsigned i=0;i<DD_LK;i++){
        const dd_sequence *s=b->leader+i;
        if(!s->len)continue;
        if(!dd_behavior_name(s->name) || s->len>10 || !dd_behavior_action(s->action))return false;
        for(unsigned j=0;j<i;j++){
            const dd_sequence *t=b->leader+j;
            if(!t->len)continue;
            unsigned k=0;
            while(k<t->len && k<s->len && dd_step(t,k)==dd_step(s,k))k++;
            if(k==s->len || k==t->len)return false;
        }
    }
    return true;
}
static inline bool dd_empty_behaviors(const uint8_t data[1024])
{
    for(unsigned i=0;i<1024;i++)if(data[i])return false;
    return true;
}
static inline bool dd_behavior_valid(const uint8_t data[1024])
{
    dd_behavior_bank b;
    memcpy(&b,data,sizeof b);
    return b.tag ? dd_valid_bank(&b) : dd_empty_behaviors(data);
}
static inline bool dd_behavior_uses(const uint8_t data[1024],uint16_t action)
{
    dd_behavior_bank b;
    memcpy(&b,data,sizeof b);
    for(unsigned i=0;i<DD_TD;i++)if(b.dance[i].id)
        for(unsigned j=0;j<6;j++)if(b.dance[i].action[j]==action)return true;
    for(unsigned i=0;i<DD_MT;i++)if(b.dual[i].id && b.dual[i].tap==action)return true;
    for(unsigned i=0;i<DD_LK;i++)if(b.leader[i].len && b.leader[i].action==action)return true;
    return false;
}
