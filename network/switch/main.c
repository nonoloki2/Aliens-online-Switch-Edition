#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>
#include <sys/socket.h>
#include <unistd.h>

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
    swkbdConfigSetGuideText(&keyboard, "PC IPv4 address");
    rc = swkbdShow(&keyboard, address, sizeof(address));
    swkbdClose(&keyboard);
    if (R_FAILED(rc))
        return;

    struct sockaddr_in host = {.sin_family = AF_INET, .sin_port = htons(32145)};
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

    unsigned char request[12] = {'L', 'A', 'N', 'P', 1, 1};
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
    if (R_SUCCEEDED(rc))
        puts("LAN Probe v1\nA: enter PC address   +: exit");
    else
        printf("Socket initialization error: 0x%x\n", rc);

    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 pressed = padGetButtonsDown(&pad);
        if (pressed & HidNpadButton_Plus)
            break;
        if (R_SUCCEEDED(rc) && (pressed & HidNpadButton_A))
            probe();
        consoleUpdate(NULL);
    }

    if (R_SUCCEEDED(rc))
        socketExit();
    consoleExit(NULL);
    return R_FAILED(rc) ? 1 : 0;
}
