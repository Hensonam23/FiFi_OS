"""Exercise the same CLI, encryption and transactions used on a FiFi desktop."""
from pathlib import Path
import concurrent.futures, os, sqlite3, subprocess, sys, tempfile

tool = str(Path(sys.argv[1]).resolve())

def call(*args, text="", good=True):
    p = subprocess.run([tool, *map(str, args)], input=text, text=True, capture_output=True)
    assert (p.returncode == 0) == good, (args, p.stderr)
    return p.stdout.strip()

with tempfile.TemporaryDirectory() as home:
    os.environ["HOME"] = home
    private = Path(home) / ".fifi-memory"
    db = private / "history.db"
    chat = call("latest", "agent")
    assert call("latest", "chat") != chat
    # Unsafe files must still be rejected, even with the wider lock scope.
    for suffix in ("-journal", "-wal", "-shm"):
        sidecar = private / (db.name + suffix)
        sidecar.write_bytes(b"test")
        sidecar.chmod(0o644)
        call("list", good=False)
        sidecar.unlink()
    # A slow pipe must not lock the whole database while waiting for input.
    writer = subprocess.Popen([tool, "begin", chat], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        subprocess.run([tool, "list"], timeout=5, check=True)
    finally:
        writer.communicate()
    assert writer.returncode != 0
    text = "private test note 日本語 😀\n\n" * 1200
    turn = call("begin", chat, text=text)
    call("draft", turn, text="partial response")
    assert "[interrupted]" in call("history", chat)
    assert call("select", "chat", chat) == chat
    # Kill an independent writer in the middle of a transaction.
    child = subprocess.Popen([sys.executable,"-c", """
import sqlite3, sys, time
c=sqlite3.connect(sys.argv[1])
c.execute("UPDATE turns SET answer=zeroblob(500000)")
print('ready', flush=True)
time.sleep(20)
""", str(db)], stdout=subprocess.PIPE)
    assert child.stdout.readline() == b"ready\n"
    child.kill()
    child.wait()
    assert "partial response" in call("history", chat)
    call("finish", turn, text="final message")
    call("draft", turn, text="late", good=False)
    excerpt = call("context", chat)
    assert "[excerpt]" in excerpt and "final message" in excerpt and "日本語" in excerpt
    assert len(excerpt.encode()) <= 5000
    assert text in call("history", chat)
    assert "interrupted" not in call("history", chat)
    assert private.stat().st_mode & 0o777 == 0o700
    for f in private.iterdir():
        assert f.stat().st_mode & 0o777 == 0o600
        assert b"private test note" not in f.read_bytes()
    def send(i):
        t = call("begin", chat, text=f"q{i}")
        call("finish", t, text=f"a{i}")
    with concurrent.futures.ThreadPoolExecutor(4) as workers:
        list(workers.map(send, range(45)))
    with sqlite3.connect(db) as c:
        assert c.execute("SELECT count(*) FROM turns WHERE done=1").fetchone()[0] == 46
    assert "final message" in call("history",chat,40)
    assert "final message" not in call("context",chat)
    with sqlite3.connect(db) as c:
        size = c.execute("SELECT length(question) FROM turns WHERE id=?", (turn,)).fetchone()[0]
        assert size < len(text.encode()) // 4
        c.execute("UPDATE turns SET answer=zeroblob(100) WHERE id=?", (turn,))
    call("history",chat,40, good=False)
    call("delete",chat)
    assert not call("list")
    assert call("latest","agent") != chat
    call("select","chat",chat,good=False)
    (private / "history.key").unlink()
    call("list",good=False)
    assert not (private / "history.key").exists()
with tempfile.TemporaryDirectory() as home:
    os.environ["HOME"] = home
    (Path(home) / ".fifi-memory").symlink_to(home)
    call("list",good=False)
print("[history] interrupted transaction, drafts, compression, privacy, concurrency and integrity PASS")
