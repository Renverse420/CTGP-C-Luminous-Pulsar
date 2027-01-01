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
  1 ROOM     host -> server: I host this room, and this is what it is (64 bytes follow, see INFO). Behind the answer comes an ASKED again, for a
             player who watches and hasn't been answered yet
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
             (room: the id it has in the list). Every 2 seconds until there is an answer. flags 1: not any more (no answer)
 12 ASKED    server -> host, with that INFO: this player would like to come in. serial: the player's number, for the answer. ip: their
             profile id, as they say. flags 1: the room isn't in its lobby, so they come in at once and watch; the question is for the next
             vote. lanIp: then, the address they come from: only whoever is in the room from there is the one this is about. flags 2: they don't
             want to any more, or have come with the room's code
 13 ANSWER   host -> server: serial: the player's number. flags 1: yes, 0: no (also for one who watches already: the host has shown them out)
 14 WAIT     server -> player: the host has been asked
 15 COME     server -> player: come in. room: the room's number, and FIND does the rest. flags 1: to watch, see ASKED
 16 NO       server -> player: flags: 1 the host said no, 2 the room is gone, 3 the host didn't answer, 4 it is full, 5 this address has
             looked into many racing rooms lately
 17 KICKED   host -> server: I've put out the player at this address (ip; serial: their profile id): whoever comes from there can't take the
             room from me, nor ask to come in for a while. No answer
INFO, after a ROOM's header:
   0  u8  consoles in the room, the host's included        1  u8  players in it
   2  u8  0 in the lobby, 1 at a vote, 2 in a race          3  u8  the race's number, from 1 (0 in the lobby)
   4  u8  races in the Grand Prix (0: not fixed)            5  u8  what it plays (the game's HostLiveMode)
   6  u8  flags: 1 hidden (not for lists), 2 somebody can come in now, 4 the host is in another menu just now, where no question shows up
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
A list has no addresses, no profile ids, no room codes and no room numbers. Full rooms come last, and no more than 3 rooms of one address are
in it, so that one computer can't push the others out.

Whose room is it. Whoever has the room's number is or was in the room. The console that hosts it by the server's book keeps it while it is
there: nobody takes a room from a host that has players with it and is heard from. Another console gets it
  - when the old host said that it leaves, or wasn't heard from for 10 seconds (it sends every 3);
  - when the old host says that it is alone and the other one isn't: it lost the connection to the others, who went on without it. Not one
    whom the host has put out (KICKED).
Once somebody has come in to watch or was put out, the room only goes at once to an address that the server knows from it: a host's, one that
has looked up its code, or one that its host has let in. Another one gets it when its host is gone and nobody has said for 10 more seconds
that they host it.
So a console that was cut off from the others for a while is told OTHERS, and its game can offer the way back into the room.
Nothing here says anything about a player to anybody but the room's own host and those who have its number, except what the list shows of
a room that isn't hidden. Addresses are never logged. Who asks for room after room that isn't there gets no answers any more for a while.

Who asks. A friend room is in the list as long as its host doesn't hide it (INFO's flag 1). Who isn't answered within a minute hears NO (3),
and can't ask that room again for 10 minutes. The time in which the host can't see the question (flag 4) doesn't count, up to 5 minutes.
Whoever the host doesn't want can't ask either, nor find the room by its number, nor take it over: that goes by the address they come from, and
in the host's own home by their profile id. Who waits for an answer when the races start comes in to watch. One address only gets into a few
racing rooms in a while without having been let in (may_watch).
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
INFO_HIDDEN, INFO_OPEN, INFO_BUSY = 1, 2, 4
LIST_WORLDWIDE, LIST_FRIENDS = 1, 2
ENTRY_CLOSED, ENTRY_FULL = 1, 2
ASKED_WATCHES = COME_WATCHES = ANSWER_YES = ASK_BACK = 1
ASKED_BACK = 2
NO_DENIED, NO_GONE, NO_SILENT, NO_FULL, NO_LATER = 1, 2, 3, 4, 5
PLACE_LOBBY, PLACE_VOTE, PLACE_RACE = 0, 1, 2

SILENT = 10.0  # seconds without a ROOM after which another console may have the room
HOSTLESS = 60.0  # seconds a room that its host left, or that has fallen silent, waits for another host
KEEP = 180.0  # seconds a room is kept without a word
MAX_ROOMS = 20000
MAX_CLAIMS = 12  # consoles in a room
MAX_CONSOLES = 12
ASK_TIME = 60.0  # seconds a host has for its answer, those in which it can't see the question not counted
ASK_LONGEST = 300.0  # all of them together
ASK_KEEP = 15.0  # seconds after which a player who waited for an answer, and asks again, is asked about anew
DENIED_TIME = 600.0
MAX_ASKERS = 16  # of a room at a time
MAX_ASKERS_HOME = 2  # of them from one address
ID_KEEP = 600.0  # seconds a list's id is kept without being shown
MAX_KICKED = 64  # addresses and profile ids of a room
STRANGER_WAIT = 10.0  # seconds longer that a room without a host waits for those whom its host has let in
MAX_STRANGERS = MAX_TRUSTED = 64
MAX_LISTED_HOME = 3  # rooms of one address in a list
MAX_SEARCHING_HOME = 12  # of those who look for a worldwide room, from one address, as many count as players
WATCHED_TIME = 600.0
MAX_WATCHED = 8  # different racing rooms, for one address in that time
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
    __slots__ = ("addr", "public", "pid", "token", "number", "serial", "info", "since", "last_seen", "waited", "told", "answer", "answered", "reason", "watches")

    def __init__(self, pid, token, number, now):
        self.pid, self.token = pid, token
        self.number = number
        self.since = self.last_seen = now
        self.waited = 0.0  # of ASK_TIME
        self.told = 0.0  # when the host heard of them last
        self.answer = None  # True, False; None: none yet
        self.answered = 0.0
        self.reason = 0  # with False: NO_...
        self.watches = False  # the room isn't in its lobby: in at once, and the question is for the next vote

    def is_refused(self, now):
        return self.answer is False and now - self.answered < DENIED_TIME


class LiveRoom:
    __slots__ = ("addr", "public", "lan", "room_key", "number", "pid", "token", "code", "last_seen", "left", "consoles", "info", "claims", "askers", "denied", "unanswered", "kicked",
                 "strangers", "trusted")

    def __init__(self, room_key, number):
        self.room_key, self.number = room_key, number
        self.code = 0  # the code that leads here
        self.left = False
        self.claims = {}  # (pid, token) of another console that says it hosts this room -> since when
        self.askers = {}  # (pid, token) -> Asker
        self.denied = {}  # whom the host didn't want (who()) -> until when
        self.unanswered = {}  # (address, profile id) of a player whom the host didn't answer -> until when
        self.kicked = {}  # the address, and the profile id, of a player the host has put out -> until when
        self.strangers = {}  # the address of a player who has the room's number without the host's yes: watches, or was put out -> since when
        self.trusted = {}  # an address that hosted this room, looked up its code or was let in -> since when

    def trust(self, ip, now):
        self.strangers.pop(ip, None)
        self.trusted.pop(ip, None)  # to the end: the one from the longest time ago goes first
        self.trusted[ip] = now
        if len(self.trusted) > MAX_TRUSTED:
            del self.trusted[next(iter(self.trusted))]

    def distrust(self, ip, now):
        self.trusted.pop(ip, None)
        if ip in self.strangers or len(self.strangers) < MAX_STRANGERS:
            self.strangers[ip] = now

    def who(self, ip, pid):
        """Whom an answer of the host is about: their address. In the host's own home that is everybody's, so their profile id there."""
        return pid if ip == self.addr[0] else ip

    def is_denied(self, ip, pid, token, now):
        """Whether the host didn't want this player here: by where they come from, or as the very player who asked (their address can change)."""
        asker = self.askers.get((pid, token))
        return self.denied.get(self.who(ip, pid), 0.0) > now or (asker is not None and asker.reason == NO_DENIED and asker.is_refused(now))

    def is_kicked(self, ip, pid, now):
        return self.kicked.get(self.who(ip, pid), 0.0) > now

    def is_racing(self):
        return self.info[2] != PLACE_LOBBY

    def is_unanswered(self, ip, pid, now):
        return self.unanswered.get((ip, pid), 0.0) > now

    def is_listed(self, now):
        return not self.left and now - self.last_seen <= SILENT and not self.info[6] & INFO_HIDDEN


class LiveRooms:
    def __init__(self, server):
        self.server = server  # djserver.RoomServer: its room codes, its socket
        self.rooms = {}  # (room key, number) -> LiveRoom
        self.by_code = {}  # a room's code -> LiveRoom
        self.lookups = {}  # a code that leads to no LiveRoom yet (its host is still opening it) -> {who has looked it up: when}
        self.ids = {}  # a list's id -> (what it stands for, when it was shown last)
        self.id_of = {}  # and back
        self.next_asker = secrets.randbits(31)
        self.max_listed_home = MAX_LISTED_HOME  # (tests have all their consoles at one address)
        self.misses = {}  # an address that asks for rooms that aren't there -> [how many, since when]
        self.watched = {}  # an address -> {(room key, number) of a racing room it got into without having been let in: when}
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
            self.on_ask(addr, public, room_key, pid, token, number, serial, data[HEADER.size:], now, bool(flags & ASK_BACK))
        elif ptype == KICKED and len(data) == HEADER.size:
            self.on_kicked(room_key, pid, token, number, ip, serial, now)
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
        self.set_code(room, 0)

    def set_code(self, room, code):
        if self.by_code.get(room.code) is room:
            del self.by_code[room.code]
        room.code = code
        if code != 0:
            self.by_code[code] = room
            for ip, when in self.lookups.pop(code, {}).items():
                room.trust(ip, when)

    def on_code(self, code, ip, pid, now):
        """Somebody has looked up a room's code (djserver.py): whoever has that was asked in."""
        room = self.by_code.get(code)
        if room is None:
            early = self.lookups.setdefault(code, {})
            if ip in early or len(early) < MAX_TRUSTED:
                early[ip] = now
            return
        if not room.is_kicked(ip, pid, now):
            room.trust(ip, now)
        for asker in [asker for asker in room.askers.values() if asker.addr[0] == ip and asker.pid == pid]:
            self.take_back(room, asker)

    def take_back(self, room, asker):
        """A question that is none any more: the host's game forgets it, too."""
        del room.askers[(asker.pid, asker.token)]
        if asker.answer is None:
            self.tell_host(room, asker, 0.0, ASKED_BACK)

    def on_room(self, addr, public, lan, room_key, pid, token, number, code, serial, info, now):
        consoles = max(1, min(info[0], MAX_CONSOLES))
        room = self.get(room_key, number, now)
        if room is not None and (room.token != token or room.pid != pid) and room.is_denied(addr[0], pid, token, now):
            return
        if room is None:
            if len(self.rooms) >= MAX_ROOMS:
                return
            room = self.rooms[(room_key, number)] = LiveRoom(room_key, number)
            self.counts["rooms"] += 1
        elif room.token != token or room.pid != pid:
            silence = now - room.last_seen
            is_stranger = bool(room.strangers) and addr[0] not in room.trusted
            is_gone = (room.left or silence > SILENT) if not is_stranger else silence > STRANGER_WAIT + (0.0 if room.left else SILENT)
            if not is_gone and (room.consoles > 1 or consoles < 2 or is_stranger or room.kicked.get(addr[0], 0.0) > now):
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
                self.set_code(room, 0)
        room.addr, room.public, room.lan = addr, public, lan
        room.pid, room.token, room.last_seen, room.left = pid, token, now, False
        room.consoles, room.info = consoles, bytes(info)
        if addr[0] not in room.trusted:
            room.trust(addr[0], now)
        if room.code != 0 and not self.server.keep_code(room.code, addr, public, room_key, pid, token, now):
            self.set_code(room, 0)  # taken back by the address it stands for
        if room.code == 0 and code != 0 and self.server.keep_code(code, addr, public, room_key, pid, token, now):
            self.set_code(room, code)
        self.send(addr, MINE, 0, room_key, pid, token, number, target=public, code=room.code, serial=serial)
        # who watches doesn't ask again: the host could have missed it, or is another one by now. One at a time, so that the answer stays short
        waiting = [asker for asker in room.askers.values() if asker.watches and asker.answer is None and now - asker.since < DENIED_TIME]
        if waiting:
            self.tell_host(room, min(waiting, key=lambda asker: asker.told), now)

    def on_find(self, addr, public, lan, room_key, pid, token, number, serial, now):
        room = self.get(room_key, number, now)
        silent = now - room.last_seen if room is not None else 0.0
        if room is not None and room.is_denied(addr[0], pid, token, now):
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

    def on_kicked(self, room_key, pid, token, number, ip, kicked_pid, now):
        room = self.get(room_key, number, now)
        if room is None or room.token != token or room.pid != pid or ip == 0:
            return
        for old in [old for old, until in room.kicked.items() if until <= now]:
            del room.kicked[old]
        address = socket.inet_ntoa(struct.pack(">I", ip))
        for who in (address, kicked_pid):  # (0: the host's game is older than Beta 180)
            if who != 0 and len(room.kicked) < MAX_KICKED:
                room.kicked[who] = now + DENIED_TIME
        if address != room.addr[0]:
            room.distrust(address, now)
        # whoever was let in before: that doesn't count any more
        for key in [key for key, asker in room.askers.items() if asker.answer is not False and address in (asker.addr[0], asker.public[0])
                    or asker.pid == kicked_pid and asker.addr[0] == room.addr[0]]:
            del room.askers[key]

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
        return {key[1:]: seeker for key, seeker in self.server.ww_rooms(now, room_key).items() if seeker.pool in self.server.WW_POOLS}

    def worldwide_host(self, number, room_key, pool, now):
        """The host of the worldwide room with this id, None: it is gone."""
        key, _ = self.ids.get(number, (None, 0.0))
        if key is None or key[:3] != ("worldwide", room_key, pool):
            return None
        self.ids[number] = (key, now)  # somebody waits for it: the number stays good, also if nobody looks at a list meanwhile
        return self.worldwide_rooms(room_key, now).get(key[2:])

    def on_list(self, addr, room_key, pid, token, flags, first, serial, now):
        self.counts["lists"] += 1
        pools, entries, homes, searching = {}, [], {}, {}

        def is_one_more(home, count, most):  # of this address
            count[home] = count.get(home, 0) + 1
            return count[home] <= most

        if flags & LIST_WORLDWIDE:
            for seeker in self.server.seekers.values():
                if seeker.room_key == room_key and now - seeker.last_seen <= self.server.ww_ttl and seeker.players < 2 and seeker.pool in self.server.WW_POOLS \
                        and is_one_more(seeker.addr[0], searching, MAX_SEARCHING_HOME):
                    pools[seeker.pool] = pools.get(seeker.pool, 0) + 1
            for (pool, group_id), seeker in self.worldwide_rooms(room_key, now).items():
                if not is_one_more(seeker.addr[0], homes, self.max_listed_home):
                    continue
                members, roster_flags = self.server.roster_of(seeker, now)
                players = max(seeker.players, len(members))
                pools[pool] = pools.get(pool, 0) + players
                host = members[0] if members else {"name": "", "rating": None}
                place = PLACE_RACE if roster_flags & self.server.ROSTER_RACING else PLACE_VOTE if roster_flags & self.server.ROSTER_VOTING else PLACE_LOBBY
                state = (ENTRY_CLOSED if seeker.flags & self.server.WW_CLOSED else 0) | (ENTRY_FULL if seeker.players >= MAX_CONSOLES else 0)
                entries.append((bool(state & ENTRY_FULL), -seeker.players, seeker.order, ENTRY.pack(
                    self.list_id(("worldwide", room_key, pool, group_id), now), pool, seeker.players, min(players, 255), place, state, 0, 0, 0, 0,
                    host["rating"] or 0, clean_name(host["name"].encode("utf-16-be", "replace")[:20].ljust(20, b"\0")))))
        if flags & LIST_FRIENDS:
            for room in self.rooms.values():
                if room.room_key != room_key or not room.is_listed(now) or room.is_denied(addr[0], pid, token, now) or room.is_kicked(addr[0], pid, now) \
                        or room.is_unanswered(addr[0], pid, now) or not is_one_more(room.addr[0], homes, self.max_listed_home):
                    continue
                info = INFO.unpack(room.info)
                state = ENTRY_FULL if room.consoles >= MAX_CONSOLES else 0
                entries.append((bool(state & ENTRY_FULL), -room.consoles, room.number, ENTRY.pack(
                    self.list_id(("friends", room_key, room.number), now), 0, room.consoles, info[1], min(info[2], PLACE_RACE), state, info[3], info[4],
                    info[5], 0, info[8], clean_name(info[9]))))
        entries.sort(key=lambda e: e[:3])  # the one with the most players first, the full ones at the end
        first = min(first, len(entries))
        here = entries[first:first + LIST_ROOMS]
        counts = sorted(pools.items())[:LIST_POOLS]
        body = LISTING.pack(len(entries), first, len(here), len(counts)) + b"".join(POOL.pack(*c) for c in counts) + b"".join(e[3] for e in here)
        self.send(addr, ROOMS, flags, room_key, pid, token, 0, serial=serial, extra=body)

    # --- a player asks a friend room's host ---

    def on_ask(self, addr, public, room_key, pid, token, number, serial, info, now, is_taken_back):
        key, _ = self.ids.get(number, (None, 0.0))
        room = self.get(room_key, key[2], now) if key is not None and key[:2] == ("friends", room_key) else None
        if is_taken_back:
            asker = room.askers.get((pid, token)) if room is not None else None
            if asker is not None and asker.answer is None:
                self.take_back(room, asker)
            return
        reply = lambda ptype, flags=0, room_number=0: self.send(addr, ptype, flags, room_key, pid, token, room_number, serial=serial)
        if room is not None and (room.is_denied(addr[0], pid, token, now) or room.is_kicked(addr[0], pid, now)):
            reply(NO, NO_DENIED)
            return
        if room is not None and room.is_unanswered(addr[0], pid, now):
            reply(NO, NO_SILENT)
            return
        if room is None or room.info[6] & INFO_HIDDEN:
            reply(NO, NO_GONE)
            return
        if room.left or now - room.last_seen > SILENT:  # another console hosts it in a moment, if there is one
            if room.consoles > 1 and now - room.last_seen <= HOSTLESS:
                reply(WAIT)
            else:
                reply(NO, NO_GONE)
            return
        asker = room.askers.get((pid, token))
        if asker is not None and asker.answer is not True:
            # from some time ago: a no that is over, or one who gave up waiting for the answer, or who didn't come in to watch a race that is over by now
            if asker.answer is False or now - asker.last_seen > ASK_KEEP and not (asker.watches and room.is_racing()):
                del room.askers[(pid, token)]
                asker = None
        if asker is None:
            there = INFO.unpack(room.info)[1]
            if room.consoles >= MAX_CONSOLES or there + (2 if INFO.unpack(info)[1] == 2 else 1) > MAX_CONSOLES:
                reply(NO, NO_FULL)
                return
            if not self.make_place(room, addr[0], now):
                reply(WAIT)  # and the host hears of it when there is room for the question
                return
            self.next_asker = self.next_asker % 0x7FFFFFFF + 1
            asker = room.askers[(pid, token)] = Asker(pid, token, self.next_asker, now)
            self.counts["asked"] += 1
        if not room.info[6] & INFO_BUSY:
            asker.waited += now - asker.last_seen
        asker.addr, asker.public, asker.last_seen, asker.serial = addr, public, now, serial
        asker.info = clean_info(info)
        if asker.answer is None and room.is_racing():
            asker.watches = True  # also one who waited in vain until the races began
        if asker.answer is None and not asker.watches and (asker.waited > ASK_TIME or now - asker.since > ASK_LONGEST):
            asker.answer, asker.answered, asker.reason = False, now, NO_SILENT
            room.unanswered[(addr[0], pid)] = now + DENIED_TIME
            reply(NO, NO_SILENT)
            return
        if asker.answer is None and asker.watches and not self.may_watch(room, addr[0], now):
            del room.askers[(pid, token)]
            reply(NO, NO_LATER)
            return
        if asker.answer is None:
            self.tell_host(room, asker, now)
        if asker.answer or asker.watches:
            reply(COME, COME_WATCHES if asker.watches else 0, room.number)
        else:
            reply(WAIT)

    def make_place(self, room, ip, now):
        """One more asker in this room: whether there is a place. Who isn't asking any more makes room (the host's game knows them by now)."""
        at_home = [asker for asker in room.askers.values() if asker.addr[0] == ip and asker.answer is None]
        if len(at_home) >= MAX_ASKERS_HOME:
            oldest = min(at_home, key=lambda asker: asker.last_seen)
            if now - oldest.last_seen <= ASK_KEEP:
                return False
            del room.askers[(oldest.pid, oldest.token)]
        if len(room.askers) >= MAX_ASKERS:
            for key in [key for key, asker in room.askers.items() if now - asker.last_seen > ASK_KEEP and (asker.answer is not None or not asker.watches)]:
                del room.askers[key]
        if len(room.askers) >= MAX_ASKERS:  # those on their way in to watch: the one who has been for the longest time
            oldest = min(room.askers.values(), key=lambda asker: asker.last_seen)
            if now - oldest.last_seen <= 180.0:
                return False
            del room.askers[(oldest.pid, oldest.token)]
        return True

    def may_watch(self, room, ip, now):
        """Whether somebody whom its host hasn't let in can watch this racing room: one address only gets into a few in a while."""
        if ip == room.addr[0]:  # the host's own home
            return True
        rooms = self.watched.setdefault(ip, {})
        for key in [key for key, when in rooms.items() if now - when > WATCHED_TIME]:
            del rooms[key]
        key = (room.room_key, room.number)
        if key not in rooms and len(rooms) >= MAX_WATCHED:
            return False
        rooms[key] = now
        if ip not in room.trusted:
            room.distrust(ip, now)
        return True

    def tell_host(self, room, asker, now, flags=0):
        asker.told = now
        address = (ip_to_int(asker.public[0]), 0) if asker.watches else None  # who only asks can't be in the room, and the host needn't know where they are
        self.send(room.addr, ASKED, flags | (ASKED_WATCHES if asker.watches else 0), room.room_key, room.pid, room.token, room.number,
                  target=(socket.inet_ntoa(struct.pack(">I", asker.pid)), 0), lan=address, serial=asker.number, extra=asker.info)

    def on_answer(self, room_key, pid, token, number, asker_number, is_yes, now):
        room = self.get(room_key, number, now)
        if room is None or room.token != token or room.pid != pid:
            return
        for asker in room.askers.values():
            if asker.number != asker_number:
                continue
            if asker.answer is None:
                self.counts["allowed" if is_yes else "denied"] += 1
            asker.answer, asker.answered = is_yes, now
            if is_yes:  # also a little late: then they can ask again at once
                room.unanswered.pop((asker.addr[0], asker.pid), None)
                room.trust(asker.addr[0], now)
                self.watched.get(asker.addr[0], {}).pop((room.room_key, room.number), None)
                self.send(asker.addr, COME, COME_WATCHES if asker.watches else 0, room_key, asker.pid, asker.token, room.number, serial=asker.serial)
            else:
                asker.reason = NO_DENIED
                room.denied[room.who(asker.addr[0], asker.pid)] = now + DENIED_TIME
                self.send(asker.addr, NO, NO_DENIED, room_key, asker.pid, asker.token, 0, serial=asker.serial)
            return

    def sweep(self, now):
        for ip in [ip for ip, miss in self.misses.items() if now - miss[1] > MISS_TIME]:
            del self.misses[ip]
        for ip in [ip for ip, seen in self.watched.items() if all(now - when > WATCHED_TIME for when in seen.values())]:
            del self.watched[ip]
        for code in [code for code, early in self.lookups.items() if all(now - when > KEEP for when in early.values())]:
            del self.lookups[code]
        for room in [room for room in self.rooms.values() if now - room.last_seen > (HOSTLESS if room.left else KEEP)]:
            self.forget(room)
        for room in self.rooms.values():
            for ip in [ip for ip, until in room.denied.items() if until <= now]:
                del room.denied[ip]
            for who in [who for who, until in room.unanswered.items() if until <= now]:
                del room.unanswered[who]
            for key in [key for key, asker in room.askers.items() if now - max(asker.last_seen, asker.answered) > DENIED_TIME]:
                del room.askers[key]
        for number in [number for number, (_, shown) in self.ids.items() if now - shown > ID_KEEP]:
            self.id_of.pop(self.ids.pop(number)[0], None)
