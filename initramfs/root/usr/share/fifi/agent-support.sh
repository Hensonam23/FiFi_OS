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
    if [ "$kind" = danger ]; then
        echo >&2
        echo "  !! DANGEROUS command proposed by the AI:" >&2
        echo "     $cmd" >&2
        printf "     This could damage the system or data. Type EXACTLY 'yes do it' to run: " >&2
        read -r ans || ans=""
        [ "$ans" = "yes do it" ] || { echo "  (skipped)" >&2; echo "OUTPUT: [refused by user - command not run]"; return; }
    elif [ "$kind" = mut ] && [ "$MODE" = ask ]; then
        # Basic inspections above run directly. Other commands, including shell
        # chains and programmable tools, follow the user's selected mode.
        echo >&2
        echo "  AI wants to run: $cmd" >&2
        printf "  Run it? [Y/N]: " >&2
        read -r ans || ans=""
        case "$ans" in y|Y|yes|YES) ;; *) echo "  (skipped)" >&2; echo "OUTPUT: [declined by user - command not run]"; return;; esac
    else
        echo "  running: $cmd" >&2
    fi
    limit=${FIFI_AGENT_COMMAND_TIMEOUT:-45}
    case "$limit" in *[!0-9]*|'') limit=45;; esac
    [ "$limit" -ge 1 ] && [ "$limit" -le 300 ] || limit=45
    "${FIFI_AGENT_EXEC:-/usr/bin/fifi-agent-exec}" "$limit" "$cmd"
}

# Extract the first RUN:/DONE: directive from a model reply. Tolerant of the
# 14B model's common deviations: leading spaces, a "> " prefix, markdown bold
# (**RUN:**), or the directive wrapped in backticks. Normalizes to a bare
# "RUN: ..." / "DONE: ..." line so the loop below matches it.
extract() {
    printf '%s' "$1" \
    | sed -E 's/^[[:space:]>*`]*//; s/\*\*//g' \
    | grep -m1 -E '^(RUN|DONE):' \
    | sed -E 's/`+[[:space:]]*$//'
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
    body="{\"messages\":[{\"role\":\"system\",\"content\":$system_json},{\"role\":\"user\",\"content\":$task_json}],\"max_tokens\":256,\"temperature\":0.1,\"stop\":[\"\\nUser:\",\"\\nOUTPUT:\",\"\\nRUN:\",\"\\nDONE:\"]}"
    if ! curl -fsS --max-time 180 "$SERVER/v1/chat/completions" \
        -H 'Content-Type: application/json' --data-binary "$body" \
        -o "$AGENT_WORK_DIR/reply.json"; then
        echo 'Local AI request failed; check fifi-ai-serve and its server.log.' >&2
        return 1
    fi
    if grep -Eq '"finish_reason"[[:space:]]*:[[:space:]]*"length"' "$AGENT_WORK_DIR/reply.json"; then
        echo 'The model response was incomplete; no command from it was run.' >&2
        return 1
    fi
    if ! LC_ALL=C awk -v mode=decode -f "${FIFI_AGENT_JSON:-/usr/share/fifi/agent-json.awk}" \
        "$AGENT_WORK_DIR/reply.json"; then
        echo 'The local AI returned an invalid text response.' >&2
        return 1
    fi
}
