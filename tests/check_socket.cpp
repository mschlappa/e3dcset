// Exercise the real transport without binding a port or contacting a network.
#include "SocketConnection.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <sys/socket.h>

int main() {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    const unsigned char message[] = "fixture";
    unsigned char received[sizeof(message)] = {};
    assert(SocketSendData(pair[0], message, sizeof(message)) == int(sizeof(message)));
    assert(SocketRecvData(pair[1], received, sizeof(received)) == int(sizeof(message)));
    assert(!memcmp(message, received, sizeof(message)));
    SocketClose(pair[0]);
    assert(SocketRecvData(pair[1], received, sizeof(received)) == 0);
    SocketClose(pair[1]);
    puts("Local socket pair and orderly close: OK");
}
