#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "portal.h"

// Reuse the Wi-Fi worker and its stack. Bind only to the AP address and
// close before station startup. A phone can still open the IP if DNS fails.
static int open_portal(void)
{
    int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if (fd<0) return -1;
    struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(53),
        .sin_addr.s_addr=inet_addr("192.168.4.1")};
    if (bind(fd,(struct sockaddr *)&local,sizeof local)<0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void poll_portal(int fd)
{
    uint8_t buf[512];
    for (int i=0;i<4;++i) {
        struct sockaddr_in client={0};
        socklen_t size=sizeof client;
        int len=recvfrom(fd,buf,sizeof buf,MSG_DONTWAIT,(struct sockaddr *)&client,&size);
        if (len<=0) break;
        if ((ntohl(client.sin_addr.s_addr)&0xffffff00u)!=0xc0a80400u) continue;
        size_t out=dd_dns_reply(buf,len,sizeof buf);
        if (out) sendto(fd,buf,out,MSG_DONTWAIT,(struct sockaddr *)&client,size);
    }
}
