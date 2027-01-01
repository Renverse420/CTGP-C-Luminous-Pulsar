#!/usr/bin/env python3
"""
Direct Join's friend rooms as the room server knows them since Luminous Redux Beta 178 / CTGP Classic v5 Beta 66 (part of djserver.py, like
djtracks.py; without this file the server works as before, and the games fall back to the older messages).

A friend room goes on when its host is gone: another console of it hosts it then (the game's Network/HostSwitch.cpp). A room code stands
for the first host's address, so the server has to know the room itself:
  - a room is known by its number, which its first host's game makes up (DWC's group id: that player's profile id and a random part of seven
    digits). Everybody in the room has it, and nobody else: a player gets it with the answer that lets them into the room;
  - the room's host tells the server about it every 3 seconds. When another console does, the server decides who hosts it (see "Whose room
    is it"), and the room's code leads to that one from then on;
  - who lost the connection asks for the room by its number and is told where its host is now.

One datagram per message, big-endian. A header of 48 bytes:
   0  u32 magic    'PULR' (0x50554C52)
   4  u8  version  1
   5  u8  type     see below
   6  u16 flags
   8  u32 roomKey  the game build's room key (with its track list): only games of the same build meet
  12  u32 pid      the sender's profile id; from the server: the receiver's
  16  u32 token    the sender's token (djserver.py's "Whose room is it"); the server's answers repeat it
  20  u32 room     the room's number
  24  u32 ip       the sender's public address as it knows it, 0 if it doesn't. From the server: see the types
  28  u16 port     its game port
  30  u16 lanPort  its game port and address on its home network
  32  u32 lanIp
  36  u32 codeHi   the room's code as its host has it, 0 for none
  40  u32 codeLo
  44  u32 serial   a number of the sender's, which the answer repeats
Types:
  1 ROOM     host -> server: I host this room, and this is what it is (64 bytes follow, see INFO)
  2 MINE     server -> host: noted. ip/port: the host as others are told. codeHi/codeLo: the code that leads to this room, 0 if the
             one it sent is somebody else's (its first host has opened another room with it): the host takes one of its own then
  3 OTHERS   server -> host: another console hosts this room. flags 1: it has been heard from since this one first said that it does, so it is
             really there, and not just gone
  4 FIND     player -> server: where is this room's host?
  5 THERE    server -> player: ip/port, and lanIp/lanPort when both are in one home. flags 1: it hasn't been heard from for a while
  6 NOWHERE  server -> player: no such room, or nobody hosts it. flags 1: its host is gone just now, another may come: ask again
  7 COMING   server -> host: this player wants in (ip/port, lanIp/lanPort): send them a packet, so that your router lets theirs in
  8 LEFT     host -> server: I'm leaving this room
  9 LIST     player -> server, 1024 bytes, zeros after the header (so that no answer is longer than its question): which rooms are there? flags: 1
             the worldwide rooms, 2 the friend rooms whose host can be asked. codeLo: from which one on
 10 ROOMS    server -> player: a LISTING behind it. flags as asked
 11 ASK      player -> server, with an INFO behind it (who they are: players, VR, names): I'd like to come into the room of this id
             (room: the id it has in the list). Every 2 seconds until there is an answer
 12 ASKED    server -> host, with that INFO: this player would like to come in. serial: the player's number, for the answer. ip: their
             profile id. flags 1: the room is racing, so they come in at once and watch; the question is for the next vote
 13 ANSWER   host -> server: serial: the player's number. flags 1: yes, 0: no (also for one who watches already: the host has shown them out)
 14 WAIT     server -> player: the host has been asked
 15 COME     server -> player: come in. room: the room's number, and FIND does the rest. flags 1: to watch, see ASKED
 16 NO       server -> player: flags: 1 the host said no, 2 the room is gone, 3 the host didn't answer, 4 it is full
  17 KICKED   host -> server: I've put out the player at this address (ip): whoever comes from there can't take the room from me. No answer
INFO, after a ROOM's header:
   0  u8  consoles in the room, the host's included        1  u8  players in it
   2  u8  0 in the lobby, 1 at a vote, 2 in a race          3  u8  the race's number, from 1 (0 in the lobby)
   4  u8  races in the Grand Prix (0: not fixed)            5  u8  what it plays (the game's HostLiveMode)
   6  u8  flags: 1 hidden (not for lists), 2 somebody can come in now
   7  u8  zero
   8  u32 the host's VR
  12  two Mii names of 10 UTF-16 characters: the host's players
  52  12 bytes zero
LISTING, after a ROOMS' header:
   0  u16 rooms in all, u16 the number of the first one here, u16 rooms here, u16 worldwides (modes) here
   8  for each worldwide: u32 pool, u32 players in it, those who look for a room included
      for each room 40 bytes: u32 id (this server's, only for ASK and for a worldwide STATUS that wants this room), u32 pool (0: a friend room),
      u8 consoles, u8 players, u8 0 open or in the lobby, 1 at a vote, 2 in a race, u8 flags (1 closed for the moment, 2 full), u8 race,
      u8 races, u8 what it plays, u8 zero, u32 the host's rating, the host's Mii name of 10 UTF-16 characters
A list has no addresses, no profile ids, no room codes and no room numbers.

Whose room is it. Whoever has the room's number is or was in the room. The console that hosts it by the server's book keeps it while it is
there: nobody takes a room from a host that has players with it and is heard from. Another console gets it
  - when the old host said that it leaves, or wasn't heard from for 10 seconds (it sends every 3);
  - when the old host says that it is alone and the other one isn't: it lost the connection to the others, who went on without it. Not one
    whom the host has put out (KICKED): with the room's number alone they'd have the room, and everybody who types its code.
So a console that was cut off from the others for a while is told OTHERS, and its game can offer the way back into the room.
Nothing here says anything about a player to anybody but the room's own host and those who have its number, except what the list shows of
a room that isn't hidden. Addresses are never logged. Who asks for room after room that isn't there gets no answers any more for a while.

Who asks. A friend room is in the list as long as its host doesn't hide it (INFO's flag 1). Who isn't answered within a minute hears NO,
as if the host had said it. Whoever the host doesn't want can't ask that room again for 10 minutes, nor find it by its number, nor take
it over: by the address they come from.
"""

import logging
import secrets
import socket
import struct

log = logging.getLogger("djserver")

MAGIC = 0x50554C52
TAG = b"PULR"
VERSION = 1
HEADER = struct.Struct(">IBBHIIIIIHHIIII")
INFO = struct.Struct(">8BI20s20s12x")
assert (HEADER.size, INFO.size) == (48, 64)
LISTING = struct.Struct(">4H")
POOL = struct.Struct(">II")
ENTRY = struct.Struct(">II8BI20s")
assert ENTRY.size == 40
LIST_SIZE = 1024
LIST_ROOMS = 20  # in one answer: 48 + 8 + 8 * 8 + 20 * 40 = 920 bytes
LIST_POOLS = 8
ROOM, MINE, OTHERS, FIND, THERE, NOWHERE, COMING, LEFT, LIST, ROOMS, ASK, ASKED, ANSWER, WAIT, COME, NO, KICKED = range(1, 18)
OTHERS_THERE = 1
THERE_SILENT = 1
NOWHERE_WAIT = 1
INFO_HIDDEN, INFO_OPEN = 1, 2
LIST_WORLDWIDE, LIST_FRIENDS = 1, 2
ENTRY_CLOSED, ENTRY_FULL = 1, 2
ASKED_WATCHES = COME_WATCHES = ANSWER_YES = 1
NO_DENIED, NO_GONE, NO_SILENT, NO_FULL = 1, 2, 3, 4
PLACE_LOBBY, PLACE_VOTE, PLACE_RACE = 0, 1, 2

SILENT = 10.0  # seconds without a ROOM after which another console may have the room
HOSTLESS = 60.0  # seconds a room that its host left, or that has fallen silent, waits for another host
KEEP = 180.0  # seconds a room is kept without a word
MAX_ROOMS = 20000
MAX_CLAIMS = 12  # consoles in a room
MAX_CONSOLES = 12
ASK_TIME = 60.0  # seconds a host has for its answer
ASK_KEEP = 15.0  # seconds a player is kept who doesn't ask any more
DENIED_TIME = 600.0
MAX_ASKERS = 8  # of a room at a time
ID_KEEP = 600.0  # seconds a list's id is kept without being shown
MAX_KICKED = 32  # addresses of a room
MISS_TIME = 60.0
MAX_MISSES = 30  # rooms that aren't there, from one address in that time: a player asks every 2 seconds, and gives up after a few


def ip_to_int(text):
    return int.from_bytes(socket.inet_aton(text), "big")


def clean_name(raw):
    """The first of a packet's Mii names as a list may show it: whole, 20 bytes, and without characters that the game's texts give a meaning."""
    units = []
    for (unit,) in struct.iter_unpack(">H", raw[:20]):
        if unit == 0:
            break
        units.append(unit if unit >= 0x20 else 0x20)
    return struct.pack(">%dH" % len(units), *units).ljust(20, b"\0")


def clean_info(info):
    """A player's INFO as the host is shown it."""
    f = list(INFO.unpack(info))
    f[9], f[10] = clean_name(f[9]), clean_name(f[10])
    return INFO.pack(*f)


class Asker:
    """A player who asks a friend room's host whether they can come in."""
    __slots__ = ("addr", "pid", "token", "number", "info", "since", "last_seen", "answer", "watches")

    def __init__(self, number, now):
        self.number = number
        self.since = now
        self.answer = None  # True, False; None: none yet
        self.watches = False


class LiveRoom:
    __slots__ = ("addr", "public", "lan", "room_key", "number", "pid", "token", "code", "last_seen", "left", "consoles", "info", "claims", "askers", "denied", "kicked")

    def __init__(self, room_key, number):
        self.room_key, self.number = room_key, number
        self.code = 0  # the code that leads here
        self.left = False
        self.claims = {}  # (pid, token) of another console that says it hosts this room -> since when
        self.askers = {}  # (pid, token) -> Asker
        self.denied = {}  # the address of a player the host didn't want -> until when
        self.kicked = {}  # the address of a player the host has put out -> until when

    def is_denied(self, ip, now):
        return self.denied.get(ip, 0.0) > now

    def is_listed(self, now):
        return not self.left and now - self.last_seen <= SILENT and not self.info[6] & INFO_HIDDEN


class LiveRooms:
    def __init__(self, server):
        self.server = server  # djserver.RoomServer: its room codes, its socket
        self.rooms = {}  # (room key, number) -> LiveRoom
        self.ids = {}  # a list's id -> (what it stands for, when it was shown last)
        self.id_of = {}  # and back
        self.next_asker = secrets.randbits(31)
        self.misses = {}  # an address that asks for rooms that aren't there -> [how many, since when]
        self.counts = {"rooms": 0, "moved": 0, "found": 0, "lost": 0, "lists": 0, "asked": 0, "allowed": 0, "denied": 0}

    def send(self, addr, ptype, flags, room_key, pid, token, number, target=None, lan=None, code=0, serial=0, extra=b""):
        ip, port = (ip_to_int(target[0]), target[1]) if target is not None else (0, 0)
        lan_ip, lan_port = lan if lan is not None else (0, 0)
        self.server.transport.sendto(HEADER.pack(MAGIC, VERSION, ptype, flags, room_key, pid, token, number, ip, port, lan_port, lan_ip,
                                                 code >> 32, code & 0xFFFFFFFF, serial) + extra, addr)

    def on_packet(self, addr, data, now, public_endpoint):
        """A datagram that begins with this module's magic."""
        if len(data) not in (HEADER.size, HEADER.size + INFO.size, LIST_SIZE):
            return False
        (magic, version, ptype, flags, room_key, pid, token, number, ip, port, lan_port, lan_ip, code_hi, code_lo, serial) = HEADER.unpack_from(data)
        if magic != MAGIC or version != VERSION or pid == 0 or token == 0:
            return False
        if ptype == LIST and len(data) == LIST_SIZE:
            self.on_list(addr, room_key, pid, token, flags, code_lo, serial, now)
            return True
        if number == 0:
            return False
        public = public_endpoint(addr, ip, port)
        if ptype == ROOM and len(data) == HEADER.size + INFO.size:
            self.on_room(addr, public, (lan_ip, lan_port), room_key, pid, token, number, (code_hi << 32) | code_lo, serial, data[HEADER.size:], now)
        elif ptype == FIND and len(data) == HEADER.size:
            self.on_find(addr, public, (lan_ip, lan_port), room_key, pid, token, number, serial, now)
        elif ptype == LEFT and len(data) == HEADER.size:
            self.on_left(room_key, pid, token, number, now)
        elif ptype == ASK and len(data) == HEADER.size + INFO.size:
            self.on_ask(addr, room_key, pid, token, number, serial, data[HEADER.size:], now)
        elif ptype == KICKED and len(data) == HEADER.size:
            self.on_kicked(room_key, pid, token, number, ip, now)
        elif ptype == ANSWER and len(data) == HEADER.size:
            self.on_answer(room_key, pid, token, number, serial, bool(flags & ANSWER_YES), now)
        else:
            return False
        return True

    def get(self, room_key, number, now):
        room = self.rooms.get((room_key, number))
        if room is not None and now - room.last_seen > (HOSTLESS if room.left else KEEP):
            self.forget(room)
            return None
        return room

    def forget(self, room):
        self.rooms.pop((room.room_key, room.number), None)
        self.server.close_code(room.code, room.token)

    def on_room(self, addr, public, lan, room_key, pid, token, number, code, serial, info, now):
        consoles = max(1, min(info[0], MAX_CONSOLES))
        room = self.get(room_key, number, now)
        if room is not None and (room.token != token or room.pid != pid) and room.is_denied(addr[0], now):
            return
        if room is None:
            if len(self.rooms) >= MAX_ROOMS:
                return
            room = self.rooms[(room_key, number)] = LiveRoom(room_key, number)
            self.counts["rooms"] += 1
        elif room.token != token or room.pid != pid:
            is_gone = room.left or now - room.last_seen > SILENT
            if not is_gone and (room.consoles > 1 or consoles < 2 or room.kicked.get(addr[0], 0.0) > now):
                since = room.claims.get((pid, token))
                if since is None:
                    since = now
                    if len(room.claims) < MAX_CLAIMS:
                        room.claims[(pid, token)] = now
                self.send(addr, OTHERS, OTHERS_THERE if room.last_seen > since else 0, room_key, pid, token, number, serial=serial)
                return
            self.counts["moved"] += 1
            room.claims.clear()
            # the code moves with the room, unless its own address has another room by now
            if not self.server.move_code(room.code, room.token, addr, public, room_key, pid, token, now):
                room.code = 0
        room.addr, room.public, room.lan = addr, public, lan
        room.pid, room.token, room.last_seen, room.left = pid, token, now, False
        room.consoles, room.info = consoles, bytes(info)
        if room.code != 0 and not self.server.keep_code(room.code, addr, public, room_key, pid, token, now):
            room.code = 0  # taken back by the address it stands for
        if room.code == 0 and code != 0 and self.server.keep_code(code, addr, public, room_key, pid, token, now):
            room.code = code
        self.send(addr, MINE, 0, room_key, pid, token, number, target=public, code=room.code, serial=serial)

    def on_find(self, addr, public, lan, room_key, pid, token, number, serial, now):
        room = self.get(room_key, number, now)
        silent = now - room.last_seen if room is not None else 0.0
        if room is not None and room.is_denied(addr[0], now):
            self.counts["lost"] += 1
            self.send(addr, NOWHERE, 0, room_key, pid, token, number, serial=serial)
            return
        if room is None and self.misses_again(addr[0], now):
            return
        if room is None or room.left or room.pid == pid or silent > HOSTLESS:
            # its host is gone, or is this very player from before their game was started again: the others may still name another
            wait = room is not None and silent <= HOSTLESS
            self.counts["lost"] += 1
            self.send(addr, NOWHERE, NOWHERE_WAIT if wait else 0, room_key, pid, token, number, serial=serial)
            return
        self.counts["found"] += 1
        same_home = room.public[0] == public[0]
        self.send(addr, THERE, THERE_SILENT if silent > SILENT else 0, room_key, pid, token, number, target=room.public,
                  lan=room.lan if same_home else None, serial=serial)
        self.send(room.addr, COMING, 0, room_key, room.pid, room.token, number, target=public, lan=lan if same_home else None)

    def misses_again(self, ip, now):
        """One more question for a room that isn't there: True when there were too many from this address."""
        miss = self.misses.get(ip)
        if miss is None or now - miss[1] > MISS_TIME:
            miss = self.misses[ip] = [0, now]
        miss[0] += 1
        return miss[0] > MAX_MISSES

    def on_kicked(self, room_key, pid, token, number, ip, now):
        room = self.get(room_key, number, now)
        if room is None or room.token != token or room.pid != pid or ip == 0:
            return
        for old in [old for old, until in room.kicked.items() if until <= now]:
            del room.kicked[old]
        if len(room.kicked) < MAX_KICKED:
            room.kicked[socket.inet_ntoa(struct.pack(">I", ip))] = now + DENIED_TIME

    def on_left(self, room_key, pid, token, number, now):
        room = self.get(room_key, number, now)
        if room is None or room.token != token or room.pid != pid:
            return
        if room.consoles <= 1:
            self.forget(room)  # the last one
            return
        room.left = True
        room.last_seen = now

    # --- the lists ---

    def list_id(self, key, now):
        """A number for this room in the lists: it says nothing about the room, and stays the same."""
        number = self.id_of.get(key)
        if number is None:
            number = secrets.randbits(32)
            while number == 0 or number in self.ids:
                number = secrets.randbits(32)
            self.id_of[key] = number
        self.ids[number] = (key, now)
        return number

    def worldwide_rooms(self, room_key, now):
        """The worldwide rooms of this build's games (djserver.py's seekers): (pool, room number) -> its host's entry."""
        rooms = {}
        for seeker in self.server.seekers.values():
            if seeker.room_key != room_key or now - seeker.last_seen > self.server.ww_ttl or seeker.players < 2 or not seeker.flags & self.server.WW_HOST:
                continue
            key = (seeker.pool, seeker.group_id)
            if key not in rooms or rooms[key].last_seen < seeker.last_seen:  # a host that left isn't forgotten at once: the newer entry is the room's
                rooms[key] = seeker
        return rooms

    def worldwide_host(self, number, room_key, pool, now):
        """The host of the worldwide room with this id, None: it is gone."""
        key, _ = self.ids.get(number, (None, 0.0))
        if key is None or key[:3] != ("worldwide", room_key, pool):
            return None
        return self.worldwide_rooms(room_key, now).get(key[2:])

    def on_list(self, addr, room_key, pid, token, flags, first, serial, now):
        self.counts["lists"] += 1
        pools, entries = {}, []
        if flags & LIST_WORLDWIDE:
            for seeker in self.server.seekers.values():
                if seeker.room_key == room_key and now - seeker.last_seen <= self.server.ww_ttl and seeker.players < 2:
                    pools[seeker.pool] = pools.get(seeker.pool, 0) + 1
            for (pool, group_id), seeker in self.worldwide_rooms(room_key, now).items():
                members, roster_flags = self.server.roster_of(seeker, now)
                players = max(seeker.players, len(members))
                pools[pool] = pools.get(pool, 0) + players
                host = members[0] if members else {"name": "", "rating": None}
                place = PLACE_RACE if roster_flags & self.server.ROSTER_RACING else PLACE_VOTE if roster_flags & self.server.ROSTER_VOTING else PLACE_LOBBY
                state = (ENTRY_CLOSED if seeker.flags & self.server.WW_CLOSED else 0) | (ENTRY_FULL if seeker.players >= MAX_CONSOLES else 0)
                entries.append((-seeker.players, seeker.order, ENTRY.pack(
                    self.list_id(("worldwide", room_key, pool, group_id), now), pool, seeker.players, min(players, 255), place, state, 0, 0, 0, 0,
                    host["rating"] or 0, clean_name(host["name"].encode("utf-16-be", "replace")[:20].ljust(20, b"\0")))))
        if flags & LIST_FRIENDS:
            for room in self.rooms.values():
                if room.room_key != room_key or not room.is_listed(now) or room.is_denied(addr[0], now):
                    continue
                info = INFO.unpack(room.info)
                state = ENTRY_FULL if room.consoles >= MAX_CONSOLES else 0
                entries.append((-room.consoles, room.number, ENTRY.pack(
                    self.list_id(("friends", room_key, room.number), now), 0, room.consoles, info[1], min(info[2], PLACE_RACE), state, info[3], info[4],
                    info[5], 0, info[8], clean_name(info[9]))))
        entries.sort(key=lambda e: e[:2])  # the fullest first
        first = min(first, len(entries))
        here = entries[first:first + LIST_ROOMS]
        counts = sorted(pools.items())[:LIST_POOLS]
        body = LISTING.pack(len(entries), first, len(here), len(counts)) + b"".join(POOL.pack(*c) for c in counts) + b"".join(e[2] for e in here)
        self.send(addr, ROOMS, flags, room_key, pid, token, 0, serial=serial, extra=body)

    # --- a player asks a friend room's host ---

    def on_ask(self, addr, room_key, pid, token, number, serial, info, now):
        key, _ = self.ids.get(number, (None, 0.0))
        room = self.get(room_key, key[2], now) if key is not None and key[:2] == ("friends", room_key) else None
        reply = lambda ptype, flags=0, room_number=0: self.send(addr, ptype, flags, room_key, pid, token, room_number, serial=serial)
        if room is not None and room.is_denied(addr[0], now):
            reply(NO, NO_DENIED)
            return
        if room is None or not room.is_listed(now):
            reply(NO, NO_GONE)
            return
        asker = room.askers.get((pid, token))
        if asker is None:
            if room.consoles >= MAX_CONSOLES:
                reply(NO, NO_FULL)
                return
            for old in [old for old, a in room.askers.items() if now - a.last_seen > ASK_KEEP]:
                del room.askers[old]
            if len(room.askers) >= MAX_ASKERS:
                reply(WAIT)  # and the host hears of it when there is room for the question
                return
            self.next_asker = self.next_asker % 0x7FFFFFFF + 1
            asker = room.askers[(pid, token)] = Asker(self.next_asker, now)
            asker.watches = room.info[2] != PLACE_LOBBY
            asker.pid, asker.token = pid, token
            self.counts["asked"] += 1
        asker.addr, asker.last_seen = addr, now
        asker.info = clean_info(info)
        if asker.answer is None and not asker.watches and now - asker.since > ASK_TIME:
            self.deny(room, asker, now)
            reply(NO, NO_SILENT)
            return
        if asker.answer is None:
            self.send(room.addr, ASKED, ASKED_WATCHES if asker.watches else 0, room_key, room.pid, room.token, room.number,
                      target=(socket.inet_ntoa(struct.pack(">I", pid)), 0), serial=asker.number, extra=asker.info)
        if asker.answer or asker.watches:
            reply(COME, COME_WATCHES if asker.watches else 0, room.number)
        else:
            reply(WAIT)

    def on_answer(self, room_key, pid, token, number, asker_number, is_yes, now):
        room = self.get(room_key, number, now)
        if room is None or room.token != token or room.pid != pid:
            return
        for asker in room.askers.values():
            if asker.number != asker_number:
                continue
            if asker.answer is None:
                self.counts["allowed" if is_yes else "denied"] += 1
            if is_yes:
                asker.answer = True
                self.send(asker.addr, COME, COME_WATCHES if asker.watches else 0, room_key, asker.pid, asker.token, room.number)
            else:
                self.deny(room, asker, now)
                self.send(asker.addr, NO, NO_DENIED, room_key, asker.pid, asker.token, 0)
            return

    def deny(self, room, asker, now):
        asker.answer = False
        room.denied[asker.addr[0]] = now + DENIED_TIME

    def sweep(self, now):
        for ip in [ip for ip, miss in self.misses.items() if now - miss[1] > MISS_TIME]:
            del self.misses[ip]
        for room in [room for room in self.rooms.values() if now - room.last_seen > (HOSTLESS if room.left else KEEP)]:
            self.forget(room)
        for room in self.rooms.values():
            for ip in [ip for ip, until in room.denied.items() if until <= now]:
                del room.denied[ip]
            for key in [key for key, asker in room.askers.items() if now - asker.last_seen > DENIED_TIME]:
                del room.askers[key]
        for number in [number for number, (_, shown) in self.ids.items() if now - shown > ID_KEEP]:
            self.id_of.pop(self.ids.pop(number)[0], None)
