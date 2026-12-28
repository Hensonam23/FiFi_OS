#include <assert.h>
#include "../../fifi/platform/linux/platform.c"

static void file(const char *path, const char *value) {
    FILE *f = fopen(path,"w"); assert(f); fputs(value,f); assert(!fclose(f));
    assert(!chmod(path,0700));
}
static void await_lines(int n) {
    for (int i=0; i<100; i++) {
        FILE *f=fopen(FIFI_LAUNCH_LOG,"r"); int lines=0,ch;
        if (f) { while ((ch=fgetc(f)) != EOF) if (ch=='\n') lines++; fclose(f); }
        if (lines==n) return;
        usleep(10000);
    }
    assert(!"application launch did not finish");
}
int main(void) {
    file(FIFI_USER_EXEC,"#!/bin/sh\nprintf '%s|%s\\n' \"$1\" \"$2\" >> '" FIFI_LAUNCH_LOG "'\n");
    gui_spawn_app("/bin/fifi-netmon"); await_lines(1);
    gui_spawn_app_with_arg("/fifi-data/apps/Code Editor.sh","document with spaces"); await_lines(2);
    gui_spawn_app("/tmp/custom-launcher"); await_lines(3);
    FILE *f=fopen(FIFI_LAUNCH_LOG,"r"); assert(f); char line[256];
    assert(fgets(line,sizeof line,f) && !strcmp(line,"/bin/fifi-netmon|\n"));
    assert(fgets(line,sizeof line,f) && !strcmp(line,"/fifi-data/apps/Code Editor.sh|document with spaces\n"));
    assert(fgets(line,sizeof line,f) && !strcmp(line,"/tmp/custom-launcher|\n")); fclose(f);
    file(FIFI_CUSTOM_APP,"#!/bin/sh\necho ROOT_FALLBACK >> '" FIFI_LAUNCH_LOG "'\n");
    assert(!unlink(FIFI_USER_EXEC));
    gui_spawn_app(FIFI_CUSTOM_APP); gui_spawn_app_with_arg(FIFI_CUSTOM_APP,"argument");
    usleep(150000);
    f=fopen(FIFI_LAUNCH_LOG,"r"); assert(f); int lines=0,ch;
    while ((ch=fgetc(f)) != EOF) if (ch=='\n') lines++; fclose(f);
    assert(lines==3); /* no direct app execution if the privilege helper is absent */
    puts("[app-launch-test] all launchers use the privilege helper and fail closed PASS");
}
