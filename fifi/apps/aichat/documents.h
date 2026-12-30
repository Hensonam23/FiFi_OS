/* Explicit user actions only. The model never chooses a path, opens a
 * file or approves an overwrite. Keep documents outside the history DB. */
static char doc_name[181];
static char *doc_text;
static bool doc_pending;

static int documents_dir(void) {
    const char *home = getenv("HOME");
    if (!home || *home != '/') return -1;
    int root = open(home,O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
    if (root < 0) return -1;
    int dir = -1;
    if (mkdirat(root,"Documents",0700)==0 || errno==EEXIST)
        dir=openat(root,"Documents",O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
    close(root);
    struct stat st;
    if (dir>=0 && (fstat(dir,&st) || st.st_uid!=getuid() || (st.st_mode & 0022))) {
        close(dir); return -1;
    }
    return dir;
}
static bool valid_name(const char *s) {
    if (!s[0] || s[0]=='.' || strlen(s)>=sizeof doc_name ||
        strpbrk(s,"/\\\r\n\t")) return false;
    const char *ext=strrchr(s,'.');
    return ext && (!strcasecmp(ext,".txt") || !strcasecmp(ext,".md") ||
                   !strcasecmp(ext,".csv") || !strcasecmp(ext,".tsv"));
}
static bool doc_read(int dir, const char *name, char *buf, size_t cap) {
    int fd=openat(dir,name,O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return false;
    struct stat st;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==getuid() &&
            st.st_nlink==1 && st.st_size>=0 && (size_t)st.st_size<cap;
    ssize_t n=ok ? read(fd,buf,cap-1) : -1;
    close(fd);
    if (n<0 || n!=st.st_size || memchr(buf,0,n)) return false;
    buf[n]=0;
    return true;
}
static bool doc_write(int dir, const char *name, const char *text, bool replace) {
    char tmp[64];
    snprintf(tmp,sizeof tmp,".chat-save-%ld",(long)getpid());
    int fd=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0) return false;
    size_t n=strlen(text);
    bool ok=write(fd,text,n)==(ssize_t)n && !fsync(fd);
    if (close(fd)) ok=false;
    char backup[200];
    if (ok && replace) {
        char existing[16385];
        snprintf(backup,sizeof backup,"%s.bak",name);
        /* Do not overwrite an existing recovery copy. */
        ok=doc_read(dir,name,existing,sizeof existing) && doc_text &&
            !strcmp(existing,doc_text) && !linkat(dir,name,dir,backup,0) && !fsync(dir);
    }
    if (ok) ok=!renameat2(dir,tmp,dir,name,replace ? 0 : RENAME_NOREPLACE);
    if (!ok) unlinkat(dir,tmp,0);
    else ok=!fsync(dir);
    return ok;
}
static void doc_clear(void) {
    free(doc_text); doc_text=NULL;
    doc_name[0]=0;
    doc_pending=false;
}
static const char *latest_answer(void) {
    for(int i=g_nmsgs-1;i>=0;i--) {
        if (g_msgs[i].role==ROLE_AI) return g_msgs[i].text;
        if (g_msgs[i].role==ROLE_USER) break;
    }
    return NULL;
}
static bool document_command(const char *line) {
    bool replace=doc_pending;
    doc_pending=false;
    bool read_doc=!strncasecmp(line,"/open ",6);
    bool save_as=!strncasecmp(line,"/save ",6) || !strncasecmp(line,"save as ",8);
    if (!replace && !read_doc && !save_as && strcmp(line,"/replace") &&
        strcmp(line,"/detach")) return false;
    if (!strcmp(line,"/detach") && !replace) {
        doc_clear(); msgs_add(ROLE_NOTE,"Document detached."); return true;
    }
    const char *name = replace || !strcmp(line,"/replace") ? doc_name :
                       line[0]=='/' ? line+6 : line+8;
    if (replace && strcasecmp(line,"y") && strcasecmp(line,"yes")) {
        msgs_add(ROLE_NOTE,"Overwrite cancelled."); return true;
    }
    if (!valid_name(name)) {
        msgs_add(ROLE_NOTE,"Use a single filename in Documents ending in .txt, .md, .csv or .tsv. Open a document before replacing it.");
        return true;
    }
    int dir=documents_dir();
    if (dir<0) { msgs_add(ROLE_NOTE,"Cannot access Documents."); return true; }
    char note[512];
    const char *answer=latest_answer();
    if (read_doc) {
        char buf[4097];
        if (doc_read(dir,name,buf,sizeof buf)) {
            doc_clear(); doc_text=strdup(buf);
            if (doc_text) {
                strcpy(doc_name,name);
                snprintf(note,sizeof note,"Attached Documents/%s for local edits. Ask for the revised text, then /replace or /save NAME. Use /detach when finished.",name);
                msgs_add(ROLE_NOTE,note); msgs_add(ROLE_NOTE,buf);
            }
        } else msgs_add(ROLE_NOTE,"Open a plain text document up to 4 KiB. Links and shared files are refused.");
    } else if (!answer || !*answer) {
        msgs_add(ROLE_NOTE,"Ask for a finished draft first.");
    } else if (!replace && !save_as) {
        snprintf(note,sizeof note,"Replace Documents/%s with the last reply? The original will be kept as %s.bak. Type Y to confirm.",name,name);
        msgs_add(ROLE_NOTE,note); doc_pending=true;
    } else if (doc_write(dir,name,answer,replace)) {
        snprintf(note,sizeof note,"Saved Documents/%s",name);
        msgs_add(ROLE_NOTE,note);
        if (replace) doc_clear();
    } else msgs_add(ROLE_NOTE,"Save failed. Check for an existing file, backup or changed original. Use /save with a new name.");
    close(dir);
    return true;
}
