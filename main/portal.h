#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Setup only. Answer one ordinary question in place. No compression pointers
// in incoming names, forwarding, authority data or caching beyond the AP.
static inline size_t dd_dns_reply(uint8_t *b,size_t len,size_t capacity)
{
    if (len<17 || len>capacity || (b[2]&0xfe) || b[4]!=0 || b[5]!=1 ||
        b[6] || b[7] || b[8] || b[9]) return 0;
    size_t pos=12;
    while (pos<len && b[pos]) {
        size_t n=b[pos++];
        if (n>63 || n>len-pos) return 0;
        pos+=n;
    }
    if (pos==12 || pos>=12+255 || pos+5>len) return 0;
    ++pos;
    unsigned type=((unsigned)b[pos]<<8)|b[pos+1];
    if (b[pos+2] || b[pos+3]!=1) return 0;
    pos+=4;
    static const uint8_t answer[]={0xc0,12,0,1,0,1,0,0,0,0,0,4,192,168,4,1};
    bool ipv4=type==1 || type==255;
    if (ipv4 && capacity-pos<sizeof answer) return 0;
    b[2]=0x84|(b[2]&1);
    b[3]=0;
    b[7]=ipv4;
    b[10]=b[11]=0;
    if (ipv4) {
        memcpy(b+pos,answer,sizeof answer);
        pos+=sizeof answer;
    }
    return pos;
}

static inline bool dd_portal_path(bool setup,const char *uri)
{
    return setup && strncmp(uri,"/api/",5) && strcmp(uri,"/api") &&
           strncmp(uri,"/favicon",8);
}
