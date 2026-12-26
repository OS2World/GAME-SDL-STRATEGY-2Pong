/* sdlnet_compat.h - the part of the SDL_net 1.2/2.0 TCP API used here, on BSD sockets
 * (public domain). SDL3_net has a different API. */
#ifndef SDLNET_COMPAT_H
#define SDLNET_COMPAT_H

#include <SDL3/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { Uint32 host; Uint16 port; } IPaddress;   /* network byte order */
typedef struct sdlnet_socket *TCPsocket;
typedef struct sdlnet_set *SDLNet_SocketSet;

int SDLNet_Init(void);
void SDLNet_Quit(void);
const char *SDLNet_GetError(void);
int SDLNet_ResolveHost(IPaddress *address, const char *host, Uint16 port);
const char *SDLNet_ResolveIP(const IPaddress *ip);
TCPsocket SDLNet_TCP_Open(IPaddress *ip);
TCPsocket SDLNet_TCP_Accept(TCPsocket server);
IPaddress *SDLNet_TCP_GetPeerAddress(TCPsocket sock);
int SDLNet_TCP_Send(TCPsocket sock, const void *data, int len);
int SDLNet_TCP_Recv(TCPsocket sock, void *data, int maxlen);
void SDLNet_TCP_Close(TCPsocket sock);
SDLNet_SocketSet SDLNet_AllocSocketSet(int maxsockets);
int SDLNet_TCP_AddSocket(SDLNet_SocketSet set, TCPsocket sock);
int SDLNet_CheckSockets(SDLNet_SocketSet set, Uint32 timeout);
int SDLNet_SocketReady(TCPsocket sock);
void SDLNet_FreeSocketSet(SDLNet_SocketSet set);
/* UDP */
typedef struct sdlnet_udp *UDPsocket;
typedef struct { int channel; Uint8 *data; int len, maxlen, status; IPaddress address; } UDPpacket;

UDPsocket SDLNet_UDP_Open(Uint16 port);
void SDLNet_UDP_Close(UDPsocket sock);
int SDLNet_UDP_Bind(UDPsocket sock, int channel, const IPaddress *address);
void SDLNet_UDP_Unbind(UDPsocket sock, int channel);
int SDLNet_UDP_Send(UDPsocket sock, int channel, UDPpacket *packet);
int SDLNet_UDP_Recv(UDPsocket sock, UDPpacket *packet);
UDPpacket *SDLNet_AllocPacket(int size);
void SDLNet_FreePacket(UDPpacket *packet);

void SDLNet_Write32(Uint32 value, void *area);
Uint32 SDLNet_Read32(const void *area);

#ifdef __cplusplus
}
#endif

#endif
