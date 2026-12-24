#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <sys/socket.h>
#include <unistd.h>

enum { probe_port = 32145, frame_size = 12, max_packets_per_frame = 8 };
enum { ping = 1, pong = 2, discover = 3, offer = 4 };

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
    static const unsigned char prefix[] = {'L', 'A', 'N', 'P', 1};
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
        if (count != frame_size || memcmp(frame, prefix, sizeof(prefix)) != 0 ||
            frame[6] != 0 || frame[7] != 0)
            continue;

        if (frame[5] == ping)
            frame[5] = pong;
        else if (frame[5] == discover)
            frame[5] = offer;
        else
            continue;

        ssize_t sent = sendto(fd, frame, frame_size, MSG_DONTWAIT, (struct sockaddr *)&peer, peer_size);
        if (sent == frame_size && frame[5] == pong) {
            char address[INET_ADDRSTRLEN];
            if (inet_ntop(AF_INET, &peer.sin_addr, address, sizeof(address)) != NULL)
                printf("Echoed request from %s\n", address);
        }
    }
    return true;
}

static bool read_host_address(char address[16], struct in_addr *ip)
{
    SwkbdConfig keyboard;
    Result rc = swkbdCreate(&keyboard, 0);
    if (R_FAILED(rc)) {
        printf("Keyboard error: 0x%x\n", rc);
        return false;
    }

    swkbdConfigMakePresetDefault(&keyboard);
    swkbdConfigSetGuideText(&keyboard, "Host IPv4 address");
    rc = swkbdShow(&keyboard, address, 16);
    swkbdClose(&keyboard);
    if (R_FAILED(rc))
        return false;

    if (inet_pton(AF_INET, address, ip) != 1 ||
        ip->s_addr == htonl(INADDR_ANY) || ntohl(ip->s_addr) >= 0xe0000000U) {
        puts("Enter a unicast IPv4 address.");
        return false;
    }
    return true;
}

static void probe(bool discovery)
{
    char address[INET_ADDRSTRLEN] = {0};
    struct sockaddr_in host = {
        .sin_family = AF_INET, .sin_port = htons(probe_port), .sin_addr.s_addr = INADDR_BROADCAST,
    };
    if (!discovery && !read_host_address(address, &host.sin_addr))
        return;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        printf("Socket error: %s\n", strerror(errno));
        return;
    }

    int enabled = 1;
    int configured = discovery ? setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled))
                               : connect(fd, (struct sockaddr *)&host, sizeof(host));
    unsigned char request[frame_size] = {'L', 'A', 'N', 'P', 1, discovery ? discover : ping};
    uint64_t start = armGetSystemTick();
    uint32_t nonce = (uint32_t)start;
    memcpy(request + 8, &nonce, sizeof(nonce));
    ssize_t sent = -1;
    if (configured == 0) {
        sent = discovery ? sendto(fd, request, sizeof(request), 0, (struct sockaddr *)&host, sizeof(host))
                         : send(fd, request, sizeof(request), 0);
    }
    if (sent != sizeof(request)) {
        printf("UDP error: %s\n", strerror(errno));
        close(fd);
        return;
    }

    request[5] = discovery ? offer : pong;
    struct in_addr seen[8];
    size_t seen_count = 0;
    struct pollfd ready = {.fd = fd, .events = POLLIN};
    unsigned char reply[sizeof(request) + 1];
    for (;;) {
        uint64_t elapsed = armTicksToNs(armGetSystemTick() - start) / 1000000;
        int available = elapsed < 2000 ? poll(&ready, 1, (int)(2000 - elapsed)) : 0;
        if (available == 0) {
            if (seen_count == 0)
                puts(discovery ? "No hosts found within 2 seconds. Try A to enter an IP."
                               : "No matching echo within 2 seconds.");
            break;
        }
        if (available < 0 && errno == EINTR)
            continue;

        if (available < 0 || !(ready.revents & POLLIN)) {
            puts("UDP polling error.");
            break;
        }
        struct sockaddr_in peer;
        socklen_t peer_size = sizeof(peer);
        ssize_t count = recvfrom(fd, reply, sizeof(reply), MSG_DONTWAIT,
                                 (struct sockaddr *)&peer, &peer_size);
        if (count < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            continue;
        if (count < 0) {
            puts("UDP receive error.");
            break;
        }
        if (count != sizeof(request) || peer.sin_port != htons(probe_port) ||
            memcmp(request, reply, sizeof(request)) != 0)
            continue;
        if (!discovery) {
            double ms = armTicksToNs(armGetSystemTick() - start) / 1000000.0;
            printf("Echo v1 from %s: %.1f ms\n", address, ms);
            break;
        }
        size_t i = 0;
        while (i < seen_count && seen[i].s_addr != peer.sin_addr.s_addr)
            ++i;
        if (i == seen_count && inet_ntop(AF_INET, &peer.sin_addr, address, sizeof(address))) {
            seen[seen_count++] = peer.sin_addr;
            printf("Host v1: %s:%d\n", address, probe_port);
            if (seen_count == sizeof(seen) / sizeof(seen[0]))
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
        puts("LAN Probe v1\nA: probe by IP   Y: discover   X: host   B: stop hosting   +: exit");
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
                probe(false);
            } else if (pressed & HidNpadButton_Y) {
                probe(true);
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
