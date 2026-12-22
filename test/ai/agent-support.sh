#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
gcc -std=c11 -O2 -Wall -Wextra -Werror \
    "$ROOT/fifi/platform/linux/fifi-agent-exec.c" -o "$TMP/fifi-agent-exec"
export FIFI_AGENT_EXEC="$TMP/fifi-agent-exec"
python3 "$ROOT/test/ai/command_runner.py" "$FIFI_AGENT_EXEC"
export FIFI_AGENT_JSON="$ROOT/initramfs/root/usr/share/fifi/agent-json.awk"
. "$ROOT/initramfs/root/usr/share/fifi/agent-support.sh"
AGENT_WORK_DIR="$TMP"; MODE=ask
[[ "$(classify 'fifi-health')" = ro ]]
[[ "$(classify 'cat /proc/cpuinfo')" = ro ]]
for cmd in 'echo hello; touch data' 'env touch data' 'awk "BEGIN {system(1)}"' 'sort -o data' 'ip link set lo down' 'date --set now' 'cat data > other' 'hostname changed' 'dmesg -C' 'ss -K' 'dmidecode --dump-bin data' 'vulkaninfo --json' 'lshw -dump data'; do
    [[ "$(classify "$cmd")" = mut ]]
done
[[ "$(classify 'mkfs /dev/sda')" = danger ]]
cmd="printf checked > '$TMP/changed'"
run_cmd "$cmd" </dev/null > "$TMP/declined"
[[ ! -e "$TMP/changed" ]]
run_cmd "$cmd" <<<Y > "$TMP/accepted"
[[ "$(cat "$TMP/changed")" = checked ]]
grep -q 'exit_status=0' "$TMP/accepted"
MODE=auto
run_cmd 'exit 42' > "$TMP/failed"
grep -q 'exit_status=42' "$TMP/failed"
FIFI_AGENT_COMMAND_TIMEOUT=1 run_cmd 'sleep 5' > "$TMP/timed"
grep -q 'timed out' "$TMP/timed"

# A real JSON consumer checks both request escaping and decoded model replies.
python3 - "$FIFI_AGENT_JSON" <<'PY'
import json,subprocess,sys,os,shutil
path=sys.argv[1]
text='quote " backslash \\ newline\n\n 日本語 😀 '+''.join(chr(c) for c in range(1,32))+'\n\n'
engines=[['awk']]
busybox=shutil.which('busybox') or '/run/host/usr/bin/busybox'
if os.access(busybox,os.X_OK): engines.append([busybox,'awk'])
def awk(mode,data):
 return subprocess.run(engine+['-v','mode='+mode,'-f',path],input=data,capture_output=True,env={**os.environ,'LC_ALL':'C'})
for engine in engines:
 assert json.loads(awk('encode',text.encode()).stdout)==text
 for escaped in (False,True):
  response=json.dumps({'choices':[{'message':{'content':text}}]},ensure_ascii=escaped).encode()
  assert awk('decode',response).stdout.decode()==text
 for bad in (b'{"error":"unavailable"}',b'{"content":"unfinished',b'{"content":"\\ud800"}'):
  assert awk('decode',bad).returncode!=0
PY
fifi-ai-serve() { echo http://127.0.0.1:8080; }
SERVER=http://127.0.0.1:8080
SYS='Inspect this machine; use real output.'
curl() {
    local body='' output=''
    while (($#)); do
        case "$1" in --data-binary) body=$2; shift;; -o) output=$2; shift;; esac
        shift
    done
    printf '%s' "$body" > "$TMP/request.json"
    printf '{"choices":[{"message":{"content":"DONE: checked"}}]}' > "$output"
}
[[ "$(server_turn 'User: inspect files with "quotes" and backslashes \ now')" = 'DONE: checked' ]]
python3 - "$TMP/request.json" <<'PY'
import json,sys
r=json.load(open(sys.argv[1])); assert r['messages'][0]['role']=='system'
assert r['messages'][1]['role']=='user' and '"quotes"' in r['messages'][1]['content']
PY
curl() { return 22; }
if server_turn test > "$TMP/http-failure" 2>/dev/null; then
    echo 'HTTP failure was accepted as model output' >&2; exit 1
fi
echo '[agent-test] confirmations, exit status, timeout, Unicode JSON and chat transport PASS'

# Exercise the complete shell loop with a deterministic local-runtime fixture.
mkdir -p "$TMP/bin" "$TMP/model" "$TMP/responses"
printf 'file=model.gguf\nname=Agent fixture\n' > "$TMP/model/model.conf"
: > "$TMP/model/model.gguf"
printf '#!/bin/sh\nexit 1\n' > "$TMP/bin/llama-cli"
printf '#!/bin/sh\necho http://127.0.0.1:8080\n' > "$TMP/bin/fifi-ai-serve"
cat > "$TMP/bin/curl" <<'MOCK'
#!/bin/sh
n=$(cat "$FAKE_CALLS" 2>/dev/null || echo 0); n=$((n+1))
printf '%s' "$n" > "$FAKE_CALLS"
while [ "$#" -gt 0 ]; do
    case "$1" in -o) output=$2; shift;; --data-binary) printf '%s' "$2" > "$FAKE_REQUEST"; shift;; esac
    shift
done
cp "$FAKE_RESPONSES/$n.json" "$output"
MOCK
chmod 755 "$TMP/bin/"*
export FAKE_CALLS="$TMP/calls" FAKE_RESPONSES="$TMP/responses" FAKE_REQUEST="$TMP/full-request.json"
python3 - "$TMP" <<'PY'
import json,sys
from pathlib import Path
p=Path(sys.argv[1])
for i,content in [(1,f"RUN: printf approved > '{p}/user-file'"),(2,"DONE: wrote and verified")]:
 (p/'responses'/f'{i}.json').write_text(json.dumps({'choices':[{'message':{'content':content},'finish_reason':'stop'}]}))
PY
PATH="$TMP/bin:$PATH" FIFI_AI_DIR="$TMP/model" \
FIFI_AGENT_SUPPORT="$ROOT/initramfs/root/usr/share/fifi/agent-support.sh" \
TERM=xterm sh "$ROOT/initramfs/root/usr/bin/fifi-agent" 'write the fixture file' \
    <<<Y > "$TMP/session" 2>&1
[[ "$(cat "$TMP/user-file")" = approved ]]
grep -q 'Starting local AI' "$TMP/session"
grep -q 'exit_status=0' "$TMP/session"
grep -q 'FiFi> wrote and verified' "$TMP/session"
python3 - "$FAKE_REQUEST" <<'PY'
import json,sys
r=json.load(open(sys.argv[1]))
assert r['messages'][0]['content'].startswith('You are FiFi Assistant')
assert r['messages'][1]['content'].startswith('User: write the fixture file')
assert 'You are FiFi Assistant' not in r['messages'][1]['content']
PY
rm "$TMP/user-file" "$FAKE_CALLS"
python3 - "$TMP/responses/1.json" <<'PY'
import json,sys
p=sys.argv[1];r=json.load(open(p));r['choices'][0]['finish_reason']='length'
open(p,'w').write(json.dumps(r))
PY
PATH="$TMP/bin:$PATH" FIFI_AI_DIR="$TMP/model" \
FIFI_AGENT_SUPPORT="$ROOT/initramfs/root/usr/share/fifi/agent-support.sh" \
TERM=xterm sh "$ROOT/initramfs/root/usr/bin/fifi-agent" 'write the fixture file' \
    </dev/null > "$TMP/incomplete" 2>&1
[[ ! -e "$TMP/user-file" ]]
grep -q 'response was incomplete' "$TMP/incomplete"
echo '[agent-session-test] full loop confirms writes and rejects incomplete model commands PASS'

# The slower CLI fallback must receive the task, rather than an option that
# overwrote the shell function's positional arguments during device selection.
printf '#!/bin/sh\nexit 1\n' > "$TMP/bin/fifi-ai-serve"
cat > "$TMP/bin/llama-cli" <<'MOCK'
#!/bin/sh
if [ "${1:-}" = --list-devices ]; then exit 0; fi
while [ "$#" -gt 0 ]; do
    case "$1" in -p) printf '%s' "$2" > "$FAKE_PROMPT"; shift;; esac
    shift
done
echo 'DONE: fallback checked'
MOCK
export FAKE_PROMPT="$TMP/fallback-prompt"
PATH="$TMP/bin:$PATH" FIFI_AI_DIR="$TMP/model" \
FIFI_AI_RUNTIME="$ROOT/initramfs/root/usr/share/fifi/ai-runtime.sh" \
FIFI_AGENT_SUPPORT="$ROOT/initramfs/root/usr/share/fifi/agent-support.sh" \
TERM=xterm sh "$ROOT/initramfs/root/usr/bin/fifi-agent" 'inspect the fallback fixture' \
    </dev/null > "$TMP/fallback" 2>&1
grep -q 'User: inspect the fallback fixture' "$FAKE_PROMPT"
grep -q 'FiFi> fallback checked' "$TMP/fallback"
echo '[agent-session-test] standalone CLI fallback receives the original task PASS'
