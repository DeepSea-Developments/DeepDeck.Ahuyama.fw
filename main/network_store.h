#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Fixed-size, versioned NVS blob. A zero count is an explicit "forget all"
// and must never resurrect the pre-upgrade ssid/pass pair.
#define DD_NETWORKS 4
#define DD_HOST_LABEL 16
typedef struct { char name[32], pass[64]; } dd_network;
typedef struct { uint8_t version, count; dd_network items[DD_NETWORKS]; } dd_saved;

static inline bool dd_hostname_valid(const char *s)
{
    size_t n = s ? strlen(s) : 0;
    if (!n || n > DD_HOST_LABEL || s[0] == '-' || s[n-1] == '-') return false;
    bool letter = false;
    for (size_t i = 0; i < n; ++i) {
        if (s[i] >= 'a' && s[i] <= 'z') letter = true;
        else if (s[i] != '-' && (s[i] < '0' || s[i] > '9')) return false;
    }
    return letter;
}

static inline int dd_network_index(const dd_saved *list, const char *name)
{
    for (int i=0; i<list->count; ++i)
        if (!strcmp(name,list->items[i].name)) return i;
    return -1;
}

static inline bool dd_saved_valid(const dd_saved *list)
{
    if (list->version != 1 || list->count > DD_NETWORKS) return false;
    for (int i=0; i<list->count; ++i) {
        const dd_network *s = &list->items[i];
        if (!s->name[0] || s->name[31] || s->pass[63] || strlen(s->pass)<8 ||
            dd_network_index(list,s->name)!=i) return false;
    }
    return true;
}

static inline bool dd_forget(dd_saved *list, const char *name)
{
    int i = dd_network_index(list,name);
    if (i < 0) return false;
    memmove(list->items+i,list->items+i+1,(list->count-i-1)*sizeof(dd_network));
    list->items[--list->count] = (dd_network){0};
    return true;
}

static inline bool dd_candidate(const dd_saved *list, const char *name,
                                const char *pass, dd_network *out)
{
    if (!name || !*name || strlen(name)>=sizeof out->name) return false;
    int i = dd_network_index(list,name);
    if (!pass) {
        if (i<0) return false;
        *out=list->items[i];
    } else {
        if (strlen(pass)<8 || strlen(pass)>=sizeof out->pass ||
            (i<0 && list->count==DD_NETWORKS)) return false;
        *out = (dd_network){0};
        strcpy(out->name,name);
        strcpy(out->pass,pass);
    }
    return true;
}

// Called only after association and DHCP on the requested network.
static inline bool dd_promote(dd_saved *list, const dd_network *joined)
{
    dd_forget(list,joined->name);
    if (list->count==DD_NETWORKS) return false;
    memmove(list->items+1,list->items,list->count*sizeof(dd_network));
    list->items[0]=*joined;
    ++list->count;
    return true;
}
