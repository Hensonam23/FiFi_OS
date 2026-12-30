#include <assert.h>
#include <string.h>
#include <sys/stat.h>
#include "../../fifi/compositor/screenshot.h"

int main(int argc, char **argv) {
    assert(argc == 2 && chdir(argv[1]) == 0);
    unsigned seq = 0;
    char name[32], data[5] = {0};
    assert(screenshot_store(".", &seq, "keep", 4, name, sizeof name));
    assert(!strcmp(name, "shot001.png"));
    assert(symlink(name, "shot002.png") == 0);
    seq = 0; /* fresh compositor after reboot */
    assert(screenshot_store(".", &seq, "next", 4, name, sizeof name));
    assert(!strcmp(name, "shot003.png"));
    struct stat st;
    assert(stat(name, &st) == 0 && (st.st_mode & 0777) == 0600);
    assert(st.st_uid == (geteuid() == 0 ? 1000 : geteuid()));
    int old = open("shot001.png", O_RDONLY);
    assert(read(old, data, 4) == 4 && !strcmp(data, "keep"));
    close(old);
    assert(!screenshot_store("missing", &seq, "x", 1, name, sizeof name));
    puts("[screenshot-test] older captures survive reboot and symlink conflicts");
}
