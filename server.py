#!/usr/bin/env python3
"""Together Play - servidor (Python 3, so biblioteca padrao).

  * Porta TCP 7070  : protocolo de linhas do PS2 (campos separados por TAB).
  * Porta HTTP 8080 : pagina de voz do celular (/v?c=CODIGO) e WebSocket (/ws?c=CODIGO).
  * Banco SQLite    : usuarios, servidores, canais, mensagens e DMs.

Voz hibrida: o PS2 so mostra quem esta na chamada e quem fala. O audio e o microfone
ficam na pagina web do celular pareado (WebRTC), entao a chamada continua mesmo que o
PS2 abra um jogo (o PS2 desconecta, o celular nao).

Uso:  python3 server.py            (variaveis: TP_DB, TP_TCP_PORT, TP_HTTP_PORT)
"""
import asyncio
import base64
import hashlib
import json
import os
import random
import re
import secrets
import sqlite3
import string
import sys
import time

DB_PATH = os.environ.get("TP_DB", "togetherplay.db")
TCP_PORT = int(os.environ.get("TP_TCP_PORT", "7070"))
HTTP_PORT = int(os.environ.get("TP_HTTP_PORT", "8080"))
MAX_SERVERS_PER_USER = 8        # iguais aos limites do PS2 (memoria de 32 MB)
MAX_CHANNELS_PER_SERVER = 8
MAX_MEMBERS_PER_SERVER = 32
MAX_LINE = 700
HISTORY = 30
PAIR_RE = re.compile(r"^[A-HJ-NP-Z2-9]{8}$")
WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

# ----------------------------------------------------------------------------- banco
db = sqlite3.connect(DB_PATH)
db.row_factory = sqlite3.Row
db.executescript("""
PRAGMA journal_mode=WAL;
CREATE TABLE IF NOT EXISTS users(id INTEGER PRIMARY KEY, name TEXT NOT NULL, av INTEGER NOT NULL DEFAULT 0,
    token TEXT UNIQUE NOT NULL, dm_priv INTEGER NOT NULL DEFAULT 0, created INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS servers(id INTEGER PRIMARY KEY, name TEXT NOT NULL, code TEXT UNIQUE NOT NULL,
    owner INTEGER NOT NULL, created INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS members(server_id INTEGER NOT NULL, user_id INTEGER NOT NULL, PRIMARY KEY(server_id, user_id));
CREATE TABLE IF NOT EXISTS channels(id INTEGER PRIMARY KEY, server_id INTEGER NOT NULL, type TEXT NOT NULL,
    name TEXT NOT NULL, created INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS messages(id INTEGER PRIMARY KEY, channel_id INTEGER NOT NULL, user_id INTEGER NOT NULL,
    text TEXT NOT NULL, ts INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS idx_msg_ch ON messages(channel_id, id);
CREATE TABLE IF NOT EXISTS dms(id INTEGER PRIMARY KEY, a INTEGER NOT NULL, b INTEGER NOT NULL, sender INTEGER NOT NULL,
    text TEXT NOT NULL, ts INTEGER NOT NULL);
CREATE INDEX IF NOT EXISTS idx_dm ON dms(a, b, id);
CREATE TABLE IF NOT EXISTS pairs(code TEXT PRIMARY KEY, user_id INTEGER NOT NULL, created INTEGER NOT NULL);
""")
db.commit()


def q(sql, *args):
    return db.execute(sql, args).fetchall()


def q1(sql, *args):
    return db.execute(sql, args).fetchone()


def run(sql, *args):
    cur = db.execute(sql, args)
    db.commit()
    return cur.lastrowid


# ----------------------------------------------------------------------------- estado em memoria
class Conn:
    """Uma conexao de PS2 (protocolo TCP)."""
    def __init__(self, writer):
        self.writer = writer
        self.uid = 0
        self.tokens = 6.0            # limitador simples: rajada de 6, 3 mensagens por segundo
        self.t = time.monotonic()

    def allow(self):
        now = time.monotonic()
        self.tokens = min(6.0, self.tokens + (now - self.t) * 3.0)
        self.t = now
        if self.tokens < 1:
            return False
        self.tokens -= 1
        return True


clients = {}      # uid -> set(Conn)
presence = {}     # uid -> (status, custom)
phones = {}       # uid -> Phone (WebSocket do celular)
voice = {}        # channel_id -> {uid: {"speaking":0/1,"muted":0/1}}
want_voice = {}   # uid -> channel_id desejado (vale quando o celular conectar)


def clean(s, n=200):
    return re.sub(r"[\t\r\n\x00-\x08\x0b\x0c\x0e-\x1f]", " ", str(s))[:n]


def line(*fields):
    return ("\t".join(clean(f, 400) for f in fields) + "\n").encode()


def send_user(uid, data):
    for c in list(clients.get(uid, ())):
        try:
            c.writer.write(data)
        except Exception:
            pass


def user_servers(uid):
    return q("SELECT s.* FROM servers s JOIN members m ON m.server_id=s.id WHERE m.user_id=? ORDER BY s.id", uid)


def server_members(sid):
    return [r["user_id"] for r in q("SELECT user_id FROM members WHERE server_id=?", sid)]


def broadcast_server(sid, data, exclude=0):
    for uid in server_members(sid):
        if uid != exclude:
            send_user(uid, data)


def is_member(uid, sid):
    return q1("SELECT 1 FROM members WHERE server_id=? AND user_id=?", sid, uid) is not None


def channel_server(cid):
    r = q1("SELECT server_id FROM channels WHERE id=?", cid)
    return r["server_id"] if r else 0


def online(uid):
    return 1 if uid in clients and clients[uid] else 0


def presence_line(uid):
    u = q1("SELECT name, av FROM users WHERE id=?", uid)
    st, custom = presence.get(uid, (0, ""))
    return line("PRES", uid, u["name"], u["av"], st if online(uid) else 3, custom, online(uid))


def send_server_snapshot(conn, sid):
    s = q1("SELECT * FROM servers WHERE id=?", sid)
    out = [line("SRV", s["id"], s["name"], s["code"], s["owner"])]
    for c in q("SELECT * FROM channels WHERE server_id=? ORDER BY id", sid):
        out.append(line("CH", sid, c["id"], c["type"], c["name"]))
    for uid in server_members(sid):
        out.append(line("MEM", sid, uid))
        out.append(presence_line(uid))
    for d in out:
        conn.writer.write(d)
    for c in q("SELECT id FROM channels WHERE server_id=? AND type='voice'", sid):
        conn.writer.write(voice_line(c["id"]))


def voice_line(cid):
    parts = ["%d:%d:%d" % (u, v["speaking"], v["muted"]) for u, v in voice.get(cid, {}).items()]
    return line("VOICE", cid, ",".join(parts))


def broadcast_voice(cid):
    sid = channel_server(cid)
    if sid:
        broadcast_server(sid, voice_line(cid))


# ----------------------------------------------------------------------------- voz
async def phone_send(uid, obj):
    p = phones.get(uid)
    if p:
        try:
            await p.send_json(obj)
        except Exception:
            pass


def user_name(uid):
    r = q1("SELECT name FROM users WHERE id=?", uid)
    return r["name"] if r else "?"


async def voice_activate(uid, cid):
    """Coloca o usuario no canal (precisa do celular conectado)."""
    voice_leave_now(uid)
    voice.setdefault(cid, {})[uid] = {"speaking": 0, "muted": 0}
    peers = [{"uid": u, "name": user_name(u)} for u in voice[cid] if u != uid]
    await phone_send(uid, {"t": "join", "cid": cid, "uid": uid, "peers": peers,
                           "channel": q1("SELECT name FROM channels WHERE id=?", cid)["name"]})
    for p in peers:
        await phone_send(p["uid"], {"t": "peer_join", "uid": uid, "name": user_name(uid)})
    broadcast_voice(cid)


def voice_leave_now(uid):
    """Tira o usuario de qualquer canal de voz (sincrono); devolve (cid, outros) se estava em algum."""
    for cid, users in list(voice.items()):
        if uid in users:
            del users[uid]
            if not users:
                del voice[cid]
            broadcast_voice(cid)
            return cid
    return 0


async def voice_leave(uid):
    cid = voice_leave_now(uid)
    if cid:
        await phone_send(uid, {"t": "leave"})
        for u in list(voice.get(cid, {})):
            await phone_send(u, {"t": "peer_leave", "uid": uid})


# ----------------------------------------------------------------------------- protocolo do PS2
def new_code():
    for _ in range(50):
        c = "".join(random.choice(string.ascii_uppercase) for _ in range(6))
        if not q1("SELECT 1 FROM servers WHERE code=?", c):
            return c
    raise RuntimeError("sem codigos")


def make_server(uid, name):
    sid = run("INSERT INTO servers(name, code, owner, created) VALUES(?,?,?,?)", name, new_code(), uid, int(time.time()))
    run("INSERT INTO members(server_id, user_id) VALUES(?,?)", sid, uid)
    run("INSERT INTO channels(server_id, type, name, created) VALUES(?,?,?,?)", sid, "text", "geral", int(time.time()))
    run("INSERT INTO channels(server_id, type, name, created) VALUES(?,?,?,?)", sid, "voice", "Voz Geral", int(time.time()))
    return sid


def msg_fields(m):
    u = q1("SELECT name, av FROM users WHERE id=?", m["user_id"])
    return (m["id"], m["channel_id"], m["user_id"], u["name"], u["av"], m["ts"], m["text"])


def rest(f, i):
    """Texto livre = todos os campos a partir de i (tabs viram espacos)."""
    return " ".join(f[i:])


async def handle_cmd(conn, f):
    cmd = f[0]
    w = conn.writer
    if cmd == "HELLO":
        token, name, av, priv = (f + ["", "", "0", "0"])[1:5]
        name = clean(name, 23).strip()
        if not name:
            return w.write(line("ERR", "nome_obrigatorio"))
        av = int(av) if av.isdigit() else 0
        priv = int(priv) if priv.isdigit() and int(priv) in (0, 1, 2) else 0
        u = q1("SELECT * FROM users WHERE token=?", token) if token and token != "-" else None
        if u:
            run("UPDATE users SET name=?, av=?, dm_priv=? WHERE id=?", name, av, priv, u["id"])
            uid, tok = u["id"], u["token"]
        else:
            tok = secrets.token_hex(16)
            uid = run("INSERT INTO users(name, av, token, dm_priv, created) VALUES(?,?,?,?,?)", name, av, tok, priv, int(time.time()))
        conn.uid = uid
        clients.setdefault(uid, set()).add(conn)
        presence.setdefault(uid, (0, ""))
        w.write(line("OK", uid, tok))
        for s in user_servers(uid):
            send_server_snapshot(conn, s["id"])
            broadcast_server(s["id"], presence_line(uid), exclude=uid)
        w.write(line("PHONE", 1 if uid in phones else 0))
        w.write(line("READY"))
        return
    if not conn.uid:
        return w.write(line("ERR", "faca_hello_primeiro"))
    uid = conn.uid
    if cmd == "PING":
        return w.write(line("PONG", f[1] if len(f) > 1 else "0"))
    if not conn.allow():
        return w.write(line("ERR", "muitas_mensagens"))
    if cmd == "SRV_CREATE":
        name = clean(rest(f, 1), 23).strip()
        if not name:
            return w.write(line("ERR", "nome_obrigatorio"))
        if len(user_servers(uid)) >= MAX_SERVERS_PER_USER:
            return w.write(line("ERR", "limite_de_servidores"))
        sid = make_server(uid, name)
        send_server_snapshot(conn, sid)
        return w.write(line("JOINED", sid))
    if cmd == "SRV_JOIN":
        code = (f[1] if len(f) > 1 else "").upper().strip()
        s = q1("SELECT * FROM servers WHERE code=?", code)
        if not s:
            return w.write(line("ERR", "codigo_invalido"))
        if is_member(uid, s["id"]):
            return w.write(line("ERR", "ja_e_membro"))
        if len(user_servers(uid)) >= MAX_SERVERS_PER_USER:
            return w.write(line("ERR", "limite_de_servidores"))
        if len(server_members(s["id"])) >= MAX_MEMBERS_PER_SERVER:
            return w.write(line("ERR", "servidor_cheio"))
        run("INSERT INTO members(server_id, user_id) VALUES(?,?)", s["id"], uid)
        send_server_snapshot(conn, s["id"])
        broadcast_server(s["id"], line("MEM", s["id"], uid) + presence_line(uid), exclude=uid)
        return w.write(line("JOINED", s["id"]))
    if cmd == "CH_CREATE":
        sid = int(f[1]) if len(f) > 1 and f[1].isdigit() else 0
        typ = f[2] if len(f) > 2 else ""
        name = clean(rest(f, 3), 23).strip().lower().replace(" ", "-") if typ == "text" else clean(rest(f, 3), 23).strip()
        s = q1("SELECT * FROM servers WHERE id=?", sid)
        if not s or typ not in ("text", "voice") or not name:
            return w.write(line("ERR", "canal_invalido"))
        if s["owner"] != uid:
            return w.write(line("ERR", "sem_permissao"))
        if q1("SELECT COUNT(*) n FROM channels WHERE server_id=?", sid)["n"] >= MAX_CHANNELS_PER_SERVER:
            return w.write(line("ERR", "limite_de_canais"))
        cid = run("INSERT INTO channels(server_id, type, name, created) VALUES(?,?,?,?)", sid, typ, name, int(time.time()))
        return broadcast_server(sid, line("CH", sid, cid, typ, name))
    if cmd == "MSG":
        cid = int(f[1]) if len(f) > 1 and f[1].isdigit() else 0
        text = clean(rest(f, 2), 300).strip()
        ch = q1("SELECT * FROM channels WHERE id=? AND type='text'", cid)
        if not ch or not text or not is_member(uid, ch["server_id"]):
            return w.write(line("ERR", "mensagem_invalida"))
        ts = int(time.time())
        mid = run("INSERT INTO messages(channel_id, user_id, text, ts) VALUES(?,?,?,?)", cid, uid, text, ts)
        u = q1("SELECT name, av FROM users WHERE id=?", uid)
        return broadcast_server(ch["server_id"], line("MSG", mid, cid, uid, u["name"], u["av"], ts, text))
    if cmd == "HIST":
        cid = int(f[1]) if len(f) > 1 and f[1].isdigit() else 0
        ch = q1("SELECT * FROM channels WHERE id=? AND type='text'", cid)
        if not ch or not is_member(uid, ch["server_id"]):
            return w.write(line("ERR", "canal_invalido"))
        rows = q("SELECT * FROM messages WHERE channel_id=? ORDER BY id DESC LIMIT ?", cid, HISTORY)
        for m in reversed(rows):
            w.write(line("HMSG", *msg_fields(m)))
        return w.write(line("HEND", cid))
    if cmd == "DM":
        to = int(f[1]) if len(f) > 1 and f[1].isdigit() else 0
        text = clean(rest(f, 2), 300).strip()
        r = q1("SELECT * FROM users WHERE id=?", to)
        if not r or not text or to == uid:
            return w.write(line("ERR", "dm_invalida"))
        if r["dm_priv"] == 2:
            return w.write(line("ERR", "dm_bloqueada"))
        if r["dm_priv"] == 1 and not q1("SELECT 1 FROM members a JOIN members b ON a.server_id=b.server_id "
                                        "WHERE a.user_id=? AND b.user_id=?", uid, to):
            return w.write(line("ERR", "dm_bloqueada"))
        a, b = min(uid, to), max(uid, to)
        ts = int(time.time())
        mid = run("INSERT INTO dms(a, b, sender, text, ts) VALUES(?,?,?,?,?)", a, b, uid, text, ts)
        u = q1("SELECT name, av FROM users WHERE id=?", uid)
        data = line("DMSG", mid, uid, u["name"], u["av"], ts, text, to)
        send_user(to, data)
        return w.write(data)
    if cmd == "DMHIST":
        other = int(f[1]) if len(f) > 1 and f[1].isdigit() else 0
        a, b = min(uid, other), max(uid, other)
        for m in reversed(q("SELECT * FROM dms WHERE a=? AND b=? ORDER BY id DESC LIMIT ?", a, b, HISTORY)):
            u = q1("SELECT name, av FROM users WHERE id=?", m["sender"])
            w.write(line("DMSG", m["id"], m["sender"], u["name"], u["av"], m["ts"], m["text"], other if m["sender"] == uid else uid))
        return w.write(line("DMEND", other))
    if cmd == "STATUS":
        st = int(f[1]) if len(f) > 1 and f[1].isdigit() and int(f[1]) < 4 else 0
        presence[uid] = (st, clean(rest(f, 2), 47))
        for s in user_servers(uid):
            broadcast_server(s["id"], presence_line(uid))
        return
    if cmd == "PAIR":
        code = (f[1] if len(f) > 1 else "").upper()
        if not PAIR_RE.match(code):
            return w.write(line("ERR", "codigo_de_pareamento_invalido"))
        old = q1("SELECT user_id FROM pairs WHERE code=?", code)
        if old and old["user_id"] != uid:
            return w.write(line("ERR", "codigo_em_uso"))
        run("INSERT OR REPLACE INTO pairs(code, user_id, created) VALUES(?,?,?)", code, uid, int(time.time()))
        return w.write(line("PAIROK", code))
    if cmd == "VOICE_JOIN":
        cid = int(f[1]) if len(f) > 1 and f[1].isdigit() else 0
        ch = q1("SELECT * FROM channels WHERE id=? AND type='voice'", cid)
        if not ch or not is_member(uid, ch["server_id"]):
            return w.write(line("ERR", "canal_invalido"))
        want_voice[uid] = cid
        if uid in phones:
            await voice_activate(uid, cid)
        else:
            w.write(line("PHONE", 0))
        return
    if cmd == "VOICE_LEAVE":
        want_voice.pop(uid, None)
        return await voice_leave(uid)
    w.write(line("ERR", "comando_desconhecido"))


async def tcp_client(reader, writer):
    conn = Conn(writer)
    try:
        while True:
            raw = await reader.readline()
            if not raw:
                break
            if len(raw) > MAX_LINE:
                writer.write(line("ERR", "linha_longa"))
                continue
            f = raw.decode("utf-8", "replace").rstrip("\r\n").split("\t")
            if not f or not f[0]:
                continue
            try:
                await handle_cmd(conn, f)
            except Exception as e:      # nunca derruba o servidor por causa de um cliente
                print("erro no comando", f[0], repr(e), file=sys.stderr)
                writer.write(line("ERR", "erro_interno"))
            await writer.drain()
    except (ConnectionError, asyncio.IncompleteReadError):
        pass
    finally:
        if conn.uid:
            clients.get(conn.uid, set()).discard(conn)
            if not clients.get(conn.uid):
                clients.pop(conn.uid, None)
                for s in user_servers(conn.uid):       # avisa que ficou offline
                    broadcast_server(s["id"], presence_line(conn.uid))
            # a voz NAO cai: ela pertence ao celular
        try:
            writer.close()
        except Exception:
            pass


# ----------------------------------------------------------------------------- WebSocket do celular
class Phone:
    def __init__(self, reader, writer, uid):
        self.reader, self.writer, self.uid = reader, writer, uid

    async def send_json(self, obj):
        data = json.dumps(obj).encode()
        n = len(data)
        head = b"\x81" + (bytes([n]) if n < 126 else b"\x7e" + n.to_bytes(2, "big") if n < 65536 else b"\x7f" + n.to_bytes(8, "big"))
        self.writer.write(head + data)
        await self.writer.drain()

    async def recv(self):
        """Devolve texto, ou None ao fechar."""
        buf = b""
        while True:
            h = await self.reader.readexactly(2)
            fin, op, ln = h[0] & 0x80, h[0] & 0x0F, h[1] & 0x7F
            masked = h[1] & 0x80
            if ln == 126:
                ln = int.from_bytes(await self.reader.readexactly(2), "big")
            elif ln == 127:
                ln = int.from_bytes(await self.reader.readexactly(8), "big")
            if ln > 65536:
                return None
            mask = await self.reader.readexactly(4) if masked else b"\0\0\0\0"
            payload = bytearray(await self.reader.readexactly(ln))
            if masked:
                for i in range(len(payload)):
                    payload[i] ^= mask[i % 4]
            if op == 8:
                return None
            if op == 9:                                       # ping -> pong
                self.writer.write(b"\x8a" + bytes([len(payload)]) + bytes(payload))
                continue
            if op in (1, 0):
                buf += bytes(payload)
                if fin:
                    return buf.decode("utf-8", "replace")


async def phone_session(reader, writer, code):
    r = q1("SELECT user_id FROM pairs WHERE code=?", code)
    if not r:
        writer.write(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
        return
    uid = r["user_id"]
    p = Phone(reader, writer, uid)
    old = phones.get(uid)
    phones[uid] = p
    if old:
        try:
            old.writer.close()
        except Exception:
            pass
    send_user(uid, line("PHONE", 1))
    await p.send_json({"t": "hello", "uid": uid, "name": user_name(uid)})
    if uid in want_voice:
        await voice_activate(uid, want_voice[uid])
    try:
        while True:
            txt = await p.recv()
            if txt is None:
                break
            try:
                m = json.loads(txt)
            except ValueError:
                continue
            t = m.get("t")
            cid = next((c for c, us in voice.items() if uid in us), 0)
            if t in ("speaking", "mute") and cid:
                st = voice[cid][uid]
                key = "speaking" if t == "speaking" else "muted"
                val = 1 if m.get("v") else 0
                if st[key] != val:
                    st[key] = val
                    broadcast_voice(cid)
            elif t == "signal" and cid:
                to = int(m.get("to", 0))
                if to in voice.get(cid, {}):
                    await phone_send(to, {"t": "signal", "from": uid, "data": m.get("data")})
            elif t == "leave":
                want_voice.pop(uid, None)
                await voice_leave(uid)
    except (ConnectionError, asyncio.IncompleteReadError):
        pass
    finally:
        if phones.get(uid) is p:
            del phones[uid]
            await voice_leave(uid)
            send_user(uid, line("PHONE", 0))


VOICE_HTML = None


def voice_page():
    global VOICE_HTML
    if VOICE_HTML is None:
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "voz.html")
        with open(path, "rb") as f:
            VOICE_HTML = f.read()
    return VOICE_HTML


async def http_client(reader, writer):
    try:
        head = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 10)
        lines = head.decode("latin-1").split("\r\n")
        method, target, _ = lines[0].split(" ", 2)
        hdr = {}
        for l in lines[1:]:
            if ":" in l:
                k, v = l.split(":", 1)
                hdr[k.strip().lower()] = v.strip()
        path, _, query = target.partition("?")
        params = dict(p.split("=", 1) for p in query.split("&") if "=" in p)
        code = params.get("c", "").upper()
        if path == "/ws" and hdr.get("upgrade", "").lower() == "websocket" and PAIR_RE.match(code):
            acc = base64.b64encode(hashlib.sha1((hdr["sec-websocket-key"] + WS_GUID).encode()).digest()).decode()
            writer.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                          "Sec-WebSocket-Accept: %s\r\n\r\n" % acc).encode())
            await writer.drain()
            await phone_session(reader, writer, code)
        elif path == "/v":
            body = voice_page()
            writer.write(b"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
                         b"Content-Length: " + str(len(body)).encode() + b"\r\n\r\n" + body)
        elif path == "/api/health":
            body = json.dumps({"ok": True, "online": len(clients), "phones": len(phones)}).encode()
            writer.write(b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + str(len(body)).encode() + b"\r\n\r\n" + body)
        else:
            writer.write(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n")
        await writer.drain()
    except (asyncio.TimeoutError, ConnectionError, asyncio.IncompleteReadError, ValueError, KeyError):
        pass
    finally:
        try:
            writer.close()
        except Exception:
            pass


async def main():
    tcp = await asyncio.start_server(tcp_client, "0.0.0.0", TCP_PORT)
    ssl_ctx = None
    cert, key = os.environ.get("TP_TLS_CERT"), os.environ.get("TP_TLS_KEY")
    if cert and key:                    # HTTPS: necessario para o celular liberar o microfone
        import ssl
        ssl_ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ssl_ctx.load_cert_chain(cert, key)
    http = await asyncio.start_server(http_client, "0.0.0.0", HTTP_PORT, ssl=ssl_ctx)
    print("Together Play: PS2 em tcp/%d, celular em %s/%d, banco %s" % (TCP_PORT, "https" if ssl_ctx else "http", HTTP_PORT, DB_PATH), flush=True)
    async with tcp, http:
        await asyncio.gather(tcp.serve_forever(), http.serve_forever())


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        pass
