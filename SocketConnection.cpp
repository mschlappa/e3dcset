#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <chrono>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/tcp.h>
#include "SocketConnection.h"

static constexpr int receiveSeconds = 3;

// POSIX IPv4 client. Bound connection establishment separately from send/receive.
static bool connectWithTimeout(int fd, const sockaddr_in& address) {
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) return false;
    if (connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) < 0) {
        if (errno != EINPROGRESS) return false;
        pollfd event = {fd, POLLOUT, 0};
        int ready = poll(&event, 1, 3000);
        if (!ready) errno = ETIMEDOUT;
        if (ready <= 0) return false;
        int error = 0;
        socklen_t length = sizeof(error);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) < 0) return false;
        if (error) {
            errno = error;
            return false;
        }
    }
    return fcntl(fd, F_SETFL, flags) != -1;
}

int SocketConnect(const char* ip, int port) {
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &address.sin_addr) != 1) {
        fprintf(stderr, "Ungültige IPv4-Adresse.\n");
        return -1;
    }
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        perror("socket");
        return -1;
    }
    timeval receive = {receiveSeconds, 0};
    timeval sendTimeout = {5, 0};
    int enable = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &receive, sizeof(receive)) < 0 ||
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &sendTimeout, sizeof(sendTimeout)) < 0 ||
#ifdef SO_NOSIGPIPE
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enable, sizeof(enable)) < 0 ||
#endif
        !connectWithTimeout(fd, address)) {
        perror("SocketConnect");
        close(fd);
        return -1;
    }
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &enable, sizeof(enable));
    return fd;
}

void SocketClose(int iSocket)
{
    // sanity check
    if(iSocket >= 0) {
        shutdown(iSocket, SHUT_RD);
        close(iSocket);
    }
}

int SocketSendData(int iSocket, const unsigned char * ucBuffer, int iLength)
{
    // sanity check
    if(iSocket < 0) {
        return iSocket;
    }

#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif
    int iSentBytes = 0;
    while(iLength)
    {
        int result = send(iSocket, ucBuffer, iLength, flags);
        if(result <= 0) {
            return -1;
        }
        iSentBytes += result;
        ucBuffer += result;
        iLength -= result;
    }
    return iSentBytes;
}

int SocketRecvData(int iSocket, unsigned char * ucBuffer, int iLength)
{
    // sanity check
    if(iSocket < 0) {
        return iSocket;
    }

    using namespace std::chrono;
    const auto deadline = steady_clock::now() + seconds(receiveSeconds);
    int count = recv(iSocket, ucBuffer, iLength, 0);
    // Bei einer Signalunterbrechung nur die verbleibende Zeit abwarten.
    if (count >= 0 || errno != EINTR) return count;
    for (;;) {
        const auto left = duration_cast<milliseconds>(deadline - steady_clock::now()).count();
        pollfd event = {iSocket, POLLIN, 0};
        const int ready = left > 0 ? poll(&event, 1, int(left)) : 0;
        if (!ready) { errno = EAGAIN; return -1; }
        if (ready < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        count = recv(iSocket, ucBuffer, iLength, MSG_DONTWAIT);
        if (count >= 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK))
            return count;
    }
}
