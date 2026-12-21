// SPDX-License-Identifier: MIT
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "auxval.h"
#include "custommem.h"
#include "debug.h"
#include "tools/box64server_cache.h"

extern FILE* ftrace;

#define CACHE_PARENT ".cache"
#define CACHE_DIRECTORY "box64"

static int OpenCacheDirectory(int writable)
{
    const int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC;
    const char* xdg = getenv("XDG_CACHE_HOME");
    int parent;
    if (xdg && xdg[0] == '/') {
        if (writable)
            mkdir(xdg, 0700);
        parent = open(xdg, flags | O_NOFOLLOW);
    } else {
        const struct passwd* user = getpwuid(geteuid());
        if (!user || !user->pw_dir || user->pw_dir[0] != '/')
            return -1;
        int home = open(user->pw_dir, flags);
        if (home < 0)
            return -1;
        if (writable)
            mkdirat(home, CACHE_PARENT, 0700);
        parent = openat(home, CACHE_PARENT, flags | O_NOFOLLOW);
        close(home);
    }
    if (parent < 0)
        return -1;
    if (writable)
        mkdirat(parent, CACHE_DIRECTORY, 0700);
    int fd = openat(parent, CACHE_DIRECTORY, flags | O_NOFOLLOW);
    close(parent);
    if (fd < 0)
        return -1;
    struct stat info;
    if (fstat(fd, &info) || info.st_uid != geteuid() || (info.st_mode & 0022)) {
        close(fd);
        return -1;
    }
    return fd;
}

#define MAX_PENDING_BLOCKS 64

typedef struct {
    box64server_abi_t abi;
    box64server_cache_t cache;
    pthread_t compiler;
} server_state_t;

typedef struct {
    cache_key_t key;
    uint64_t hash;
    uintptr_t guest_rip;
    dynarec_lock_snapshot_t locks;
} compile_job_t;

static struct {
    pthread_mutex_t mutex;
    pthread_cond_t ready;
    compile_job_t jobs[MAX_PENDING_BLOCKS];
    unsigned first;
    unsigned count;
    int closed;
} compile_queue = {
    .mutex = PTHREAD_MUTEX_INITIALIZER,
    .ready = PTHREAD_COND_INITIALIZER,
};

static void QueueCompilation(const cache_key_t* key, uint64_t hash, uintptr_t guest_rip, const dynarec_lock_snapshot_t* locks)
{
    pthread_mutex_lock(&compile_queue.mutex);
    for (unsigned i = 0; i < compile_queue.count; ++i) {
        const compile_job_t* job = &compile_queue.jobs[(compile_queue.first + i) % MAX_PENDING_BLOCKS];
        if (job->hash != hash)
            continue;
        int same_locks = job->locks.count == locks->count &&
            (locks->count > DYNAREC_SNAPSHOT_MAX_LOCKS ||
             (!memcmp(job->locks.addresses, locks->addresses, locks->count * sizeof(locks->addresses[0])) &&
              (!locks->count || job->guest_rip == guest_rip)));
        if (same_locks && !memcmp(&job->key, key, sizeof(*key))) {
            pthread_mutex_unlock(&compile_queue.mutex);
            return;
        }
    }
    if (compile_queue.count < MAX_PENDING_BLOCKS) {
        unsigned index = (compile_queue.first + compile_queue.count++) % MAX_PENDING_BLOCKS;
        compile_queue.jobs[index] = (compile_job_t) { .key = *key, .hash = hash, .guest_rip = guest_rip, .locks = *locks };
        pthread_cond_signal(&compile_queue.ready);
    }
    pthread_mutex_unlock(&compile_queue.mutex);
}

static uint64_t MonotonicSeconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec;
}

static void* CompilePendingBlocks(void* arg)
{
    const server_state_t* server = arg;
    PruneBox64ServerCache(&server->cache, &server->abi);
    uint64_t next_cleanup = MonotonicSeconds() + 3600;
    pthread_mutex_lock(&compile_queue.mutex);
    for (;;) {
        while (!compile_queue.count && !compile_queue.closed)
            pthread_cond_wait(&compile_queue.ready, &compile_queue.mutex);
        if (!compile_queue.count)
            break;
        const compile_job_t* job = &compile_queue.jobs[compile_queue.first];
        pthread_mutex_unlock(&compile_queue.mutex);

        uint64_t now = MonotonicSeconds();
        if (now >= next_cleanup) {
            PruneBox64ServerCache(&server->cache, &server->abi);
            next_cleanup = now + 3600;
        }
        dynarec_artifact_t* artifact = calloc(1, sizeof(*artifact));
        const dynarec_snapshot_t* request = &job->key.request;
        cpuext.x = job->key.abi.cpu_features;
        if (artifact && CompileDynarecSnapshot(request, job->guest_rip, &job->locks, artifact) && Box64ServerArtifactValid(request, artifact))
            WriteBox64ServerCache(&server->cache, job->hash, &job->key, artifact);
        free(artifact);

        pthread_mutex_lock(&compile_queue.mutex);
        compile_queue.first = (compile_queue.first + 1) % MAX_PENDING_BLOCKS;
        --compile_queue.count;
    }
    pthread_mutex_unlock(&compile_queue.mutex);
    return NULL;
}

static uint32_t GetBlock(int directory, int writable, const cache_key_t* key, uintptr_t guest_rip, const dynarec_lock_snapshot_t* locks, dynarec_artifact_t* artifact)
{
    const dynarec_snapshot_t* request = &key->request;
    if (request->size < DYNAREC_SNAPSHOT_LOOKAHEAD || request->size > sizeof(request->bytes) ||
        request->is32bits > 1 || request->file_mapped != 1 || !request->file_id || request->wine > 1 ||
        request->elf_mapped > 1 || request->relocate != (request->elf_mapped && !request->is32bits) ||
        request->reserved[0] || request->reserved[1] || request->reserved[2])
        return BOX64SERVER_MISS;
    uint64_t hash = Box64ServerChecksum(key, sizeof(*key));
    if (ReadBox64ServerCache(directory, writable, hash, key, guest_rip, locks, artifact))
        return BOX64SERVER_CACHED;
    if (writable)
        QueueCompilation(key, hash, guest_rip, locks);
    return BOX64SERVER_MISS;
}

#define MAX_CLIENTS 1024
#define HANDSHAKE_TIMEOUT 5
#define IDLE_TIMEOUT 5

typedef struct {
    box64server_abi_t abi;
    uint64_t accepted_at;
    unsigned mode;
} server_client_t;

static int OpenCache(server_state_t* server, int writable)
{
    box64server_cache_t* cache = &server->cache;
    if (cache->directory < 0)
        cache->directory = OpenCacheDirectory(writable);
    if (cache->directory < 0)
        return 0;
    if (writable && cache->usage < 0) {
        cache->usage = OpenBox64ServerCacheUsage(cache->directory);
        if (cache->usage >= 0 && pthread_create(&server->compiler, NULL, CompilePendingBlocks, server)) {
            close(cache->usage);
            cache->usage = -1;
        }
    }
    return 1;
}

static int InitClient(int fd, server_client_t* client, server_state_t* server)
{
    box64server_hello_t hello;
    if (recv(fd, &hello, sizeof(hello), MSG_TRUNC) != sizeof(hello))
        return 0;
    box64server_abi_t abi = server->abi;
    abi.cpu_features = hello.abi.cpu_features;
    uint32_t accepted = hello.protocol == BOX64SERVER_PROTOCOL && (hello.mode == 1 || hello.mode == 2) &&
        !(abi.cpu_features & ~server->abi.cpu_features) &&
        !memcmp(&abi, &hello.abi, sizeof(abi));
#ifdef RV64
    cpu_ext_t ext = { .x = abi.cpu_features }, host = { .x = server->abi.cpu_features };
    if (ext.vector && ext.vlen != host.vlen)
        accepted = 0;
#endif
    if (accepted)
        accepted = OpenCache(server, hello.mode == 1);
    client->abi = abi;
    client->mode = hello.mode;
    return send(fd, &accepted, sizeof(accepted), MSG_NOSIGNAL) == sizeof(accepted) && accepted;
}

static int ServeRequest(int fd, const server_client_t* client, const box64server_cache_t* cache)
{
    box64server_request_t message;
    if (recv(fd, &message, sizeof(message), MSG_TRUNC) != sizeof(message))
        return 0;
    cache_key_t key = { .abi = client->abi, .request = message.snapshot };
    uintptr_t guest_rip = message.snapshot.guest_rip;
    if (key.request.relocate == 1 && !key.request.is32bits) {
        // Keep the guest page offset so the backend sees the same alignment.
        key.request.guest_rip = UINT64_C(0x2000000000) + (guest_rip & (box64_pagesize - 1));
    }
    box64server_reply_t* reply = calloc(1, sizeof(*reply));
    if (!reply)
        return 0;
    int writable = client->mode == 1 && cache->usage >= 0;
    reply->status = GetBlock(cache->directory, writable, &key, guest_rip, &message.locks, &reply->artifact);
    size_t length = reply->status == BOX64SERVER_MISS ? sizeof(reply->status) : offsetof(box64server_reply_t, artifact.data) + reply->artifact.data_size;
    int sent = send(fd, reply, length, MSG_NOSIGNAL) == (ssize_t)length;
    free(reply);
    return sent;
}

static void ServeClients(int listener, server_state_t* server)
{
    struct pollfd* sockets = calloc(MAX_CLIENTS + 1, sizeof(*sockets));
    server_client_t* clients = calloc(MAX_CLIENTS + 1, sizeof(*clients));
    if (!sockets || !clients) {
        free(sockets);
        free(clients);
        return;
    }
    sockets[0] = (struct pollfd) { .fd = listener, .events = POLLIN };
    unsigned count = 1;
    uint64_t last_active = MonotonicSeconds();
    while (count > 1 || MonotonicSeconds() - last_active < IDLE_TIMEOUT) {
        if (poll(sockets, count, 1000) < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        uint64_t now = MonotonicSeconds();
        for (unsigned i = 1; i < count;) {
            int fd = sockets[i].fd;
            int keep = !(sockets[i].revents & (POLLERR | POLLHUP | POLLNVAL));
            if (keep && (sockets[i].revents & POLLIN)) {
                keep = clients[i].mode ? ServeRequest(fd, &clients[i], &server->cache) : InitClient(fd, &clients[i], server);
            } else if (!clients[i].mode && now - clients[i].accepted_at >= HANDSHAKE_TIMEOUT) {
                keep = 0;
            }
            if (keep) {
                ++i;
            } else {
                close(fd);
                sockets[i] = sockets[--count];
                clients[i] = clients[count];
                last_active = now;
            }
        }
        // Bound accept work so existing connections continue making progress.
        for (unsigned i = 0; (sockets[0].revents & POLLIN) && i < 32; ++i) {
            int fd = accept4(listener, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
            if (fd < 0)
                break;
            if (count > MAX_CLIENTS || !Box64ServerIsPeer(fd)) {
                close(fd);
                continue;
            }
            sockets[count] = (struct pollfd) { .fd = fd, .events = POLLIN };
            clients[count++] = (server_client_t) { .accepted_at = now };
            last_active = now;
        }
    }
    for (unsigned i = 1; i < count; ++i)
        close(sockets[i].fd);
    free(clients);
    free(sockets);
}

static void CloseInheritedDescriptors(void)
{
#ifdef SYS_close_range
    if (!syscall(SYS_close_range, 3, ~0U, 0))
        return;
#endif
    DIR* dir = opendir("/proc/self/fd");
    if (!dir)
        _exit(1);
    struct dirent* entry;
    while ((entry = readdir(dir))) {
        int fd = atoi(entry->d_name);
        if (fd >= 3 && fd != dirfd(dir))
            close(fd);
    }
    closedir(dir);
}

static int StartListener(void)
{
    int listener = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (listener < 0)
        return -1;
    struct sockaddr_un addr;
    socklen_t length = Box64ServerAddress(&addr);
    if (bind(listener, (struct sockaddr*)&addr, length)) {
        int error = errno;
        close(listener);
        return error == EADDRINUSE ? -2 : -1;
    }
    if (listen(listener, 128)) {
        close(listener);
        return -1;
    }
    return listener;
}

int main(int argc, const char** argv, char** env)
{
    if (argc != 1 || getuid() != geteuid() || getgid() != getegid())
        return 1;
    CloseInheritedDescriptors();
    int null = open("/dev/null", O_RDWR);
    if (null < 0)
        return 1;
    for (int fd = 0; fd <= STDERR_FILENO; ++fd)
        if (dup2(null, fd) < 0)
            return 1;
    if (null > STDERR_FILENO)
        close(null);

    // Serialize bind and listen so a concurrent launcher can connect as soon as it returns.
    struct sockaddr_un startup;
    socklen_t startup_length = Box64ServerAddress(&startup);
    startup.sun_path[startup_length - offsetof(struct sockaddr_un, sun_path)] = '!';
    int lock = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (lock < 0)
        return 1;
    unsigned retries = 50;
    while (bind(lock, (struct sockaddr*)&startup, startup_length + 1)) {
        if (errno != EADDRINUSE || !retries--)
            return 1;
        const struct timespec retry = { .tv_nsec = 1000000 };
        nanosleep(&retry, NULL);
    }
    int listener = StartListener();
    close(lock);
    if (listener < 0)
        return listener == -2 ? 0 : 1;
    pid_t worker = fork();
    if (worker != 0)
        _exit(worker < 0);
    if (setsid() < 0 || chdir("/"))
        return 1;

    ftrace = stderr;
    init_auxval(argc, argv, env);
    box64_pagesize = sysconf(_SC_PAGESIZE);
    if (!box64_pagesize || box64_pagesize == (uintptr_t)-1 || !DetectHostCpuFeatures())
        return 1;
    init_custommem_helper(NULL);
    server_state_t server = { .abi = Box64ServerABI(), .cache = { .directory = -1, .usage = -1 } };
    ServeClients(listener, &server);
    if (server.cache.usage >= 0) {
        pthread_mutex_lock(&compile_queue.mutex);
        compile_queue.closed = 1;
        pthread_cond_signal(&compile_queue.ready);
        pthread_mutex_unlock(&compile_queue.mutex);
        pthread_join(server.compiler, NULL);
        close(server.cache.usage);
    }
    if (server.cache.directory >= 0)
        close(server.cache.directory);
    close(listener);
    return 0;
}
