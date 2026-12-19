// Exercise the real transport without binding a port or contacting a network.
#include "SocketConnection.h"
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/socket.h>
#include <sys/time.h>
#include <signal.h>
#include <unistd.h>

static volatile sig_atomic_t sender;
static void interruptRead(int) {
    const int saved = errno;
    if (write(sender, "x", 1) != 1) _exit(2);
    errno = saved;
}

int main() {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    const unsigned char message[] = "fixture";
    unsigned char received[sizeof(message)] = {};
    assert(SocketSendData(pair[0], message, sizeof(message)) == int(sizeof(message)));
    assert(SocketRecvData(pair[1], received, sizeof(received)) == int(sizeof(message)));
    assert(!memcmp(message, received, sizeof(message)));
    // Interrupt a blocking recv and provide the byte from the signal handler.
    struct sigaction action = {}, previous = {};
    action.sa_handler = interruptRead;
    sigemptyset(&action.sa_mask);
    assert(sigaction(SIGALRM, &action, &previous) == 0);
    sender = pair[0];
    itimerval timer = {};
    timer.it_value.tv_usec = 30000;
    assert(setitimer(ITIMER_REAL, &timer, nullptr) == 0);
    assert(SocketRecvData(pair[1], received, 1) == 1 && received[0] == 'x');
    assert(sigaction(SIGALRM, &previous, nullptr) == 0);
    SocketClose(pair[0]);
    assert(SocketRecvData(pair[1], received, sizeof(received)) == 0);
    SocketClose(pair[1]);
    puts("Local socket pair and orderly close: OK");
}
