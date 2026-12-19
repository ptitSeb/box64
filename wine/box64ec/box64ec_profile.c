// SPDX-License-Identifier: MIT
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <string.h>

#include "debug.h"
#include "os.h"
#include "tools/env_private.h"
#include "custommem.h"
#include "box64ec_private.h"
#include "wine/compiler.h"

NTSYSAPI NTSTATUS NTAPI NtOpenProcessToken(HANDLE, ACCESS_MASK, PHANDLE);
NTSYSAPI NTSTATUS NTAPI NtQueryInformationToken(HANDLE, TOKEN_INFORMATION_CLASS, PVOID, ULONG, PULONG);
NTSYSAPI BOOLEAN NTAPI RtlEqualSid(PSID, PSID);
NTSYSAPI NTSTATUS NTAPI RtlExpandEnvironmentStrings_U(PWSTR, PUNICODE_STRING, PUNICODE_STRING, PULONG);

static BOOL is_system_service(void)
{
    if (NtCurrentTeb()->ProcessEnvironmentBlock->SessionId != 0)
        return FALSE;
    SID system = { SID_REVISION, 1, SECURITY_NT_AUTHORITY, { SECURITY_LOCAL_SYSTEM_RID } };
    struct {
        TOKEN_USER user;
        BYTE sid[SECURITY_MAX_SID_SIZE];
    } token;
    ULONG size;
    HANDLE process_token;
    if (NtOpenProcessToken(NtCurrentProcess(), TOKEN_QUERY, &process_token))
        return FALSE;
    NTSTATUS status = NtQueryInformationToken(process_token, TokenUser, &token, sizeof(token), &size);
    NtClose(process_token);
    return !status && RtlEqualSid(token.user.User.Sid, &system);
}

static BOOL read_profile_string(const WCHAR* key, const WCHAR* name, WCHAR* value, size_t capacity)
{
    UNICODE_STRING path, field;
    OBJECT_ATTRIBUTES attributes;
    HANDLE handle;
    RtlInitUnicodeString(&path, key);
    InitializeObjectAttributes(&attributes, &path, OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (NtOpenKey(&handle, KEY_QUERY_VALUE, &attributes))
        return FALSE;

    union {
        KEY_VALUE_PARTIAL_INFORMATION info;
        BYTE data[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + MAX_PATH * sizeof(WCHAR)];
    } result;
    DWORD size;
    RtlInitUnicodeString(&field, name);
    NTSTATUS status = NtQueryValueKey(handle, &field, KeyValuePartialInformation, &result, sizeof(result), &size);
    NtClose(handle);
    if (status || (result.info.Type != REG_SZ && result.info.Type != REG_EXPAND_SZ))
        return FALSE;
    size_t bytes = result.info.DataLength;
    if (!bytes || bytes % sizeof(WCHAR) || bytes > capacity * sizeof(WCHAR))
        return FALSE;
    WCHAR* text = (WCHAR*)result.info.Data;
    if (!text[0] || text[bytes / sizeof(WCHAR) - 1])
        return FALSE;
    if (result.info.Type == REG_EXPAND_SZ) {
        UNICODE_STRING source, expanded = { 0, capacity * sizeof(WCHAR), value };
        RtlInitUnicodeString(&source, text);
        return !RtlExpandEnvironmentStrings_U(NULL, &source, &expanded, NULL) && expanded.Length;
    }
    memcpy(value, text, bytes);
    return TRUE;
}

#define PROFILE_LIST L"\\Registry\\Machine\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\ProfileList"

// ProcessInit runs before Kernel32 and WTS are available.
static BOOL get_user_profile(WCHAR* home, size_t capacity)
{
    ULONG session = INTERNAL_TS_ACTIVE_CONSOLE_ID;
    if (!session || session == 0xffffffff)
        return FALSE;

    WCHAR key[320], sid[192];
    int count = _snwprintf(key, ARRAYSIZE(key),
        L"\\Registry\\Machine\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\LogonUI\\SessionData\\%lu", session);
    if (count <= 0 || count >= ARRAYSIZE(key) || !read_profile_string(key, L"LoggedOnUserSID", sid, ARRAYSIZE(sid)))
        return FALSE;
    count = _snwprintf(key, ARRAYSIZE(key), PROFILE_LIST L"\\%ls", sid);
    return count > 0 && count < ARRAYSIZE(key) && read_profile_string(key, L"ProfileImagePath", home, capacity)
        && INTERNAL_TS_ACTIVE_CONSOLE_ID == session;
}

static HANDLE open_service_profile(void)
{
    WCHAR home[MAX_PATH], filename[MAX_PATH + 20];
    if (!is_system_service() || !get_user_profile(home, ARRAYSIZE(home)))
        return NULL;
    if (home[1] != ':' || home[2] != '\\' || !home[3])
        return NULL;
    int count = _snwprintf(filename, ARRAYSIZE(filename), L"\\??\\%ls\\.box64rc", home);
    if (count <= 0 || count >= ARRAYSIZE(filename))
        return NULL;

    UNICODE_STRING path;
    OBJECT_ATTRIBUTES attributes;
    IO_STATUS_BLOCK io;
    HANDLE file;
    RtlInitUnicodeString(&path, filename);
    InitializeObjectAttributes(&attributes, &path, OBJ_CASE_INSENSITIVE | OBJ_DONT_REPARSE, NULL, NULL);
    if (NtOpenFile(&file, FILE_READ_DATA | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &attributes, &io,
            FILE_SHARE_READ | FILE_SHARE_DELETE, FILE_NON_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_NO_RECALL))
        return NULL;

    FILE_STANDARD_INFORMATION info;
    if (!NtQueryInformationFile(file, &io, &info, sizeof(info), FileStandardInformation)
        && info.EndOfFile.QuadPart > 0 && info.EndOfFile.QuadPart <= 64 * 1024)
        return file;
    NtClose(file);
    return NULL;
}

typedef struct {
    const char* image;
    box64env_t settings[ENV_SECTION_COUNT];
} service_profile_t;

static void collect_service_section(const char* name, env_section_kind_t kind, box64env_t* env, void* data)
{
    service_profile_t* profile = data;
    if ((kind == ENV_SECTION_EXACT && strcmp(name, profile->image)) || (kind == ENV_SECTION_WILDCARD && !strstr(profile->image, name))) {
        FreeEnvSection(env);
        return;
    }

#define INTEGER(NAME, name, default, min, max, wine, dynacache)
#define INTEGER64(NAME, name, default, wine, dynacache)
#define BOOLEAN(NAME, name, default, wine, dynacache)
#define ADDRESS(NAME, name, wine, dynacache)
#define STRING(NAME, name, wine, dynacache)                                                                                                                                                      \
    if (env->is_##name##_overridden && strcmp(#NAME, "BOX64_PROFILE") && strcmp(#NAME, "BOX64_NODYNAREC") && strcmp(#NAME, "BOX64_DYNAREC_TEST") && strcmp(#NAME, "BOX64_DYNAREC_DUMP_RANGE")) { \
        WinFree(env->name);                                                                                                                                                                      \
        env->name = NULL;                                                                                                                                                                        \
        env->is_##name##_overridden = 0;                                                                                                                                                         \
    }
    ENVSUPER()
#undef INTEGER
#undef INTEGER64
#undef BOOLEAN
#undef ADDRESS
#undef STRING

    box64env_t* dest = &profile->settings[kind];
    if (kind == ENV_SECTION_EXACT) {
        FreeEnvSection(dest);
        *dest = *env;
    } else {
        MergeEnvSection(dest, env, true);
        FreeEnvSection(env);
    }
}

void Box64EC_ApplyServiceProfile(const char* image)
{
    if (BOX64ENV(noenvfiles))
        return;
    HANDLE file = open_service_profile();
    if (!file)
        return;

    char* name = LowerCase(image);
    if (name) {
        BOXFILE stream = { .hFile = file };
        service_profile_t profile = { .image = name };
        ReadEnvSections(&stream, NULL, 0, collect_service_section, &profile);
        ApplyEnvDefaults(profile.settings, ENV_SECTION_COUNT);
        box_free(name);
    }
    NtClose(file);
}
