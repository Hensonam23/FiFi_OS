/* Local conversation storage. Only user messages and displayable replies
 * enter this process, via stdin. No network, shell, tool or approval state.
 * One durable transaction per message or streaming checkpoint. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <sqlite3.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include "../../shared/ai_context.h"

#define LIMIT 65536
#define DB "history.db"
#define KEY "history.key"
typedef sqlite3_int64 Id;
static sqlite3 *db;
static unsigned char key[32];
static void fail(const char *what) {
    fprintf(stderr, "FiFi memory: %s\n", what);
    exit(1);
}
static void check(int rc) {
    if (rc != SQLITE_OK) fail(sqlite3_errmsg(db));
}
static void sql(const char *s) { check(sqlite3_exec(db, s, NULL, NULL, NULL)); }
static sqlite3_stmt *query(const char *s) {
    sqlite3_stmt *p = NULL;
    check(sqlite3_prepare_v2(db, s, -1, &p, NULL));
    return p;
}
static void bind_id(sqlite3_stmt *p, int n, Id id) {
    check(sqlite3_bind_int64(p, n, id));
}
static bool row(sqlite3_stmt *s) {
    int rc = sqlite3_step(s);
    if (rc != SQLITE_ROW && rc != SQLITE_DONE) fail(sqlite3_errmsg(db));
    return rc == SQLITE_ROW;
}
static void changed(sqlite3_stmt *p) {
    if (row(p) || sqlite3_changes(db) != 1) fail("missing or already completed record");
    check(sqlite3_finalize(p));
}
static Id number(const char *s) {
    char *end;
    errno = 0;
    Id n = strtoll(s, &end, 10);
    if (errno || *end || n <= 0) fail("invalid number");
    return n;
}
static bool private_file(const char *name) {
    struct stat st;
    if (lstat(name, &st) != 0) {
        if (errno != ENOENT) fail("could not inspect storage");
        return false;
    }
    if (!S_ISREG(st.st_mode) || st.st_uid != geteuid() || st.st_nlink != 1 ||
        (st.st_mode & 077)) fail("unsafe storage permissions");
    return true;
}
/* Keep this directory locked until SQLite closes. A second helper must
 * never validate a journal while the first one is creating or unlinking it. */
static int open_store(void) {
    const char *home = getenv("HOME");
    umask(0077);
    if (!home || *home != '/' || chdir(home)) fail("missing home directory");
    if (mkdir(".fifi-memory",0700) && errno != EEXIST) fail("cannot create private folder");
    int d = open(".fifi-memory", O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
    struct stat st;
    if (d < 0 || fstat(d,&st) || st.st_uid != geteuid() || (st.st_mode & 077) ||
        fchdir(d) || flock(d,LOCK_EX)) fail("unsafe private folder");
    if (private_file(DB) && !private_file(KEY)) fail("missing key, keeping history intact");
    private_file(DB "-journal");
    private_file(DB "-wal");
    private_file(DB "-shm");
    if (!private_file(KEY)) {
        if (RAND_bytes(key,sizeof key) != 1) fail("randomness unavailable");
        char tmp[] = ".key-XXXXXX";
        int fd = mkstemp(tmp);
        if (fd < 0 || write(fd,key,sizeof key) != sizeof key || fsync(fd) ||
            close(fd) || rename(tmp,KEY) || fsync(d)) fail("cannot save key");
    }
    int fd = open(KEY,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (fd < 0 || fstat(fd,&st) || st.st_size != sizeof key ||
        read(fd,key,sizeof key) != sizeof key) fail("cannot read key");
    close(fd);
    check(sqlite3_open_v2(DB,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE|SQLITE_OPEN_NOFOLLOW,NULL));
    sqlite3_busy_timeout(db, 1500);
    sql("PRAGMA page_size=4096; PRAGMA trusted_schema=OFF; PRAGMA temp_store=MEMORY; PRAGMA secure_delete=ON;"
        "PRAGMA foreign_keys=ON; PRAGMA synchronous=EXTRA; PRAGMA journal_mode=DELETE;"
        "PRAGMA auto_vacuum=FULL; PRAGMA max_page_count=16384;"
        "CREATE TABLE IF NOT EXISTS chats(id INTEGER PRIMARY KEY AUTOINCREMENT);"
        "CREATE TABLE IF NOT EXISTS current(client TEXT PRIMARY KEY, chat INTEGER REFERENCES chats ON DELETE CASCADE);"
        "CREATE TABLE IF NOT EXISTS turns(id INTEGER PRIMARY KEY AUTOINCREMENT,chat INTEGER REFERENCES chats ON DELETE CASCADE,"
        " question BLOB, answer BLOB, done INTEGER NOT NULL DEFAULT 0,created INTEGER DEFAULT(unixepoch()));"
        "CREATE INDEX IF NOT EXISTS sequence ON turns(chat,id);");
    if (fsync(d)) fail("cannot sync storage");
    return d;
}

/* Version byte, random GCM nonce, tag and DEFLATE data. Authenticate the
 * chat, turn and role too, including the incomplete/complete distinction. */
enum { HEADER=29 };
static void codec(bool seal, unsigned char *blob, int len, unsigned char *plain,
                  Id chat, Id turn, char role) {
    char label[96];
    int m = snprintf(label,sizeof label,"FiFi/1/%lld/%lld/%c",chat,turn,role);
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    int n, extra;
    unsigned char *out = seal ? blob+HEADER : plain;
    if (blob[0]!=1 || !c ||
        EVP_CipherInit_ex(c,EVP_aes_256_gcm(),NULL,key,blob+1,seal)!=1 ||
        EVP_CipherUpdate(c,NULL,&n,(unsigned char *)label,m)!=1 ||
        EVP_CipherUpdate(c,out,&n,seal?plain:blob+HEADER,len)!=1 || n!=len ||
        (!seal && EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,16,blob+13)!=1) ||
        EVP_CipherFinal_ex(c,out+n,&extra)!=1 || extra ||
        (seal && EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,16,blob+13)!=1))
        fail("cannot authenticate message");
    EVP_CIPHER_CTX_free(c);
}
static size_t read_message(unsigned char *input) {
    size_t size=fread(input,1,LIMIT+1,stdin);
    if (!size || size>LIMIT || ferror(stdin)) fail("message too large or empty");
    for(size_t i=0;i<size;i++) if ((input[i]<32 && input[i]!='\n' && input[i]!='\t') || input[i]==127)
        input[i]=' ';
    return size;
}
static void save(Id id, bool question, bool done, const unsigned char *input, size_t size) {
    unsigned char compressed[LIMIT+128], blob[HEADER+LIMIT+128];
    uLongf len=sizeof compressed;
    if (compress2(compressed,&len,input,size,Z_DEFAULT_COMPRESSION)!=Z_OK ||
        RAND_bytes(blob+1,12)!=1) fail("cannot encode message");
    sql("BEGIN IMMEDIATE");
    Id chat=id;
    if (question) {
        sqlite3_stmt *p=query("INSERT INTO turns(chat) VALUES(?)");
        bind_id(p,1,chat); changed(p);
        id=sqlite3_last_insert_rowid(db);
    } else {
        sqlite3_stmt *p=query("SELECT chat FROM turns WHERE id=? AND done=0");
        bind_id(p,1,id);
        if (!row(p)) fail("no open turn");
        chat=sqlite3_column_int64(p,0);
        sqlite3_finalize(p);
    }
    blob[0]=1;
    codec(true,blob,(int)len,compressed,chat,id,question?'U':done?'A':'P');
    sqlite3_stmt *p=query(question?"UPDATE turns SET question=?1 WHERE id=?2":
                          "UPDATE turns SET answer=?1,done=?3 WHERE id=?2");
    check(sqlite3_bind_blob(p,1,blob,(int)len+HEADER,SQLITE_TRANSIENT));
    bind_id(p,2,id);
    if(!question) bind_id(p,3,done);
    changed(p);
    sql("COMMIT");
    if(question) printf("%lld\n",id);
}
static char *read_text(sqlite3_stmt *p,int col,Id chat,Id turn,char role) {
    int n=sqlite3_column_bytes(p,col);
    if (!n && sqlite3_column_type(p,col)==SQLITE_NULL && role=='P') return strdup("");
    if(n<=HEADER || n>HEADER+LIMIT+128) fail("invalid message size");
    unsigned char blob[HEADER+LIMIT+128], compressed[LIMIT+128];
    memcpy(blob,sqlite3_column_blob(p,col),n);
    codec(false,blob,n-HEADER,compressed,chat,turn,role);
    uLongf bytes=LIMIT;
    char *out=malloc(LIMIT+1);
    if(!out || uncompress((unsigned char*)out,&bytes,compressed,n-HEADER)!=Z_OK)
        fail("invalid compressed message");
    out[bytes]=0;
    return out;
}
static void select_chat(const char *client, Id id, bool make_new) {
    sql("BEGIN IMMEDIATE");
    if(!id && !make_new) {
        sqlite3_stmt *p=query("SELECT chat FROM current WHERE client=?");
        check(sqlite3_bind_text(p,1,client,-1,SQLITE_STATIC));
        if(row(p)) id=sqlite3_column_int64(p,0);
        sqlite3_finalize(p);
    }
    if(!id) {
        sql("INSERT INTO chats DEFAULT VALUES");
        id=sqlite3_last_insert_rowid(db);
    }
    sqlite3_stmt *p=query("INSERT OR REPLACE INTO current VALUES(?,?)");
    check(sqlite3_bind_text(p,1,client,-1,SQLITE_STATIC));
    bind_id(p,2,id); changed(p);
    sql("COMMIT");
    printf("%lld\n",id);
}
static void history(Id id, bool wire, bool context, Id offset) {
    sqlite3_stmt *p=query("SELECT * FROM (SELECT id,question,answer,done FROM turns "
                          "WHERE chat=? ORDER BY id DESC LIMIT 20 OFFSET ?) ORDER BY id");
    bind_id(p,1,id); bind_id(p,2,offset);
    char recent[5001]={0};
    size_t used=0, sizes[20], first=0, count=0;
    while(row(p)) {
        Id turn=sqlite3_column_int64(p,0);
        char role=sqlite3_column_int(p,3)?'A':'P';
        char *q=read_text(p,1,id,turn,'U'), *a=read_text(p,2,id,turn,role);
        if (!a) fail("out of memory");
        if(wire) printf("U%s\036%c%s\036",q,role,a);
        else if(!context) printf("You> %s\nFiFi> %s%s\n",q,a,role=='P'?" [interrupted]":"");
        else {
            char *buf=NULL, question[1701], answer[3201];
            bool large = strlen(q)+strlen(a)>4950;
            int n=asprintf(&buf,"User: %s\nAssistant: %s%s\n",
                           large ? fifi_context_excerpt(q,question,sizeof question) : q,
                           large ? fifi_context_excerpt(a,answer,sizeof answer) : a,
                           role=='P'?" [interrupted]":"");
            if(n<0 || (size_t)n>=sizeof recent) fail("context too large");
            while(used+(size_t)n>=sizeof recent) {
                size_t drop=sizes[first++];
                used-=drop;
                memmove(recent,recent+drop,used);
            }
            sizes[count++]=(size_t)n;
            memcpy(recent+used,buf,n+1);
            used+=n;
            free(buf);
        }
        free(q); free(a);
    }
    sqlite3_finalize(p);
    if(context) fputs(recent,stdout);
}
static void list_chats(Id offset) {
    sqlite3_stmt *p=query("SELECT chat,count(*),min(id),max(created) FROM turns GROUP BY chat "
                          "ORDER BY max(id) DESC LIMIT 20 OFFSET ?");
    bind_id(p,1,offset);
    while(row(p)) {
        Id chat=sqlite3_column_int64(p,0), first=sqlite3_column_int64(p,2);
        sqlite3_stmt *title=query("SELECT question FROM turns WHERE id=?");
        bind_id(title,1,first);
        if(!row(title)) fail("missing title");
        char *q=read_text(title,0,chat,first,'U');
        size_t end=strcspn(q,"\r\n");
        if(end>64) { end=64; while(end && ((unsigned char)q[end]&192)==128) --end; }
        printf("#%lld  (%d)  %.*s\n",chat,sqlite3_column_int(p,1),(int)end,q);
        free(q); sqlite3_finalize(title);
    }
    sqlite3_finalize(p);
}

int main(int argc,char **argv) {
    if(argc<2 || argc>4) return 2;
    const char *op=argv[1];
    /* A client still streaming input must not block other conversations. */
    unsigned char input[LIMIT+1];
    bool writing = argc >= 3 && (!strcmp(op,"begin") || !strcmp(op,"finish") || !strcmp(op,"draft"));
    size_t size = writing ? read_message(input) : 0;
    int dir = open_store();
    if(!strcmp(op,"list") && argc<=3) list_chats(argc==3?number(argv[2]):0);
    else if((!strcmp(op,"new") || !strcmp(op,"latest") || !strcmp(op,"select")) &&
            argc==(!strcmp(op,"select")?4:3) && (!strcmp(argv[2],"chat") || !strcmp(argv[2],"agent")))
        select_chat(argv[2],argc==4?number(argv[3]):0,!strcmp(op,"new"));
    else if(argc>=3) {
        Id id=number(argv[2]);
        if(!strcmp(op,"history") || !strcmp(op,"load") || !strcmp(op,"context"))
            history(id,!strcmp(op,"load"),!strcmp(op,"context"),argc==4?number(argv[3]):0);
        else if(writing) save(id,!strcmp(op,"begin"),!strcmp(op,"finish"),input,size);
        else if(!strcmp(op,"delete")) {
            sqlite3_stmt *p=query("DELETE FROM chats WHERE id=?");
            bind_id(p,1,id); changed(p);
        } else return 2;
    } else return 2;
    if(sqlite3_close(db) != SQLITE_OK) fail("cannot close history");
    close(dir);
    OPENSSL_cleanse(key,sizeof key);
    return fflush(stdout) ? 1 : 0;
}
