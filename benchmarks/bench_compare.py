import os
import time
import random
import string
import shutil
import subprocess
import re
from pathlib import Path

try:
    from dotenv import load_dotenv as _load_dotenv
except Exception:
    _load_dotenv = None

def _load_env_file():
    env_path = Path(__file__).resolve().parent / ".env"
    if not env_path.exists():
        return
    if _load_dotenv is not None:
        _load_dotenv(dotenv_path=env_path)
        return
    try:
        for line in env_path.read_text().splitlines():
            s = line.strip()
            if not s or s.startswith("#"):
                continue
            if "=" in s:
                k, v = s.split("=", 1)
                v = v.strip().strip('"').strip("'")
                os.environ.setdefault(k.strip(), v)
    except Exception:
        pass


def find_repl():
    root = Path(__file__).resolve().parents[1]
    cands = [root / "build" / "gitdb_repl.exe", root / "build" / "gitdb_repl"]
    p = os.environ.get("GITDB_REPL")
    if p and Path(p).exists():
        return p
    for c in cands:
        if c.exists():
            return str(c)
    raise FileNotFoundError("gitdb_repl not found")


def run_script(exe, lines, cwd=None, capture=False):
    script = "\n".join(lines) + "\nquit\n"
    out = subprocess.DEVNULL if not capture else subprocess.PIPE
    res = subprocess.run([exe], input=script, text=True, stdout=out, stderr=subprocess.STDOUT, cwd=cwd)
    return res


def rand_kv(n, val_size=32, seed=123):
    r = random.Random(seed)
    keys = []
    vals = []
    for i in range(n):
        sfx = "".join(r.choices(string.ascii_lowercase + string.digits, k=8))
        keys.append(f"k:{i:08d}:{sfx}")
        vals.append("".join(r.choices(string.ascii_letters, k=val_size)))
    return keys, vals


def _norm_repo_path(p):
    return str(p).replace("\\", "/")

def _human_bytes(n):
    try:
        n = int(n)
    except Exception:
        return str(n)
    units = ["B","KB","MB","GB","TB"]
    i = 0
    v = float(n)
    while v >= 1024.0 and i < len(units)-1:
        v /= 1024.0
        i += 1
    return f"{v:.2f}{units[i]}"

def _dir_size(path):
    p = Path(path)
    total = 0
    if not p.exists():
        return 0
    for root, dirs, files in os.walk(p):
        for f in files:
            fp = os.path.join(root, f)
            try:
                total += os.path.getsize(fp)
            except OSError:
                pass
    return total


def populate_gitdb(exe, repo_dir, keys, vals):
    repo_dir_n = _norm_repo_path(repo_dir)
    lines = [f'repo init "{repo_dir_n}"']
    for k, v in zip(keys, vals):
        lines.append(f'put "{k}" "{v}"')
    lines.append('commit create "seed"')
    res = run_script(exe, lines, capture=True)
    if os.environ.get("BENCH_VERBOSE") == "1":
        print(f"[populate_gitdb] repo: {repo_dir_n}")
        if res.stdout:
            print(res.stdout)
    # Ensure directory was created
    Path(repo_dir_n).mkdir(parents=True, exist_ok=True)


def bench_gitdb_put(exe, repo_dir, keys, vals):
    t0 = time.perf_counter()
    repo_dir_n = _norm_repo_path(repo_dir)
    lines = [f'repo init "{repo_dir_n}"'] + [f'put "{k}" "{v}"' for k, v in zip(keys, vals)]
    run_script(exe, lines)
    t1 = time.perf_counter()
    return t1 - t0


def bench_gitdb_get(exe, repo_dir, keys):
    t0 = time.perf_counter()
    repo_dir_n = _norm_repo_path(repo_dir)
    lines = [f'repo open "{repo_dir_n}"'] + [f'get "{k}"' for k in keys]
    run_script(exe, lines)
    t1 = time.perf_counter()
    return t1 - t0


def bench_gitdb_scan(exe, repo_dir, prefix):
    t0 = time.perf_counter()
    repo_dir_n = _norm_repo_path(repo_dir)
    lines = [f'repo open "{repo_dir_n}"', f'scan "{prefix}"']
    run_script(exe, lines)
    t1 = time.perf_counter()
    return t1 - t0


def bench_gitdb_match(exe, repo_dir, pattern):
    t0 = time.perf_counter()
    repo_dir_n = _norm_repo_path(repo_dir)
    lines = [f'repo open "{repo_dir_n}"', f'match "{pattern}"']
    run_script(exe, lines)
    t1 = time.perf_counter()
    return t1 - t0


def _gitdb_head_hex(exe, repo_dir):
    repo_dir_n = _norm_repo_path(repo_dir)
    res = run_script(exe, [f'repo open "{repo_dir_n}"', "root"], capture=True)
    out = res.stdout or ""
    m = None
    for m in re.finditer(r"\b[0-9a-fA-F]{64}\b", out):
        pass
    if m:
        return m.group(0)
    return None


def bench_gitdb_branch(exe, repo_dir):
    hex_head = _gitdb_head_hex(exe, repo_dir)
    if not hex_head:
        return None
    t0 = time.perf_counter()
    repo_dir_n = _norm_repo_path(repo_dir)
    # Create a branch pointing at current HEAD
    lines = [f'repo open "{repo_dir_n}"', f'branch create bench_branch {hex_head}']
    run_script(exe, lines)
    t1 = time.perf_counter()
    return t1 - t0

def bench_gitdb_branch_multi(exe, repo_dir, count=50):
    hex_head = _gitdb_head_hex(exe, repo_dir)
    if not hex_head:
        return None
    run_id = int(time.time() * 1000) % 1000000000
    repo_dir_n = _norm_repo_path(repo_dir)
    lines = [f'repo open "{repo_dir_n}"']
    for i in range(count):
        lines.append(f'branch create bench_b{run_id}_{i} {hex_head}')
    t0 = time.perf_counter()
    run_script(exe, lines)
    t1 = time.perf_counter()
    return t1 - t0


def parse_kv_dsn(s):
    d = {}
    if not s:
        return d
    parts = [p for p in s.replace(";", "&").split("&") if p]
    for p in parts:
        if "=" in p:
            k, v = p.split("=", 1)
            d[k.strip()] = v.strip()
    return d


def have_psycopg2():
    try:
        import psycopg2  # noqa
        return True
    except Exception:
        return False


def have_mysql():
    try:
        import mysql.connector  # noqa
        return True
    except Exception:
        return False


def have_redis():
    try:
        import redis  # noqa
        return True
    except Exception:
        return False

def bench_sqlite(db_path, keys, vals, prefix, pattern):
    try:
        import sqlite3
        if db_path:
            try:
                os.remove(db_path)
            except OSError:
                pass
        conn = sqlite3.connect(db_path or ":memory:")
        cur = conn.cursor()
        try:
            jm = os.environ.get("SQLITE_JOURNAL_MODE", "WAL")
            sync = os.environ.get("SQLITE_SYNCHRONOUS", "NORMAL")
            cur.execute(f"PRAGMA journal_mode={jm}")
            cur.execute(f"PRAGMA synchronous={sync}")
            # Fresh DB file; ensure no leftover kv tables
            cur.execute("DROP TABLE IF EXISTS kv")
            cur.execute("DROP TABLE IF EXISTS kv_branch")
            cur.execute("CREATE TABLE kv(key TEXT PRIMARY KEY, value TEXT)")
            t0 = time.perf_counter()
            cur.execute("BEGIN")
            cur.executemany("INSERT INTO kv(key,value) VALUES (?,?)", list(zip(keys, vals)))
            conn.commit()
            t1 = time.perf_counter()
            t_put = t1 - t0
            t0 = time.perf_counter()
            for k in keys:
                cur.execute("SELECT value FROM kv WHERE key=?", (k,))
                cur.fetchall()
            t1 = time.perf_counter()
            t_get = t1 - t0
            t0 = time.perf_counter()
            cur.execute("SELECT key,value FROM kv WHERE key LIKE ? ORDER BY key", (prefix + "%",))
            cur.fetchall()
            t1 = time.perf_counter()
            t_scan = t1 - t0
            t0 = time.perf_counter()
            if pattern == ".*":
                cur.execute("SELECT key,value FROM kv ORDER BY key")
                cur.fetchall()
            else:
                like = pattern.replace(".*", "%").replace("^", "").replace("$", "")
                cur.execute("SELECT key,value FROM kv WHERE key LIKE ? ORDER BY key", (like,))
                cur.fetchall()
            t1 = time.perf_counter()
            t_match = t1 - t0
            # branch: simulate by copying to a new table
            t0 = time.perf_counter()
            cur.execute("DROP TABLE IF EXISTS kv_branch")
            cur.execute("CREATE TABLE kv_branch AS SELECT * FROM kv")
            conn.commit()
            t1 = time.perf_counter()
            t_branch = t1 - t0
            # Size on disk (db + wal/shm if any)
            return t_put, t_get, t_scan, t_match, t_branch, int(sqlite_size(db_path))
        finally:
            cur.close()
            conn.close()
    except Exception:
        return None

def bench_sqlite_branch_multi(db_path, count=50):
    try:
        import sqlite3
        conn = sqlite3.connect(db_path or ":memory:")
        cur = conn.cursor()
        try:
            run_id = int(time.time() * 1000) % 1000000000
            t0 = time.perf_counter()
            for i in range(count):
                cur.execute(f"DROP TABLE IF EXISTS kv_branch_{run_id}_{i}")
                cur.execute(f"CREATE TABLE kv_branch_{run_id}_{i} AS SELECT * FROM kv")
            conn.commit()
            t1 = time.perf_counter()
            return t1 - t0
        finally:
            cur.close()
            conn.close()
    except Exception:
        return None

def sqlite_size(db_path):
    sz = 0
    try:
        sz += os.path.getsize(db_path)
    except OSError:
        pass
    for ext in ("-wal","-shm"):
        try:
            sz += os.path.getsize(db_path + ext)
        except OSError:
            pass
    return sz


def _env_int(name, default):
    try:
        return int(os.environ.get(name, default))
    except Exception:
        return default


def pg_conn():
    import psycopg2
    dsn = os.environ.get("POSTGRES_DSN", "")
    timeout = _env_int("POSTGRES_CONNECT_TIMEOUT", 3)
    if dsn:
        return psycopg2.connect(dsn=dsn, connect_timeout=timeout)
    host = os.environ.get("POSTGRES_HOST", "127.0.0.1")
    user = os.environ.get("POSTGRES_USER", "postgres")
    password = os.environ.get("POSTGRES_PASSWORD", "")
    db = os.environ.get("POSTGRES_DB", "postgres")
    return psycopg2.connect(host=host, user=user, password=password, dbname=db, connect_timeout=timeout)


def my_conn():
    import mysql.connector
    d = parse_kv_dsn(os.environ.get("MYSQL_DSN", ""))
    host = d.get("host", os.environ.get("MYSQL_HOST", "127.0.0.1"))
    user = d.get("user", os.environ.get("MYSQL_USER", "root"))
    password = d.get("password", os.environ.get("MYSQL_PASSWORD", ""))
    database = d.get("database", os.environ.get("MYSQL_DB", "test"))
    timeout = _env_int("MYSQL_CONNECT_TIMEOUT", 3)
    return mysql.connector.connect(host=host, user=user, password=password, database=database, connection_timeout=timeout)


def bench_pg(keys, vals, prefix, pattern):
    if not have_psycopg2():
        return None
    try:
        import psycopg2
        conn = pg_conn()
        conn.autocommit = True
        cur = conn.cursor()
        try:
            # Clean any leftover kv* tables from previous runs
            cur.execute("SELECT tablename FROM pg_tables WHERE schemaname = current_schema() AND tablename LIKE 'kv%'")
            rows = cur.fetchall()
            for (tname,) in rows:
                cur.execute(f'DROP TABLE IF EXISTS "{tname}"')
            cur.execute("DROP TABLE IF EXISTS kv")
            cur.execute("CREATE TABLE kv(key TEXT PRIMARY KEY, value TEXT)")
            t0 = time.perf_counter()
            cur.execute("BEGIN")
            cur.executemany("INSERT INTO kv(key,value) VALUES (%s,%s)", list(zip(keys, vals)))
            cur.execute("COMMIT")
            t1 = time.perf_counter()
            t_put = t1 - t0
            t0 = time.perf_counter()
            for k in keys:
                cur.execute("SELECT value FROM kv WHERE key=%s", (k,))
                cur.fetchall()
            t1 = time.perf_counter()
            t_get = t1 - t0
            t0 = time.perf_counter()
            cur.execute("SELECT key,value FROM kv WHERE key LIKE %s ORDER BY key", (prefix + "%",))
            cur.fetchall()
            t1 = time.perf_counter()
            t_scan = t1 - t0
            t0 = time.perf_counter()
            cur.execute("SET statement_timeout TO 5000")
            cur.execute("SELECT key,value FROM kv WHERE key ~ %s ORDER BY key", (pattern,))
            cur.fetchall()
            t1 = time.perf_counter()
            t_match = t1 - t0
            # branch: simulate by making a copy of the table
            t0 = time.perf_counter()
            cur.execute("DROP TABLE IF EXISTS kv_branch")
            cur.execute("CREATE TABLE kv_branch AS SELECT * FROM kv")
            t1 = time.perf_counter()
            t_branch = t1 - t0
            # Size before any x50 happens: kv + kv_branch (single)
            cur.execute("""
                SELECT COALESCE(SUM(pg_total_relation_size(c.oid)),0)
                FROM pg_class c
                JOIN pg_namespace n ON n.oid = c.relnamespace
                WHERE n.nspname = current_schema()
                  AND c.relkind = 'r'
                  AND c.relname IN ('kv','kv_branch')
            """)
            row = cur.fetchone()
            sz = int(row[0]) if row and row[0] is not None else 0
            return t_put, t_get, t_scan, t_match, t_branch, sz
        finally:
            cur.close()
            conn.close()
    except Exception as e:
        if os.environ.get("BENCH_VERBOSE") == "1":
            print(f"PostgreSQL error: {e}")
        return None

def bench_pg_branch_multi(keys, vals, count=50):
    if not have_psycopg2():
        return None
    try:
        import psycopg2
        conn = pg_conn()
        conn.autocommit = True
        cur = conn.cursor()
        try:
            run_id = int(time.time() * 1000) % 1000000000
            t0 = time.perf_counter()
            for i in range(count):
                cur.execute(f"DROP TABLE IF EXISTS kv_branch_{run_id}_{i}")
                cur.execute(f"CREATE TABLE kv_branch_{run_id}_{i} AS SELECT * FROM kv")
            t1 = time.perf_counter()
            return t1 - t0
        finally:
            cur.close()
            conn.close()
    except Exception:
        return None

def pg_size_all():
    if not have_psycopg2():
        return None
    try:
        import psycopg2
        conn = pg_conn()
        conn.autocommit = True
        cur = conn.cursor()
        try:
            cur.execute("""
                SELECT COALESCE(SUM(pg_total_relation_size(c.oid)),0)
                FROM pg_class c
                JOIN pg_namespace n ON n.oid = c.relnamespace
                WHERE n.nspname = current_schema()
                  AND c.relkind = 'r'
                  AND c.relname LIKE 'kv%';
            """)
            row = cur.fetchone()
            return int(row[0]) if row and row[0] is not None else 0
        finally:
            cur.close()
            conn.close()
    except Exception:
        return None


def redis_conn():
    import redis
    url = os.environ.get("REDIS_URL")
    if url:
        return redis.Redis.from_url(url, socket_connect_timeout=_env_int("REDIS_CONNECT_TIMEOUT", 3), socket_timeout=_env_int("REDIS_SOCKET_TIMEOUT", 5))
    host = os.environ.get("REDIS_HOST", "127.0.0.1")
    port = int(os.environ.get("REDIS_PORT", "6379"))
    db = int(os.environ.get("REDIS_DB", "15"))
    password = os.environ.get("REDIS_PASSWORD") or None
    return redis.Redis(host=host, port=port, db=db, password=password, socket_connect_timeout=_env_int("REDIS_CONNECT_TIMEOUT", 3), socket_timeout=_env_int("REDIS_SOCKET_TIMEOUT", 5))


def bench_redis(keys, vals, prefix, pattern):
    if not have_redis():
        return None
    try:
        import redis  # noqa
        r = redis_conn()
        ns = os.environ.get("BENCH_REDIS_PREFIX", "gitdb_bench:")
        nsb = os.environ.get("BENCH_REDIS_BRANCH_PREFIX", "gitdb_bench_branch:")
        # Clean namespace
        for pat in (f"{ns}*", f"{nsb}*"):
            cursor = 0
            to_del = []
            while True:
                cursor, batch = r.scan(cursor=cursor, match=pat)
                if batch:
                    to_del.extend(batch)
                    if len(to_del) >= 1000:
                        if to_del:
                            r.delete(*to_del)
                            to_del.clear()
                if cursor == 0:
                    break
            if to_del:
                r.delete(*to_del)
        # Put (pipeline)
        t0 = time.perf_counter()
        p = r.pipeline(transaction=False)
        for k, v in zip(keys, vals):
            p.set(ns + k, v)
        p.execute()
        t1 = time.perf_counter()
        t_put = t1 - t0
        # Get (pipeline)
        t0 = time.perf_counter()
        p = r.pipeline(transaction=False)
        for k in keys:
            p.get(ns + k)
        p.execute()
        t1 = time.perf_counter()
        t_get = t1 - t0
        # Scan prefix: SCAN MATCH ns+prefix* and MGET values
        t0 = time.perf_counter()
        cursor = 0
        found = []
        match_glob = f"{ns}{prefix}*"
        while True:
            cursor, batch = r.scan(cursor=cursor, match=match_glob, count=1000)
            if batch:
                found.extend(batch)
            if cursor == 0:
                break
        if found:
            # MGET in chunks
            for i in range(0, len(found), 1000):
                r.mget(found[i:i+1000])
        t1 = time.perf_counter()
        t_scan = t1 - t0
        # Match ".*" → scan all keys in namespace
        t0 = time.perf_counter()
        cursor = 0
        found = []
        while True:
            cursor, batch = r.scan(cursor=cursor, match=f"{ns}*", count=1000)
            if batch:
                found.extend(batch)
            if cursor == 0:
                break
        if found:
            for i in range(0, len(found), 1000):
                r.mget(found[i:i+1000])
        t1 = time.perf_counter()
        t_match = t1 - t0
        # branch: copy all keys to a new namespace
        t0 = time.perf_counter()
        nsb = os.environ.get("BENCH_REDIS_BRANCH_PREFIX", "gitdb_bench_branch:")
        cursor = 0
        while True:
            cursor, batch = r.scan(cursor=cursor, match=f"{ns}*", count=1000)
            if batch:
                p = r.pipeline(transaction=False)
                vals = r.mget(batch)
                for key, val in zip(batch, vals):
                    if val is not None:
                        # map ns+a -> nsb+a
                        suffix = key.decode().split(ns, 1)[1]
                        p.set(nsb + suffix, val)
                p.execute()
            if cursor == 0:
                break
        t1 = time.perf_counter()
        t_branch = t1 - t0
        try:
            def ns_size(match_pat):
                total = 0
                cursor = 0
                while True:
                    cursor, batch = r.scan(cursor=cursor, match=match_pat, count=1000)
                    if batch:
                        p = r.pipeline(transaction=False)
                        for key in batch:
                            p.execute_command("MEMORY", "USAGE", key)
                        res = p.execute()
                        for v in res:
                            if isinstance(v, int):
                                total += v
                    if cursor == 0:
                        break
                return total
            sz = ns_size(f"{ns}*") + ns_size(f"{nsb}*")
        except Exception as se:
            if os.environ.get("BENCH_VERBOSE") == "1":
                print(f"Redis size error: {se}")
            sz = 0
        return t_put, t_get, t_scan, t_match, t_branch, int(sz)
    except Exception as e:
        if os.environ.get("BENCH_VERBOSE") == "1":
            print(f"Redis error: {e}")
        return None

def bench_redis_branch_multi(keys, vals, count=50):
    if not have_redis():
        return None
    try:
        import redis  # noqa
        r = redis_conn()
        ns = os.environ.get("BENCH_REDIS_PREFIX", "gitdb_bench:")
        run_id = int(time.time() * 1000) % 1000000000
        t0 = time.perf_counter()
        for i in range(count):
            target_ns = f"{os.environ.get('BENCH_REDIS_BRANCH_PREFIX','gitdb_bench_branch:')}{run_id}_{i}:"
            cursor = 0
            while True:
                cursor, batch = r.scan(cursor=cursor, match=f"{ns}*", count=1000)
                if batch:
                    p = r.pipeline(transaction=False)
                    vals = r.mget(batch)
                    for key, val in zip(batch, vals):
                        if val is not None:
                            suffix = key.decode().split(ns, 1)[1]
                            p.set(target_ns + suffix, val)
                    p.execute()
                if cursor == 0:
                    break
        t1 = time.perf_counter()
        return t1 - t0
    except Exception:
        return None


def bench_my(keys, vals, prefix, pattern):
    if not have_mysql():
        return None
    try:
        import mysql.connector
        conn = my_conn()
        cur = conn.cursor()
        try:
            cur.execute("DROP TABLE IF EXISTS kv")
            cur.execute("CREATE TABLE kv(key VARCHAR(512) PRIMARY KEY, value TEXT)")
            t0 = time.perf_counter()
            conn.start_transaction()
            cur.executemany("INSERT INTO kv(key,value) VALUES (%s,%s)", list(zip(keys, vals)))
            conn.commit()
            t1 = time.perf_counter()
            t_put = t1 - t0
            t0 = time.perf_counter()
            for k in keys:
                cur.execute("SELECT value FROM kv WHERE key=%s", (k,))
                cur.fetchall()
            t1 = time.perf_counter()
            t_get = t1 - t0
            t0 = time.perf_counter()
            cur.execute("SELECT key,value FROM kv WHERE key LIKE %s ORDER BY key", (prefix + "%",))
            cur.fetchall()
            t1 = time.perf_counter()
            t_scan = t1 - t0
            t0 = time.perf_counter()
            cur.execute("SELECT key,value FROM kv WHERE key REGEXP %s ORDER BY key", (pattern,))
            cur.fetchall()
            t1 = time.perf_counter()
            t_match = t1 - t0
            return t_put, t_get, t_scan, t_match
        finally:
            cur.close()
            conn.close()
    except Exception:
        return None


def rate(n, secs):
    if secs <= 0:
        return "inf/s"
    r = n / secs
    if r >= 1e6:
        return f"{r/1e6:.2f}M/s"
    if r >= 1e3:
        return f"{r/1e3:.2f}k/s"
    return f"{r:.2f}/s"


def main():
    _load_env_file()
    exe = find_repl()
    root = Path(__file__).resolve().parents[1]
    tmp = root / "benchmarks" / "tmp"
    if tmp.exists() and os.environ.get("BENCH_PERSIST") != "1":
        shutil.rmtree(tmp)
    n = int(os.environ.get("GITDB_BENCH_N", "10000"))
    v = int(os.environ.get("GITDB_BENCH_VAL_SIZE", "32"))
    keys, vals = rand_kv(n, v, seed=42)
    repo_seed = str(tmp / "gitdb_repo")
    populate_gitdb(exe, repo_seed, keys, vals)
    t_put_g = bench_gitdb_put(exe, str(tmp / "gitdb_put"), keys, vals)
    t_get_g = bench_gitdb_get(exe, repo_seed, keys)
    t_scan_g = bench_gitdb_scan(exe, repo_seed, "k:")
    t_match_g = bench_gitdb_match(exe, repo_seed, ".*")
    print("GitDB")
    print(f"put   {t_put_g:.3f}s {rate(n, t_put_g)}")
    print(f"get   {t_get_g:.3f}s {rate(n, t_get_g)}")
    print(f"scan  {t_scan_g:.3f}s")
    print(f"match {t_match_g:.3f}s")
    t_branch_g = bench_gitdb_branch(exe, repo_seed)
    if t_branch_g is not None:
        print(f"branch {t_branch_g:.3f}s")
    else:
        print("branch (GitDB) skipped")
    t_branch50_g = bench_gitdb_branch_multi(exe, repo_seed, 200)
    if t_branch50_g is not None:
        print(f"branch x200 {t_branch50_g:.3f}s")
    else:
        print("branch x50 (GitDB) skipped")
    sz_g = _dir_size(repo_seed)
    print(f"size  {sz_g} ({_human_bytes(sz_g)})")
    pg = bench_pg(keys, vals, "k:", ".*")
    if pg:
        t_put_p, t_get_p, t_scan_p, t_match_p, t_branch_p, sz_p = pg
        print("PostgreSQL")
        print(f"put   {t_put_p:.3f}s {rate(n, t_put_p)}")
        print(f"get   {t_get_p:.3f}s {rate(n, t_get_p)}")
        print(f"scan  {t_scan_p:.3f}s")
        print(f"match {t_match_p:.3f}s")
        print(f"branch {t_branch_p:.3f}s")
        t_branch50_p = bench_pg_branch_multi(keys, vals, 200)
        if t_branch50_p is not None:
            print(f"branch x200 {t_branch50_p:.3f}s")
        print(f"size  {sz_p} ({_human_bytes(sz_p)})")
        sz_p_after = pg_size_all()
        if sz_p_after is not None:
            print(f"size (after x200) {sz_p_after} ({_human_bytes(sz_p_after)})")
    else:
        print("PostgreSQL skipped")
    my = bench_my(keys, vals, "k:", ".*")
    # MySQL removed from benchmark
    sqlite_path = str(tmp / "sqlite.db")
    sq = bench_sqlite(sqlite_path, keys, vals, "k:", ".*")
    if sq:
        t_put_s, t_get_s, t_scan_s, t_match_s, t_branch_s, sz_s = sq
        print("SQLite")
        print(f"put   {t_put_s:.3f}s {rate(n, t_put_s)}")
        print(f"get   {t_get_s:.3f}s {rate(n, t_get_s)}")
        print(f"scan  {t_scan_s:.3f}s")
        print(f"size  {sz_s} ({_human_bytes(sz_s)})")
        print(f"branch {t_branch_s:.3f}s")
        t_branch50_s = bench_sqlite_branch_multi(sqlite_path, 200)
        if t_branch50_s is not None:
            print(f"branch x200 {t_branch50_s:.3f}s")
            sz_s_after = sqlite_size(sqlite_path)
            print(f"size (after x200) {sz_s_after} ({_human_bytes(sz_s_after)})")
        print(f"match {t_match_s:.3f}s")
    else:
        print("SQLite skipped")
    rd = bench_redis(keys, vals, "k:", ".*")
    if rd:
        t_put_r, t_get_r, t_scan_r, t_match_r, t_branch_r, sz_r = rd
        print("Redis")
        print(f"put   {t_put_r:.3f}s {rate(n, t_put_r)}")
        print(f"get   {t_get_r:.3f}s {rate(n, t_get_r)}")
        print(f"scan  {t_scan_r:.3f}s")
        print(f"size  {sz_r} ({_human_bytes(sz_r)})")
        print(f"branch {t_branch_r:.3f}s")
        t_branch50_r = bench_redis_branch_multi(keys, vals, 200)
        if t_branch50_r is not None:
            print(f"branch x200 {t_branch50_r:.3f}s")
            # Sum all bench namespaces after x50: original and any gitdb_bench_branch:* copies
            try:
                import redis  # noqa
                rsz = 0
                r = redis_conn()
                pref = os.environ.get("BENCH_REDIS_PREFIX", "gitdb_bench:")
                bpref = os.environ.get("BENCH_REDIS_BRANCH_PREFIX", "gitdb_bench_branch:")
                for match_pat in (f"{pref}*", f"{bpref}*"):
                    cursor = 0
                    while True:
                        cursor, batch = r.scan(cursor=cursor, match=match_pat, count=1000)
                        if batch:
                            p = r.pipeline(transaction=False)
                            for key in batch:
                                p.execute_command("MEMORY", "USAGE", key)
                            res = p.execute()
                            for v in res:
                                if isinstance(v, int): rsz += v
                        if cursor == 0:
                            break
                print(f"size (after x200) {rsz} ({_human_bytes(rsz)})")
            except Exception:
                pass
        print(f"match {t_match_r:.3f}s")

    # Plot basic comparisons if matplotlib is available
    try:
        import matplotlib.pyplot as plt  # type: ignore
        labels = []
        b1 = []
        bN = []
        s_before = []
        s_after = []
        # GitDB
        labels.append("GitDB")
        b1.append(t_branch_g if t_branch_g is not None else 0.0)
        bN.append(t_branch50_g if 't_branch50_g' in locals() and t_branch50_g is not None else 0.0)
        s_before.append(sz_g)
        s_after.append(_dir_size(repo_seed))
        # PostgreSQL
        if 't_branch_p' in locals():
            labels.append("PostgreSQL")
            b1.append(t_branch_p)
            bN.append(t_branch50_p if 't_branch50_p' in locals() and t_branch50_p is not None else 0.0)
            s_before.append(sz_p)
            s_after.append(sz_p_after if 'sz_p_after' in locals() and sz_p_after is not None else sz_p)
        # SQLite
        if 't_branch_s' in locals():
            labels.append("SQLite")
            b1.append(t_branch_s)
            bN.append(t_branch50_s if 't_branch50_s' in locals() and t_branch50_s is not None else 0.0)
            s_before.append(sz_s)
            s_after.append(sz_s_after if 'sz_s_after' in locals() else sz_s)
        # Redis
        if 't_branch_r' in locals():
            labels.append("Redis")
            b1.append(t_branch_r)
            bN.append(t_branch50_r if 't_branch50_r' in locals() and t_branch50_r is not None else 0.0)
            s_before.append(sz_r)
            # rsz variable may exist from above
            s_after.append(rsz if 'rsz' in locals() else sz_r)
        import math
        x = list(range(len(labels)))
        plt.figure(figsize=(10, 6))
        plt.subplot(2,1,1)
        plt.bar([i-0.2 for i in x], b1, width=0.4, label="branch 1")
        plt.bar([i+0.2 for i in x], bN, width=0.4, label="branch x200")
        plt.xticks(x, labels)
        plt.ylabel("seconds")
        plt.title("Branch Latencies")
        plt.legend()
        plt.subplot(2,1,2)
        plt.bar([i-0.2 for i in x], [sb/1024.0 for sb in s_before], width=0.4, label="size before")
        plt.bar([i+0.2 for i in x], [sa/1024.0 for sa in s_after], width=0.4, label="size after x200")
        plt.xticks(x, labels)
        plt.ylabel("KiB")
        plt.title("Size Comparison")
        plt.legend()
        out_dir = Path(root) / "benchmarks" / "tmp"
        out_dir.mkdir(parents=True, exist_ok=True)
        plt.tight_layout()
        plt.savefig(out_dir / "bench_branch_size.png")
        print(f"plots saved: {out_dir / 'bench_branch_size.png'}")
        # Additional plot: throughput and scan/match latencies
        # Build aligned arrays for all DBs
        labels2 = []
        put_rates2 = []
        get_rates2 = []
        scan_secs = []
        match_secs = []
        # GitDB
        labels2.append("GitDB")
        put_rates2.append((n / t_put_g) if t_put_g and t_put_g > 0 else 0.0)
        get_rates2.append((n / t_get_g) if t_get_g and t_get_g > 0 else 0.0)
        scan_secs.append(t_scan_g if t_scan_g is not None else 0.0)
        match_secs.append(t_match_g if t_match_g is not None else 0.0)
        # PostgreSQL
        if 't_put_p' in locals():
            labels2.append("PostgreSQL")
            put_rates2.append((n / t_put_p) if t_put_p and t_put_p > 0 else 0.0)
            get_rates2.append((n / t_get_p) if t_get_p and t_get_p > 0 else 0.0)
            scan_secs.append(t_scan_p if t_scan_p is not None else 0.0)
            match_secs.append(t_match_p if t_match_p is not None else 0.0)
        # SQLite
        if 't_put_s' in locals():
            labels2.append("SQLite")
            put_rates2.append((n / t_put_s) if t_put_s and t_put_s > 0 else 0.0)
            get_rates2.append((n / t_get_s) if t_get_s and t_get_s > 0 else 0.0)
            scan_secs.append(t_scan_s if t_scan_s is not None else 0.0)
            match_secs.append(t_match_s if t_match_s is not None else 0.0)
        # Redis
        if 't_put_r' in locals():
            labels2.append("Redis")
            put_rates2.append((n / t_put_r) if t_put_r and t_put_r > 0 else 0.0)
            get_rates2.append((n / t_get_r) if t_get_r and t_get_r > 0 else 0.0)
            scan_secs.append(t_scan_r if t_scan_r is not None else 0.0)
            match_secs.append(t_match_r if t_match_r is not None else 0.0)
        x2 = list(range(len(labels2)))
        plt.figure(figsize=(10, 6))
        plt.subplot(2,1,1)
        w = 0.35
        plt.bar([i - w/2 for i in x2], put_rates2, width=w, label="put ops/s")
        plt.bar([i + w/2 for i in x2], get_rates2, width=w, label="get ops/s")
        plt.xticks(x2, labels2)
        plt.ylabel("ops/s")
        plt.title("Throughput")
        plt.legend()
        plt.subplot(2,1,2)
        plt.bar([i - w/2 for i in x2], scan_secs, width=w, label="scan (s)")
        plt.bar([i + w/2 for i in x2], match_secs, width=w, label="match (s)")
        plt.xticks(x2, labels2)
        plt.ylabel("seconds")
        plt.title("Scan/Match Latencies")
        plt.legend()
        plt.tight_layout()
        plt.savefig(out_dir / "bench_throughput_latency.png")
        print(f"plots saved: {out_dir / 'bench_throughput_latency.png'}")
    except Exception:
        pass


if __name__ == "__main__":
    main()
