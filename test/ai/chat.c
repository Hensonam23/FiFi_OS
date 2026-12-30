/* Exercise production request generation and fragmented server events.
 * With --live, also use the client's unmodified async path on the laptop. */
#define main aichat_app_main
#include "../../fifi/apps/aichat/aichat.c"
#undef main
#include <assert.h>

static long elapsed_ms(struct timespec start) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - start.tv_sec)*1000 + (now.tv_nsec - start.tv_nsec)/1000000;
}

static void live(const char *input) {
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    msgs_add(ROLE_USER, input);
    ai_start();
    assert(g_ai_pipe >= 0);
    long first = -1;
    while (g_ai_pipe >= 0) {
        struct pollfd p = {g_ai_pipe, POLLIN, 0};
        assert(poll(&p, 1, 65000) > 0);
        char buf[1024];
        ssize_t n = read(g_ai_pipe, buf, sizeof buf);
        if (n == 0) { ai_finish(); break; }
        assert(n > 0);
        ai_append(buf, (size_t)n);
        if (g_reply_len && first < 0) first = elapsed_ms(start);
    }
    printf("first=%ldms total=%ldms reply=%s\n", first, elapsed_ms(start), g_reply);
    assert(first >= 0 && g_done && !g_invalid && !g_limited);
}

int main(int argc, char **argv) {
    msgs_add(ROLE_AI, "local greeting");
    if (argc == 2 && !strcmp(argv[1],"--live")) {
        signal(SIGCHLD, SIG_DFL);
        live("What is a frame rate? Explain in one short sentence.");
        live("In one sentence, how do I measure it?");
    } else {
        if (getenv("FIFI_TEST_MEMORY")) {
            setenv("FIFI_MEMORY",getenv("FIFI_TEST_MEMORY"),1);
            assert(!valid_name("../outside.txt") && !valid_name("execute.sh"));
            msgs_add(ROLE_AI,"first version");
            assert(document_command("/save report.md"));
            assert(document_command("/open report.md") && !strcmp(doc_text,"first version"));
            msgs_add(ROLE_AI,"revision");
            assert(document_command("/save report.md")); /* no clobber */
            assert(document_command("/replace") && doc_pending && document_command("n"));
            assert(document_command("/replace") && document_command("Y") && !doc_text);
            char data[64];
            int dir=documents_dir();
            assert(doc_read(dir,"report.md",data,sizeof data) && !strcmp(data,"revision"));
            assert(doc_read(dir,"report.md.bak",data,sizeof data) && !strcmp(data,"first version"));
            assert(!symlinkat("report.md",dir,"link.md") && !doc_read(dir,"link.md",data,sizeof data));
            close(dir);
            open_chat("new",NULL);
            assert(chat_id[0]);
            char *tid=memory_call("begin",chat_id,NULL,"Remember basil");
            assert(tid);
            snprintf(turn_id,sizeof turn_id,"%s",tid);
            free(tid);
            strcpy(g_reply,"green"); g_reply_len=5;
            checkpoint(false);
            open_chat("latest",NULL);
            assert(g_nmsgs==3 && strstr(g_msgs[2].text,"Interrupted"));
            assert(history_command("/private") && !chat_id[0] && !g_nmsgs);
            g_input_len=snprintf(g_input,sizeof g_input,"/calc 10 / (2 - 2)");
            submit_input();
            assert(!g_thinking && g_nmsgs==2 && strstr(g_msgs[1].text,"divide by zero"));
            assert(history_command("/new") && chat_id[0]);
            g_input_len=snprintf(g_input,sizeof g_input,"/calc -p 1 10793 / 360");
            submit_input();
            assert(!g_thinking && !turn_id[0] && !g_input_len);
            open_chat("latest",NULL);
            assert(g_nmsgs==2 && g_msgs[1].role==ROLE_AI && !strcmp(g_msgs[1].text,"30.0"));
            char result[128];
            fifi_calculate(" 4 * (2 + 3.5) / -2", result, sizeof result);
            assert(!strcmp(result,"-11"));
            fifi_calculate("1 + 2 foo", result, sizeof result);
            assert(strstr(result,"decimal numbers"));
            fifi_calculate("(((((((((((((((((((((((((((((1", result, sizeof result);
            assert(strstr(result,"nested"));
            fifi_calculate("-p 12 4/3", result, sizeof result);
            assert(strstr(result,"Use /calc"));
            clear_messages(); g_reply[0]=0; g_reply_len=0;
            assert(fifi_ui_font_init_blank(&g_font,256,8,16));
            g_fb=calloc(g_win_w*g_win_h,sizeof(*g_fb));
            assert(g_fb);
            render();
            size_t bytes=HEADER_H*g_win_w*sizeof(*g_fb);
            uint32_t *header=malloc(bytes);
            assert(header);
            memcpy(header,g_fb,bytes);
            for (int i=0;i<25;i++) msgs_add(ROLE_AI,"test wrapping test wrapping test wrapping test wrapping test wrapping");
            g_stick=false; g_scroll=50;
            render();
            assert(!memcmp(header,g_fb,bytes));
            clear_messages();
            free(header); free(g_fb); g_fb=NULL;
            fifi_ui_font_destroy(&g_font);
            msgs_add(ROLE_NOTE,"local greeting");
        }
        msgs_add(ROLE_USER, "test \"quotes\"\n");
        FILE *fp = tmpfile();
        assert(fp && write_request(fp));
        char request[4096] = {0};
        assert(fread(request, 1, sizeof request - 1, fp) > 0);
        fclose(fp);
        assert(!strstr(request,"local greeting") && strstr(request,"\"stream\":true"));
        assert(strstr(request,"\"role\":\"user\",\"content\":\"test \\\"quotes\\\"\\n\""));
        assert(strstr(request, "fifi-health") && strstr(request, "FPS or latency"));
        msgs_add(ROLE_USER, "Typing in terminal is slow");
        fp = tmpfile();
        assert(fp && write_request(fp));
        memset(request, 0, sizeof request);
        assert(fread(request, 1, sizeof request - 1, fp) > 0);
        fclose(fp);
        assert(strstr(request, "before/after Enter") && strstr(request, "\"temperature\":0}"));
        char long_reply[9000], resumed[12000] = {0};
        memset(long_reply,'x',sizeof long_reply);
        strcpy(long_reply+sizeof long_reply-5,"tail");
        msgs_add(ROLE_AI,long_reply);
        msgs_add(ROLE_USER,"continue");
        fp=tmpfile();
        assert(fp && write_request(fp));
        assert(fread(resumed,1,sizeof resumed-1,fp)>0);
        fclose(fp);
        assert(strstr(resumed,"[excerpt]") && strstr(resumed,"tail") &&
               strstr(resumed,"Typing in terminal") && strstr(resumed,"continue"));
        strcpy(g_input,"/search no network");
        g_input_len = strlen(g_input); submit_input();
        assert(!g_thinking && !*web_query && strstr(g_msgs[g_nmsgs-1].text,"DuckDuckGo"));
        strcpy(g_input,"n"); g_input_len=1; submit_input();
        assert(!g_thinking && !*web_query && !*web_results);
        strcpy(web_query,"test");
        const char refs[]="sources: 7\n[1] abc\n";
        for (size_t i=0;i<sizeof refs-1;i++) ai_append(refs+i,1);
        assert(!strcmp(web_results,"[1] abc") && !web_remaining);
        web_query[0]=web_results[0]=0;
        const char stream[] =
            "data: {\"delta\":{\"role\":\"assistant\",\"content\":null}}\n\n"
            "data: {\"delta\":{\"content\":\"Hello\"}}\n\n"
            "data: {\"delta\":{\"content\":\" 世界\\n\"}}\r\n\r\n"
            "data: {\"delta\":{\"content\":\"  code\"}}\n\n";
        for (size_t i=0; i<sizeof stream-1; i++) ai_append(stream+i,1);
        assert(!g_done && !strcmp(g_reply, "Hello 世界\n  code"));
        const char unicode[] = "data: {\"delta\":{\"content\":\"\\u00e9\\u4e16\\ud83d\\ude00\"}}\n\n";
        ai_append(unicode, sizeof unicode-1);
        assert(!g_invalid && !strcmp(g_reply,"Hello 世界\n  codeé世😀"));
        const char end[] = "data: {\"finish_reason\": \"length\"}\n\ndata: [DONE]\n\n";
        ai_append(end, sizeof end - 1);
        assert(g_done && g_limited);
        g_done = false;
        const char broken[] = "data: {\"delta\":{\"content\":\"unfinished\\ud800\"}}\n\n";
        ai_append(broken, sizeof broken-1);
        assert(g_invalid && !strcmp(g_reply,"Hello 世界\n  codeé世😀"));
        g_invalid = false;
        memset(g_line,'x',sizeof g_line);
        g_line_len = sizeof g_line - 1;
        ai_append("x",1);
        assert(g_invalid);
        puts("[chat-test] private request, streamed whitespace, Unicode and incomplete replies PASS");
    }
    for (int i=0; i<g_nmsgs; i++) free(g_msgs[i].text);
    return 0;
}
