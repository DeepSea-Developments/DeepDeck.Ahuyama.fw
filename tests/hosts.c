#include <assert.h>
#include <stdio.h>
#include "../components/ble/include/ble_hosts.h"

int main(void) {
    dd_hosts s={0};
    dd_peer a={{1}},b={{2}},c={{3}};
    assert(!strcmp(host_banner(&s),"BT wait"));
    assert(!strcmp(host_banner(&(dd_hosts){.mode=DD_OFF}),"BT off"));
    assert(!strcmp(host_banner(&(dd_hosts){.mode=DD_PAUSED}),"BT idle"));
    assert(!strcmp(host_banner(&(dd_hosts){.mode=DD_PAIR}),"BT pair"));
    assert(!strcmp(host_banner(&(dd_hosts){.mode=DD_WAITING}),"BT wait"));
    assert(!strcmp(host_banner(&(dd_hosts){.connected=true}),"BT on"));
    assert(host_allowed(&s,a,0));
    host_connected(&s,a);
    assert(!host_allowed(&s,b,1));
    assert(!host_wait(&s,&b,2));
    assert(host_wait(&s,NULL,3));
    assert(!host_allowed(&s,a,4));
    assert(host_allowed(&s,b,4));
    host_connected(&s,b);
    assert(s.connected && s.count==2 && same_host(s.active,b));
    assert(host_wait(&s,&a,UINT32_MAX-50));
    assert(!host_allowed(&s,b,50));
    assert(host_allowed(&s,a,50));
    assert(!host_allowed(&s,c,60000));
    assert(!host_allowed(&s,b,60000));
    assert(s.mode==DD_WAITING && host_allowed(&s,a,60000));
    assert(host_wait(&s,&b,60000));
    host_cancel(&s);
    assert(s.mode==DD_WAITING && host_allowed(&s,a,60000));
    host_connected(&s,b);
    assert(host_wait(&s,&a,60001));
    host_removed(&s,a);
    assert(s.mode==DD_AUTO && s.connected && host_index(&s,b)==0);
    host_removed(&s,b);
    assert(!s.connected && !s.count);
    assert(s.mode==DD_PAUSED && !host_allowed(&s,b,70000));
    assert(host_wait(&s,NULL,80000));
    assert(host_allowed(&s,b,80001));
    assert(!host_allowed(&s,b,140000) && s.mode==DD_PAUSED);
    assert(host_wait(&s,NULL,150000));
    host_connected(&s,b);
    host_pause(&s);
    s.connected=false;
    assert(!host_allowed(&s,b,999999) && !host_allowed(&s,c,999999));
    assert(host_wait(&s,&b,UINT32_MAX-5));
    assert(host_allowed(&s,b,10) && !host_allowed(&s,c,10));
    host_cancel(&s);
    assert(!host_allowed(&s,b,11));
    assert(host_wait(&s,&b,20));
    assert(host_allowed(&s,b,25020) && s.mode==DD_WAITING);
    assert(host_allowed(&s,b,86400000) && !host_allowed(&s,c,86400000));
    host_connected(&s,b);
    s.connected=false; // accidental link loss still reconnects
    assert(host_allowed(&s,b,22) && s.mode==DD_AUTO);
    host_removed(&s,b);
    puts("Manual disconnect, explicit resume, last-host removal and cancel PASS");
    for (int i=0;i<DD_HOSTS;i++) host_connected(&s,(dd_peer){{i+10}});
    assert(!host_wait(&s,NULL,0));
    assert(!host_allowed(&s,c,0));
    puts("Bluetooth selection, pairing, timeout, capacity and removal PASS");
}
