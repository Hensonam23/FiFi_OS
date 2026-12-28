#include <assert.h>
#include "../../fifi/platform/linux/ipc.c"
int main(void) {
    g_clients[0].active=true; g_clients[0].fd=4; g_clients[0].win_w=600;
    strcpy(g_clients[0].app_id,"fifi-terminal");
    strcpy(g_clients[0].title,"Terminal: a changing working directory");
    g_clients[2].active=true; g_clients[2].fd=5; g_clients[2].win_w=600;
    strcpy(g_clients[2].app_id,"fifi-settings");
    char id[64];
    assert(ipc_window_app_id(0,id,sizeof id) && !strcmp(id,"fifi-terminal"));
    assert(ipc_window_app_id(1,id,sizeof id) && !strcmp(id,"fifi-settings"));
    g_clients[0].minimized=true;
    assert(ipc_window_app_id(0,id,sizeof id) && !strcmp(id,"fifi-terminal"));
    g_clients[0].active=false;
    assert(ipc_window_app_id(0,id,sizeof id) && !strcmp(id,"fifi-settings"));
    assert(!ipc_window_app_id(1,id,sizeof id));
    int pipes[2]; assert(!pipe(pipes));
    g_clients[2].fd = pipes[0]; g_clients[2].instance_id = 22;
    assert(ipc_window_token(0) == 22 && !ipc_window_token(1));
    ipc_window_close_token(21); assert(g_clients[2].active);
    ipc_window_close_token(22); assert(!g_clients[2].active);
    assert(!ipc_window_token(0)); close(pipes[1]);
    puts("[dock-test] stable app identities follow visible and minimized window slots");
}
