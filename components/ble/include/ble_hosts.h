#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

// Bluedroid owns all bond keys. Retain only peer identities here.
#define DD_HOSTS 15
typedef struct {uint8_t id[6];} dd_peer;
typedef enum {DD_AUTO,DD_PAIR,DD_SWITCH,DD_PAUSED} dd_host_mode;
typedef struct {
    dd_peer hosts[DD_HOSTS],target,active;
    unsigned count;
    bool connected, resume_paused;
    dd_host_mode mode;
    uint32_t until;
} dd_hosts;
static inline bool same_host(dd_peer a,dd_peer b){return !memcmp(a.id,b.id,6);}
static inline int host_index(const dd_hosts *s,dd_peer peer){
    for(unsigned i=0;i<s->count;i++)if(same_host(s->hosts[i],peer))return (int)i;
    return -1;
}
static inline void host_pause(dd_hosts *s){
    s->mode=DD_PAUSED;
    s->resume_paused=true;
}
static inline void host_cancel(dd_hosts *s){
    s->mode=s->resume_paused?DD_PAUSED:DD_AUTO;
}
static inline void host_expire(dd_hosts *s,uint32_t now){
    if((s->mode==DD_PAIR || s->mode==DD_SWITCH) && (int32_t)(now-s->until)>=0)
        host_cancel(s);
}
static inline bool host_wait(dd_hosts *s,const dd_peer *target,uint32_t now){
    s->resume_paused=s->mode==DD_PAUSED;
    if(target){
        if(host_index(s,*target)<0)return false;
        s->target=*target;
        s->mode=DD_SWITCH;
    }else{
        if(s->count>=DD_HOSTS)return false;
        s->mode=DD_PAIR;
    }
    s->until=now+60000;
    return true;
}
static inline bool host_allowed(dd_hosts *s,dd_peer peer,uint32_t now){
    host_expire(s,now);
    if(s->mode==DD_PAUSED)return false;
    if(s->mode==DD_SWITCH)return same_host(peer,s->target);
    int known=host_index(s,peer);
    if(s->mode==DD_PAIR)return known<0 && s->count<DD_HOSTS;
    return known>=0 || !s->count;
}
static inline void host_connected(dd_hosts *s,dd_peer peer){
    if(host_index(s,peer)<0 && s->count<DD_HOSTS)s->hosts[s->count++]=peer;
    s->active=peer;s->connected=true;s->mode=DD_AUTO;s->resume_paused=false;
}
static inline void host_removed(dd_hosts *s,dd_peer peer){
    int idx=host_index(s,peer);
    if(idx<0)return;
    s->hosts[idx]=s->hosts[--s->count];
    if(s->connected&&same_host(s->active,peer))s->connected=false;
    if(!s->count)host_pause(s);
    else if(s->mode==DD_SWITCH && same_host(s->target,peer))host_cancel(s);
}
void dd_hosts_read(dd_hosts *out);
bool dd_host_wait(const dd_peer *target);
void dd_host_cancel(void);
bool dd_host_remove(dd_peer peer);
bool dd_host_accept(const uint8_t *addr);
bool dd_host_pause(void);
void disconnect_ble(void);
