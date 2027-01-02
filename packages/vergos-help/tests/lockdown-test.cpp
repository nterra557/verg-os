// What the service can't do any more once it is locked down, on a thread
// that was there before as well as on this one.
#include "lockdown.h"

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <netinet/in.h>
#include <semaphore>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace
{
int failures = 0;

void expect(bool right, const char *what)
{
    if (!right) {
        std::fprintf(stderr, "still possible: %s\n", what);
        ++failures;
    }
}

void tryEverything(int unconnected)
{
    for (const int family : {AF_UNIX, AF_INET, AF_INET6, AF_NETLINK}) {
        for (const int type : {SOCK_STREAM, SOCK_DGRAM, SOCK_RAW}) {
            expect(socket(family, type, 0) < 0 && errno == EACCES, "socket");
        }
    }
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(53);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    expect(connect(unconnected, reinterpret_cast<sockaddr *>(&to), sizeof to) < 0 && errno == EACCES, "connect");
    expect(syscall(SYS_io_uring_setup, 1, nullptr) < 0 && errno == EACCES, "io_uring");
    expect(open("/tmp/vergos-search-test", O_WRONLY | O_CREAT, 0600) < 0 && errno == EACCES, "making a file");
    expect(open("/dev/null", O_RDWR) < 0 && errno == EACCES, "opening for writing");
    expect(open("/dev/null", O_RDONLY) >= 0, "nothing: reading has to work");
    expect(execl("/bin/true", "true", nullptr) < 0 && errno == EACCES, "starting a program");
}
}

int main()
{
    const int unconnected = socket(AF_INET, SOCK_DGRAM, 0);
    std::binary_semaphore locked{0};
    std::thread earlier([&] {
        locked.acquire();
        tryEverything(unconnected);
    });
    if (!lockDown()) {
        std::fprintf(stderr, "the kernel refused the filter\n");
        return 1;
    }
    locked.release();
    earlier.join();
    tryEverything(unconnected);
    return failures ? 1 : 0;
}
