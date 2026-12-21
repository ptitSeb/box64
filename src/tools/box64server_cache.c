// SPDX-License-Identifier: MIT
#include <dlfcn.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "box64server_cache.h"
#include "debug.h"
#include "khash.h"

typedef struct {
    cache_key_t key;
    uint64_t checksum;
    dynarec_artifact_t artifact;
} cache_record_t;

typedef struct {
    uint8_t signature[8];
    box64server_abi_t abi;
    uint64_t generation;
} cache_header_t;

// A file header is followed by entries for the same guest file.
// When the stored size is smaller than the record size, the payload is a zlib stream.
typedef struct {
    uint64_t hash;
    uint32_t stored_size;
    uint32_t record_size;
} cache_entry_t;

static const uint8_t signature[] = { 'B', 'O', 'X', '6', '4', 'D', 'C', BOX64SERVER_CACHE_FORMAT };

#define STRINGIFY_(value) #value
#define STRINGIFY(value) STRINGIFY_(value)
#define CACHE_PREFIX "v" STRINGIFY(BOX64SERVER_CACHE_FORMAT) "-"
#define CACHE_SUFFIX ".dynacache"
#define CACHE_NAME_SIZE (sizeof(CACHE_PREFIX) - 1 + 16 + sizeof(CACHE_SUFFIX))
#define BOX64SERVER_CACHE_LIMIT (UINT64_C(4) * 1024 * 1024 * 1024)

KHASH_MAP_INIT_INT64(cache_entries, off_t)

typedef struct {
    dev_t device;
    ino_t inode;
    uint64_t generation;
    off_t end;
    khash_t(cache_entries) * entries;
} cache_index_t;

KHASH_MAP_INIT_INT64(cache_indexes, cache_index_t)

static khash_t(cache_indexes) * indexes;
static pthread_mutex_t index_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t zlib_once = PTHREAD_ONCE_INIT;
static int (*zlib_compress)(uint8_t*, unsigned long*, const uint8_t*, unsigned long, int);
static int (*zlib_uncompress)(uint8_t*, unsigned long*, const uint8_t*, unsigned long);

static void LoadZlib(void)
{
    void* library = dlopen("libz.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (library) {
        zlib_compress = dlsym(library, "compress2");
        zlib_uncompress = dlsym(library, "uncompress");
    }
}

static int ReadAt(int fd, void* data, size_t size, off_t offset)
{
    uint8_t* bytes = data;
    while (size) {
        ssize_t count = pread(fd, bytes, size, offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return 0;
        bytes += count;
        offset += count;
        size -= count;
    }
    return 1;
}

static int WriteAt(int fd, const void* data, size_t size, off_t offset)
{
    const uint8_t* bytes = data;
    while (size) {
        ssize_t count = pwrite(fd, bytes, size, offset);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return 0;
        bytes += count;
        offset += count;
        size -= count;
    }
    return 1;
}

static void CacheName(char name[CACHE_NAME_SIZE], uint64_t file_id)
{
    snprintf(name, CACHE_NAME_SIZE, CACHE_PREFIX "%016" PRIx64 CACHE_SUFFIX, file_id);
}

static int LockCacheFile(int fd, int lock)
{
    int result;
    do {
        result = flock(fd, lock);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}

static int IsCacheFile(const struct stat* info)
{
    return S_ISREG(info->st_mode) && info->st_uid == geteuid() && info->st_nlink == 1;
}

static int OpenCacheFile(int directory, const char* name, int flags, int lock, struct stat* info)
{
    int fd = openat(directory, name, O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_NOATIME | flags, 0600);
    if (fd < 0)
        return -1;
    if ((!lock || LockCacheFile(fd, lock)) && !fstat(fd, info) && IsCacheFile(info))
        return fd;
    close(fd);
    return -1;
}

int OpenBox64ServerCacheUsage(int directory)
{
    struct stat info;
    int fd = OpenCacheFile(directory, ".usage", O_RDWR | O_CREAT, 0, &info);
    if (fd >= 0 && (info.st_mode & 0077)) {
        close(fd);
        return -1;
    }
    return fd;
}

static cache_header_t CacheHeader(box64server_abi_t abi)
{
    // CPU feature subsets share a file. The full ABI is checked for each record.
    abi.cpu_features = 0;
    cache_header_t header = { .abi = abi };
    memcpy(header.signature, signature, sizeof(signature));
    return header;
}

static int ReadCacheHeader(int fd, const cache_header_t* expected, cache_header_t* header)
{
    return ReadAt(fd, header, sizeof(*header), 0) && !memcmp(header, expected, offsetof(cache_header_t, generation));
}

static int ValidCacheEntry(const cache_entry_t* entry, off_t remaining)
{
    return entry->record_size >= offsetof(cache_record_t, artifact.data) && entry->record_size <= sizeof(cache_record_t) &&
           entry->stored_size && entry->stored_size <= entry->record_size && (off_t)entry->stored_size <= remaining;
}

static int CompareTimes(struct timespec a, struct timespec b)
{
    if (a.tv_sec != b.tv_sec)
        return a.tv_sec < b.tv_sec ? -1 : 1;
    return (a.tv_nsec > b.tv_nsec) - (a.tv_nsec < b.tv_nsec);
}

static struct timespec LastUsed(const struct stat* info)
{
    return CompareTimes(info->st_atim, info->st_mtim) > 0 ? info->st_atim : info->st_mtim;
}

static int IsCacheName(const char* name)
{
    if (strncmp(name, CACHE_PREFIX, sizeof(CACHE_PREFIX) - 1))
        return 0;
    const char* id = name + sizeof(CACHE_PREFIX) - 1;
    return strspn(id, "0123456789abcdef") == 16 && !strcmp(id + 16, CACHE_SUFFIX);
}

static void RemoveLegacyCacheFile(int directory, const char* name)
{
    const char* suffix = strrchr(name, '.');
    if (!suffix)
        return;
    int temporary = strcmp(suffix, ".box64") != 0;
    if (temporary) {
        static const char digits[] = "0123456789";
        static const char prefix[] = ".box64.tmp.";
        const char* pid = suffix;
        while (pid > name && pid[-1] >= '0' && pid[-1] <= '9')
            --pid;
        if (pid == suffix || (size_t)(pid - name) < sizeof(prefix) - 1 ||
            memcmp(pid - (sizeof(prefix) - 1), prefix, sizeof(prefix) - 1) ||
            !suffix[1] || suffix[1 + strspn(suffix + 1, digits)])
            return;
    }

    struct stat info;
    int fd = OpenCacheFile(directory, name, O_RDONLY, LOCK_EX | LOCK_NB, &info);
    if (fd < 0)
        return;

    static const char legacy_signature[] = "DynaCache";
    char header[sizeof(legacy_signature)];
    if ((!temporary || difftime(time(NULL), info.st_mtime) >= 60) &&
        ReadAt(fd, header, sizeof(header), 0) && !memcmp(header, legacy_signature, sizeof(header)))
        unlinkat(directory, name, 0);
    close(fd);
}

typedef struct {
    char name[CACHE_NAME_SIZE];
    struct stat info;
} cache_file_t;

static int CompareCacheFiles(const void* a, const void* b)
{
    const cache_file_t* first = a;
    const cache_file_t* second = b;
    int age = CompareTimes(LastUsed(&first->info), LastUsed(&second->info));
    return age ? age : strcmp(first->name, second->name);
}

static int RemoveCacheFile(int directory, const cache_file_t* file)
{
    struct stat info;
    int fd = OpenCacheFile(directory, file->name, O_RDONLY, LOCK_EX | LOCK_NB, &info);
    if (fd < 0)
        return 0;
    int removed = info.st_dev == file->info.st_dev && info.st_ino == file->info.st_ino &&
                  info.st_size == file->info.st_size && CompareTimes(LastUsed(&info), LastUsed(&file->info)) <= 0 &&
                  !unlinkat(directory, file->name, 0);
    close(fd);
    return removed;
}

// The usage lock serializes quota accounting, pruning, and appends across workers.
static uint64_t PruneCache(const box64server_cache_t* cache, const box64server_abi_t* abi, const char* writing, uint64_t target)
{
    int fd = openat(cache->directory, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return UINT64_MAX;
    DIR* dir = fdopendir(fd);
    if (!dir) {
        close(fd);
        return UINT64_MAX;
    }

    cache_header_t header = CacheHeader(*abi);
    cache_file_t* files = NULL;
    size_t count = 0, capacity = 0;
    uint64_t size = 0;
    for (;;) {
        errno = 0;
        struct dirent* entry = readdir(dir);
        if (!entry) {
            if (errno)
                size = UINT64_MAX;
            break;
        }
        if (!IsCacheName(entry->d_name)) {
            RemoveLegacyCacheFile(cache->directory, entry->d_name);
            continue;
        }
        cache_file_t file;
        if (fstatat(cache->directory, entry->d_name, &file.info, AT_SYMLINK_NOFOLLOW) || !IsCacheFile(&file.info))
            continue;
        if ((uint64_t)file.info.st_size >= UINT64_MAX - size) {
            size = UINT64_MAX;
            break;
        }
        size += file.info.st_size;
        if (writing && !strcmp(entry->d_name, writing))
            continue;
        memcpy(file.name, entry->d_name, sizeof(file.name));
        int invalid = file.info.st_mode & 0077;
        if (!invalid) {
            struct stat info;
            int file_fd = OpenCacheFile(cache->directory, file.name, O_RDONLY, 0, &info);
            if (file_fd >= 0) {
                cache_header_t stored;
                cache_entry_t first;
                invalid = !ReadCacheHeader(file_fd, &header, &stored) ||
                          !ReadAt(file_fd, &first, sizeof(first), sizeof(stored)) ||
                          !ValidCacheEntry(&first, info.st_size - (off_t)(sizeof(stored) + sizeof(first)));
                close(file_fd);
            }
        }
        if (invalid && RemoveCacheFile(cache->directory, &file)) {
            size -= file.info.st_size;
            continue;
        }
        if (count == capacity) {
            size_t next = capacity ? 2 * capacity : 32;
            cache_file_t* resized = realloc(files, next * sizeof(*files));
            if (!resized) {
                size = UINT64_MAX;
                break;
            }
            files = resized;
            capacity = next;
        }
        files[count++] = file;
    }
    closedir(dir);

    if (size != UINT64_MAX && size > target && count) {
        qsort(files, count, sizeof(*files), CompareCacheFiles);
        for (size_t i = 0; i < count && size > target; ++i)
            if (RemoveCacheFile(cache->directory, &files[i]))
                size -= files[i].info.st_size;
    }
    free(files);
    return size;
}

void PruneBox64ServerCache(const box64server_cache_t* cache, const box64server_abi_t* abi)
{
    if (LockCacheFile(cache->usage, LOCK_EX)) {
        uint64_t size = PruneCache(cache, abi, NULL, BOX64SERVER_CACHE_LIMIT);
        if (size != UINT64_MAX)
            WriteAt(cache->usage, &size, sizeof(size), 0);
        LockCacheFile(cache->usage, LOCK_UN);
    }
}

static int ReserveCacheSpace(const box64server_cache_t* cache, const box64server_abi_t* abi, const char* writing, uint64_t length)
{
    if (length > BOX64SERVER_CACHE_LIMIT)
        return 0;
    uint64_t target = BOX64SERVER_CACHE_LIMIT - length;
    uint64_t size;
    if (!ReadAt(cache->usage, &size, sizeof(size), 0) || size > target) {
        size = PruneCache(cache, abi, writing, target);
        if (size > target)
            return 0;
    }
    // Reserve before writing so an interrupted append can only overcount.
    size += length;
    return WriteAt(cache->usage, &size, sizeof(size), 0);
}

// Scan only new headers after the first lookup.
static cache_index_t* ScanCache(int fd, uint64_t file_id, const cache_header_t* header, const struct stat* info)
{
    if (!indexes)
        indexes = kh_init(cache_indexes);
    if (!indexes)
        return NULL;
    int inserted;
    khint_t slot = kh_put(cache_indexes, indexes, file_id, &inserted);
    if (inserted < 0)
        return NULL;
    cache_index_t* index = &kh_value(indexes, slot);
    if (inserted)
        *index = (cache_index_t) { 0 };
    if (!index->end || index->device != info->st_dev || index->inode != info->st_ino ||
        index->generation != header->generation || index->end > info->st_size) {
        if (index->entries)
            kh_clear(cache_entries, index->entries);
        if (!index->entries)
            index->entries = kh_init(cache_entries);
        if (!index->entries)
            return NULL;
        index->device = info->st_dev;
        index->inode = info->st_ino;
        index->generation = header->generation;
        index->end = sizeof(*header);
    }
    while (info->st_size - index->end >= (off_t)sizeof(cache_entry_t)) {
        cache_entry_t entry;
        if (!ReadAt(fd, &entry, sizeof(entry), index->end))
            return NULL;
        if (!ValidCacheEntry(&entry, info->st_size - index->end - (off_t)sizeof(entry)))
            break;
        slot = kh_put(cache_entries, index->entries, entry.hash, &inserted);
        if (inserted < 0)
            return NULL;
        kh_value(index->entries, slot) = index->end;
        index->end += sizeof(entry) + entry.stored_size;
    }
    return index;
}

static int ReadCacheRecord(int fd, const cache_index_t* index, uint64_t hash, const cache_key_t* key, cache_record_t* record)
{
    khint_t slot = kh_get(cache_entries, index->entries, hash);
    if (slot == kh_end(index->entries))
        return 0;
    off_t offset = kh_value(index->entries, slot);
    cache_entry_t entry;
    if (!ReadAt(fd, &entry, sizeof(entry), offset) || entry.hash != hash || !ValidCacheEntry(&entry, index->end - offset - (off_t)sizeof(entry)))
        return 0;
    offset += sizeof(entry);
    if (entry.stored_size == entry.record_size) {
        if (!ReadAt(fd, record, entry.record_size, offset))
            return 0;
    } else {
        uint8_t* compressed = malloc(entry.stored_size);
        if (!compressed)
            return 0;
        unsigned long size = entry.record_size;
        pthread_once(&zlib_once, LoadZlib);
        int valid = zlib_uncompress && ReadAt(fd, compressed, entry.stored_size, offset) &&
            !zlib_uncompress((uint8_t*)record, &size, compressed, entry.stored_size) && size == entry.record_size;
        free(compressed);
        if (!valid)
            return 0;
    }
    size_t artifact_size = entry.record_size - offsetof(cache_record_t, artifact);
    return record->artifact.data_size == artifact_size - offsetof(dynarec_artifact_t, data) && !memcmp(&record->key, key, sizeof(*key)) && record->checksum == Box64ServerChecksum(&record->artifact, artifact_size) && Box64ServerArtifactValid(&key->request, &record->artifact);
}

static int LockDependenciesMatch(const dynarec_artifact_t* artifact, uintptr_t guest_rip, const dynarec_lock_snapshot_t* locks)
{
    const dynarec_lock_dependency_t* dependencies = DynarecArtifactLockDependencies(artifact);
    for (size_t i = 0; i < artifact->lock_count; ++i) {
        const dynarec_lock_dependency_t* dep = &dependencies[i];
        uintptr_t address = dep->address + (dep->rip_relative ? guest_rip : 0);
        if (DynarecSnapshotIsLockAddress(locks, address) != (int)dep->locked)
            return 0;
    }
    return 1;
}

int ReadBox64ServerCache(int directory, int writable, uint64_t hash, const cache_key_t* key, uintptr_t guest_rip, const dynarec_lock_snapshot_t* locks, dynarec_artifact_t* artifact)
{
    char name[CACHE_NAME_SIZE];
    CacheName(name, key->request.file_id);
    struct stat info;
    int fd = OpenCacheFile(directory, name, O_RDONLY, LOCK_SH | LOCK_NB, &info);
    if (fd < 0)
        return 0;
    int hit = 0;
    cache_header_t expected = CacheHeader(key->abi);
    cache_header_t header;
    if (!(info.st_mode & 0077) && ReadCacheHeader(fd, &expected, &header) && !pthread_mutex_trylock(&index_mutex)) {
        cache_index_t* index = ScanCache(fd, key->request.file_id, &header, &info);
        cache_record_t* record = index ? malloc(sizeof(*record)) : NULL;
        if (record && ReadCacheRecord(fd, index, hash, key, record) && LockDependenciesMatch(&record->artifact, guest_rip, locks)) {
            memcpy(artifact, &record->artifact, offsetof(dynarec_artifact_t, data) + record->artifact.data_size);
            hit = 1;
        }
        free(record);
        pthread_mutex_unlock(&index_mutex);
    }
    if (hit && writable && difftime(time(NULL), LastUsed(&info).tv_sec) >= 3600) {
        const struct timespec times[] = { { .tv_nsec = UTIME_NOW }, { .tv_nsec = UTIME_OMIT } };
        futimens(fd, times);
    }
    close(fd);
    return hit;
}

static void AppendCacheRecord(const box64server_cache_t* cache, const cache_key_t* key, const cache_entry_t* entry, const void* payload, size_t artifact_size, const dynarec_artifact_t* artifact)
{
    char name[CACHE_NAME_SIZE];
    CacheName(name, key->request.file_id);
    struct stat info;
    int fd = OpenCacheFile(cache->directory, name, O_RDWR | O_CREAT, LOCK_EX, &info);
    if (fd < 0)
        return;
    if (info.st_mode & 0077) {
        close(fd);
        return;
    }

    cache_header_t header = CacheHeader(key->abi);
    cache_header_t stored;
    off_t offset = 0;
    if (ReadCacheHeader(fd, &header, &stored)) {
        pthread_mutex_lock(&index_mutex);
        cache_index_t* index = ScanCache(fd, key->request.file_id, &stored, &info);
        cache_record_t* previous = index ? malloc(sizeof(*previous)) : NULL;
        int duplicate = previous && ReadCacheRecord(fd, index, entry->hash, key, previous) &&
                        previous->artifact.data_size == artifact->data_size && !memcmp(&previous->artifact, artifact, artifact_size);
        free(previous);
        if (index)
            offset = index->end;
        pthread_mutex_unlock(&index_mutex);
        if (!offset || duplicate)
            goto done;
    }
    // Drop an incomplete tail or replace a file with an invalid header.
    if (info.st_size != offset && ftruncate(fd, offset))
        goto done;

    size_t length = sizeof(*entry) + entry->stored_size + (offset ? 0 : sizeof(header));
    if ((uint64_t)offset + length > BOX64SERVER_CACHE_LIMIT || !ReserveCacheSpace(cache, &key->abi, name, length))
        goto done;
    if (!offset && (getrandom(&header.generation, sizeof(header.generation), GRND_NONBLOCK) != sizeof(header.generation) ||
                    !WriteAt(fd, &header, sizeof(header), 0)))
        goto rollback;
    off_t start = offset ? offset : (off_t)sizeof(header);
    if (WriteAt(fd, entry, sizeof(*entry), start) && WriteAt(fd, payload, entry->stored_size, start + sizeof(*entry))) {
        close(fd);
        return;
    }

rollback:
    ftruncate(fd, offset);
done:
    if (!fstat(fd, &info) && !info.st_size)
        unlinkat(cache->directory, name, 0);
    close(fd);
}

void WriteBox64ServerCache(const box64server_cache_t* cache, uint64_t hash, const cache_key_t* key, const dynarec_artifact_t* artifact)
{
    cache_record_t* record = calloc(1, sizeof(*record));
    if (!record)
        return;
    record->key = *key;
    record->artifact = *artifact;
    size_t artifact_size = offsetof(dynarec_artifact_t, data) + artifact->data_size;
    record->checksum = Box64ServerChecksum(artifact, artifact_size);
    unsigned long size = offsetof(cache_record_t, artifact) + artifact_size;
    uint8_t* compressed = malloc(sizeof(*record));
    unsigned long stored_size = size - 1;
    const void* payload = record;
    pthread_once(&zlib_once, LoadZlib);
    if (compressed && zlib_compress && zlib_uncompress && !zlib_compress(compressed, &stored_size, (const uint8_t*)record, size, 1))
        payload = compressed;
    else
        stored_size = size;
    cache_entry_t entry = { .hash = hash, .stored_size = stored_size, .record_size = size };

    if (LockCacheFile(cache->usage, LOCK_EX)) {
        AppendCacheRecord(cache, key, &entry, payload, artifact_size, artifact);
        LockCacheFile(cache->usage, LOCK_UN);
    }
    free(compressed);
    free(record);
}
