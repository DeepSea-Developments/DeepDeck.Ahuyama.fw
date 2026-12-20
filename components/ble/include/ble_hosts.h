#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

// Bluedroid owns all bond keys. Retain only peer identities here.
#define DD_HOSTS 15
typedef struct {uint8_t id[6];} dd_peer;
typedef enum {DD_AUTO,DD_PAIR,DD_SWITCH,DD_PAUSED,DD_OFF,DD_WAITING} dd_host_mode;
typedef struct {
    dd_peer hosts[DD_HOSTS],target,active,prior_target;
    uint8_t names[DD_HOSTS];
    unsigned count;
    bool connected;
    dd_host_mode mode,prior_mode;
    uint32_t until;
} dd_hosts;
static inline bool same_host(dd_peer a,dd_peer b){return !memcmp(a.id,b.id,6);}
static inline int host_index(const dd_hosts *s,dd_peer peer){
    for(unsigned i=0;i<s->count;i++)if(same_host(s->hosts[i],peer))return (int)i;
    return -1;
}
// Seven 5px characters fit beside the longest Wi-Fi banner.
static inline const char *host_banner(const dd_hosts *s){
    if(s->mode==DD_OFF)return "BT off";
    if(s->mode==DD_PAUSED)return "BT idle";
    if(s->mode==DD_PAIR)return "BT pair";
    if(s->mode==DD_SWITCH || s->mode==DD_WAITING)return "BT wait";
    return s->connected?"BT on":"BT wait";
}
static inline bool host_listening(const dd_hosts *s){
    return s->mode!=DD_OFF && s->mode!=DD_PAUSED && !s->connected;
}
static inline void host_pause(dd_hosts *s){
    if(s->mode!=DD_OFF)s->mode=DD_PAUSED;
}
static inline void host_cancel(dd_hosts *s){
    if(s->mode!=DD_SWITCH && s->mode!=DD_PAIR)return;
    s->mode=s->prior_mode;
    s->target=s->prior_target;
    if(s->mode==DD_WAITING && host_index(s,s->target)<0)s->mode=DD_PAUSED;
}
static inline void host_expire(dd_hosts *s,uint32_t now){
    if((int32_t)(now-s->until)<0)return;
    // The countdown only limits time spent on the OLED. Keep listening
    // for the selected host so a late wake cannot route keys elsewhere.
    if(s->mode==DD_SWITCH)s->mode=DD_WAITING;
    else if(s->mode==DD_PAIR)host_cancel(s);
}
static inline bool host_wait(dd_hosts *s,const dd_peer *target,uint32_t now){
    if(s->mode==DD_OFF || s->mode==DD_PAIR || s->mode==DD_SWITCH)return false;
    if(target ? host_index(s,*target)<0 : s->count>=DD_HOSTS)return false;
    s->prior_mode=s->mode;
    s->prior_target=s->target;
    if(target)s->target=*target;
    s->mode=target?DD_SWITCH:DD_PAIR;
    s->until=now+(target?25000u:45000u);
    return true;
}
static inline bool host_allowed(dd_hosts *s,dd_peer peer,uint32_t now){
    host_expire(s,now);
    if(s->mode==DD_PAUSED || s->mode==DD_OFF)return false;
    if(s->mode==DD_SWITCH || s->mode==DD_WAITING)return same_host(peer,s->target);
    int known=host_index(s,peer);
    if(s->mode==DD_PAIR)return known<0 && s->count<DD_HOSTS;
    return known>=0 || !s->count;
}
static inline void host_connected(dd_hosts *s,dd_peer peer){
    if(host_index(s,peer)<0 && s->count<DD_HOSTS){
        s->names[s->count]=0;
        s->hosts[s->count++]=peer;
    }
    s->active=peer;s->connected=true;s->mode=DD_AUTO;
}
static inline void host_removed(dd_hosts *s,dd_peer peer){
    int idx=host_index(s,peer);
    if(idx<0)return;
    s->hosts[idx]=s->hosts[--s->count];
    s->names[idx]=s->names[s->count];
    s->names[s->count]=0;
    if(s->connected&&same_host(s->active,peer))s->connected=false;
    if(!s->count)host_pause(s);
    else if(s->mode==DD_SWITCH && same_host(s->target,peer))host_cancel(s);
    else if(s->mode==DD_WAITING && same_host(s->target,peer))host_pause(s);
}
// The index is stored on the deck. Extend the list only at the end.
extern const char *const dd_host_names[];
extern const unsigned dd_host_name_count;
static inline bool host_name_available(const dd_hosts *s,dd_peer peer,uint8_t name){
    if(name>=dd_host_name_count)return false;
    if(!name)return true;
    for(unsigned i=0;i<s->count;i++)
        if(s->names[i]==name && !same_host(s->hosts[i],peer))return false;
    return true;
}
bool dd_host_rename(dd_peer peer,uint8_t name);
void dd_hosts_read(dd_hosts *out);
bool dd_host_wait(const dd_peer *target);
void dd_host_cancel(void);
bool dd_host_remove(dd_peer peer);
bool dd_host_open(const uint8_t *addr);
bool dd_host_accept(const uint8_t *addr);
bool dd_host_pause(void);
bool dd_host_power(bool enabled);
void disconnect_ble(void);
