/* Synchronous local operations have bounded input. Only operation names
 * and numeric IDs go in argv. No shell or shared temporary filenames. */
static char chat_id[24], turn_id[24], status_text[128];
static time_t draft_time;
static bool deleting;
#define MEMORY_RESULT (20 * (2 * 65536 + 4) + 1)
static char *memory_call(const char *op, const char *id, const char *arg, const char *text) {
    bool web = !strcmp(op,"search");
    const char *exe = getenv(web ? "FIFI_SEARCH" : "FIFI_MEMORY");
    if (web && (!exe || !*exe)) exe = "/usr/bin/fifi-search";
    if (!exe || !*exe) exe = "/usr/bin/fifi-memory";
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM|SOCK_CLOEXEC, 0, pair)) return NULL;
    pid_t pid = fork();
    if (!pid) {
        close(pair[0]);
        if (dup2(pair[1],0)<0 || dup2(pair[1],1)<0) _exit(1);
        close(pair[1]);
        if (web) execl(exe,exe,(char *)NULL);
        else execl(exe, exe, op, id, arg, (char *)NULL);
        _exit(127);
    }
    close(pair[1]);
    if (pid < 0) { close(pair[0]); return NULL; }
    bool ok = true;
    size_t len = text ? strlen(text) : 0;
    while (len) {
        ssize_t n = send(pair[0], text, len, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { ok = false; break; }
        len -= n; text += n;
    }
    shutdown(pair[0], SHUT_WR);
    size_t cap = !strcmp(op,"load") || !strcmp(op,"history") ? MEMORY_RESULT : 8192;
    char *result = malloc(cap);
    size_t used = 0;
    while (result && used < cap-1) {
        ssize_t n = read(pair[0], result+used, cap-1-used);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) ok = false;
        if (n <= 0) break;
        used += n;
    }
    close(pair[0]);
    int st = -1;
    while (waitpid(pid,&st,0)<0 && errno == EINTR) {}
    if (!result || !ok || st || used == cap-1) { free(result); return NULL; }
    result[used] = 0;
    if (used && result[used-1] == '\n') result[used-1] = 0;
    return result;
}
static void clear_messages(void) {
    doc_clear();
    while (g_nmsgs) free(g_msgs[--g_nmsgs].text);
    chat_id[0] = turn_id[0] = 0;
    g_scroll = 0;
    g_stick = true;
}
static void history_error(void) {
    strcpy(status_text,"Local save unavailable. Check storage or /new");
}
static void open_chat(const char *action, const char *id) {
    char *number = memory_call(action,"chat",id,NULL);
    char *data = number ? memory_call("load",number,NULL,NULL) : NULL;
    if (!data) {
        free(number);
        if (chat_id[0]) msgs_add(ROLE_NOTE,"Could not open this chat. Use /chats to see saved IDs.");
        else history_error();
        return;
    }
    clear_messages();
    snprintf(chat_id,sizeof chat_id,"%s",number);
    snprintf(status_text,sizeof status_text,"Chat #%s    /chats   /new   /private   /help",chat_id);
    char *cursor = data, *record;
    while ((record = strsep(&cursor,"\036")) && *record) {
        if (*record == 'U') msgs_add(ROLE_USER,record+1);
        else if (*record == 'A') msgs_add(ROLE_AI,record+1);
        else if (*record == 'P') {
            if (record[1]) msgs_add(ROLE_NOTE,record+1);
            msgs_add(ROLE_NOTE,"Interrupted reply. Ask again to continue.");
        }
    }
    free(number); free(data);
}
static char web_query[401], web_results[4096];
static size_t web_remaining, web_received;
static void checkpoint(bool complete) {
    if (!*turn_id || !g_reply_len) return;
    time_t now = time(NULL);
    if (!complete && draft_time && now - draft_time < 2) return;
    char *with_sources = NULL;
    if (complete && *web_results && asprintf(&with_sources,"%s\n\n%s",g_reply,web_results)<0)
        with_sources = NULL;
    char *result = memory_call(complete?"finish":"draft",turn_id,NULL,
                               with_sources ? with_sources : g_reply);
    free(with_sources);
    if (!result) history_error();
    free(result);
    draft_time = now;
    if (complete) *turn_id = 0;
}
static bool history_command(const char *line) {
    if (deleting) {
        deleting = false;
        if (!strcasecmp(line,"y")) {
            char *r = memory_call("delete",chat_id,NULL,NULL);
            if (!r) { msgs_add(ROLE_NOTE,"Could not delete chat."); return true; }
            free(r); clear_messages(); open_chat("new",NULL);
        } else msgs_add(ROLE_NOTE,"Deletion cancelled.");
        return true;
    }
    if (!strcmp(line,"/help"))
        msgs_add(ROLE_NOTE,"/open NAME.txt attaches a document for editing. /save NAME.txt saves the last reply. "
                 "/replace needs confirmation. /detach stops including a document. Also supports .md, .csv and .tsv.\n"
                 "/search QUERY looks up a topic after approval. Include site:example.org to limit results.\n"
                 "/calc (3 + 2) * 4 calculates locally. /calc -p 1 10793 / 360 rounds to one decimal.\n"
                 "/new starts a saved chat. /private starts a temporary one.\n"
                 "/chats lists conversations. /resume ID opens one. /delete removes this one.\n"
                 "/history 20 shows the previous 20 turns. /chats 20 lists older conversations.");
    else if (!strcmp(line,"/new") || !strcmp(line,"/reset")) open_chat("new",NULL);
    else if (!strcmp(line,"/private")) {
        clear_messages();
        strcpy(status_text,"Private chat    /new to save again");
    } else if (!strncmp(line,"/resume ",8)) open_chat("select",line+8);
    else if (!strcmp(line,"/delete") && *chat_id) {
        deleting = true;
        msgs_add(ROLE_NOTE,"Permanently delete this chat? Type Y and press Enter to confirm.");
    } else if (!strcmp(line,"/chats") || !strncmp(line,"/chats ",7) ||
               !strcmp(line,"/history") || !strncmp(line,"/history ",9)) {
        bool list = line[1]=='c';
        const char *offset = strchr(line,' ');
        if (offset) ++offset;
        char *r = list ? memory_call("list",offset,NULL,NULL) :
                  memory_call("history",chat_id,offset,NULL);
        msgs_add(ROLE_NOTE,r && *r ? r : "No history on this page.");
        free(r);
    } else return false;
    return true;
}
