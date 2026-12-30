/* One explicitly requested text search. No shell, redirects, cookies, file
 * inputs, browser profile or follow-up fetch of URLs from search results. */
#define _GNU_SOURCE
#include <curl/curl.h>
#include <libxml/HTMLparser.h>
#include <libxml/xpath.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PAGE (1024*1024)
static char page[MAX_PAGE+1];
static size_t used;
static size_t collect(char *p, size_t size, size_t count, void *ignored) {
    (void)ignored;
    if (used > MAX_PAGE || !size || count > (MAX_PAGE-used)/size) return 0;
    size_t n = size*count;
    memcpy(page+used,p,n);
    used += n;
    return n;
}
static void clean(char *p, size_t max) {
    size_t i = 0;
    for (;p[i] && i<max;i++)
        if ((unsigned char)p[i] < 32 || p[i]==127) p[i]=' ';
    while(i && ((unsigned char)p[i]&192)==128) --i;
    p[i]=0;
}
static bool safe_query(const char *q) {
    if (!*q || strlen(q)>400 || !xmlCheckUTF8((const xmlChar *)q)) return false;
    for (;*q;q++) if ((unsigned char)*q<32 || *q==127) return false;
    return true;
}
static int results(void) {
    htmlDocPtr doc = htmlReadMemory(page, (int)used, NULL, "UTF-8",
        HTML_PARSE_NONET|HTML_PARSE_NOERROR|HTML_PARSE_NOWARNING);
    if (!doc) return 1;
    xmlXPathContextPtr ctx = xmlXPathNewContext(doc);
    xmlXPathObjectPtr links = ctx ? xmlXPathEvalExpression(
        BAD_CAST "//a[contains(concat(' ',normalize-space(@class),' '),' result__a ')]",ctx) : NULL;
    xmlNodeSetPtr nodes = links ? links->nodesetval : NULL;
    int count=0;
    for(int i=0;nodes && i<nodes->nodeNr && count<4;i++) {
        xmlNodePtr node=nodes->nodeTab[i];
        xmlChar *href=xmlGetProp(node,BAD_CAST "href");
        if(!href) continue;
        const char *u=(char *)href;
        char *decoded=NULL;
        const char *redirect="//duckduckgo.com/l/?uddg=";
        if(!strncmp(u,"https:",6) && !strncmp(u+6,redirect,strlen(redirect))) u+=6;
        if(!strncmp(u,redirect,strlen(redirect))) {
            u+=strlen(redirect);
            size_t n=strcspn(u,"&");
            int len=0;
            decoded=n ? curl_easy_unescape(NULL,u,(int)n,&len) : NULL;
            u=decoded && (int)strlen(decoded)==len ? decoded : "";
        }
        if ((!strncmp(u,"https://",8) || !strncmp(u,"http://",7)) &&
            strlen(u)<400 && strcspn(u,"\r\n\t ")==strlen(u) && safe_query(u)) {
            xmlChar *title=xmlNodeGetContent(node);
            xmlXPathObjectPtr desc=xmlXPathNodeEval(node,BAD_CAST
                "ancestor::div[contains(concat(' ',normalize-space(@class),' '),' result ')][1]//a[contains(@class,'result__snippet')]",ctx);
            xmlChar *snippet=desc && desc->nodesetval && desc->nodesetval->nodeNr ?
                xmlNodeGetContent(desc->nodesetval->nodeTab[0]) : NULL;
            if (title && *title) {
                clean((char*)title,120);
                if(snippet) clean((char*)snippet,320);
                printf("[%d] %s\n%s\n%s\n",++count,title,u,snippet?(char*)snippet:"");
            }
            xmlFree(title); xmlFree(snippet); xmlXPathFreeObject(desc);
        }
        curl_free(decoded); xmlFree(href);
    }
    xmlXPathFreeObject(links); xmlXPathFreeContext(ctx); xmlFreeDoc(doc);
    return !count;
}
int main(void) {
    char q[402]={0};
    size_t n=fread(q,1,sizeof(q)-1,stdin);
    if(ferror(stdin) || n!=strlen(q) || !safe_query(q)) return 2;
    CURL *c=curl_easy_init();
    if(!c) return 1;
    char *encoded=curl_easy_escape(c,q,(int)n);
    if(!encoded) return 1;
    char url[1300];
    snprintf(url,sizeof url,"https://html.duckduckgo.com/html/?q=%s",encoded);
    curl_free(encoded);
    curl_easy_setopt(c,CURLOPT_URL,url);
    curl_easy_setopt(c,CURLOPT_PROXY,"");
    curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,6L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT,18L);
    curl_easy_setopt(c,CURLOPT_USERAGENT,"FiFi OS local search/1.0");
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,collect);
    CURLcode rc=curl_easy_perform(c);
    long status=0;
    curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
    curl_easy_cleanup(c);
    if(rc!=CURLE_OK || status!=200 || !used) return 1;
    return results();
}
