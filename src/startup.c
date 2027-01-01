#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <shlobj.h>

static const WCHAR link_name[] = L"\\Cmd Remap.lnk";
static const WCHAR arguments[] = L"-startup";

static BOOL create_link(IShellLinkW *link, IPersistFile *file, LPCWSTR path, LPCWSTR exe)
{
    if (IShellLinkW_SetPath(link, exe) != S_OK ||
        IShellLinkW_SetArguments(link, arguments) != S_OK)
        return FALSE;

    // Reserve the name first. IPersistFile::Save can overwrite an existing file.
    HANDLE handle = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, NULL);
    if (handle == INVALID_HANDLE_VALUE)
        return FALSE;
    CloseHandle(handle);
    if (IPersistFile_Save(file, path, TRUE) == S_OK)
        return TRUE;
    DeleteFileW(path);
    return FALSE;
}

static BOOL matches_link(IShellLinkW *link, IPersistFile *file, LPCWSTR path, LPCWSTR exe)
{
    WCHAR value[MAX_PATH];
    return IPersistFile_Load(file, path, STGM_READ) == S_OK &&
           IShellLinkW_GetPath(link, value, MAX_PATH, NULL, 0) == S_OK &&
           CompareStringOrdinal(value, -1, exe, -1, TRUE) == CSTR_EQUAL &&
           IShellLinkW_GetArguments(link, value, MAX_PATH) == S_OK &&
           CompareStringOrdinal(value, -1, arguments, -1, FALSE) == CSTR_EQUAL;
}

enum startup_action { CHECK_LINK, ENABLE_LINK, DISABLE_LINK };

static BOOL startup_link(enum startup_action action)
{
    WCHAR path[MAX_PATH], exe[MAX_PATH];
    int folder = CSIDL_STARTUP;
    if (action == ENABLE_LINK)
        folder |= CSIDL_FLAG_CREATE;
    if (SHGetFolderPathW(NULL, folder, NULL, SHGFP_TYPE_CURRENT, path) != S_OK)
        return FALSE;
    size_t length = (size_t)lstrlenW(path);
    if (!length || length + ARRAYSIZE(link_name) > MAX_PATH)
        return FALSE;
    for (size_t i = 0; i < ARRAYSIZE(link_name); ++i)
        path[length + i] = link_name[i];

    DWORD attrs = GetFileAttributesW(path);
    BOOL exists = attrs != INVALID_FILE_ATTRIBUTES;
    if (!exists) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND)
            return FALSE;
        if (action != ENABLE_LINK)
            return action == DISABLE_LINK;
    } else if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
        return FALSE;
    }

    DWORD count = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (!count || count >= MAX_PATH)
        return FALSE;
    IShellLinkW *link;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IShellLinkW, (void **)&link)))
        return FALSE;

    BOOL ok = FALSE;
    IPersistFile *file;
    if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file))) {
        ok = exists ? matches_link(link, file, path, exe) : create_link(link, file, path, exe);
        IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
    return ok && (action != DISABLE_LINK || DeleteFileW(path));
}

BOOL startup_enabled(void)
{
    return startup_link(CHECK_LINK);
}

BOOL set_startup(BOOL enable)
{
    return startup_link(enable ? ENABLE_LINK : DISABLE_LINK);
}
