# JSON string transport for the shell agent; no optional jq/Python dependency.
function hex4(s, n,i,k) {
    n=0
    for(i=1;i<=4;i++) {
        k=index("0123456789abcdef",tolower(substr(s,i,1)))-1
        if(k<0) { bad=1; return 0 }
        n=n*16+k
    }
    return n
}
function utf8(n) {
    if(n==0 || n>1114111 || (n>=55296 && n<=57343)) { bad=1; return "" }
    if(n<128) return sprintf("%c",n)
    if(n<2048) return sprintf("%c%c",192+int(n/64),128+n%64)
    if(n<65536) return sprintf("%c%c%c",224+int(n/4096),128+int(n/64)%64,128+n%64)
    return sprintf("%c%c%c%c",240+int(n/262144),128+int(n/4096)%64,128+int(n/64)%64,128+n%64)
}
# A never-matching separator preserves blank lines on both GNU and BusyBox awk.
# BusyBox treats RS="\0" as paragraph mode and silently removes empty lines.
BEGIN { if (mode!="stream") RS="^$"; ORS=""; for(i=1;i<32;i++) control=control sprintf("%c",i) }

# One record per event for the local server. Print only answer text. Never
# release a command until curl and the server both confirm a complete reply.
mode=="stream" {
    sub(/\r$/, "")
    if (!$0 || /^:/) next
    if (done || length($0)>65536 || !sub(/^data: */, "")) { bad=1; exit 1 }
    if ($0=="[DONE]") { done=1; next }
    if (stopped || $0 !~ /^\{.*\}$/ || $0 !~ /"delta"[[:space:]]*:[[:space:]]*[{]/) { bad=1; exit 1 }
    if ($0 ~ /"finish_reason"[[:space:]]*:[[:space:]]*"stop"/) stopped=1
    if ($0 ~ /"finish_reason"[[:space:]]*:[[:space:]]*"length"/) limited=1
    if ($0 !~ /"content"[[:space:]]*:[[:space:]]*"/) {
        if ($0 ~ /"content"[[:space:]]*:/ && $0 !~ /"content"[[:space:]]*:[[:space:]]*null/) bad=1
        next
    }
    piece=decode($0)
    if (bad || length(reply)+length(piece)>32768) { bad=1; exit 1 }
    reply=reply piece
    if (substr(reply,1,6)=="DONE: ") {
        if (!shown) { printf "FiFi> "; shown=6 }
        out=substr(reply,shown+1)
        gsub(/[\001-\010\013-\037\177]/,"",out)
        printf "%s",out
        fflush()
        shown=length(reply)
        # Pass only display text on stdin. Never checkpoint a RUN proposal.
        if (turn ~ /^[1-9][0-9]*$/ && ENVIRON["FIFI_MEMORY"] ~ /^\/[a-zA-Z0-9_.\/-]+$/ &&
            shown>6 && (!saved || shown-saved>=256 || systime()-saved_at>=2)) {
            cmd=ENVIRON["FIFI_MEMORY"] " draft " turn
            printf "%s",substr(reply,7) | cmd
            close(cmd)
            saved=shown
            saved_at=systime()
        }
    }
    next
}
{ data=data $0 }
END {
    if(mode=="encode") {
        printf "\""
        for(i=1;i<=length(data);i++) {
            c=substr(data,i,1)
            if(c=="\\") printf "\\\\"
            else if(c=="\"") printf "\\\""
            else if((k=index(control,c))>0) printf "\\u%04x",k
            else printf "%s",c
        }
        printf "\""
        exit
    }
    if(mode=="stream") {
        if (shown) { printf "\n"; fflush() }
        if (bad || !done || limited || !stopped || !length(reply)) exit 1
        if (substr(reply,1,5)=="RUN: " && length(reply)>5 && reply !~ /[[:cntrl:]]/) {
            printf "%s",reply > replypath
        } else if (shown && length(reply)>6) {
            gsub(/[\001-\010\013-\037\177]/,"",reply)
            printf "%s",reply > replypath
        } else exit 1
        if (close(replypath)!=0) exit 1
        exit
    }
    value=decode(data)
    if(bad) exit 1
    printf "%s",value
}
function decode(data, i,c,k,n,low,value,closed) {
    if(!match(data,/"content"[[:space:]]*:[[:space:]]*"/)) {bad=1; return ""}
    data=substr(data,RSTART+RLENGTH)
    value=""; closed=0
    for(i=1;i<=length(data);i++) {
        c=substr(data,i,1)
        if(c=="\"") { closed=1; break }
        if(index(control,c)) {bad=1; return ""}
        if(c!="\\") { value=value c; continue }
        c=substr(data,++i,1)
        if(c=="n") value=value "\n"
        else if(c=="r") value=value "\r"
        else if(c=="t") value=value "\t"
        else if(c=="b") value=value sprintf("%c",8)
        else if(c=="f") value=value sprintf("%c",12)
        else if(c=="\"" || c=="\\" || c=="/") value=value c
        else if(c=="u") {
            if(i+4>length(data)) {bad=1; return ""}
            n=hex4(substr(data,i+1,4)); i+=4
            if(n>=55296 && n<=56319) {
                if(substr(data,i+1,2)!="\\u" || i+6>length(data)) {bad=1; return ""}
                low=hex4(substr(data,i+3,4)); i+=6
                if(low<56320 || low>57343) {bad=1; return ""}
                n=65536+(n-55296)*1024+low-56320
            }
            value=value utf8(n)
            if(bad) return ""
        } else {bad=1; return ""}
    }
    if(!closed || bad) {bad=1; return ""}
    return value
}
