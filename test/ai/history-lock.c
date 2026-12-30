/* Catch directory locks released before SQLite creates or unlinks its
 * journal. A second open file description must be unable to take the lock
 * throughout a write, including the COMMIT that removes the journal. */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <sqlite3.h>
#include <sys/file.h>
#include <unistd.h>

int __real_sqlite3_exec(sqlite3 *, const char *, sqlite3_callback, void *, char **);

int __wrap_sqlite3_exec(sqlite3 *db, const char *sql, sqlite3_callback cb,
                        void *ctx, char **error) {
    int fd = open(".", O_DIRECTORY | O_RDONLY | O_CLOEXEC);
    assert(fd >= 0);
    assert(flock(fd, LOCK_EX | LOCK_NB) == -1 && errno == EWOULDBLOCK);
    close(fd);
    return __real_sqlite3_exec(db, sql, cb, ctx, error);
}
