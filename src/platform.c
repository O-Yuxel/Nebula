#include "nebula.h"

#include <stdio.h>

int nebula_platform_init(void) {
#ifdef _WIN32
    WSADATA wsa;
    int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (rc != 0) {
        fprintf(stderr, "WSAStartup failed: %d\n", rc);
        return -1;
    }
#else
    return 0;
#endif
    return 0;
}

void nebula_platform_cleanup(void) {
#ifdef _WIN32
    WSACleanup();
#endif
}
