#!/usr/bin/env python3
"""Teste automatico do servidor Together Play: simula 2 PS2 (TCP) e 1 celular (WebSocket)."""
import asyncio, base64, json, os, subprocess, sys, tempfile, time

TCP, HTTP = 27070, 28080
RESULTS = []


def check(name, cond):
    RESULTS.append(bool(cond))
    print(("  ok   " if cond else "  FALHA"), name)


class Ps2:
    async def connect(self):
        self.r, self.w = await asyncio.open_connection("127.0.0.1", TCP)

    def send(self, *f):
        self.w.write(("\t".join(str(x) for x in f) + "\n").encode())

    async def collect(self, t=0.35):
        out = []
        while True:
            try:
                raw = await asyncio.wait_for(self.r.readline(), t)
            except asyncio.TimeoutError:
                return out
            if not raw:
                return out
            out.append(raw.decode().rstrip("\n").split("\t"))

    async def hello(self, name, av=0, token="-", priv=0):
        self.send("HELLO", token, name, av, priv)
        lines = await self.collect()
        ok = next(l for l in lines if l[0] == "OK")
        self.uid, self.token = int(ok[1]), ok[2]
        return lines


class Phone:
    async def connect(self, code):
        self.r, self.w = await asyncio.open_connection("127.0.0.1", HTTP)
        key = base64.b64encode(os.urandom(16)).decode()
        self.w.write(("GET /ws?c=%s HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                      "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n" % (code, key)).encode())
        head = await asyncio.wait_for(self.r.readuntil(b"\r\n\r\n"), 3)
        return b"101" in head.split(b"\r\n")[0]

    def send(self, obj):
        data = json.dumps(obj).encode(); mask = os.urandom(4)
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
        self.w.write(b"\x81" + bytes([0x80 | len(data)]) + mask + masked)

    async def recv_all(self, t=0.35):
        out = []
        while True:
            try:
                h = await asyncio.wait_for(self.r.readexactly(2), t)
            except (asyncio.TimeoutError, asyncio.IncompleteReadError):
                return out
            ln = h[1] & 0x7F
            if ln == 126: ln = int.from_bytes(await self.r.readexactly(2), "big")
            out.append(json.loads((await self.r.readexactly(ln)).decode()))

    def close(self):
        self.w.write(b"\x88\x80\0\0\0\0"); self.w.close()


def voice_uids(line):
    """'1:0:0,2:1:0' -> {1: (0,0), 2: (1,0)}"""
    return {int(p.split(":")[0]): tuple(map(int, p.split(":")[1:])) for p in line[2].split(",") if p}


def kinds(lines, k):
    return [l for l in lines if l[0] == k]


async def main():
    tmp = tempfile.mkdtemp()
    env = dict(os.environ, TP_DB=os.path.join(tmp, "t.db"), TP_TCP_PORT=str(TCP), TP_HTTP_PORT=str(HTTP))
    proc = subprocess.Popen([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "server.py")],
                           env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    await asyncio.sleep(1.0)
    try:
        print("Conta e servidor")
        a, b = Ps2(), Ps2()
        await a.connect(); await b.connect()
        l = await a.hello("Ana", 3)
        check("HELLO cria usuario e devolve token", a.token and len(a.token) == 32)
        a.send("SRV_CREATE", "Galera"); l = await a.collect()
        srv = kinds(l, "SRV")[0]; code = srv[3]; sid = int(srv[1])
        check("servidor criado com codigo de 6 letras", len(code) == 6 and code.isalpha() and code.isupper())
        chs = kinds(l, "CH")
        check("canal 'geral' (texto) e 'Voz Geral' (voz) criados", [(c[3], c[4]) for c in chs] == [("text", "geral"), ("voice", "Voz Geral")])
        txt = int(chs[0][2]); vc = int(chs[1][2])

        await b.hello("Beto", 5)
        b.send("SRV_JOIN", "ZZZZZZ"); l = await b.collect()
        check("codigo errado e recusado", kinds(l, "ERR") and kinds(l, "ERR")[0][1] == "codigo_invalido")
        b.send("SRV_JOIN", code.lower()); l = await b.collect()
        check("entrar com o codigo funciona (aceita minusculas)", kinds(l, "JOINED"))
        la = await a.collect()
        check("dono recebe MEM e presenca do novo membro", kinds(la, "MEM") and any(p[1] == str(b.uid) for p in kinds(la, "PRES")))
        b.send("SRV_JOIN", code); l = await b.collect()
        check("entrar duas vezes e recusado", kinds(l, "ERR")[0][1] == "ja_e_membro")

        print("Mensagens e historico")
        a.send("MSG", txt, "Oi pessoal!\tcom\ttab"); la = await a.collect(); lb = await b.collect()
        check("mensagem chega para os dois", kinds(la, "MSG") and kinds(lb, "MSG"))
        check("tabs do texto sao higienizados", kinds(lb, "MSG")[0][7] == "Oi pessoal! com tab")
        c = Ps2(); await c.connect(); await c.hello("Intruso")
        c.send("MSG", txt, "invasao"); l = await c.collect()
        check("quem nao e membro nao escreve", kinds(l, "ERR"))
        b.send("HIST", txt); l = await b.collect()
        check("historico devolve a mensagem + HEND", len(kinds(l, "HMSG")) == 1 and kinds(l, "HEND"))

        print("Canais e limites")
        a.send("CH_CREATE", sid, "text", "Jogos PS2"); la = await a.collect(); lb = await b.collect()
        check("dono cria canal de texto (nome vira 'jogos-ps2')", kinds(lb, "CH") and kinds(lb, "CH")[0][4] == "jogos-ps2")
        b.send("CH_CREATE", sid, "voice", "Sala B"); l = await b.collect()
        check("membro comum nao cria canal", kinds(l, "ERR")[0][1] == "sem_permissao")
        for i in range(5):
            a.send("CH_CREATE", sid, "voice", "Sala %d" % i); await asyncio.sleep(0.4)
        await a.collect(); a.send("CH_CREATE", sid, "text", "extra"); l = await a.collect()
        check("maximo de 8 canais por servidor", kinds(l, "ERR") and kinds(l, "ERR")[0][1] == "limite_de_canais")
        for i in range(7):
            a.send("SRV_CREATE", "S%d" % i); await asyncio.sleep(0.4)
        await a.collect(0.6); a.send("SRV_CREATE", "S9"); l = await a.collect()
        check("maximo de 8 servidores por usuario", kinds(l, "ERR") and kinds(l, "ERR")[0][1] == "limite_de_servidores")

        print("DMs e privacidade")
        a.send("DM", b.uid, "oi beto"); la = await a.collect(); lb = await b.collect()
        check("DM chega ao destinatario e ecoa ao remetente", kinds(lb, "DMSG") and kinds(la, "DMSG"))
        await b.hello("Beto", 5, b.token, 2)
        a.send("DM", b.uid, "de novo"); l = await a.collect()
        check("privacidade 'ninguem' bloqueia DM", kinds(l, "ERR") and kinds(l, "ERR")[0][1] == "dm_bloqueada")
        await b.hello("Beto", 5, b.token, 0)

        print("Voz hibrida (PS2 + celular)")
        a.send("PAIR", "ABCD2345"); l = await a.collect()
        check("pareamento registrado", kinds(l, "PAIROK"))
        a.send("VOICE_JOIN", vc); l = await a.collect()
        check("sem celular: PS2 recebe 'PHONE 0'", any(x[0] == "PHONE" and x[1] == "0" for x in l))
        ph = Phone(); check("celular conecta pelo WebSocket", await ph.connect("ABCD2345"))
        pm = await ph.recv_all(); la = await a.collect(); lb = await b.collect()
        check("celular recebe 'join' do canal de voz", any(m["t"] == "join" and m["cid"] == vc for m in pm))
        check("PS2 e amigo veem o dono na chamada", any(x[0] == "VOICE" and x[1] == str(vc) and voice_uids(x).get(a.uid) == (0, 0) for x in lb))
        ph.send({"t": "speaking", "v": True}); lb = await b.collect()
        check("amigo ve 'falando' em tempo real", any(x[0] == "VOICE" and voice_uids(x).get(a.uid) == (1, 0) for x in lb))
        # segundo usuario com celular entra e eles trocam sinalizacao
        b.send("PAIR", "WXYZ6789"); await b.collect()
        ph2 = Phone(); await ph2.connect("WXYZ6789"); await ph2.recv_all()
        b.send("VOICE_JOIN", vc); await b.collect(); pm2 = await ph2.recv_all(); pm = await ph.recv_all()
        check("quem ja estava na call e avisado do novo par", any(m["t"] == "peer_join" and m["uid"] == b.uid for m in pm))
        check("novo par recebe a lista de quem esta na call", any(m["t"] == "join" and any(p["uid"] == a.uid for p in m["peers"]) for m in pm2))
        ph2.send({"t": "signal", "to": a.uid, "data": {"sdp": "oferta"}}); pm = await ph.recv_all()
        check("sinalizacao WebRTC e repassada entre celulares", any(m["t"] == "signal" and m["from"] == b.uid for m in pm))
        # o PS2 de Ana fecha (ex.: abriu um jogo pelo OPL) - a voz precisa continuar
        a.w.close(); await asyncio.sleep(0.4)
        ph2.send({"t": "speaking", "v": True}); lb = await b.collect()
        voice_lines = [x for x in lb if x[0] == "VOICE"]
        check("PS2 fechou: Ana CONTINUA na chamada", voice_lines and any(a.uid in voice_uids(x) for x in voice_lines))
        a2 = Ps2(); await a2.connect(); await a2.hello("Ana", 3, a.token)
        l2 = await a2.collect(0.2)
        a2.send("PING", "123"); l = await a2.collect()
        check("reconexao com token mantem a mesma conta", a2.uid == a.uid and any(x[0] == "PONG" for x in l))
        ph.close(); await asyncio.sleep(0.4); lb = await b.collect()
        check("celular fechou: Ana sai da chamada", any(x[0] == "VOICE" and a.uid not in voice_uids(x) for x in lb))
    finally:
        proc.terminate()
        err = proc.stderr.read().decode()
        if err.strip():
            print("--- erros do servidor ---\n" + err)
    print("\n%d/%d verificacoes passaram" % (sum(RESULTS), len(RESULTS)))
    return 0 if all(RESULTS) else 1


sys.exit(asyncio.run(main()))
