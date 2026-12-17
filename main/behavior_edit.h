#pragma once
#include "profile_core.h"

typedef struct {
    uint16_t id,ms,tap,hold,action;
    char name[13];
    uint8_t count[6],path[10],length;
    uint16_t taps[6];
} dd_behavior_change;
enum { DD_CREATE, DD_UPDATE, DD_DELETE, DD_CLEAR };

static bool dd_behavior_assigned(const dd_profile *p,unsigned code)
{
    for(unsigned i=0;i<p->count;i++)
        for(unsigned j=0;j<16;j++)
            if(p->layer[i].key_map[j/4][j%4]==code)return true;
    return false;
}

// A definition and its optional assignment are committed together. Missing
// IDs on old layouts must not become active by allocating a new definition.
static bool dd_behavior_edit(dd_profile *p,const dd_behavior_change *v,unsigned op,int layer,unsigned pos)
{
    if(layer>=p->count || pos>=16 || op>DD_CLEAR)return false;
    dd_layer *target=layer>=0?p->layer+layer:NULL;
    if(op==DD_CLEAR){
        if(!target)return false;
        uint16_t *action=&target->key_map[pos/4][pos%4];
        if(*action<601 || *action>DD_LEADER)return false;
        *action=0;
        strcpy(target->key_map_names[pos/4][pos%4],"Empty");
        return true;
    }
    if(v->id<601 || v->id>715 || (op==DD_DELETE && target))return false;
    dd_behavior_bank b;
    memcpy(&b,p->behaviors,sizeof b);
    unsigned code=v->id>700?DD_LEADER:v->id;
    if(v->id<=700 && op!=DD_UPDATE && dd_behavior_assigned(p,code))return false;
    bool create=op==DD_CREATE;
    if(v->id<=650){
        dd_dance *d=NULL;
        for(unsigned i=0;i<DD_TD;i++){
            if(b.dance[i].id==v->id-600){if(create)return false;d=&b.dance[i];}
            else if(create && !b.dance[i].id && !d)d=&b.dance[i];
        }
        if(!d)return false;
        *d=(dd_dance){0};
        if(op!=DD_DELETE){
            d->id=v->id-600;
            d->ms=v->ms;
            memcpy(d->name,v->name,sizeof d->name);
            memcpy(d->count,v->count,sizeof d->count);
            memcpy(d->action,v->taps,sizeof d->action);
        }
    }else if(v->id<=700){
        dd_dual *m=NULL;
        for(unsigned i=0;i<DD_MT;i++){
            if(b.dual[i].id==v->id-650){if(create)return false;m=&b.dual[i];}
            else if(create && !b.dual[i].id && !m)m=&b.dual[i];
        }
        if(!m)return false;
        *m=(dd_dual){0};
        if(op!=DD_DELETE){
            *m=(dd_dual){.id=v->id-650,.tap=v->tap,.hold=v->hold,.ms=v->ms};
            memcpy(m->name,v->name,sizeof m->name);
        }
    }else{
        dd_sequence *s=&b.leader[v->id-DD_LEADER];
        if(create==(s->len!=0))return false;
        *s=(dd_sequence){0};
        if(op!=DD_DELETE){
            if(!v->length || v->length>10)return false;
            b.timeout=v->ms;
            s->action=v->action;
            memcpy(s->name,v->name,sizeof s->name);
            for(unsigned i=0;i<v->length;i++){
                if(v->path[i]>15 || (target && v->path[i]==pos))return false;
                dd_add_step(s,v->path[i]);
            }
        }else if(dd_behavior_assigned(p,code)){
            bool any=false;
            for(unsigned i=0;i<DD_LK;i++)if(b.leader[i].len)any=true;
            if(!any)return false;
        }
    }
    if(!dd_valid_bank(&b))return false;
    memcpy(p->behaviors,&b,sizeof b);
    if(!dd_behavior_links(p))return false;
    if(target){
        char *label=target->key_map_names[pos/4][pos%4];
        target->key_map[pos/4][pos%4]=code;
        if(code==DD_LEADER)strcpy(label,"Leader");
        else{
            size_t n=strlen(v->name);
            if(n>6)n=6;
            while(n && ((unsigned char)v->name[n]&0xc0)==0x80)n--;
            memcpy(label,v->name,n);
            label[n]=0;
        }
    }
    return true;
}
