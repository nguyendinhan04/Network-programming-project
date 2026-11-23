#ifndef MEMBER4_TEST_WINDOWS_NETINET_IN_H
#define MEMBER4_TEST_WINDOWS_NETINET_IN_H

/* session.h obtains INET_ADDRSTRLEN from a POSIX header. The isolated MinGW
 * test uses the corresponding Windows header without compiling any socket I/O. */
#include <ws2tcpip.h>

#endif
