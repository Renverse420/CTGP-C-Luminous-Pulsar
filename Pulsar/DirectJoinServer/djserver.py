#!/usr/bin/env python3
"""
Direct Join room server (a "traversal server") for the Luminous Redux pack's Direct Join.

It introduces Direct Join hosts and guests to each other, so that nobody has to forward a port. A host registers
its room code here. When a guest looks the code up, the server tells the guest where the host is and tells the
host where the guest is. Both then send packets to each other at the same time, which opens their routers for
each other ("UDP hole punching"). Race traffic never goes through this server: it only introduces players.

It also finds worldwide rooms (see "Worldwide rooms" below): a game that looks for one is told which console to
join, and that console is told to expect it. The server only names consoles: who hosts a room, who is let in and
the races themselves are the games' own business.

Needs Python 3.7 or newer and nothing else. Run: python3 djserver.py --port 47800

Protocol: one 32-byte UDP datagram per message, big-endian (the Wii's byte order).
   0  u32 magic    'PULS' (0x50554C53)
   4  u8  version  1
   5  u8  type     see below
   6  u16 flags    0
   8  u32 roomKey  the game build's room key: a guest only finds rooms of the same build
  12  u32 pid      a profile id (the sender's, or the one named by the type)
  16  u32 codeHi   the 12-digit room code as a number: its high 32 bits
  20  u32 codeLo   its low 32 bits
  24  u32 ip       an IPv4 address, a.b.c.d = a<<24 | b<<16 | c<<8 | d (what it is depends on the type)
  28  u16 port
  30  u16 pad      0
Types:
  1 REGISTER        host -> server: this code is my room. The host sends it again every ~10 s, which also keeps
                    its router open for the server's punch requests. ip/port = the host's own public address as
                    it knows it (0 if it doesn't), see below.
  2 REGISTER_ACK    server -> host: ip/port = the host as other players will be told
  3 LOOKUP          guest -> server: where is the room with this code? The guest repeats it until the host answers.
                    ip/port = the guest's own public address as it knows it (0 if it doesn't).
  4 LOOKUP_ACK      server -> guest: ip/port = the host, pid = the host's
  5 LOOKUP_FAIL     server -> guest: no such room right now (or one of another build)
  6 PUNCH_REQUEST   server -> host: ip/port = a guest that wants in, pid = the guest's
  7 UNREGISTER      host -> server: the room is closed
  8 REGISTER_TAKEN  server -> host: another host (another pid) holds this code right now; pid = that host's

A player on the server's own network reaches it through their shared router, which passes the traffic on from
its home-network address (192.168.x.x and such): that address is no use to anyone else. For such a player, the
server tells the others the public address the game gave in its REGISTER/LOOKUP instead (and its game port,
which most routers keep as the public one). Its own replies still go where it sees the player.

Worldwide rooms: one 48-byte UDP datagram per message, big-endian.
   0  u32 magic     'PULW' (0x50554C57)
   4  u8  version   1
   5  u8  type      see below
   6  u8  players   STATUS: consoles in the sender's room, itself included (1 = alone). PEER: in the named one's room
   7  u8  flags     STATUS: 1 = can take a newcomer (it hosts a room, or looks alone), 2 = its room is closed for now
                    (a race is about to start), 4 = it looks for a room. NONE: 1 = a room exists, but is closed
   8  u32 roomKey   the game build's room key: only games of the same build meet
  12  u32 pid       the sender's profile id; in PEER and PUNCH the named console's
  16  u32 pool      which worldwide (mode and region): only games with the same number meet
  20  u32 groupId   STATUS: the sender's room (0 if none). PEER: the named console's
  24  u32 ip        STATUS: the sender's public address as it knows it (0 if it doesn't). PEER, PUNCH: the named console
  28  u16 port      STATUS: the sender's game port. PEER, PUNCH: the named console's
  30  u16 lanPort   STATUS: the sender's game port on its home network. PEER, PUNCH: the named console's, see lanIp
  32  u32 lanIp     STATUS: the sender's home-network address. PEER, PUNCH: the named console's, only when both are
                    behind the same public address (two consoles in one home), else 0
  36  u32 selfIp    from the server: where it sees the receiver, as the other players will be told
  40  u16 selfPort
  42  u16 count     from the server: players in this pool right now
  44  u32 token     STATUS: a random number the game keeps for its session; the answer repeats it (0 in PUNCH).
                    A game is known to the server by its profile id and the address it sends from, and while it
                    is there (heard from in the last 8 s) by this token as well: a STATUS for it with another is ignored
Types:
  1 STATUS  game -> server, every few seconds while it looks for a room or hosts one; once with flags 0 when it has
            joined somebody's room (the server then forgets it; it also does after 30 s without a STATUS)
  2 PEER    server -> a game that looks: join this console
  3 NONE    server -> a game that looks: nobody for you right now, ask again
  4 PUNCH   server -> the console named in a PEER: this one is coming, send it a packet so your router lets it in
  5 OK      server -> a game that doesn't look: noted
Who a game that looks is told to join: the fullest room that is open; if a room is only closed for a moment (its
race is starting), nobody, so that it waits for that room and everybody ends up together; else the console that
has been looking the longest, if that isn't the asker itself. So of two games that look, the newer joins the older.
"""

import argparse
import asyncio
import ipaddress
import logging
import socket
import struct
import time

MAGIC = 0x50554C53
VERSION = 1
PACKET = struct.Struct(">IBBHIIIIIHH")
assert PACKET.size == 32

REGISTER, REGISTER_ACK, LOOKUP, LOOKUP_ACK, LOOKUP_FAIL, PUNCH_REQUEST, UNREGISTER, REGISTER_TAKEN = range(1, 9)

MAX_CODE = 10 ** 12  # 12 decimal digits

log = logging.getLogger("djserver")


def ip_to_int(text):
    return int.from_bytes(socket.inet_aton(text), "big")


def int_to_ip(value):
    return socket.inet_ntoa(struct.pack(">I", value))


def is_public(ip_text):
    try:
        return ipaddress.ip_address(ip_text).is_global
    except ValueError:
        return False


def public_endpoint(addr, claimed_ip, claimed_port):
    """Where other players can reach a player the server sees at addr: addr itself, unless that is a home-network
    address (the player is on the server's own network) and the game gave a public address of its own."""
    if is_public(addr[0]) or claimed_ip == 0:
        return addr
    claimed = int_to_ip(claimed_ip)
    if not is_public(claimed):
        return addr
    return (claimed, claimed_port or addr[1])


class Room:
    __slots__ = ("addr", "public", "room_key", "pid", "last_seen")

    def __init__(self, addr, public, room_key, pid, now):
        self.addr = addr  # where the server sees the host: its own sends go there
        self.public = public  # where guests are told the host is (public_endpoint)
        self.room_key = room_key
        self.pid = pid
        self.last_seen = now


class RateLimiter:
    """A token bucket per source address: `rate` packets a second, `burst` at once."""

    def __init__(self, rate, burst):
        self.rate = rate
        self.burst = burst
        self.buckets = {}

    def allow(self, ip, now):
        tokens, last = self.buckets.get(ip, (self.burst, now))
        tokens = min(self.burst, tokens + (now - last) * self.rate)
        allowed = tokens >= 1.0
        self.buckets[ip] = (tokens - 1.0 if allowed else tokens, now)
        return allowed

    def forget_idle(self, now, idle):
        for ip in [ip for ip, (_, last) in self.buckets.items() if now - last > idle]:
            del self.buckets[ip]


class RoomServer(asyncio.DatagramProtocol):
    def __init__(self, ttl, max_rooms, limiter):
        self.ttl = ttl
        self.max_rooms = max_rooms
        self.limiter = limiter
        self.rooms = {}  # room code -> Room
        self.transport = None
        self.counts = {"registers": 0, "lookups": 0, "found": 0, "ignored": 0, "worldwide": 0, "introduced": 0,
                       "refused": 0}
        self.owners = {}  # room code -> when the address it stands for last registered it
        self.max_owners = 200000
        self.seekers = {}  # (room key, pool, pid, the address it sends from) -> Seeker
        self.seeker_order = 0
        self.ww_ttl = 30.0  # seconds a game is kept without a STATUS
        self.ww_patience = 150.0  # seconds a closed room keeps the others waiting for it
        self.ww_alive = 8.0  # seconds after a STATUS during which only the same token may speak for that game

    def connection_made(self, transport):
        self.transport = transport

    def error_received(self, exc):
        # an ICMP error for an earlier send (a player that went away): nothing to do
        log.debug("socket error: %s", exc)

    def datagram_received(self, data, addr):
        now = time.monotonic()
        if len(data) not in (PACKET.size, WW_PACKET.size) or not self.limiter.allow(addr[0], now):
            self.counts["ignored"] += 1
            return
        if len(data) == WW_PACKET.size:
            self.on_worldwide(addr, data, now)
            return
        magic, version, ptype, token_hi, room_key, pid, code_hi, code_lo, ip, port, token_lo = PACKET.unpack(data)
        code = (code_hi << 32) | code_lo
        if magic != MAGIC or version != VERSION or code >= MAX_CODE:
            self.counts["ignored"] += 1
            return
        if ptype == REGISTER:
            self.on_register(addr, public_endpoint(addr, ip, port), room_key, pid, code, now)
        elif ptype == LOOKUP:
            self.on_lookup(addr, public_endpoint(addr, ip, port), room_key, pid, code, now)
        elif ptype == UNREGISTER:
            self.on_unregister(addr, pid, code)
        else:
            self.counts["ignored"] += 1

    def send(self, addr, ptype, room_key, pid, code, target=None):
        ip, port = (ip_to_int(target[0]), target[1]) if target is not None else (0, 0)
        packet = PACKET.pack(MAGIC, VERSION, ptype, 0, room_key, pid, code >> 32, code & 0xFFFFFFFF, ip, port, 0)
        self.transport.sendto(packet, addr)

    def live_room(self, code, now):
        room = self.rooms.get(code)
        if room is not None and now - room.last_seen > self.ttl:
            del self.rooms[code]
            return None
        return room

    def on_register(self, addr, public, room_key, pid, code, now):
        self.counts["registers"] += 1
        room = self.live_room(code, now)
        if room is not None and room.pid != pid:
            self.send(addr, REGISTER_TAKEN, room_key, room.pid, code)
            return
        if room is None:
            if len(self.rooms) >= self.max_rooms:
                return
            self.rooms[code] = Room(addr, public, room_key, pid, now)
            log.debug("room %012d opened", code)
        else:
            room.addr = addr  # the host's router may have given it another port meanwhile
            room.public = public
            room.room_key = room_key
            room.last_seen = now
        self.send(addr, REGISTER_ACK, room_key, pid, code, public)

    def on_lookup(self, addr, public, room_key, pid, code, now):
        self.counts["lookups"] += 1
        room = self.live_room(code, now)
        if room is None or room.room_key != room_key:
            self.send(addr, LOOKUP_FAIL, room_key, pid, code)
            return
        self.counts["found"] += 1
        self.send(addr, LOOKUP_ACK, room_key, room.pid, code, room.public)
        self.send(room.addr, PUNCH_REQUEST, room_key, pid, code, public)

    def on_unregister(self, addr, pid, code):
        room = self.rooms.get(code)
        if room is None or not room.is_host(addr, pid, token):
            return
        if room.token == 0 and room.addr != addr:
            return  # no token: only from the very address the room is at
        del self.rooms[code]
        log.debug("room %012d closed", code)

    # --- worldwide rooms ---

    def ww_send(self, addr, ptype, players, flags, seeker_key, pid, group_id, target, lan, me, token):
        room_key, pool = seeker_key
        ip, port = (ip_to_int(target[0]), target[1]) if target is not None else (0, 0)
        lan_ip, lan_port = lan if lan is not None else (0, 0)
        packet = WW_PACKET.pack(WW_MAGIC, WW_VERSION, ptype, min(players, 255), flags, room_key, pid, pool, group_id,
                                ip, port, lan_port, lan_ip, ip_to_int(me[0]), me[1],
                                min(self.ww_count(seeker_key), 65535), token)
        self.transport.sendto(packet, addr)

    def ww_count(self, seeker_key):
        return sum(s.players for s in self.seekers.values() if (s.room_key, s.pool) == seeker_key)

    def on_worldwide(self, addr, data, now):
        (magic, version, ptype, players, flags, room_key, pid, pool, group_id, ip, port, lan_port, lan_ip,
         _self_ip, _self_port, _count, token) = WW_PACKET.unpack(data)
        if magic != WW_MAGIC or version != WW_VERSION or ptype != WW_STATUS or pid == 0:
            self.counts["ignored"] += 1
            return
        self.counts["worldwide"] += 1
        pool_key = (room_key, pool)
        # a game is its profile id at the address it sends from: nobody elsewhere can change or remove its entry, and
        # an entry made elsewhere with its profile id is not in its way
        key = (room_key, pool, pid, addr[0])
        public = public_endpoint(addr, ip, port)
        seeker = self.seekers.get(key)
        if seeker is not None and now - seeker.last_seen > self.ww_ttl:
            del self.seekers[key]
            seeker = None
        if seeker is not None and seeker.token != token:
            # another session than the one this entry belongs to: the same game started again, or somebody else behind
            # its address who uses its profile id. While the entry's own game is still there, it is left alone
            if seeker.addr != addr and now - seeker.last_seen <= self.ww_alive:
                self.counts["refused"] += 1
                return
            del self.seekers[key]
            seeker = None
        if flags & (WW_HOST | WW_WANT) == 0:  # it joined somebody's room, or left
            self.seekers.pop(key, None)
            self.ww_send(addr, WW_OK, 0, 0, pool_key, pid, 0, None, None, public, token)
            return
        if seeker is None:
            if len(self.seekers) >= self.max_rooms:
                return
            self.seeker_order += 1
            seeker = self.seekers[key] = Seeker(self.seeker_order)
        seeker.token = token
        seeker.addr = addr  # where the server sees it: its own sends go there
        seeker.public = public  # where the others are told it is
        seeker.lan = (lan_ip, lan_port)
        seeker.room_key, seeker.pool, seeker.pid = room_key, pool, pid
        seeker.group_id = group_id
        seeker.players = max(1, min(players, WW_MAX_PLAYERS))
        seeker.flags = flags
        seeker.last_seen = now
        if flags & WW_CLOSED:
            if seeker.closed_since is None:
                seeker.closed_since = now
        else:
            seeker.closed_since = None
        if not flags & WW_WANT:
            self.ww_send(addr, WW_OK, 0, 0, pool_key, pid, 0, None, None, public, token)
            return
        best, wait = self.ww_pick(seeker, now)
        if best is None:
            self.ww_send(addr, WW_NONE, 0, WW_BUSY if wait else 0, pool_key, pid, 0, None, None, public, token)
            return
        self.counts["introduced"] += 1
        # two consoles behind one public address (one home) reach each other at their home-network addresses
        same_home = best.public[0] == public[0]
        self.ww_send(addr, WW_PEER, best.players, 0, pool_key, best.pid, best.group_id, best.public,
                     best.lan if same_home else None, public, token)
        self.ww_send(best.addr, WW_PUNCH, 0, 0, pool_key, pid, 0, public, seeker.lan if same_home else None,
                     best.public, 0)

    def ww_pick(self, asker, now):
        """Who the asker should join (or None), and whether it should wait for a room that is only closed."""
        best = None
        wait = False
        lone = None
        for other in self.seekers.values():
            if other is asker or (other.room_key, other.pool) != (asker.room_key, asker.pool):
                continue
            if other.pid == asker.pid:  # its own profile id, listed from elsewhere: never somebody to join
                continue
            if now - other.last_seen > self.ww_ttl:
                continue
            alone_and_looking = other.players < 2 and other.flags & WW_WANT
            if alone_and_looking:
                if other.order < asker.order and (lone is None or other.order < lone.order):
                    lone = other
                continue
            if not other.flags & WW_HOST or other.players >= WW_MAX_PLAYERS:
                continue
            if other.flags & WW_CLOSED:
                if other.closed_since is not None and now - other.closed_since < self.ww_patience:
                    wait = True
                continue
            if best is None or (other.players, -other.order) > (best.players, -best.order):
                best = other
        if best is not None:
            return best, False
        if wait:
            return None, True
        return lone, False

    def sweep(self, now):
        for code in [code for code, room in self.rooms.items() if now - room.last_seen > self.ttl]:
            del self.rooms[code]
        for key in [key for key, seeker in self.seekers.items() if now - seeker.last_seen > self.ww_ttl]:
            del self.seekers[key]
        for code in [code for code, since in self.owners.items() if now - since >= OWNER_MEMORY]:
            del self.owners[code]
        self.limiter.forget_idle(now, 120.0)


async def serve(args):
    loop = asyncio.get_running_loop()
    server = RoomServer(args.ttl, args.max_rooms, RateLimiter(args.rate, args.burst))
    transport, _ = await loop.create_datagram_endpoint(lambda: server, local_addr=(args.host, args.port))
    log.info("Direct Join room server listening on UDP %s:%d", args.host, args.port)
    last_report = time.monotonic()
    try:
        while True:
            await asyncio.sleep(10)
            now = time.monotonic()
            server.sweep(now)
            if now - last_report >= args.report:
                c = server.counts
                hosting = sum(1 for s in server.seekers.values() if s.players >= 2)
                log.info("rooms open %d, worldwide rooms %d, looking %d | last %d min: registers %d, lookups %d"
                         " (found %d), worldwide messages %d (introductions %d), refused %d, ignored %d",
                         len(server.rooms), hosting, len(server.seekers) - hosting, round((now - last_report) / 60),
                         c["registers"], c["lookups"], c["found"], c["worldwide"], c["introduced"], c["refused"],
                         c["ignored"])
                for key in c:
                    c[key] = 0
                last_report = now
    finally:
        transport.close()


def main():
    parser = argparse.ArgumentParser(description="Direct Join room server (introduces hosts and guests).")
    parser.add_argument("--host", default="0.0.0.0", help="address to listen on (default: all)")
    parser.add_argument("--port", type=int, default=47800, help="UDP port to listen on (default: 47800)")
    parser.add_argument("--ttl", type=float, default=180.0, help="seconds a room is kept without a keep-alive")
    parser.add_argument("--max-rooms", type=int, default=20000, help="most rooms kept at once")
    parser.add_argument("--rate", type=float, default=20.0, help="packets a second allowed per address")
    parser.add_argument("--burst", type=float, default=40.0, help="packets at once allowed per address")
    parser.add_argument("--report", type=float, default=600.0, help="seconds between activity lines in the log")
    parser.add_argument("--verbose", action="store_true", help="log every room opened and closed")
    args = parser.parse_args()
    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(asctime)s %(levelname)s %(message)s")
    try:
        asyncio.run(serve(args))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
