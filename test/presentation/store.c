#define main appstore_main
#include "../../fifi/apps/appstore/appstore.c"
#undef main
#include <assert.h>

int main(int argc, char **argv) {
    assert(argc == 2);
    read_catalog(argv[1]);
    rebuild_view();
    assert(g_nview >= 100 && g_nview < MAX_APPS);
    for (int i=0; i<g_nview; ++i) {
        App *a=&g_apps[g_view[i]];
        assert(*a->name && *a->cat && *a->repo && *a->desc);
        assert(!strchr(a->name,'/') && !strchr(a->name,' '));
        for(int j=0;j<i;++j) assert(strcasecmp(a->name,g_apps[j].name));
    }
    int count=0;
    for(int i=1; i<NTABS; ++i) {
        strcpy(g_cat,TABS[i][1]); rebuild_view();
        assert(g_nview>0);
        count+=g_nview;
    }
    assert(count==g_napps);
    g_cat[0]=0;
    strcpy(g_search,"qbittorrent"); g_slen=strlen(g_search); rebuild_view();
    assert(g_nview==1 && !strcmp(g_apps[g_view[0]].name,"qBittorrent"));
    strcpy(g_search,"electronic circuits"); g_slen=strlen(g_search); rebuild_view();
    assert(g_nview>0);
    g_slen=0; g_search[0]=0; rebuild_view();
    for(int w=300; w<=1200; w+=5) {
        g_win_w=w; g_win_h=w==300 ? 220 : 580;
        int vis=visible_rows(); assert(vis>=1);
        for(int i=0;i<NTABS;i++) {
            int right=g_tab_x[i]+g_tab_w[i];
            assert(right<=WIN_W-PAD_X);
            if (g_tab_y[i]==TITLE_H+SRCH_H) assert(right<g_instab_x);
            if(i+1<NTABS && g_tab_y[i]==g_tab_y[i+1]) assert(right<g_tab_x[i+1]);
        }
        g_scroll=MAX_APPS; clamp_scroll();
        assert(g_scroll+vis==g_napps);
    }
    printf("[store] %d apps, all categories, search, narrow layout and last row PASS\n",g_napps);
}
