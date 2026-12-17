#pragma once
#include "behavior_defs.h"

// Only the main input consumer advances these timers. Definitions and layer
// positions are immutable during a pass, including simultaneous key edges.
typedef struct {
    uint32_t dance_at,leader_at,pressed_at[16];
    uint16_t consumed,holding,candidates,clicks;
    uint8_t dual[16],dance_pos,dance_index,depth,source;
} dd_behavior_state;
typedef enum { BEH_TAP, BEH_DOWN, BEH_UP, BEH_HINT } dd_behavior_op;
typedef void (*dd_behavior_output)(void *arg,dd_behavior_op op,unsigned pos,uint16_t action);

static inline void dd_end_leader(dd_behavior_state *s,dd_behavior_output send,void *arg)
{
    s->candidates=0;
    send(arg,BEH_HINT,0,0);
}
static inline void dd_cancel_behaviors(dd_behavior_state *s,dd_behavior_output send,void *arg)
{
    for(unsigned pos=0;pos<16;pos++)if(s->holding&(1u<<pos))send(arg,BEH_UP,pos,0);
    if(s->candidates)dd_end_leader(s,send,arg);
    // Swallow releases of cancelled physical presses without touching keys
    // which were already held independently on the previous layer.
    *s=(dd_behavior_state){.consumed=s->consumed};
}
static inline void dd_finish_dance(dd_behavior_state *s,const dd_behavior_bank *b,
                                   dd_behavior_output send,void *arg)
{
    const dd_dance *d=&b->dance[s->dance_index-1];
    for(unsigned j=0;j<6;j++)if(s->clicks && d->count[j]==s->clicks){
        send(arg,BEH_TAP,s->dance_pos,d->action[j]);
        break;
    }
    s->dance_index=0;
    s->clicks=0;
}
static inline void dd_behavior_tick(dd_behavior_state *s,const dd_behavior_bank *b,uint32_t now,
                                    bool interrupt,dd_behavior_output send,void *arg)
{
    if(s->candidates && now-s->leader_at>=b->timeout)dd_end_leader(s,send,arg);
    if(s->dance_index && !(s->consumed&(1u<<s->dance_pos)) &&
       (interrupt || now-s->dance_at>=b->dance[s->dance_index-1].ms))
        dd_finish_dance(s,b,send,arg);
    for(unsigned i=0;i<16;i++){
        if(!s->dual[i] || (s->holding&(1u<<i)))continue;
        const dd_dual *m=&b->dual[s->dual[i]-1];
        if(interrupt || now-s->pressed_at[i]>=m->ms){
            s->holding|=1u<<i;
            send(arg,BEH_DOWN,i,m->hold);
        }
    }
}
static inline void dd_leader_step(dd_behavior_state *s,const dd_behavior_bank *b,
                                   unsigned pos,uint32_t now,dd_behavior_output send,void *arg)
{
    bool start=!s->candidates;
    if(start){s->source=pos;s->depth=0;}
    else if(s->source==pos){dd_end_leader(s,send,arg);return;}
    uint16_t choices=0,next=0;
    for(unsigned i=0;i<DD_LK;i++){
        const dd_sequence *q=b->leader+i;
        if(!q->len)continue;
        unsigned depth=s->depth;
        if(!start){
            if(!(s->candidates&(1u<<i)) || dd_step(q,depth++)!=pos)continue;
            if(depth==q->len){
                dd_end_leader(s,send,arg);
                send(arg,BEH_TAP,pos,q->action);
                return;
            }
        }
        // The source is reserved for cancel. Exclude the whole path before
        // suggesting a prefix the owner would never be able to complete.
        if(start){
            bool reserved=false;
            for(unsigned k=0;k<q->len;k++)if(dd_step(q,k)==s->source)reserved=true;
            if(reserved)continue;
        }
        choices|=1u<<dd_step(q,depth);
        next|=1u<<i;
    }
    if(!start)s->depth++;
    s->leader_at=now;
    s->candidates=next;
    send(arg,BEH_HINT,s->depth,choices);
}
static inline bool dd_behavior_key(dd_behavior_state *s,const dd_behavior_bank *b,
                                   unsigned pos,unsigned code,bool down,uint32_t now,
                                   dd_behavior_output send,void *arg)
{
    if(pos>=16)return true;
    uint16_t bit=1u<<pos;
    if(down && (s->consumed&bit))return true;
    if(down && code>=400 && code<=402 && !s->candidates){
        dd_cancel_behaviors(s,send,arg);
        return false;
    }
    dd_behavior_tick(s,b,now,false,send,arg);
    if(!down){
        if(!(s->consumed&bit))return false;
        s->consumed&=~bit;
        if(s->dual[pos]){
            const dd_dual *m=&b->dual[s->dual[pos]-1];
            if(s->holding&bit)send(arg,BEH_UP,pos,0);
            else send(arg,BEH_TAP,pos,m->tap);
            s->holding&=~bit;
            s->dual[pos]=0;
        }else if(s->dance_index && pos==s->dance_pos){
            s->dance_at=now;
            if(s->clicks<256)s->clicks++;
        }
        return true;
    }
    if(s->candidates){
        s->consumed|=bit;
        dd_leader_step(s,b,pos,now,send,arg);
        return true;
    }
    // A different press finishes a released dance and promotes pending holds
    // before composing that press. Continued taps on the same key stay grouped.
    if(!s->dance_index || s->dance_pos!=pos){
        dd_behavior_tick(s,b,now,true,send,arg);
        if(s->dance_index)dd_finish_dance(s,b,send,arg);
    }
    if(code<601 || code>DD_LEADER)return false;
    s->consumed|=bit;
    if(code==DD_LEADER)dd_leader_step(s,b,pos,now,send,arg);
    else if(code<=650){
        for(unsigned i=0;i<DD_TD;i++)if(b->dance[i].id==code-600){
            s->dance_index=i+1;
            s->dance_pos=pos;
            break;
        }
    }else{
        for(unsigned i=0;i<DD_MT;i++)if(b->dual[i].id==code-650){
            s->dual[pos]=i+1;
            s->pressed_at[pos]=now;
            break;
        }
    }
    return true;
}
