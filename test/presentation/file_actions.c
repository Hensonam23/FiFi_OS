/* Exercise Files operations only inside this test's temporary directory. */
#define main filebrowser_main
#include "../../fifi/apps/filebrowser/filebrowser.c"
#undef main
#include <assert.h>

int main(int argc, char **argv) {
    assert(argc == 2 && strlen(argv[1]) < sizeof g_path);
    assert(mkdir(argv[1], 0700) == 0 && chdir(argv[1]) == 0);
    strcpy(g_path, argv[1]);
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    int fd = pair[0];
    assert(close(open("a", O_CREAT | O_EXCL | O_WRONLY, 0600)) == 0);
    load_dir(g_path);
    for (int i = 0; i < 21; ++i) assert(delete_key(fd, 'd'));
    assert(g_confirm_delete && !access("a", F_OK));
    assert(delete_key(fd, 'N') && !g_confirm_delete);
    assert(!delete_key(fd, 'y') && !access("a", F_OK));
    assert(delete_key(fd, KEY_DEL));
    load_dir(g_path);
    assert(!delete_key(fd, 'Y') && !access("a", F_OK));
    assert(close(open("b", O_CREAT | O_EXCL | O_WRONLY, 0600)) == 0);
    strcpy(g_rename_buf, "b");
    assert(rename_entry("a", "b") < 0 && errno == EEXIST);
    strcpy(g_rename_buf, "subdir/file");
    assert(rename_entry("a", g_rename_buf) < 0 && errno == EINVAL);
    strcpy(g_rename_buf, "c");
    assert(rename_entry("a", "c") == 0 && !access("c", F_OK));
    load_dir(g_path);
    assert(delete_key(fd, KEY_DEL) && delete_key(fd, 'Y'));
    assert(g_nentries == 1 && !g_confirm_delete);
    assert(!delete_key(fd, 'Y') && g_nentries == 1);
    assert(delete_key(fd, 'D') && delete_key(fd, 'y'));
    assert(g_nentries == 0);
    assert(delete_key(fd, KEY_DEL) && !g_confirm_delete);
    close(pair[0]);
    close(pair[1]);
    puts("[files-test] repeated keys, cancellations and rename collisions protect files");
    return 0;
}
