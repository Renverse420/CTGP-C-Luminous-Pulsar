#!/usr/bin/env python3
"""
Checks a Direct Join room server from any PC: it plays a host and a guest on two sockets, and reports whether the
server registers the room, finds it, sends the punch request to the host, and closes it again. It also plays
somebody who wants the host's room for themselves, and reports whether the server keeps them out. Then it plays
three games that look for a worldwide room, and reports whether the server sends them to each other as it should,
and a friend room that goes on with another host. Last, it asks what a game's main menu asks: which beta is the newest, and for that beta's files, if it has any, for
each pack the server serves (Luminous Redux, CTGP Classic).

Run:  python3 check_server.py <server address> [port]      (port default 47800)
Example: python3 check_server.py 203.0.113.10
"""

import hashlib
import ipaddress
import random
import socket
import struct
import sys
import time

MAGIC = 0x50554C53
VERSION = 1
PACKET = struct.Struct(">IBBHIIIIIHH")
REGISTER, REGISTER_ACK, LOOKUP, LOOKUP_ACK, LOOKUP_FAIL, PUNCH_REQUEST, UNREGISTER, REGISTER_TAKEN = range(1, 9)
NAMES = {REGISTER_ACK: "REGISTER_ACK", LOOKUP_ACK: "LOOKUP_ACK", LOOKUP_FAIL: "LOOKUP_FAIL",
         PUNCH_REQUEST: "PUNCH_REQUEST", REGISTER_TAKEN: "REGISTER_TAKEN"}
TEST_ROOM_KEY = 0x7E57  # not a game build's key: a game never finds this test room

WW_MAGIC = 0x50554C57
WW_PACKET = struct.Struct(">IBBBBIIIIIHHIIHHI")
WW_STATUS, WW_PEER, WW_NONE, WW_PUNCH, WW_OK = range(1, 6)
WW_NAMES = {WW_PEER: "PEER", WW_NONE: "NONE", WW_PUNCH: "PUNCH", WW_OK: "OK"}
WW_HOST, WW_CLOSED, WW_WANT = 1, 2, 4

NEWS_MAGIC = 0x50554C55
NEWS_HEADER = struct.Struct(">IBBHII")
NEWS_QUESTION = 1024
NEWS_ASK, NEWS_NEWS, NEWS_NONE = 1, 2, 3
ANNOUNCEMENT = struct.Struct(">IHHIIHH")
ROOT, ROOTIS, GET, PART, GONE = range(7, 12)
GET_SIZE, PART_SIZE, PASS_SIZE, ID_SIZE = 64, 1024, 8, 16
RELEASE_ROOT = struct.Struct(">IHHIIII32s4I24s")
RELEASE_LIST = struct.Struct(">IHHII")
RELEASE_FILE = struct.Struct(">sBHI32s20s36s")
# the packs, by the last word of a news or file message's header (djserver.py's PACKS)
PACKS = {0: "", 0x29C: " (CTGP Classic)"}

LIVE_MAGIC = 0x50554C52  # djrooms.py's
LIVE_HEADER = struct.Struct(">IBBHIIIIIHHIIII")
LIVE_INFO = struct.Struct(">8BI20s20s12x")
ROOM, MINE, OTHERS, FIND, THERE, NOWHERE, COMING, LEFT = range(1, 9)
LIVE_NAMES = {MINE: "MINE", OTHERS: "OTHERS", THERE: "THERE", NOWHERE: "NOWHERE", COMING: "COMING"}
OLD_ROOMS = " - this djserver.py is from before Luminous Redux Beta 178, or djrooms.py isn't next to it: copy both over and restart it"

OLD_PACKS = " - this djserver.py is from before CTGP Classic: copy the new one over and restart it"


OLD_SERVER = " - this djserver.py is an older one, which lets anybody who knows a player's profile id speak for" \
             " that player: copy the new one over and restart it"


def packet(ptype, pid, code, ip="0.0.0.0", port=0, token=0):
    """token: the host's random number, which the server asks of whoever speaks for a room (REGISTER, UNREGISTER)."""
    ip_value = int.from_bytes(socket.inet_aton(ip), "big")
    return PACKET.pack(MAGIC, VERSION, ptype, token >> 16, TEST_ROOM_KEY, pid, code >> 32, code & 0xFFFFFFFF,
                       ip_value, port, token & 0xFFFF)


def receive(sock, expected):
    try:
        data, _ = sock.recvfrom(64)
    except socket.timeout:
        return None, "no answer"
    except OSError:  # Windows reports "nothing listens on that port" this way
        return None, "no answer (the port is closed)"
    if len(data) != PACKET.size:
        return None, "a %d-byte answer" % len(data)
    fields = PACKET.unpack(data)
    if fields[0] != MAGIC or fields[1] != VERSION:
        return None, "an answer of another protocol"
    if fields[2] != expected:
        return None, "%s instead of %s" % (NAMES.get(fields[2], fields[2]), NAMES[expected])
    return fields, None


class Game:
    """A game for the worldwide check: its socket, and the STATUS messages it sends."""

    def __init__(self, server, pool):
        self.server, self.pool = server, pool
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(3.0)
        self.sock.bind(("0.0.0.0", 0))
        self.port = self.sock.getsockname()[1]
        self.pid = random.randrange(1, 2 ** 31)
        self.token = random.randrange(1, 2 ** 32)

    def status(self, flags, players):
        self.sock.sendto(WW_PACKET.pack(WW_MAGIC, 1, WW_STATUS, players, flags, TEST_ROOM_KEY, self.pid, self.pool, 0,
                                        0, self.port, self.port, 0, 0, 0, 0, self.token), self.server)

    def receive(self, expected):
        """The answer's fields as a dict, or None and what went wrong."""
        try:
            data, _ = self.sock.recvfrom(64)
        except socket.timeout:
            return None, "no answer"
        except OSError:
            return None, "no answer (the port is closed)"
        if len(data) != WW_PACKET.size:
            return None, "a %d-byte answer" % len(data)
        f = WW_PACKET.unpack(data)
        if f[0] != WW_MAGIC or f[1] != 1:
            return None, "an answer of another protocol"
        if f[2] != expected:
            return None, "%s instead of %s" % (WW_NAMES.get(f[2], f[2]), WW_NAMES[expected])
        return {"players": f[3], "flags": f[4], "pid": f[6], "count": f[15]}, None


def check_worldwide(server, report):
    """Three games look for a worldwide room: the newer ones are sent to the oldest, and wait while its room is closed."""
    pool = random.randrange(1, 2 ** 31)  # a pool of its own: real games never see these
    a, b, c = Game(server, pool), Game(server, pool), Game(server, pool)

    def named(fields, error, game, what):
        if error or fields["pid"] == game.pid:
            return error
        return "it named another game than %s" % what

    a.status(WW_WANT | WW_HOST, 1)
    fields, error = a.receive(WW_NONE)
    if error == "no answer":
        error += " - this djserver.py is an older one, without worldwide rooms: copy the new one over and restart it"
    report("worldwide: the first game that looks is told to wait", fields, error)
    if error:
        return
    b.status(WW_WANT | WW_HOST, 1)
    fields, error = b.receive(WW_PEER)
    report("worldwide: a second game is sent to the first", fields, named(fields, error, a, "the first"))
    fields, error = a.receive(WW_PUNCH)
    report("worldwide: the first game is told the second is coming", fields, named(fields, error, b, "the second"))
    a.status(WW_WANT | WW_HOST, 1)
    fields, error = a.receive(WW_NONE)
    report("worldwide: the first game is never sent to the newer one", fields, error)
    # somebody else says "that one left" with the first game's profile id, but not its token
    stranger = Game(server, pool)
    stranger.pid = a.pid
    stranger.status(0, 1)
    time.sleep(0.3)
    c.status(WW_WANT | WW_HOST, 1)
    fields, error = c.receive(WW_PEER)
    error = named(fields, error, a, "the first")
    if error:
        error += OLD_SERVER
    report("worldwide: nobody else can take a game off the list", fields, error)
    (b if error else a).receive(WW_PUNCH)  # whoever was named is told that the third is coming
    c.status(0, 1)
    c.receive(WW_OK)
    a.status(WW_HOST, 2)  # the first two are a room now, hosted by the first
    fields, error = a.receive(WW_OK)
    report("worldwide: a room's host is noted", fields, error)
    b.status(0, 2)
    fields, error = b.receive(WW_OK)
    report("worldwide: a game that joined is forgotten", fields, error)
    c.status(WW_WANT | WW_HOST, 1)
    fields, error = c.receive(WW_PEER)
    error = named(fields, error, a, "the room's host")
    if not error and fields["players"] != 2:
        error = "it said the room has %d players instead of 2" % fields["players"]
    report("worldwide: a third game is sent to the room", fields, error)
    a.receive(WW_PUNCH)
    a.status(WW_HOST | WW_CLOSED, 2)  # the room's race is starting
    a.receive(WW_OK)
    time.sleep(0.3)
    c.status(WW_WANT | WW_HOST, 1)
    fields, error = c.receive(WW_NONE)
    if not error and not fields["flags"] & 1:
        error = "it didn't say that a room exists"
    report("worldwide: while the room is closed, the third game waits for it", fields, error)
    for game in (a, c):  # leave nothing behind
        game.status(0, 1)
        game.receive(WW_OK)


class Console:
    """A console of a friend room, for the check of djrooms.py: its socket, and what it sends about the room."""

    def __init__(self, server, number):
        self.server, self.number = server, number
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(3.0)
        self.sock.bind(("0.0.0.0", 0))
        self.pid, self.token = random.randrange(1, 2 ** 31), random.randrange(1, 2 ** 32)

    def send(self, ptype, consoles=0, pid=0):
        data = LIVE_HEADER.pack(LIVE_MAGIC, 1, ptype, 0, TEST_ROOM_KEY, pid or self.pid, self.token, self.number, 0, 0, 0, 0, 0, 0, 1)
        if consoles:
            data += LIVE_INFO.pack(consoles, consoles, 2, 1, 4, 0, 0, 0, 5000, b"", b"")
        self.sock.sendto(data, self.server)

    def receive(self, expected):
        """The answer's flags, address and port, or None and what went wrong."""
        try:
            data, _ = self.sock.recvfrom(256)
        except socket.timeout:
            return None, "no answer"
        except OSError:
            return None, "no answer (the port is closed)"
        if len(data) != LIVE_HEADER.size:
            return None, "a %d-byte answer" % len(data)
        f = LIVE_HEADER.unpack(data)
        if f[0] != LIVE_MAGIC or f[1] != 1:
            return None, "an answer of another protocol"
        if f[2] != expected:
            return None, "%s instead of %s" % (LIVE_NAMES.get(f[2], f[2]), LIVE_NAMES[expected])
        if f[5] != self.pid or f[6] != self.token:
            return None, "somebody else's profile id or token in it"
        return (f[3], f[8], f[9]), None


def check_live_rooms(server, report):
    """A friend room whose host leaves (djrooms.py): the next host gets it, and whoever looks for the room is sent there."""
    number = random.randrange(1, 2 ** 32)
    first, second, player = (Console(server, number) for _ in range(3))
    first.send(ROOM, consoles=3)
    at_first, error = first.receive(MINE)
    report("a friend room's host tells the server about it", at_first, error + OLD_ROOMS if error else None)
    if error:
        return
    second.send(ROOM, consoles=2)
    fields, error = second.receive(OTHERS)
    report("nobody else gets the room while its host is there", fields, error)

    def find(host, address, step):
        player.send(FIND)
        fields, error = player.receive(THERE)
        if not error and fields[1:] != address[1:]:
            error = "it sent the player to another address than the host's"
        report(step, fields, error)
        fields, error = host.receive(COMING)
        report("  and that host is told that a player comes", fields, error)

    find(first, at_first, "a player who knows the room is sent to its host")
    second.send(LEFT, pid=first.pid)  # with the host's profile id, but without its token
    time.sleep(0.3)
    find(first, at_first, "the host's profile id alone doesn't end its room")
    first.send(LEFT)
    time.sleep(0.3)
    second.send(ROOM, consoles=2)
    at_second, error = second.receive(MINE)
    report("its host leaves: the next one gets the room", at_second, error)
    if error:
        return
    find(second, at_second, "a player who knows the room is sent to the new host")
    second.send(ROOM, consoles=1)
    second.receive(MINE)
    for _ in range(2):  # as with "close the room": two sockets
        second.send(LEFT)
        time.sleep(0.3)
        player.send(FIND)
        fields, error = player.receive(NOWHERE)
        if not error:
            break
    report("the last one leaves: the room is gone", fields, error)


def check_news(server, report, pack=0):
    """Which beta is the newest? And a question that is too short, as somebody would send who wants long answers to go to another address."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(3.0)
    nonce = random.randrange(1, 2 ** 32)
    question = NEWS_HEADER.pack(NEWS_MAGIC, 1, NEWS_ASK, 0, nonce, pack)
    error, detail = None, ""
    sock.sendto(question + bytes(NEWS_QUESTION - len(question)), server)
    try:
        data, _ = sock.recvfrom(2048)
        magic, version, ptype, length, back, answer_pack = NEWS_HEADER.unpack_from(data) if len(data) >= NEWS_HEADER.size else [0] * 6
        if magic != NEWS_MAGIC or version != 1 or back != nonce or len(data) != NEWS_HEADER.size + length:
            error = "an answer of another protocol"
        elif answer_pack != pack:
            error = "an answer for another pack" + OLD_PACKS
        elif ptype == NEWS_NONE:
            detail = " (nothing is announced)"
        elif ptype != NEWS_NEWS or length < ANNOUNCEMENT.size:
            error = "an answer that makes no sense"
        else:
            fields = ANNOUNCEMENT.unpack_from(data, NEWS_HEADER.size)
            start = NEWS_HEADER.size + ANNOUNCEMENT.size
            detail = " (%s, announced %s)" % (data[start:start + fields[5]].decode("ascii", "replace"),
                                              time.strftime("%Y-%m-%d %H:%M", time.localtime(fields[4])))
    except (socket.timeout, OSError):
        error = "no answer - this djserver.py is an older one, which can't announce betas: copy the new one over and restart it"
    report("news%s: a game's main menu is told about the newest beta" % PACKS[pack], None, error, detail)
    if error or pack != 0:
        return
    sock.settimeout(1.0)
    sock.sendto(question, server)
    try:
        sock.recvfrom(2048)
        error = "it got one"
    except (socket.timeout, OSError):
        pass
    report("news: a question that is too short gets no answer", None, error)


def ask(sock, server, ptype, content=b"", size=NEWS_QUESTION, pack=0):
    """A question of the News family: its answer's type and content, or (None, b"") if there is none (or only one for another pack)."""
    nonce = random.randrange(1, 2 ** 32)
    question = NEWS_HEADER.pack(NEWS_MAGIC, 1, ptype, len(content), nonce, pack) + content
    for _ in range(3):
        try:
            sock.sendto(question + bytes(size - len(question)), server)
            while True:
                data, _ = sock.recvfrom(2048)
                if len(data) >= NEWS_HEADER.size:
                    magic, _version, answer, length, back, answer_pack = NEWS_HEADER.unpack_from(data)
                    if magic == NEWS_MAGIC and back == nonce and answer_pack == pack and len(data) == NEWS_HEADER.size + length:
                        return answer, data[NEWS_HEADER.size:]
        except (socket.timeout, OSError):
            pass
    return None, b""


def download(sock, server, game_pass, sha, size, pack=0):
    """A file as a game gets it, 32 parts at a time; None if parts are missing in the end."""
    count = (size + PART_SIZE - 1) // PART_SIZE
    parts = {}
    nonce = random.randrange(1, 2 ** 32)
    header = NEWS_HEADER.pack(NEWS_MAGIC, 1, GET, 0, nonce, pack) + game_pass + sha[:ID_SIZE]
    last = time.monotonic()
    sock.settimeout(0.3)
    while len(parts) < count and time.monotonic() - last < 5:
        for index in [i for i in range(count) if i not in parts][:32]:
            question = header + struct.pack(">I", index)
            sock.sendto(question + bytes(GET_SIZE - len(question)), server)
        try:
            for _ in range(32):
                data, _ = sock.recvfrom(2048)
                if len(data) > NEWS_HEADER.size + 4 and data[5] == PART and struct.unpack_from(">I", data, 8)[0] == nonce:
                    parts[struct.unpack_from(">I", data, NEWS_HEADER.size)[0]] = data[NEWS_HEADER.size + 4:]
                    last = time.monotonic()
                if len(parts) == count:
                    break
        except (socket.timeout, OSError):
            pass
    return b"".join(parts[i] for i in range(count)) if len(parts) == count else None


def check_release(server, report, pack=0):
    """The newest beta's files, as the window's Download button gets them."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(2.0)
    tag = PACKS[pack]
    step = "files%s: the main menu's window can ask for the newest beta's" % tag
    ptype, content = ask(sock, server, ROOT, pack=pack)
    if ptype is None:
        report(step, None, "no answer - this djserver.py is an older one, which can't give files" + (OLD_PACKS if pack else ": copy the new one over and restart it"))
        return
    if ptype != ROOTIS or len(content) not in (PASS_SIZE, PASS_SIZE + RELEASE_ROOT.size + 256):
        report(step, None, "an answer that makes no sense")
        return
    if len(content) == PASS_SIZE:
        report(step, None, None, " (there are none)")
        return
    game_pass = content[:PASS_SIZE]
    fields = RELEASE_ROOT.unpack_from(content, PASS_SIZE)
    list_size, list_hash = fields[6], fields[7]
    report(step, None, None, " (%s, for packs from beta %d on)" % (fields[12].rstrip(b"\0").decode("ascii", "replace"), fields[5]))

    files = download(sock, server, game_pass, list_hash, list_size, pack)
    error = "parts of it are missing" if files is None else None if hashlib.sha256(files).digest() == list_hash else "it isn't the one the maker signed"
    report("files%s: their list is the maker's" % tag, None, error, "" if error else " (%d files)" % RELEASE_LIST.unpack_from(files)[2])
    if not error:
        _region, _kind, _zero, size, sha, _sha1, _path = RELEASE_FILE.unpack_from(files, RELEASE_LIST.size)
        began = time.monotonic()
        data = download(sock, server, game_pass, sha, size, pack)
        error = "parts of it are missing" if data is None else None if hashlib.sha256(data).digest() == sha else "it isn't the one in the list"
        report("files%s: the first one arrives whole" % tag, None, error, " (%d KB in %.1f s)" % (size >> 10, time.monotonic() - began))

    sock.settimeout(1.0)
    ptype, content = ask(sock, server, GET, bytes(PASS_SIZE) + list_hash[:ID_SIZE] + bytes(4), GET_SIZE, pack)
    report("files%s: nobody gets any without a pass" % tag, None, None if ptype == GONE and content[:1] == b"\1" else "it answered otherwise")


def tcp_file(server, sha_id, pack=0):
    """(status, bytes, seconds) of a file over TCP as a game from Beta 112 on asks for it (djserver.py's "Files over TCP"); None without a connection"""
    try:
        conn = socket.create_connection(server, timeout=5)
    except OSError:
        return None
    try:
        began = time.monotonic()
        conn.sendall(struct.pack(">IBBHII16sII24x", 0x50554C54, 1, 1, 0, pack, 0, sha_id, 0, 0))
        head = b""
        while len(head) < 16:
            chunk = conn.recv(16 - len(head))
            if not chunk:
                return None
            head += chunk
        _magic, _version, status, _zero, size, _whole = struct.unpack(">IBBHII", head)
        data = b""
        while status == 0 and len(data) < size:
            chunk = conn.recv(1 << 16)
            if not chunk:
                break
            data += chunk
        return status, data, time.monotonic() - began
    except OSError:
        return None
    finally:
        conn.close()


def check_tcp(server, report):
    """Luminous Redux's newest files over TCP, as the games from Beta 112 on get them; a note only if the port doesn't answer (older servers, a closed firewall)"""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.settimeout(2.0)
    ptype, content = ask(sock, server, ROOT)
    root = content[PASS_SIZE:] if ptype == ROOTIS and len(content) == PASS_SIZE + RELEASE_ROOT.size + 256 else b""
    list_size, list_hash = (RELEASE_ROOT.unpack_from(root)[6], RELEASE_ROOT.unpack_from(root)[7]) if root else (0, bytes(32))
    got = tcp_file(server, list_hash[:ID_SIZE])
    if got is None:
        print("note  files over TCP: TCP port %d doesn't answer: the games from Beta 112 on take the UDP parts (a djserver.py from before Beta 112, or the port is"
              " closed in a firewall)" % server[1])
        return
    if not root:
        report("files over TCP (Beta 112): the port answers", None, None if got[0] == 2 else "an answer that makes no sense (%d)" % got[0], " (no release to get)")
        return
    error = None if got[0] == 0 and hashlib.sha256(got[1]).digest() == list_hash else "a wrong answer (status %d, %d bytes)" % (got[0], len(got[1]))
    report("files over TCP (Beta 112): the list arrives whole", None, error)
    if error:
        return
    _region, _kind, _zero, size, sha, _sha1, _path = RELEASE_FILE.unpack_from(got[1], RELEASE_LIST.size)
    got = tcp_file(server, sha[:ID_SIZE])
    error = "no connection" if got is None else None if got[0] == 0 and hashlib.sha256(got[1]).digest() == sha else "it isn't the one in the list"
    report("files over TCP (Beta 112): the first one arrives whole", None, error, "" if error else " (%d KB in %.1f s)" % (size >> 10, got[2]))


def endpoint(fields):
    return "%s:%d" % (socket.inet_ntoa(struct.pack(">I", fields[8])), fields[9])


def is_public(ip_text):
    try:
        return ipaddress.ip_address(ip_text).is_global
    except ValueError:
        return False


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    server = (socket.gethostbyname(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else 47800)
    host = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    guest = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    for sock in (host, guest):
        sock.settimeout(3.0)
        sock.bind(("0.0.0.0", 0))
    host_port, guest_port = host.getsockname()[1], guest.getsockname()[1]
    code = random.randrange(10 ** 11, 10 ** 12)
    host_pid, guest_pid = random.randrange(1, 2 ** 31), random.randrange(1, 2 ** 31)
    host_token = random.randrange(1, 2 ** 32)
    ok = True

    def report(step, fields, error, detail=""):
        nonlocal ok
        if error:
            ok = False
            print("FAIL  %s: %s" % (step, error))
        else:
            print("ok    %s%s" % (step, detail))

    def expect(fields, error, wanted):
        if error or endpoint(fields) == wanted:
            return error
        return "it said %s instead of %s" % (endpoint(fields), wanted)

    print("Checking the room server at %s:%d (test room %012d)" % (server[0], server[1], code))
    host.sendto(packet(REGISTER, host_pid, code, token=host_token), server)
    fields, error = receive(host, REGISTER_ACK)
    report("register", fields, error, "" if error else " (it sees this PC at %s)" % endpoint(fields))
    if error:
        print("\nThe server didn't answer: check that it runs, and that UDP port %d is open in the cloud firewall"
              " AND in the server's own firewall." % server[1])
        return 1

    # A server on this PC's own network sees it at a home-network address (its router's, say). The game then also
    # sends its public address, and the server must tell the other players that one: played here with the server's
    # address, which is this network's public address when the server runs at home.
    claim = None
    if not is_public(endpoint(fields).split(":")[0]):
        print("note  that is a home-network address: the server runs on this PC's own network")
        if is_public(server[0]):
            claim = server[0]
        else:
            print("note  give the server's public name or address to also check what players here are told")

    if claim is not None:
        host.sendto(packet(REGISTER, host_pid, code, claim, host_port, host_token), server)
        fields, error = receive(host, REGISTER_ACK)
        wanted = "%s:%d" % (claim, host_port)
        error = expect(fields, error, wanted)
        if error and fields is not None:
            error += " - this djserver.py is an older one: copy the new one over and restart it"
        report("a host on the server's network is shown at its public address", fields, error,
               "" if error else " (%s)" % wanted)
        if error:
            claim = None  # the rest is checked as before

    guest.sendto(packet(LOOKUP, guest_pid, code, claim or "0.0.0.0", guest_port if claim else 0), server)
    fields, error = receive(guest, LOOKUP_ACK)
    if claim is not None:
        error = expect(fields, error, "%s:%d" % (claim, host_port))
    report("lookup", fields, error, "" if error else " (host at %s)" % endpoint(fields))
    fields, error = receive(host, PUNCH_REQUEST)
    if claim is not None:
        error = expect(fields, error, "%s:%d" % (claim, guest_port))
    report("punch request to the host", fields, error, "" if error else " (guest at %s)" % endpoint(fields))

    # Somebody who knows the host's profile id (everybody the host plays with does) says the room is theirs: from
    # the guest's socket, without the host's token. The server must keep the room where it is.
    other_token = host_token ^ 0x5A5A5A5A
    guest.sendto(packet(REGISTER, host_pid, code, token=other_token), server)
    fields, error = receive(guest, REGISTER_TAKEN)
    if error and fields is None and "REGISTER_ACK" in error:
        error += OLD_SERVER
        # that server has moved the room to the guest's socket: back to the host's, for the checks that follow
        host.sendto(packet(REGISTER, host_pid, code, claim or "0.0.0.0", host_port if claim else 0, host_token), server)
        receive(host, REGISTER_ACK)
    report("the host's profile id alone doesn't get somebody else the room", fields, error)
    guest.sendto(packet(UNREGISTER, host_pid, code, token=other_token), server)
    time.sleep(0.3)
    guest.sendto(packet(LOOKUP, guest_pid, code), server)
    fields, error = receive(guest, LOOKUP_ACK)
    if not error and fields[5] != 0:
        error = "it passes the host's profile id on" + OLD_SERVER
    report("nor does it close the room", fields, error)
    receive(host, PUNCH_REQUEST)

    host.sendto(packet(REGISTER, random.randrange(1, 2 ** 31), code), server)  # someone else claiming the code
    fields, error = receive(host, REGISTER_TAKEN)
    report("a second host can't take the code", fields, error)

    # The close and the lookup leave from two sockets at once: the network may swap them, or lose one. So wait a
    # moment between them, and try once more before calling it a failure.
    for _ in range(2):
        host.sendto(packet(UNREGISTER, host_pid, code, token=host_token), server)
        time.sleep(0.5)
        guest.sendto(packet(LOOKUP, guest_pid, code), server)
        fields, error = receive(guest, LOOKUP_FAIL)
        if not error:
            break
    report("close the room", fields, error)

    check_worldwide(server, report)
    check_live_rooms(server, report)
    for pack in PACKS:
        check_news(server, report, pack)
        check_release(server, report, pack)
    check_tcp(server, report)

    print("\nAll good: the server works." if ok else "\nSomething failed (see above).")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
