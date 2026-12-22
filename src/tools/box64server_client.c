// SPDX-License-Identifier: MIT
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

#include "box64context.h"
#include "box64server_protocol.h"
#include "custommem.h"
#include "debug.h"
#include "elfloader.h"
#include "volatile_fences.h"

static pthread_mutex_t server_mutex = PTHREAD_MUTEX_INITIALIZER;
static _Atomic int server_socket = -1;
static uint64_t server_cookie;
static _Atomic pid_t server_owner;
static int server_atfork;

static int IsServerSocket(int fd)
{
    uint64_t cookie;
    socklen_t size = sizeof(cookie);
    return fd >= 0 && getsockopt(fd, SOL_SOCKET, SO_COOKIE, &cookie, &size) == 0 && cookie == server_cookie;
}

int Box64ServerReadGuest(uintptr_t addr, void* bytes, size_t size)
{
    struct iovec local = { .iov_base = bytes, .iov_len = size };
    struct iovec remote = { .iov_base = (void*)addr, .iov_len = size };
    return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == (ssize_t)size;
}

static void CloseServer(void)
{
    if (IsServerSocket(server_socket))
        close(server_socket);
    server_socket = -1;
}

static void LockServerForFork(void)
{
    pthread_mutex_lock(&server_mutex);
}

static void UnlockServerAfterFork(void)
{
    pthread_mutex_unlock(&server_mutex);
}

static void CloseServerInForkChild(void)
{
    int saved_errno = errno;
    CloseServer();
    server_owner = 0;
    UnlockServerAfterFork();
    errno = saved_errno;
}

static ssize_t ReceivePacket(int fd, void* data, size_t size)
{
    struct pollfd event = { .fd = fd, .events = POLLIN };
    if (poll(&event, 1, 50) != 1 || !(event.revents & POLLIN))
        return -1;
    return recv(fd, data, size, MSG_DONTWAIT | MSG_TRUNC);
}

static int ConnectServer(void)
{
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;
    if (fd <= STDERR_FILENO) {
        int safe_fd = fcntl(fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (safe_fd < 0) {
            int error = errno;
            close(fd);
            errno = error;
            return -1;
        }
        close(fd);
        fd = safe_fd;
    }
    struct sockaddr_un addr;
    socklen_t length = Box64ServerAddress(&addr);
    if (!connect(fd, (struct sockaddr*)&addr, length) && Box64ServerIsPeer(fd))
        return fd;
    close(fd);
    return -1;
}

static void LaunchServer(void)
{
    // An orphaned daemon must not become a child visible to the emulated program.
    int subreaper = 0;
    if (getpid() == 1 || prctl(PR_GET_CHILD_SUBREAPER, &subreaper, 0, 0, 0) || subreaper)
        return;

    char executable[PATH_MAX];
    ssize_t length = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
    if (length <= 0 || length == sizeof(executable) - 1)
        return;
    executable[length] = '\0';
    char* basename = strrchr(executable, '/');
    if (!basename || sizeof(executable) - (size_t)(basename - executable) < sizeof("/box64server"))
        return;
    memcpy(basename, "/box64server", sizeof("/box64server"));

    char* args[] = { executable, NULL };
    pid_t launcher;
    if (posix_spawn(&launcher, executable, NULL, NULL, args, environ))
        return;
    while (waitpid(launcher, NULL, 0) < 0 && errno == EINTR)
        ;
}

static void ConnectClient(int launch)
{
    server_owner = getpid();
    box64server_hello_t hello = {
        .abi = Box64ServerABI(),
        .protocol = BOX64SERVER_PROTOCOL,
        .mode = BOX64ENV(dynacache),
    };
    if (!server_atfork) {
        if (pthread_atfork(LockServerForFork, UnlockServerAfterFork, CloseServerInForkChild))
            return;
        server_atfork = 1;
    }
    int fd = ConnectServer();
    if (fd < 0 && launch) {
        LaunchServer();
        fd = ConnectServer();
    }
    if (fd < 0)
        return;
    socklen_t cookie_size = sizeof(server_cookie);
    uint32_t accepted;
    if (getsockopt(fd, SOL_SOCKET, SO_COOKIE, &server_cookie, &cookie_size) ||
        send(fd, &hello, sizeof(hello), MSG_DONTWAIT | MSG_NOSIGNAL) != sizeof(hello) ||
        ReceivePacket(fd, &accepted, sizeof(accepted)) != sizeof(accepted) || accepted != 1) {
        close(fd);
        return;
    }
    server_socket = fd;
    dynarec_log(LOG_DEBUG, "Connected to box64server\n");
}

void Box64ServerStart(void)
{
    if (!BOX64ENV(dynacache) || !BOX64ENV(dynarec))
        return;
    pthread_mutex_lock(&server_mutex);
    if (!server_owner)
        ConnectClient(1);
    pthread_mutex_unlock(&server_mutex);
}

int Box64ServerIdentifyBlock(uintptr_t addr, uint64_t* file_id, uint64_t* offset, uint8_t* elf_mapped)
{
    elfheader_t* elf = FindElfAddress(my_context, addr);
    const char* path = ElfPath(elf);
    uintptr_t base;
    *elf_mapped = elf != NULL;
    if (path && *path) {
        base = (uintptr_t)GetElfDelta(elf);
    } else if (!IsAddrFileMapped(addr, &path, &base) || !*path || !strncmp(path, "/memfd:", 7)) {
        return 0;
    }
    *file_id = Box64ServerChecksum(path, strlen(path));
    *offset = addr - base;
    return *file_id != 0;
}

static int CaptureBlockSnapshot(uintptr_t addr, int is32bits, box64server_request_t* message)
{
    if (mutex_trylock(&my_context->mutex_dyndump))
        return 0;
    memset(message, 0, sizeof(*message));
    dynarec_snapshot_t* request = &message->snapshot;
    request->guest_rip = addr;
    request->is32bits = is32bits;
    request->wine = !!box64_wine;
    request->file_mapped = Box64ServerIdentifyBlock(addr, &request->file_id, &request->file_offset, &request->elf_mapped);
    if (!request->file_mapped) {
        mutex_unlock(&my_context->mutex_dyndump);
        return 0;
    }
    request->relocate = request->elf_mapped && !is32bits;
    box64env_t* settings = GetCurEnvByAddr(addr);
    if (settings->dynarec_dump || settings->dynarec_trace || settings->dynarec_test) {
        mutex_unlock(&my_context->mutex_dyndump);
        return 0;
    }
#define X(name) request->name = BOX64ENV(name);
    DYNAREC_SNAPSHOT_SETTINGS(X)
#undef X
#define X(name) \
    if (settings->is_##name##_overridden) request->name = settings->name;
    DYNAREC_SNAPSHOT_FILE_SETTINGS(X)
#undef X
    message->locks.count = copyLockAddresses(message->locks.addresses, DYNAREC_SNAPSHOT_MAX_LOCKS);

    const uint32_t prot_mask = PROT_READ | PROT_WRITE | PROT_EXEC | PROT_NEVERPROT;
    while (request->size < sizeof(request->bytes)) {
        uintptr_t next = addr + request->size;
        if ((getProtection(next) & prot_mask) != (PROT_READ | PROT_EXEC))
            break;
        size_t count = X86_PAGE_SIZE - (next & (X86_PAGE_SIZE - 1));
        if (count > sizeof(request->bytes) - request->size)
            count = sizeof(request->bytes) - request->size;
        if (request->wine) {
            // The syscall ABI depends on the mapping containing the instruction.
            uint64_t file_id, offset;
            uint8_t elf_mapped;
            if (!Box64ServerIdentifyBlock(next + count - 1, &file_id, &offset, &elf_mapped) ||
                file_id != request->file_id || elf_mapped != request->elf_mapped ||
                offset != request->file_offset + request->size + count - 1)
                break;
        }
        if (!Box64ServerReadGuest(next, request->bytes + request->size, count))
            break;
        request->size += count;
    }
    mutex_unlock(&my_context->mutex_dyndump);
    if (request->size < DYNAREC_SNAPSHOT_LOOKAHEAD)
        return 0;
    VolatileFenceCopy(addr, request->size, request->dynarec_strongmem, request->memory_order);
    return 1;
}

box64server_block_t* Box64ServerFetch(uintptr_t addr, int is32bits)
{
    if ((addr >> 48) || !BOX64ENV(dynacache) || BOX64ENV(dynarec_dump) || BOX64ENV(dynarec_test) || BOX64ENV(dynarec_trace) || BOX64ENV(dynarec_gdbjit) || BOX64ENV(dynarec_perf_map) || BOX64ENV(unity))
        return NULL;
    pid_t owner = server_owner;
    if (!owner && !pthread_mutex_trylock(&server_mutex)) {
        if (!server_owner)
            ConnectClient(0);
        pthread_mutex_unlock(&server_mutex);
        owner = server_owner;
    }
    if (owner != getpid() || atomic_load_explicit(&server_socket, memory_order_relaxed) < 0)
        return NULL;

    // The reply alone is larger than some guest threads' native stacks.
    box64server_block_t* block = box_malloc(sizeof(*block));
    if (!block)
        return NULL;
    if (!CaptureBlockSnapshot(addr, is32bits, &block->request) || pthread_mutex_trylock(&server_mutex)) {
        box_free(block);
        return NULL;
    }
    int hit = 0;
    if (server_socket < 0)
        goto done;
    int fd = fcntl(server_socket, F_DUPFD_CLOEXEC, 3);
    if (fd < 0 || !IsServerSocket(fd)) {
        if (fd >= 0)
            close(fd);
        CloseServer();
        server_owner = 0;
        goto done;
    }
    box64server_reply_t* reply = &block->reply;
    ssize_t size = -1;
    if (send(fd, &block->request, sizeof(block->request), MSG_DONTWAIT | MSG_NOSIGNAL) == sizeof(block->request))
        size = ReceivePacket(fd, reply, sizeof(*reply));
    if (size >= offsetof(box64server_reply_t, artifact.data) && size <= sizeof(*reply) && size == offsetof(box64server_reply_t, artifact.data) + reply->artifact.data_size && reply->status == BOX64SERVER_CACHED && Box64ServerArtifactValid(&block->request.snapshot, &reply->artifact)) {
        hit = 1;
    } else if (size != sizeof(reply->status) || reply->status != BOX64SERVER_MISS) {
        CloseServer();
        server_owner = 0;
    }
    close(fd);
done:
    pthread_mutex_unlock(&server_mutex);
    if (!hit) {
        box_free(block);
        return NULL;
    }
    dynarec_log(LOG_DEBUG, "box64server loaded block at %p\n", (void*)addr);
    return block;
}
