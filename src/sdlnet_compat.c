/* sdlnet_compat.c - see sdlnet_compat.h (public domain). */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include "sdlnet_compat.h"

struct sdlnet_socket { int fd; int ready; IPaddress peer; };
struct sdlnet_set { int count, max; TCPsocket *s; };

static const char *last_error = "";

static void set_error(void) { last_error = strerror(errno); }

int SDLNet_Init(void) { return 0; }
void SDLNet_Quit(void) { }
const char *SDLNet_GetError(void) { return last_error; }

int SDLNet_ResolveHost(IPaddress *address, const char *host, Uint16 port)
{
    address->port = htons(port);
    if (!host) {
        address->host = htonl(INADDR_ANY);
        return 0;
    }
    address->host = inet_addr(host);
    if (address->host == INADDR_NONE) {
        struct hostent *h = gethostbyname(host);
        if (!h) {
            last_error = "unknown host";
            return -1;
        }
        memcpy(&address->host, h->h_addr_list[0], 4);
    }
    return 0;
}

/* Only used to print addresses. A name lookup can block for a very long time on
 * OS/2 without a working DNS, so just give the numbers. */
const char *SDLNet_ResolveIP(const IPaddress *ip)
{
    static char text[32];
    struct in_addr a;

    a.s_addr = ip->host;
    strncpy(text, inet_ntoa(a), sizeof(text) - 1);
    return text;
}

static TCPsocket wrap(int fd)
{
    TCPsocket s = (TCPsocket)calloc(1, sizeof(*s));
    int one = 1;
    s->fd = fd;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (char *)&one, sizeof(one));
    return s;
}

TCPsocket SDLNet_TCP_Open(IPaddress *ip)
{
    struct sockaddr_in sa;
    int fd = socket(AF_INET, SOCK_STREAM, 0), one = 1;

    if (fd < 0) {
        set_error();
        return NULL;
    }
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = ip->port;
    sa.sin_addr.s_addr = ip->host;
    if (ip->host == htonl(INADDR_ANY)) {   /* listening socket */
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (char *)&one, sizeof(one));
        if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(fd, 5) != 0) {
            set_error();
            close(fd);
            return NULL;
        }
    } else if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        set_error();
        close(fd);
        return NULL;
    }
    return wrap(fd);
}

TCPsocket SDLNet_TCP_Accept(TCPsocket server)
{
    struct sockaddr_in sa;
    socklen_t len = sizeof(sa);
    int fd = accept(server->fd, (struct sockaddr *)&sa, &len);
    TCPsocket s;

    server->ready = 0;
    if (fd < 0) {
        set_error();
        return NULL;
    }
    s = wrap(fd);
    s->peer.host = sa.sin_addr.s_addr;
    s->peer.port = sa.sin_port;
    return s;
}

IPaddress *SDLNet_TCP_GetPeerAddress(TCPsocket sock) { return &sock->peer; }

int SDLNet_TCP_Send(TCPsocket sock, const void *data, int len)
{
    const char *p = (const char *)data;
    int sent = 0;
    while (sent < len) {
        int n = send(sock->fd, p + sent, len - sent, 0);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            set_error();
            break;
        }
        sent += n;
    }
    return sent;
}

int SDLNet_TCP_Recv(TCPsocket sock, void *data, int maxlen)
{
    int n = recv(sock->fd, data, maxlen, 0);
    sock->ready = 0;
    if (n < 0)
        set_error();
    return n;
}

void SDLNet_TCP_Close(TCPsocket sock)
{
    if (sock) {
        close(sock->fd);
        free(sock);
    }
}

SDLNet_SocketSet SDLNet_AllocSocketSet(int maxsockets)
{
    SDLNet_SocketSet set = (SDLNet_SocketSet)calloc(1, sizeof(*set));
    set->max = maxsockets;
    set->s = (TCPsocket *)calloc(maxsockets, sizeof(TCPsocket));
    return set;
}

int SDLNet_TCP_AddSocket(SDLNet_SocketSet set, TCPsocket sock)
{
    if (set->count >= set->max)
        return -1;
    set->s[set->count++] = sock;
    return set->count;
}

int SDLNet_CheckSockets(SDLNet_SocketSet set, Uint32 timeout)
{
    fd_set fds;
    struct timeval tv;
    int i, maxfd = -1, n;

    FD_ZERO(&fds);
    for (i = 0; i < set->count; i++) {
        FD_SET(set->s[i]->fd, &fds);
        if (set->s[i]->fd > maxfd)
            maxfd = set->s[i]->fd;
    }
    tv.tv_sec = timeout / 1000;
    tv.tv_usec = (timeout % 1000) * 1000;
    n = select(maxfd + 1, &fds, NULL, NULL, &tv);
    if (n < 0)
        set_error();
    for (i = 0; i < set->count; i++)
        set->s[i]->ready = n > 0 && FD_ISSET(set->s[i]->fd, &fds);
    return n;
}

int SDLNet_SocketReady(TCPsocket sock) { return sock && sock->ready; }

void SDLNet_FreeSocketSet(SDLNet_SocketSet set)
{
    if (set) {
        free(set->s);
        free(set);
    }
}

void SDLNet_Write32(Uint32 value, void *area)
{
    value = htonl(value);
    memcpy(area, &value, 4);
}

Uint32 SDLNet_Read32(const void *area)
{
    Uint32 value;
    memcpy(&value, area, 4);
    return ntohl(value);
}

/* UDP: one bound address per channel, receiving never blocks */
#define UDP_CHANNELS 32
struct sdlnet_udp {
    int fd;
    int used[UDP_CHANNELS];
    IPaddress peer[UDP_CHANNELS];
};

UDPsocket SDLNet_UDP_Open(Uint16 port)
{
    struct sockaddr_in sa;
    UDPsocket s;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);

    if (fd < 0) {
        set_error();
        return NULL;
    }
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons(port);
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) < 0) {
        set_error();
        close(fd);
        return NULL;
    }
    s = (UDPsocket)calloc(1, sizeof *s);
    if (!s) {
        close(fd);
        return NULL;
    }
    s->fd = fd;
    return s;
}

void SDLNet_UDP_Close(UDPsocket s)
{
    if (s) {
        close(s->fd);
        free(s);
    }
}

int SDLNet_UDP_Bind(UDPsocket s, int channel, const IPaddress *address)
{
    if (!s)
        return -1;
    if (channel < 0)
        for (channel = 0; channel < UDP_CHANNELS && s->used[channel]; channel++)
            ;
    if (channel < 0 || channel >= UDP_CHANNELS)
        return -1;
    s->used[channel] = 1;
    s->peer[channel] = *address;
    return channel;
}

void SDLNet_UDP_Unbind(UDPsocket s, int channel)
{
    if (s && channel >= 0 && channel < UDP_CHANNELS)
        s->used[channel] = 0;
}

int SDLNet_UDP_Send(UDPsocket s, int channel, UDPpacket *p)
{
    struct sockaddr_in sa;
    IPaddress to;

    if (!s)
        return 0;
    if (channel < 0)
        to = p->address;
    else if (channel < UDP_CHANNELS && s->used[channel])
        to = s->peer[channel];
    else
        return 0;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = to.host;
    sa.sin_port = to.port;
    p->status = sendto(s->fd, (const void *)p->data, p->len, 0, (struct sockaddr *)&sa, sizeof sa);
    if (p->status < 0) {
        set_error();
        return 0;
    }
    return 1;
}

int SDLNet_UDP_Recv(UDPsocket s, UDPpacket *p)
{
    struct sockaddr_in sa;
    struct timeval tv = { 0, 0 };
    socklen_t len = sizeof sa;
    fd_set set;
    int n, i;

    if (!s)
        return -1;
    FD_ZERO(&set);
    FD_SET(s->fd, &set);
    n = select(s->fd + 1, &set, NULL, NULL, &tv);
    if (n <= 0)
        return n;
    n = recvfrom(s->fd, (void *)p->data, p->maxlen, 0, (struct sockaddr *)&sa, &len);
    if (n < 0) {
        set_error();
        return -1;
    }
    p->len = p->status = n;
    p->address.host = sa.sin_addr.s_addr;
    p->address.port = sa.sin_port;
    p->channel = -1;
    for (i = 0; i < UDP_CHANNELS; i++)
        if (s->used[i] && s->peer[i].host == p->address.host && s->peer[i].port == p->address.port) {
            p->channel = i;
            break;
        }
    return 1;
}

UDPpacket *SDLNet_AllocPacket(int size)
{
    UDPpacket *p = (UDPpacket *)calloc(1, sizeof *p + size);

    if (p) {
        p->data = (Uint8 *)(p + 1);
        p->maxlen = size;
    }
    return p;
}

void SDLNet_FreePacket(UDPpacket *p)
{
    free(p);
}
