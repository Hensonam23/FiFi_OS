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
BEGIN { RS="^$"; ORS=""; for(i=1;i<32;i++) control=control sprintf("%c",i) }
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
    if(!match(data,/"content"[[:space:]]*:[[:space:]]*"/)) exit 1
    data=substr(data,RSTART+RLENGTH)
    value=""; closed=0
    for(i=1;i<=length(data);i++) {
        c=substr(data,i,1)
        if(c=="\"") { closed=1; break }
        if(c!="\\") { value=value c; continue }
        c=substr(data,++i,1)
        if(c=="n") value=value "\n"
        else if(c=="r") value=value "\r"
        else if(c=="t") value=value "\t"
        else if(c=="b") value=value sprintf("%c",8)
        else if(c=="f") value=value sprintf("%c",12)
        else if(c=="\"" || c=="\\" || c=="/") value=value c
        else if(c=="u") {
            if(i+4>length(data)) exit 1
            n=hex4(substr(data,i+1,4)); i+=4
            if(n>=55296 && n<=56319) {
                if(substr(data,i+1,2)!="\\u" || i+6>length(data)) exit 1
                low=hex4(substr(data,i+3,4)); i+=6
                if(low<56320 || low>57343) exit 1
                n=65536+(n-55296)*1024+low-56320
            }
            value=value utf8(n)
            if(bad) exit 1
        } else exit 1
    }
    if(!closed || bad) exit 1
    printf "%s",value
}
