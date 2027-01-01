#include "lockdown.h"

#include <cerrno>
#include <initializer_list>
#include <fcntl.h>
#include <seccomp.h>
#include <sys/prctl.h>
#include <sys/resource.h>

void keepOutOfCrashReports()
{
    const rlimit none{0, 0};
    setrlimit(RLIMIT_CORE, &none);
    // systemd-coredump is handed a crash whatever the limit, unless the
    // process isn't dumpable.
    prctl(PR_SET_DUMPABLE, 0);
}

bool lockDown()
{
    scmp_filter_ctx filter = seccomp_init(SCMP_ACT_ALLOW);
    if (!filter) {
        return false;
    }
    const auto deny = SCMP_ACT_ERRNO(EACCES);
    bool made = true;
    // The thread that reads from the bus is running already, so the filter
    // has to reach threads other than this one.
    made = made && seccomp_attr_set(filter, SCMP_FLTATR_CTL_TSYNC, 1) == 0;
    // io_uring opens sockets and files without the calls below.
    for (const int call : {SCMP_SYS(socket), SCMP_SYS(connect), SCMP_SYS(bind), SCMP_SYS(listen), SCMP_SYS(accept), SCMP_SYS(accept4),
                           SCMP_SYS(io_uring_setup), SCMP_SYS(io_uring_enter), SCMP_SYS(io_uring_register),
                           SCMP_SYS(execve), SCMP_SYS(execveat), SCMP_SYS(ptrace), SCMP_SYS(process_vm_readv), SCMP_SYS(process_vm_writev),
                           SCMP_SYS(creat), SCMP_SYS(truncate), SCMP_SYS(mknod), SCMP_SYS(mknodat)}) {
        made = made && seccomp_rule_add(filter, deny, call, 0) == 0;
    }
    // openat2 keeps its flags where a filter can't look, and libc has openat.
    made = made && seccomp_rule_add(filter, SCMP_ACT_ERRNO(ENOSYS), SCMP_SYS(openat2), 0) == 0;
    for (const int mode : {O_WRONLY, O_RDWR}) {
        made = made && seccomp_rule_add(filter, deny, SCMP_SYS(open), 1, SCMP_A1(SCMP_CMP_MASKED_EQ, O_ACCMODE, scmp_datum_t(mode))) == 0;
        made = made && seccomp_rule_add(filter, deny, SCMP_SYS(openat), 1, SCMP_A2(SCMP_CMP_MASKED_EQ, O_ACCMODE, scmp_datum_t(mode))) == 0;
    }
    made = made && seccomp_load(filter) == 0;
    seccomp_release(filter);
    return made;
}
