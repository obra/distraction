// Trial only. One task owns the database and its rollback journal on the SD card.
// SQLite must use memory for temporary tables and a dedicated absolute path.
#include "sqlite3.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "esp_random.h"
#endif

typedef struct {
    sqlite3_file base;
    int fd;
    int lock;
} CardFile;

static sqlite3_file* database;

static int cardClose(sqlite3_file* file) {
    if (file == database) database = NULL;
    file->pMethods = NULL;
    return close(((CardFile*)file)->fd) ? SQLITE_IOERR_CLOSE : SQLITE_OK;
}

static int cardSize(sqlite3_file* file, sqlite3_int64* size) {
    struct stat info;
    if (fstat(((CardFile*)file)->fd,&info) || info.st_size < 0) return SQLITE_IOERR_FSTAT;
    *size = info.st_size;
    return SQLITE_OK;
}

static int cardRead(sqlite3_file* file, void* out, int count, sqlite3_int64 offset) {
    sqlite3_int64 size;
    int rc = cardSize(file,&size);
    if (rc != SQLITE_OK) return rc;
    // FatFs can extend a writable file on seek, even for a read past EOF.
    ssize_t n = 0;
    if (offset < size) {
        int fd = ((CardFile*)file)->fd;
        if (lseek(fd,offset,SEEK_SET) != offset) return SQLITE_IOERR_SEEK;
        n = read(fd,out,count);
        if (n < 0) return SQLITE_IOERR_READ;
    }
    if (n == count) return SQLITE_OK;
    memset((char*)out+n,0,count-n);
    return SQLITE_IOERR_SHORT_READ;
}

static int cardWrite(sqlite3_file* file, const void* data, int count, sqlite3_int64 offset) {
    int fd = ((CardFile*)file)->fd;
    if (offset > INT32_MAX-count) return SQLITE_FULL;
    if (lseek(fd,offset,SEEK_SET) != offset) return SQLITE_IOERR_SEEK;
    ssize_t n = write(fd,data,count);
    if (n == count) return SQLITE_OK;
    return n >= 0 || errno == ENOSPC ? SQLITE_FULL : SQLITE_IOERR_WRITE;
}

static int cardTruncate(sqlite3_file* file, sqlite3_int64 size) {
    if (size > INT32_MAX) return SQLITE_FULL;
    return ftruncate(((CardFile*)file)->fd,size) ? SQLITE_IOERR_TRUNCATE : SQLITE_OK;
}

static int cardSync(sqlite3_file* file, int flags) {
    return fsync(((CardFile*)file)->fd) ? SQLITE_IOERR_FSYNC : SQLITE_OK;
}

static int cardLock(sqlite3_file* file, int level) {
    ((CardFile*)file)->lock = level;
    return SQLITE_OK;
}

static int cardReserved(sqlite3_file* file, int* reserved) {
    *reserved = ((CardFile*)file)->lock >= SQLITE_LOCK_RESERVED;
    return SQLITE_OK;
}

static int cardControl(sqlite3_file* file, int op, void* arg) {
    return SQLITE_NOTFOUND;
}

static int cardSector(sqlite3_file* file) {
    return 512;
}

static int cardCharacteristics(sqlite3_file* file) {
    return 0;
}

static const sqlite3_io_methods methods = {
    .iVersion = 1, .xClose = cardClose, .xRead = cardRead, .xWrite = cardWrite,
    .xTruncate = cardTruncate, .xSync = cardSync, .xFileSize = cardSize,
    .xLock = cardLock, .xUnlock = cardLock, .xCheckReservedLock = cardReserved,
    .xFileControl = cardControl, .xSectorSize = cardSector,
    .xDeviceCharacteristics = cardCharacteristics
};

static int cardOpen(sqlite3_vfs* vfs, const char* name, sqlite3_file* file, int flags, int* result) {
    file->pMethods = NULL;
    if (!name || !(flags & (SQLITE_OPEN_MAIN_DB | SQLITE_OPEN_MAIN_JOURNAL))) return SQLITE_CANTOPEN;
    if ((flags & SQLITE_OPEN_MAIN_DB) && database) return SQLITE_BUSY;
    int mode = flags & SQLITE_OPEN_READWRITE ? O_RDWR : O_RDONLY;
    if (flags & SQLITE_OPEN_CREATE) mode |= O_CREAT;
    if (flags & SQLITE_OPEN_EXCLUSIVE) mode |= O_EXCL;
    CardFile* card = (CardFile*)file;
    card->fd = open(name,mode,0600);
    if (card->fd < 0) return SQLITE_CANTOPEN;
    if (flags & SQLITE_OPEN_MAIN_DB) database = file;
    card->lock = SQLITE_LOCK_NONE;
    file->pMethods = &methods;
    if (result) *result = flags;
    return SQLITE_OK;
}

static int cardDelete(sqlite3_vfs* vfs, const char* name, int syncDir) {
    // FatFs f_unlink calls sync_fs after removing the directory entry.
    if (!unlink(name)) return SQLITE_OK;
    return errno == ENOENT ? SQLITE_IOERR_DELETE_NOENT : SQLITE_IOERR_DELETE;
}

static int cardAccess(sqlite3_vfs* vfs, const char* name, int flags, int* result) {
    int mode = flags == SQLITE_ACCESS_READWRITE ? R_OK | W_OK :
               flags == SQLITE_ACCESS_READ ? R_OK : F_OK;
    *result = !access(name,mode);
    return *result || errno == ENOENT || errno == EACCES ? SQLITE_OK : SQLITE_IOERR_ACCESS;
}

static int cardPath(sqlite3_vfs* vfs, const char* name, int length, char* out) {
    if (name[0] != '/' || strlen(name) >= (size_t)length) return SQLITE_CANTOPEN;
    strcpy(out,name);
    return SQLITE_OK;
}

static int cardRandom(sqlite3_vfs* vfs, int count, char* out) {
#ifdef ESP_PLATFORM
    esp_fill_random(out,count);
#else
    arc4random_buf(out,count);
#endif
    return count;
}

static int cardSleep(sqlite3_vfs* vfs, int us) {
    return usleep(us) ? 0 : us;
}

static int cardTime(sqlite3_vfs* vfs, double* julian) {
    struct timeval now;
    if (gettimeofday(&now,NULL)) return SQLITE_ERROR;
    *julian = 2440587.5 + (now.tv_sec + now.tv_usec/1e6)/86400;
    return SQLITE_OK;
}

static sqlite3_vfs card = {
    .iVersion = 1, .szOsFile = sizeof(CardFile), .mxPathname = 255, .zName = "card",
    .xOpen = cardOpen, .xDelete = cardDelete, .xAccess = cardAccess, .xFullPathname = cardPath,
    .xRandomness = cardRandom, .xSleep = cardSleep, .xCurrentTime = cardTime
};

int sqlite3_os_init(void) {
    return sqlite3_vfs_register(&card,1);
}

int sqlite3_os_end(void) {
    return SQLITE_OK;
}
