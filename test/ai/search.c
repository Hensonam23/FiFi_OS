#define main search_app
#include "../../fifi/platform/linux/fifi-search.c"
#undef main
#include <assert.h>
int main(void) {
    assert(!safe_query("") && !safe_query("two\nlines"));
    assert(safe_query("site:kernel.org file systems"));
    const char html[] = "<div class='result'><a class='result__a' href='//duckduckgo.com/l/?uddg=https%3A%2F%2Fdocs.example%2Findex&amp;x=1'>Getting &amp; started</a><a class='result__snippet'>Step <b>one</b></a></div><a class='result__a' href='file:///etc/passwd'>bad</a>";
    assert(collect((char*)html,1,strlen(html),NULL)==strlen(html));
    assert(!collect((char*)html,MAX_PAGE,2,NULL));
    assert(!results());
    return 0;
}
