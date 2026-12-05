#ifndef TFILESYSTEM_H
#define TFILESYSTEM_H

/*
 * On POSIX the implementation needs _POSIX_C_SOURCE >= 200809L,
 * defined before any system header in the implementing file.
 */

/* ==================== CONFIGURATION ==================== */

#ifndef TFILESYSTEM_API
#define TFILESYSTEM_API extern
#endif

#include <stdbool.h>

/* ==================== PUBLIC TYPES ===================== */

/* Filesystem entry kind, NONE means missing or unsupported */
typedef enum {
    TFS_KIND_NONE = 0,
    TFS_KIND_FILE = 1,
    TFS_KIND_DIR = 2,
} tfs_kind;

/* Directory listing callback, return false to stop early */
typedef bool (*tfs_list_fn)(const char *name, tfs_kind kind, void *ud);

/* ==================== PUBLIC API ======================= */

TFILESYSTEM_API bool is_path_sep(char c);

/* Last path component, points into path */
TFILESYSTEM_API const char *tfs_base_name(const char *path);

/* Kind of path, following symlinks */
TFILESYSTEM_API tfs_kind tfs_path_kind(const char *path);

/*
 * Calls fn for each file and directory in dir, in no particular order.
 * Skips "." and "..", dot/hidden entries unless hidden is set,
 * symlinked directories and special files. Symlinks to files count as files.
 * Returns false if dir cannot be opened.
 */
TFILESYSTEM_API bool tfs_list_dir(const char *dir, bool hidden, tfs_list_fn fn, void *ud);

#endif /* TFILESYSTEM_H */

/* ==================== IMPLEMENTATION =================== */

#ifdef TFILESYSTEM_IMPLEMENTATION
#ifndef TFILESYSTEM_IMPLEMENTED
#define TFILESYSTEM_IMPLEMENTED

#include <string.h>

#ifdef _WIN32
#include <stdlib.h>
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

/* Public functions */

TFILESYSTEM_API bool is_path_sep(char c) {
#ifdef _WIN32
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

TFILESYSTEM_API const char *tfs_base_name(const char *path) {
    const char *b = path;
    for (; *path; path++)
        if (is_path_sep(*path)) b = path + 1;
    return b;
}

TFILESYSTEM_API tfs_kind tfs_path_kind(const char *path) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path);
    if (a == INVALID_FILE_ATTRIBUTES) return TFS_KIND_NONE;
    return (a & FILE_ATTRIBUTE_DIRECTORY) ? TFS_KIND_DIR : TFS_KIND_FILE;
#else
    struct stat st;
    if (stat(path, &st) != 0) return TFS_KIND_NONE;
    if (S_ISDIR(st.st_mode)) return TFS_KIND_DIR;
    if (S_ISREG(st.st_mode)) return TFS_KIND_FILE;
    return TFS_KIND_NONE;
#endif
}

TFILESYSTEM_API bool tfs_list_dir(const char *dir, bool hidden, tfs_list_fn fn, void *ud) {
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;
    size_t n = strlen(dir);
    char *pattern = (char *) malloc(n + 3);
    if (!pattern) return false;
    memcpy(pattern, dir, n);
    if (n > 0 && !is_path_sep(dir[n - 1])) pattern[n++] = '\\';
    pattern[n++] = '*';
    pattern[n] = '\0';
    h = FindFirstFileA(pattern, &fd);
    free(pattern);
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        const char *name = fd.cFileName;
        DWORD a = fd.dwFileAttributes;
        tfs_kind kind = TFS_KIND_FILE;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (!hidden && (name[0] == '.' || (a & FILE_ATTRIBUTE_HIDDEN))) continue;
        if (a & FILE_ATTRIBUTE_DIRECTORY) {
            if (a & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            kind = TFS_KIND_DIR;
        }
        if (!fn(name, kind, ud)) break;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return true;
#else
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d) return false;
    while ((e = readdir(d)) != NULL) {
        const char *name = e->d_name;
        struct stat st;
        tfs_kind kind = TFS_KIND_NONE;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (!hidden && name[0] == '.') continue;
        if (fstatat(dirfd(d), name, &st, AT_SYMLINK_NOFOLLOW) == 0) {
            if (S_ISDIR(st.st_mode)) kind = TFS_KIND_DIR;
            else if (S_ISREG(st.st_mode)) kind = TFS_KIND_FILE;
            else if (S_ISLNK(st.st_mode) && fstatat(dirfd(d), name, &st, 0) == 0 && S_ISREG(st.st_mode))
                kind = TFS_KIND_FILE;
        }
        if (kind != TFS_KIND_NONE && !fn(name, kind, ud)) break;
    }
    closedir(d);
    return true;
#endif
}

#endif /* TFILESYSTEM_IMPLEMENTED */
#endif /* TFILESYSTEM_IMPLEMENTATION */
