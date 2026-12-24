#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <sys/socket.h>
#include <unistd.h>

enum { probe_port = 32145, frame_size = 12, max_packets_per_frame = 8 };

static int open_host(void)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        printf("Socket error: %s\n", strerror(errno));
        return -1;
    }

    struct sockaddr_in local = {.sin_family = AF_INET, .sin_port = htons(probe_port)};
    if (bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0) {
        printf("Unable to listen on UDP %d: %s\n", probe_port, strerror(errno));
        close(fd);
        return -1;
    }

    struct in_addr ip = {.s_addr = (in_addr_t)gethostid()};
    char address[INET_ADDRSTRLEN];
    if (ip.s_addr != INADDR_ANY && ip.s_addr != INADDR_NONE &&
        inet_ntop(AF_INET, &ip, address, sizeof(address)) != NULL) {
        printf("Hosting at %s:%d. B: stop\n", address, probe_port);
    } else {
        printf("Hosting on UDP %d. Find the LAN IPv4 in system settings. B: stop\n", probe_port);
    }
    return fd;
}

static bool serve_host(int fd)
{
    static const unsigned char header[] = {'L', 'A', 'N', 'P', 1, 1, 0, 0};
    for (int i = 0; i < max_packets_per_frame; ++i) {
        unsigned char frame[frame_size + 1];
        struct sockaddr_in peer;
        socklen_t peer_size = sizeof(peer);
        ssize_t count = recvfrom(fd, frame, sizeof(frame), MSG_DONTWAIT,
                                 (struct sockaddr *)&peer, &peer_size);
        if (count < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                return true;
            printf("UDP receive error: %s\n", strerror(errno));
            return false;
        }
        if (count != frame_size || memcmp(frame, header, sizeof(header)) != 0)
            continue;

        frame[5] = 2;
        if (sendto(fd, frame, frame_size, MSG_DONTWAIT, (struct sockaddr *)&peer, peer_size) == frame_size) {
            char address[INET_ADDRSTRLEN];
            if (inet_ntop(AF_INET, &peer.sin_addr, address, sizeof(address)) != NULL)
                printf("Echoed request from %s\n", address);
        }
    }
    return true;
}

static void probe(void)
{
    SwkbdConfig keyboard;
    Result rc = swkbdCreate(&keyboard, 0);
    if (R_FAILED(rc)) {
        printf("Keyboard error: 0x%x\n", rc);
        return;
    }

    char address[16] = {0};
    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetGuideText(&keyboard, "Host IPv4 address");
    rc = swkbdShow(&keyboard, address, sizeof(address));
    swkbdClose(&keyboard);
    if (R_FAILED(rc))
        return;

    struct sockaddr_in host = {.sin_family = AF_INET, .sin_port = htons(probe_port)};
    if (inet_pton(AF_INET, address, &host.sin_addr) != 1 ||
        host.sin_addr.s_addr == htonl(INADDR_ANY) || ntohl(host.sin_addr.s_addr) >= 0xe0000000U) {
        puts("Enter a unicast IPv4 address.");
        return;
    }

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        printf("Socket error: %s\n", strerror(errno));
        return;
    }

    unsigned char request[frame_size] = {'L', 'A', 'N', 'P', 1, 1};
    uint64_t start = armGetSystemTick();
    uint32_t nonce = (uint32_t)start;
    memcpy(request + 8, &nonce, sizeof(nonce));
    if (connect(fd, (struct sockaddr *)&host, sizeof(host)) < 0 ||
        send(fd, request, sizeof(request), 0) != sizeof(request)) {
        printf("UDP error: %s\n", strerror(errno));
        close(fd);
        return;
    }

    request[5] = 2;
    struct pollfd ready = {.fd = fd, .events = POLLIN};
    unsigned char reply[sizeof(request) + 1];
    for (;;) {
        uint64_t elapsed = armTicksToNs(armGetSystemTick() - start) / 1000000;
        int available = elapsed < 2000 ? poll(&ready, 1, (int)(2000 - elapsed)) : 0;
        if (available == 0) {
            puts("No matching echo within 2 seconds.");
            break;
        }
        if (available < 0 && errno == EINTR)
            continue;

        if (available < 0 || !(ready.revents & POLLIN)) {
            puts("UDP polling error.");
            break;
        }
        ssize_t count = recv(fd, reply, sizeof(reply), MSG_DONTWAIT);
        if (count < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            continue;
        if (count < 0) {
            puts("UDP receive error.");
            break;
        }
        if (count == sizeof(request) && memcmp(request, reply, sizeof(request)) == 0) {
            double ms = armTicksToNs(armGetSystemTick() - start) / 1000000.0;
            printf("Echo v1 from %s: %.1f ms\n", address, ms);
            break;
        }
    }
    close(fd);
}

int main(void)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    Result rc = socketInitializeDefault();
    int host_fd = -1;
    if (R_SUCCEEDED(rc))
        puts("LAN Probe v1\nA: probe a host   X: host   B: stop hosting   +: exit");
    else
        printf("Socket initialization error: 0x%x\n", rc);

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 pressed = padGetButtonsDown(&pad);
        if (pressed & HidNpadButton_Plus)
            break;
        if (R_SUCCEEDED(rc)) {
            if (host_fd >= 0) {
                if ((pressed & HidNpadButton_B) || !serve_host(host_fd)) {
                    close(host_fd);
                    host_fd = -1;
                    puts("Host stopped.");
                }
            } else if (pressed & HidNpadButton_X) {
                host_fd = open_host();
            } else if (pressed & HidNpadButton_A) {
                probe();
            }
        }
        consoleUpdate(NULL);
    }

    if (host_fd >= 0)
        close(host_fd);
    if (R_SUCCEEDED(rc))
        socketExit();
    consoleExit(NULL);
    return R_FAILED(rc) ? 1 : 0;
}
