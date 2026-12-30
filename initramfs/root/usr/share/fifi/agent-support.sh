# Shared unprivileged agent command and JSON helpers.
# ── classify a command: prints "ro" (read-only), "mut" (mutating), or "danger"
classify() {
    c=$1
    case "$c" in
        *"rm -rf /"*|*"rm -fr /"*|*mkfs*|*wipefs*|*" dd "*of=/dev/*|*">/dev/sd"*|\
        *">/dev/nvme"*|*fdisk*|*sgdisk*|*parted*|*":(){"*|*reboot*|*poweroff*|*shutdown*|\
        *halt*|*/fifi-data/boot*|*switch_root*|*chroot*)
            echo danger; return;;
    esac
    case "$c" in
        *';'*|*'&'*|*'|'*|*'$'*|*'`'*|*'('*|*')'*|*'
'*) echo mut; return;;
    esac
    # Basic inspection shortcuts; compound/programmed commands need confirmation.
    first=$(printf '%s' "$c" | sed 's/^ *//' | cut -d' ' -f1)
    case "$first" in
        ls|cat|head|tail|df|du|free|ps|uname|uptime|grep|egrep|fgrep|\
        stat|echo|pwd|whoami|id|lsblk|pidof|pgrep|lsusb|lspci|lscpu|lsmod|lsof|\
        sensors|glxinfo|eglinfo|getconf|\
        wc|readlink|realpath|\
        sha1sum|md5sum|netstat|printenv|which|type|nproc|\
        fifi-health|vmstat|cut|test|od|strings)
            case "$c" in *">"*|*"<"*|*" --set"*|*" -s "*) echo mut; return;; esac
            echo ro; return;;
    esac
    echo mut
}

run_cmd() {
    cmd=$1
    kind=$(classify "$cmd")
    # run_cmd is invoked inside $(...): stdout is captured for the transcript,
    # so all user-facing prompt text MUST go to stderr to reach the terminal.
    if [ "$MODE" = chat ]; then
        echo "OUTPUT: [chat only - no command run]"
        return
    fi
    # Extra prompts, not a sandbox. Auto runs desktop-user shell code.
    case "$cmd" in
        *fifi-admin*|*system-update*|*curl*|*wget*|*ssh*|*scp*|*rsync*|*socat*) confirm=yes;;
        *) confirm=no;;
    esac
    if [ "$kind" = danger ]; then
        echo >&2
        echo "  !! DANGEROUS command proposed by the AI:" >&2
        printf '     %s\n' "$cmd" >&2
        printf "     This could damage the system or data. Type EXACTLY 'yes do it' to run: " >&2
        read -r ans || ans=""
        [ "$ans" = "yes do it" ] || { echo "  (skipped)" >&2; echo "OUTPUT: [refused by user - command not run]"; return; }
    elif [ "$MODE" = confirm ] || [ "$confirm" = yes ] ||
         { [ "$kind" = mut ] && [ "$MODE" != auto ]; }; then
        # Basic inspections above run directly. Other commands, including shell
        # chains and programmable tools, follow the user's selected mode.
        echo >&2
        printf '  AI wants to run: %s\n' "$cmd" >&2
        printf "  Run it? [Y/N]: " >&2
        read -r ans || ans=""
        case "$ans" in y|Y|yes|YES) ;; *) echo "  (skipped)" >&2; echo "OUTPUT: [declined by user - command not run]"; return;; esac
    else
        printf '  running: %s\n' "$cmd" >&2
    fi
    limit=${FIFI_AGENT_COMMAND_TIMEOUT:-45}
    case "$limit" in *[!0-9]*|'') limit=45;; esac
    [ "$limit" -ge 1 ] && [ "$limit" -le 300 ] || limit=45
    "${FIFI_AGENT_EXEC:-/usr/bin/fifi-agent-exec}" "$limit" "$cmd"
}

# Only execute commands occupying the entire reply, never examples in prose.
extract() {
    line=$(printf '%s\n' "$1" | head -n 1 | sed -E 's/^[[:space:]]*//; s/^\*\*RUN:\*\*/RUN:/')
    case "$line" in
        RUN:*)
            case "$1" in *'
'*) return;; esac
            if printf '%s' "$1" | LC_ALL=C grep -q '[[:cntrl:]]'; then return; fi
            printf '%s\n' "$line" | sed -E '/^RUN:[[:space:]]*$/d'
            ;;
        DONE:*|'**DONE:**'*)
            printf '%s\n' "$1" | sed -E '1s/^[[:space:]*]*DONE:(\*\*)?[[:space:]]*/DONE: /'
            ;;
    esac
}

# Allow only a known broker operation with a validated argument.
broker_retry() {
    case "$1" in
        "fifi-wifi-ctl scan "*|"/bin/fifi-wifi-ctl scan "*)
            iface=${1#* scan }
            case "$iface" in ''|*[!a-zA-Z0-9_.-]*) return 1;; esac
            [ "${#iface}" -le 31 ] || return 1
            printf 'fifi-admin wifi scan %s\n' "$iface";;
        *) return 1;;
    esac
}

# Preserve status and actionable evidence. /last shows the bounded original.
compact_output() {
    LC_ALL=C awk -v health="$1" -v kernel="$2" '
        NR==1 {print; next}
        /^\[Output truncated:|^\[Command timed out|^\[Command cancelled/ {print; next}
        kernel && /apparmor="ALLOWED"/ && !/apparmor="DENIED"/ {audit++; next}
        health && /^\[OK\]/ && !/Vulkan can use|render offload|user namespaces|AppArmor|compositor error/ {next}
        /^\[WARN\]|^\[FAIL\]|^Summary:|apparmor="DENIED"/ {print; next}
        length($0) && (n>=10 || bytes+length($0)>1200) {hidden++; next}
        length($0) {n++; bytes+=length($0); print}
        END {
            if(audit) printf "[%d AppArmor ALLOWED audit entries omitted, not denials]\n",audit
            if(hidden) printf "[%d lines omitted, narrow the command to see details]\n",hidden
        }'
}

json_encode() {
    LC_ALL=C awk -v mode=encode -f "${FIFI_AGENT_JSON:-/usr/share/fifi/agent-json.awk}"
}

server_turn() {
    # Play/General transitions can retire an idle resident model. Reconnect on
    # every turn so an already-open terminal keeps working across that change.
    fresh_server=$(fifi-ai-serve) || return 1
    case "$fresh_server" in http://127.0.0.1:8080) SERVER=$fresh_server;;
        *) echo 'Local AI did not return its loopback endpoint.' >&2; return 1;; esac
    # Ask through the model's chat template, rather than raw text completion.
    system_json=$(printf '%s' "$SYS" | json_encode)
    task_json=$(printf '%s' "$1" | json_encode)
    # Constrain the control line itself. Only a DONE reply may span lines.
    grammar='root ::= "RUN: " [^\n\r]+ | "DONE: " [^\r]+'
    if [ "$MODE" = chat ] || [ "${summarize:-no}" = yes ]; then
        grammar='root ::= "DONE: " [^\r]+'
    fi
    grammar_json=$(printf '%s' "$grammar" | json_encode)
    body="{\"messages\":[{\"role\":\"system\",\"content\":$system_json},{\"role\":\"user\",\"content\":$task_json}],\"grammar\":$grammar_json,\"max_tokens\":512,\"cache_prompt\":true,\"temperature\":0.1,\"stream\":true}"
    # The pipeline returns awk's status on POSIX sh. Record curl's success
    # separately so even a late transport failure cannot release a RUN line.
    reply_file="$AGENT_WORK_DIR/reply.txt"
    complete="$AGENT_WORK_DIR/transport-ok"
    rm -f "$reply_file" "$complete" || return 1
    if ! {
        printf '%s' "$body" | curl -q --noproxy '*' -fsSN --max-time 180 "$SERVER/v1/chat/completions" \
            -H 'Content-Type: application/json' --data-binary @- && : > "$complete"
    } | LC_ALL=C FIFI_MEMORY="${MEMORY:-}" awk -v mode=stream -v turn="${turn_id:-}" -v replypath="$reply_file" \
        -f "${FIFI_AGENT_JSON:-/usr/share/fifi/agent-json.awk}" >&2 || [ ! -f "$complete" ]; then
        echo 'The model response was incomplete. No command from it was run.' >&2
        return 1
    fi
    cat "$reply_file"
}

# Numeric measurements only. Never feed the server log itself to the model.
recent_timing() {
    tail -n 60 "$1" | LC_ALL=C awk '
        /prompt eval time =/ {
            for(i=1;i<=NF;i++) if($i=="=") {
                ms=$(i+1); tokens=$(i+4); break
            }
        }
        / eval time =/ && !/prompt eval time =/ {
            for(i=1;i<=NF;i++) if($i=="tokens" && $(i+1)=="per") rate=$(i-1)
        }
        END {
            if(ms+0>0 && tokens+0>0 && rate+0>0)
                printf "Latest AI prompt processing only: %d tokens in %.2f seconds (excludes reply generation). Reply speed: %.1f tokens/s.\n",tokens,ms/1000,rate
        }'
}
