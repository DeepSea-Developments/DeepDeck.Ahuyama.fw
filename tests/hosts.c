#include <assert.h>
#include <stdio.h>
#include "../components/ble/include/ble_hosts.h"

int main(void) {
    dd_hosts s={0};
    dd_peer a={{1}},b={{2}},c={{3}};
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
    assert(host_allowed(&s,b,60000));
    assert(s.mode==DD_AUTO);
    assert(host_wait(&s,&a,60001));
    host_removed(&s,a);
    assert(s.mode==DD_AUTO && s.connected && host_index(&s,b)==0);
    host_removed(&s,b);
    assert(!s.connected && !s.count);
    for (int i=0;i<DD_HOSTS;i++) host_connected(&s,(dd_peer){{i+10}});
    assert(!host_wait(&s,NULL,0));
    assert(!host_allowed(&s,c,0));
    puts("Bluetooth selection, pairing, timeout, capacity and removal PASS");
}
