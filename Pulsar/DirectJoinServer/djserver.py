#!/usr/bin/env python3
"""
Direct Join room server (a "traversal server") for the Luminous Redux and CTGP Classic packs' Direct Join.

It introduces Direct Join hosts and guests to each other, so that nobody has to forward a port. A host registers
its room code here. When a guest looks the code up, the server tells the guest where the host is and tells the
host where the guest is. Both then send packets to each other at the same time, which opens their routers for
each other ("UDP hole punching"). Race traffic never goes through this server: it only introduces players.

It also finds worldwide rooms (see "Worldwide rooms" below): a game that looks for one is told which console to
join, and that console is told to expect it. The server only names consoles: who hosts a room, who is let in and
the races themselves are the games' own business.

And it tells the games which beta of their pack is the newest and what changed in it (see "News" below), for the message
in their main menu, and gives them that beta's files (see "Releases" below), for the download button under it. Each pack
has its own: announcements, files and the key they are signed with (PACKS below). Rooms and worldwides need nothing of the
kind: a pack's games only meet its own already, by the room key and the worldwide pool.

Since Beta 178 and CTGP Classic v5 Beta 66 it also follows a friend room whose host changed, and leads players back to it. That part is djrooms.py, next
to this file; without it, everything else here works as always.

And (since Beta 159 and CTGP Classic v5 Beta 47) it keeps each pack's track updates: new tracks and arenas that a project manager publishes
without a new beta. That part is djtracks.py, next to this file; without it, everything else here works as always.

Needs Python 3.7 or newer (3.9 for the track updates) and nothing else. Run: python3 djserver.py --port 47800

Protocol: one 32-byte UDP datagram per message, big-endian (the Wii's byte order).
   0  u32 magic    'PULS' (0x50554C53)
   4  u8  version  1
   5  u8  type     see below
   6  u16 token    REGISTER, UNREGISTER: the high half of the host's token (see "Whose room is it"), else 0
   8  u32 roomKey  the game build's room key: a guest only finds rooms of the same build
  12  u32 pid      REGISTER, LOOKUP, UNREGISTER: the sender's profile id. From the server: the receiver's own, or 0
  16  u32 codeHi   the 12-digit room code as a number: its high 32 bits
  20  u32 codeLo   its low 32 bits
  24  u32 ip       an IPv4 address, a.b.c.d = a<<24 | b<<16 | c<<8 | d (what it is depends on the type)
  28  u16 port
  30  u16 token    the low half of the host's token, else 0
Types:
  1 REGISTER        host -> server: this code is my room. The host sends it again every ~10 s, which also keeps
                    its router open for the server's punch requests. ip/port = the host's own public address as
                    it knows it (0 if it doesn't), see below.
  2 REGISTER_ACK    server -> host: ip/port = the host as other players will be told
  3 LOOKUP          guest -> server: where is the room with this code? The guest repeats it until the host answers.
                    ip/port = the guest's own public address as it knows it (0 if it doesn't).
  4 LOOKUP_ACK      server -> guest: ip/port = the host
  5 LOOKUP_FAIL     server -> guest: no such room right now (or one of another build)
  6 PUNCH_REQUEST   server -> host: ip/port = a guest that wants in
  7 UNREGISTER      host -> server: the room is closed
  8 REGISTER_TAKEN  server -> host: this code's room is somebody else's right now (the host asks again every 10 s)

Whose room is it. A guest is sent to whatever address a room is registered at, so nobody but a room's host may
register it or move it:
  - With its first REGISTER the host sends a random number, its token, which only it and this server know (the
    pack's Beta 37 and older send 0). A later REGISTER, or the UNREGISTER, counts for that room only with the same token
    and the same profile id. A room without a token is its host's by the profile id and the address it came from.
  - A room code is made from the host's public address (the game's DirectJoin/JoinCode.cpp). So a REGISTER that
    comes from the address its code stands for is the code's own host: it gets its code's room whoever holds it, unless
    that one came from that address too. And once it has opened it, nobody at another address can open that code's
    room for 30 days (kept in memory only: a restart of the server forgets it).
  - A code that stands for no public address (its host couldn't find its own, or sits behind a second router), or a
    host that this server sees at another address than its code's, proves nothing: such a room is whoever opens it
    first, and is kept by the token.
  - A room whose host has sent nothing for 25 s (it repeats REGISTER every 10 s) can be opened anew with the same
    profile id, from its code's address (or, for a code that proves nothing, from the room's own address): that is a
    host whose game was started again, which has a new token.
  - The server never passes on a profile id or a token.
Players behind one public address (one home, or one provider's shared address) are not told apart by address.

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
                    (a race is about to start), 4 = it looks for a room, 8 = for one room only, see selfIp (since Beta 179).
                    NONE: 1 = a room exists, but is closed (or full, for one room only), 2 = the one room is gone,
                    4 (with 1) = the one room has no place for everybody at this console
   8  u32 roomKey   the game build's room key: only games of the same build meet
  12  u32 pid       the sender's profile id; in PEER and PUNCH the named console's
  16  u32 pool      which worldwide (mode and region): only games with the same number meet
  20  u32 groupId   STATUS: the sender's room (0 if none). PEER: the named console's
  24  u32 ip        STATUS: the sender's public address as it knows it (0 if it doesn't). PEER, PUNCH: the named console
  28  u16 port      STATUS: the sender's game port. PEER, PUNCH: the named console's
  30  u16 lanPort   STATUS: the sender's game port on its home network. PEER, PUNCH: the named console's, see lanIp
  32  u32 lanIp     STATUS: the sender's home-network address. PEER, PUNCH: the named console's, only when both are
                    behind the same public address (two consoles in one home), else 0
  36  u32 selfIp    from the server: where it sees the receiver, as the other players will be told. STATUS with flag 8: the
                    room it wants, by the number that djrooms.py's list gives it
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
  6 ROSTER  game -> server (since Beta 113): who plays there. A room's host sends it with each STATUS, a game that looks alone every
            10 s with itself. The header as STATUS's (players = how many consoles follow, flags 1 = the room votes, 2 = it races), then
            64 bytes for each console:
               0  u64 its friend code as the game has it (the 12 digits as a number; 0: none)
               8  u32 its profile id
              12  u32 its VR (BR in a battle pool), as the room shows it
              16  u8  players at it (1, or 2 with split screen)
              17  u8  its aid
              18  u16 zero
              20  two Mii names of 10 UTF-16 characters (the second player's, or zeros)
              60  u32 zero
            Taken only for the entry of the same room key, pool, profile id, address and token as its STATUS; never answered.
            This server only gives it to a program on its own machine (the API below), never to the games
Who a game that looks is told to join: the fullest room that is open; if a room is only closed for a moment (its
race is starting), nobody, so that it waits for that room and everybody ends up together; else the console that
has been looking the longest, if that isn't the asker itself. So of two games that look, the newer joins the older.
Whose room a groupId is, for the lists and the API: of two who say that they host it, the one who said so first, until nothing has been heard from it
for 12 s. Players count, not consoles: a room of 11 has no place for a split screen.

The worldwide API (since Beta 113): HTTP on --api (127.0.0.1:47801: only this machine), for the pack's Discord bot (lumbot). GET /worldwide
answers JSON: {"updated", "rooms": [{"id": "DC-<a number>", "mode": "vs_666" (the pool: its kind and region), "players", "closed" (a race
is starting), "state" ("racing", else "voting", else "starting" when closed, else "open": from its host's ROSTER flags and "closed"),
"since", "named" (whether its host sent who plays), "members": [{"name", "fc" ("1234-5678-9012" or ""), "rating" (or null)}]}],
"searching": [{"mode", "players": [...as members], "unnamed": consoles looking alone that sent no names}]}. No room keys, no addresses. A
room's id is the same as long as the room is there, and isn't its groupId.
The public worldwide list (2026-12-21): --public-api (none unless given, e.g. 0.0.0.0:47802) answers the same GET /worldwide to anyone, for the
Luminous & Classic Launcher's Direct Connection tab: a copy at most 2 s old, 2 questions a second (burst 4) and 8 connections per address,
questions of 8 KB at most, 429 when an address asks too often. Besides it only the track updates are there (/tracks/..., djtracks.py); nothing else of the server is reachable through it.

News: the newest beta, as the pack's maker announced it (announce.ps1). One UDP datagram per message, big-endian.
   0  u32 magic     'PULU' (0x50554C55)
   4  u8  version   1
   5  u8  type      see below
   6  u16 length    how many bytes follow this header
   8  u32 nonce     a random number of the asker's, which the answer repeats
  12  u32 pack      which pack's news and files (PACKS): 0 Luminous Redux (every game from before this field: they send 0),
                    0x29C CTGP Classic. The answer repeats it; a question for a pack the server doesn't know gets none
Types:
  1 ASK        game -> server: which beta is the newest? The question says nothing about the player or the game's own version. A game from Beta 112
               on puts u32 2 after the header (length 4): it understands announcements of format 2 (below), which it then gets where there is one
  2 NEWS       server -> game: the announcement follows
  3 NONE       server -> game: nothing is announced
  4 PUBLISH    maker -> server: the announcement that follows is the newest one
  5 PUBLISHED  server -> maker: the games are told this from now on. A byte follows: 1 = it is kept on disk too, 0 = only until
               the server stops
  6 REFUSED    server -> maker: a byte follows: 1 = damaged, or not signed with the pack's key, 2 = not newer than what
               the server has, whose serial then follows too (u32)
 16 PAST       game -> server: u32 a beta's number. The answer is NEWS with the announcement that beta had, if the server still has it
               (the last 40 betas announced, in a file next to the newest one), else NONE. For the window of a player who missed several
               betas: what changed in each of them (since Beta 103). From Beta 112 on u32 2 follows the number, as in ASK
ASK, PUBLISH and PAST are always exactly 1024 bytes, filled up with zeros. So an answer is never longer than its question, and the
server is of no use to somebody who wants to flood another address with it.
The announcement:
   0  u32 magic     'LUPD' (0x4C555044)
   4  u16 format    1
   6  u16 zero
   8  u32 number    the beta's number; a game shows the message when its own is lower. 0: nothing is announced (any more)
  12  u32 serial    when it was signed, in seconds since 1970: the server only takes a newer one than it has
  16  u16 nameLength, u16 textLength
  20  the name ("Beta 92") and what changed, with a newline (10) between its lines: printable ASCII
  ..  the RSA signature (2048 bits, SHA-256, PKCS#1 v1.5) of everything before it: 256 bytes
Format 2 (since Beta 112) has longer notes and a link: u16 linkLength and u16 zero follow textLength, then the name, the text (up to 600 characters
in 20 lines, which the game shows 5 at a time), and the link (up to 100 printable characters: where the beta's zip is, for the QR code of a beta
that can't be downloaded in the game). The maker publishes it first, then format 1 with the same serial and the first 5 lines, for the games from
before it. A game that asks for format 2 gets it only where its serial is that of the format 1 announcement, so both always say the same; else format 1.
Whoever runs the server, or sits between it and a game, can't make up an announcement: the games check the signature themselves,
with the public key in their code (PulsarEngine/Update/UpdateKey.hpp), their own pack's. The private keys are only on the maker's PC.

Releases: the files that make the newest beta out of an older one, as the maker's announce.ps1 uploaded them. The same header as News (with
its pack: each pack's release, files and passes are its own), and these types:
  7 ROOT      game -> server, 1024 bytes: which files are there?
  8 ROOTIS    server -> game: a pass (8 bytes) and the release's root, or only the pass if there is no release
  9 GET       game -> server, 64 bytes: the pass, a file's id (the first 16 bytes of its SHA-256), u32 the number of the part wanted
 10 PART      server -> game: u32 its number, then the part: 1024 bytes, the last one shorter
 11 GONE      server -> game: a byte follows: 1 = the pass is no longer good, ask for the root again, 2 = there is no such file or part
 12 OFFER     maker -> server, 1024 bytes: a new release's root
 13 WANTED    server -> maker: a pass for the upload (8 bytes) and the ids of files the server doesn't have yet (some of them, if there are many).
              Once it has them all, it answers an OFFER with PUBLISHED, and the games are given the new release
 14 PUT       maker -> server, 1072 bytes: the pass, a file's id, u32 the part's number, u32 zero, the part
 15 HAVE      server -> maker: the id's first 8 bytes, u32 the part's number, and a byte: 0 = noted, 1 = the file is complete and right,
              2 = it is complete but wrong: from the start again
A game's pass is made from its address, so somebody who sends questions under another address never has the right one: PARTs, which are longer than the GETs,
only go to whoever really asks.
The root: u32 magic 'LUPR' (0x4C555052), u16 format 1, u16 zero, u32 number, u32 serial, u32 the oldest beta these files can be added to, u32 the list's size, the
list's SHA-256, u32 the bytes to download on a disc of each region (P, E, J, K), 24 characters name, and the signature as in an announcement.
The list: u32 magic 'LUPL' (0x4C55504C), u16 format 1, u16 how many files, u32 number, u32 zero, then 96 bytes for each file: its region's letter or 0 for all,
a byte (1 = the code, 2 = a file on the disc), u16 zero, u32 size, its SHA-256, its SHA-1 (the code only, the game's loader uses it), 36 characters: its path on the disc.
Only the root is signed. It vouches for the list, and the list for the files.
A release has 1 GB at most, a file 64 MB (the game gives each stored file 64 MB of its make-believe disc: PulsarEngine/Update/UpdateStorage.cpp).
With a folder, the files are read from the disk as they are asked for; without one they are kept in memory.

Files over TCP (since Beta 112): the same port number, TCP. A game connects, then asks for a file, as often as it wants, one after the other:
   0  u32 magic     'PULT' (0x50554C54)
   4  u8  version   1
   5  u8  type      1: a file
   6  u16 zero
   8  u32 pack      as in a news message
  12  u32 zero
  16  the file's id (the first 16 bytes of its SHA-256)
  32  u32 the first byte wanted
  36  u32 how many bytes (0: up to the end)
  40  24 zero bytes
The answer: u32 magic 'PULT', u8 version 1, u8 status (0: the bytes follow; 2: there is no such file, or the first byte is past its end; 3: busy, too
many connections from this address or all together, or too much from it in the last hour), u16 zero, u32 how many bytes follow, u32 the file's
whole size; then the bytes. A UDP part costs the game as much as these do a whole 32 KB (each is a call of the console's network library): 1 KB parts
come at about 350 KB/s, TCP at what the network and the console's storage take (measured in Dolphin, 2026-12-18). TCP needs no pass: nobody can make
up the address a connection comes from. At most 4 connections an address, 200 together, 20 seconds for a question, 30 for the game to take what was
sent, 4 GB an address an hour. A game whose connection doesn't come about (an older server, a firewall without the port) takes the UDP parts.
"""

import argparse
import asyncio
import hashlib
import hmac
import ipaddress
import json
import logging
import mmap
import os
import secrets
import socket
import struct
import time

MAGIC = 0x50554C53
VERSION = 1
PACKET = struct.Struct(">IBBHIIIIIHH")
assert PACKET.size == 32

REGISTER, REGISTER_ACK, LOOKUP, LOOKUP_ACK, LOOKUP_FAIL, PUNCH_REQUEST, UNREGISTER, REGISTER_TAKEN = range(1, 9)

MAX_CODE = 10 ** 12  # 12 decimal digits
STALE_ROOM = 25.0  # seconds without a REGISTER after which a room's host is taken to be gone (it repeats it every 10 s)
OWNER_MEMORY = 30 * 24 * 3600.0  # seconds a code stays its own address's after that address opened its room

# a room code as the game makes it (DirectJoin/JoinCode.cpp): ((ip * 8 + port variant) * 29 + check), scrambled over
# the 12 digits
CODE_SCRAMBLE_AINV = 226421542947
CODE_SCRAMBLE_B = 271828182845
CODE_MAX_PAYLOAD = (4294967295 * 8 + 7) * 29 + 28

WW_MAGIC = 0x50554C57
WW_VERSION = 1
WW_PACKET = struct.Struct(">IBBBBIIIIIHHIIHHI")
assert WW_PACKET.size == 48
WW_STATUS, WW_PEER, WW_NONE, WW_PUNCH, WW_OK = range(1, 6)
WW_HOST, WW_CLOSED, WW_WANT, WW_ONE_ROOM = 1, 2, 4, 8  # STATUS flags
WW_BUSY, WW_GONE, WW_FULL = 1, 2, 4  # NONE flags (FULL since Beta 179, with BUSY)
WW_HEARD = 12.0  # seconds since a room's last STATUS (its host sends one every 5) in which nobody else is taken for its host
WW_POOLS = frozenset(kind << 16 | region for kind in (0x7673, 0x6274) for region in (666, 667, 668, 669))  # "vs" and "bt" of both packs, each with its Online TT
WW_MAX_PLAYERS = 12
WW_ROSTER = 6  # since Beta 113: who plays (the notes' "6 ROSTER")
ROSTER_VOTING, ROSTER_RACING = 1, 2  # its flags
ROSTER_ENTRY = struct.Struct(">QIIBBH20s20sI")
assert ROSTER_ENTRY.size == 64
ROSTER_SIZES = frozenset(WW_PACKET.size + n * ROSTER_ENTRY.size for n in range(1, WW_MAX_PLAYERS + 1))
ROSTER_MAX_AGE = 30.0  # seconds a ROSTER counts without a newer one
MAX_RATING = 1000000  # the pack's VR and BR (PulsarEngine/Network/Rating)

NEWS_MAGIC = 0x50554C55
NEWS_VERSION = 1
NEWS_HEADER = struct.Struct(">IBBHII")
assert NEWS_HEADER.size == 16
NEWS_QUESTION = 1024  # the size of an ASK or a PUBLISH
NEWS_ASK, NEWS_NEWS, NEWS_NONE, NEWS_PUBLISH, NEWS_PUBLISHED, NEWS_REFUSED = range(1, 7)
NEWS_PAST = 16
PAST_MAX = 40  # betas whose announcement is kept for PAST
NEWS_NOT_VALID, NEWS_NOT_NEWER = 1, 2  # why a PUBLISH is refused

ROOT, ROOTIS, GET, PART, GONE, OFFER, WANTED, PUT, HAVE = range(7, 16)
GET_SIZE, PUT_SIZE, PART_SIZE, PASS_SIZE, ID_SIZE = 64, 1072, 1024, 8, 16
GONE_PASS, GONE_FILE = 1, 2
PUT_NOTED, PUT_COMPLETE, PUT_WRONG = 0, 1, 2
RELEASE_ROOT = struct.Struct(">IHHIIII32s4I24s")
RELEASE_LIST = struct.Struct(">IHHII")
RELEASE_FILE = struct.Struct(">sBHI32s20s36s")
assert (RELEASE_ROOT.size, RELEASE_LIST.size, RELEASE_FILE.size) == (96, 16, 96)
ROOT_MAGIC, LIST_MAGIC = 0x4C555052, 0x4C55504C
FILES_MAX = 200
EMPTY_HASH = hashlib.sha256(b"").digest()
RELEASE_BYTES_MAX = 1 << 30  # all files of a release together (1 GB); with a folder they are read from the disk as they are asked for
FILE_BYTES_MAX = 64 << 20  # one file: what the game's UpdateStorage.cpp gives each (placeSize)

TCP_MAGIC = 0x50554C54
TCP_QUESTION = struct.Struct(">IBBHII16sII24x")
TCP_ANSWER = struct.Struct(">IBBHII")
assert (TCP_QUESTION.size, TCP_ANSWER.size) == (64, 16)
TCP_FILE = 1
TCP_HERE, TCP_NO_FILE, TCP_BUSY = 0, 2, 3
TCP_CONNECTIONS_MAX, TCP_ADDRESS_CONNECTIONS_MAX = 200, 4
TCP_WAIT_QUESTION, TCP_WAIT_TAKEN = 20.0, 30.0  # seconds
TCP_ADDRESS_BYTES_HOUR = 4 << 30
TCP_CHUNK = 64 << 10

ANNOUNCEMENT = struct.Struct(">IHHIIHH")
ANNOUNCEMENT2 = struct.Struct(">IHHIIHHHH")  # format 2: and linkLength, zero
assert (ANNOUNCEMENT.size, ANNOUNCEMENT2.size) == (20, 24)
ANNOUNCEMENT_MAGIC = 0x4C555044
ANNOUNCEMENT_FORMAT, ANNOUNCEMENT_FORMAT_LONG = 1, 2
NAME_MAX, TEXT_MAX, TEXT_LINES_MAX = 20, 180, 5  # what the game's window has room for (PulsarEngine/Update/UpdateClient.hpp)
LONG_TEXT_MAX, LONG_LINES_MAX, LINK_MAX = 600, 20, 100  # format 2's, the same there
assert NEWS_HEADER.size + ANNOUNCEMENT2.size + NAME_MAX + LONG_TEXT_MAX + LINK_MAX + 256 <= NEWS_QUESTION  # the answer is never longer than the question
# the public key announcements are signed with, the same as in PulsarEngine/Update/UpdateKey.hpp (announce.ps1 -ShowKey)
UPDATE_KEY_N = int("""
a7159a60ef761949d8a98eeac32a5b40df8d410e0a5e621c1f0dbe8ef1905e5e
a5fefa55adc93f82ae14fd48f77e0dfe86ae2a5bfe130128be8ccec606577588
c7a3ab08039ea3b623a83b53061d0cf3cfcc93156d9a342da321aef0dc85ed3a
9ae3723f26db9e46e307de514b0ef7e625d50487a5bf0dafa50bcd386d00b13d
a407a3258513e8e7b9d36f7c36ca1a16d44b286873ff71c643614c6c3e8cbe0f
c3c37861891acb823e944ec99ab8eab37aa68d890505ca3a8768a35dfe8fd561
3273b648748d7fa796dfea1536fd736f0b6a076f3933fe5530f9077f31ac8a82
1f5b468b61d0f74a3fa65b996a9b36405d13403084d9f04e269e3bf20c0ac071
""".replace("\n", ""), 16)
UPDATE_KEY_E = 65537
# CTGP Classic's (announce.ps1 -Pack Classic -ShowKey), the same as in C:\pulsarcode_CTGPC's PulsarEngine/Update/UpdateKey.hpp
CLASSIC_KEY_N = int("""
c3e8ef529c8c09d04fa69000ce63cce264b0cb4de82fba7760f9f06288238bc8
976d56e9a8b61d73e5d0bd8905dad31aacf651592fe7a57ba95093bcf42cfaf7
1a9df4a6fc8eb32152baafed02fbe360270701210fcc738500b2fc66effef4a9
39fc33079f707bf1b53db800f6bbc1e25f6e30595c93daabfbaf8f55eecdc810
2f8d447a358e1ac7bc7938bd0ea66d85e5f3ac346b4495b4df034d35fb21b43a
1552440d139458fb965fbefd2e36dce70bf27035c54098ca1ca2525631a515af
8a06d4d49824db85097a7ea1004fc83e107fb1eece1d6f11f2a01c0e66c440db
920f5d27e68bc4a921acaccb4167a9cb9c2d4340bd77e92da3c7c3e44c33b015
""".replace("\n", ""), 16)

# The packs, by the id in the last word of a news or file message's header (the games' UpdateClient.cpp serverPack; Luminous Redux's games
# have none and send 0): their names, and the public key their announcements and releases are signed with (looked up when used)
PACK_LUMINOUS, PACK_CLASSIC = 0, 0x29C
PACK_NAMES = {PACK_LUMINOUS: "Luminous Redux", PACK_CLASSIC: "CTGP Classic"}


def pack_key(pack):
    return UPDATE_KEY_N if pack == PACK_LUMINOUS else CLASSIC_KEY_N


def pack_tag(pack):
    """For the log: nothing for Luminous Redux (as before), " (CTGP Classic)" for the other."""
    return "" if pack == PACK_LUMINOUS else " (%s)" % PACK_NAMES[pack]


try:
    import djtracks  # each pack's track updates
except Exception as error:  # a mistake there must not keep the rooms from opening
    djtracks = None
    djtracks_error = error

try:
    import djrooms  # friend rooms that go on without their first host
except Exception as error:  # nor must one there
    djrooms = None
    djrooms_error = error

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


def code_address(code):
    """The IPv4 address (as a number) that a room code stands for, or None for a number no game makes a code of."""
    payload = (code - CODE_SCRAMBLE_B) % MAX_CODE * CODE_SCRAMBLE_AINV % MAX_CODE
    if payload > CODE_MAX_PAYLOAD:
        return None
    check, value = payload % 29, payload // 29
    variant, ip = value & 7, value >> 3
    a, b, c, d = ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255
    if check != (a + b * 3 + c * 7 + d * 13 + variant * 17) % 29:
        return None
    return ip


def public_endpoint(addr, claimed_ip, claimed_port):
    """Where other players can reach a player the server sees at addr: addr itself, unless that is a home-network
    address (the player is on the server's own network) and the game gave a public address of its own."""
    if is_public(addr[0]) or claimed_ip == 0:
        return addr
    claimed = int_to_ip(claimed_ip)
    if not is_public(claimed):
        return addr
    return (claimed, claimed_port or addr[1])


def signature_fits(data, signature, pack=PACK_LUMINOUS):
    """Whether this is the RSA signature (PKCS#1 v1.5, SHA-256) of data, made with the private half of the pack's key."""
    key = pack_key(pack)
    size = (key.bit_length() + 7) // 8
    value = int.from_bytes(signature, "big")
    if len(signature) != size or value >= key:
        return False
    digest_info = bytes.fromhex("3031300d060960864801650304020105000420") + hashlib.sha256(data).digest()
    expected = b"\x00\x01" + b"\xff" * (size - 3 - len(digest_info)) + b"\x00" + digest_info
    return pow(value, UPDATE_KEY_E, key).to_bytes(size, "big") == expected


def roster_name(raw):
    """A Mii name from a ROSTER (10 UTF-16 characters, zeros after the last), for showing: control and private characters dropped."""
    units = []
    for (unit,) in struct.iter_unpack(">H", raw):
        if unit == 0:
            break
        units.append(unit)
    text = b"".join(struct.pack(">H", u) for u in units).decode("utf-16-be", "replace")
    return "".join(c for c in text if c.isprintable())[:10]


def friend_code(value):
    """The game's friend code (the 12 digits as a number) as players write it, "1234-5678-9012"; "" for none."""
    if not 0 < value < 10 ** 12:
        return ""
    digits = "%012d" % value
    return "%s-%s-%s" % (digits[:4], digits[4:8], digits[8:])


def pool_mode(pool):
    """A worldwide pool as the API names it: its kind and its region, "vs_666", "bt_666"."""
    kind = bytes([(pool >> 24) & 255, (pool >> 16) & 255]).decode("ascii", "replace")
    return "%s_%d" % (kind, pool & 0xFFFF)


def iso_time(when):
    return None if when is None else time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(when))


class Announcement:
    """What the pack's maker announced, in format 1 or 2 (form). Raises ValueError if the bytes are no announcement signed with the pack's key."""

    def __init__(self, blob, pack=PACK_LUMINOUS):
        if len(blob) < ANNOUNCEMENT.size:
            raise ValueError("too short")
        magic, form, zero, self.number, self.serial, name_length, text_length = ANNOUNCEMENT.unpack_from(blob)
        if magic != ANNOUNCEMENT_MAGIC or form not in (ANNOUNCEMENT_FORMAT, ANNOUNCEMENT_FORMAT_LONG) or zero != 0:
            raise ValueError("not an announcement")
        start, link_length, text_max, lines_max = ANNOUNCEMENT.size, 0, TEXT_MAX, TEXT_LINES_MAX
        if form == ANNOUNCEMENT_FORMAT_LONG:
            if len(blob) < ANNOUNCEMENT2.size or ANNOUNCEMENT2.unpack_from(blob)[8] != 0:
                raise ValueError("not an announcement")
            start, link_length, text_max, lines_max = ANNOUNCEMENT2.size, ANNOUNCEMENT2.unpack_from(blob)[7], LONG_TEXT_MAX, LONG_LINES_MAX
        end = start + name_length + text_length + link_length
        if len(blob) != end + 256:
            raise ValueError("not an announcement")
        name, text, link = blob[start:start + name_length], blob[start + name_length:end - link_length], blob[end - link_length:end]
        if name_length > NAME_MAX or text_length > text_max or text.count(b"\n") >= lines_max or link_length > LINK_MAX:
            raise ValueError("too long")
        if any(not 32 <= c < 127 for c in name + link) or any(not 32 <= c < 127 and c != 10 for c in text):
            raise ValueError("characters the game can't show")
        if self.number != 0 and name_length == 0:
            raise ValueError("no name")
        if form == ANNOUNCEMENT_FORMAT_LONG and self.number == 0:
            raise ValueError("a long announcement of nothing")  # taking the message away is format 1's
        if not signature_fits(blob[:end], blob[end:], pack):
            raise ValueError("not signed with the pack's key")
        self.form = form
        self.blob, self.name, self.text, self.link = blob, name.decode("ascii"), text.decode("ascii"), link.decode("ascii")


class News:
    """The newest announcement and those of the betas before it (PAST), kept in files (the path, and the path + ".past": u16 size and the
    announcement, one after the other) so that they survive a restart of the server. The format 2 ones (longer notes, a link) in the path + ".long",
    as ".past"."""

    def __init__(self, path, pack=PACK_LUMINOUS):
        self.path = path  # None: in memory only
        self.pack = pack  # whose: its announcements are signed with that pack's key
        self.tag = pack_tag(pack)
        self.current = None
        self.past = {}  # a beta's number -> its announcement (the newest one of it)
        self.long = {}  # a beta's number -> its newest announcement in format 2
        self.refused_serial = 0  # of the announcement that a refused one wasn't newer than
        if path is None:
            return
        for kept in self.read_list(path + ".long"):
            if kept.form == ANNOUNCEMENT_FORMAT_LONG:
                self.long[kept.number] = kept
        try:
            with open(path, "rb") as file:
                self.current = Announcement(file.read(NEWS_QUESTION), pack)
        except FileNotFoundError:
            pass
        except (OSError, ValueError) as error:
            log.warning("news%s: the kept announcement can't be used: %s", self.tag, error)
        try:
            with open(path + ".past", "rb") as file:
                data = file.read()
            at = 0
            while at + 2 <= len(data):
                size = struct.unpack_from(">H", data, at)[0]
                try:
                    old = Announcement(data[at + 2:at + 2 + size], pack)
                    if old.number:
                        self.past[old.number] = old
                except ValueError as error:
                    log.warning("news%s: a kept past announcement can't be used: %s", self.tag, error)
                at += 2 + size
        except FileNotFoundError:
            pass
        except OSError as error:
            log.warning("news%s: the past announcements can't be read: %s", self.tag, error)
        if self.current is not None and self.current.number and self.current.number not in self.past:
            self.past[self.current.number] = self.current  # announced before the server kept them

    def read_list(self, path):
        """The announcements in a file of them (u16 size and the announcement, one after the other)."""
        found = []
        try:
            with open(path, "rb") as file:
                data = file.read()
        except FileNotFoundError:
            return found
        except OSError as error:
            log.warning("news%s: %s can't be read: %s", self.tag, os.path.basename(path), error)
            return found
        at = 0
        while at + 2 <= len(data):
            size = struct.unpack_from(">H", data, at)[0]
            try:
                found.append(Announcement(data[at + 2:at + 2 + size], self.pack))
            except ValueError as error:
                log.warning("news%s: a kept announcement can't be used: %s", self.tag, error)
            at += 2 + size
        return found

    def answer(self, number=None, form=ANNOUNCEMENT_FORMAT):
        """What a game is told: the newest announcement (number None) or that of a beta (PAST), in format 2 if it asks for that and there is one
        with the same serial as the format 1 announcement, else format 1. None: nothing."""
        short = self.current if number is None else self.past.get(number)
        if short is None or short.number == 0:
            return None
        if form >= ANNOUNCEMENT_FORMAT_LONG:
            long = self.long.get(short.number)
            if long is not None and long.serial == short.serial:
                return long
        return short

    def take(self, blob):
        """A new announcement: 0, or why it is refused."""
        try:
            new = Announcement(blob, self.pack)
        except ValueError as error:
            log.info("news%s: an announcement was refused: %s", self.tag, error)
            return NEWS_NOT_VALID
        if new.form == ANNOUNCEMENT_FORMAT_LONG:  # the games are told it once the format 1 one with its serial is there too (answer)
            old = self.long.get(new.number)
            if old is not None and old.blob != new.blob and new.serial <= old.serial:
                log.info("news%s: a long announcement was refused: not newer than the one here", self.tag)
                self.refused_serial = old.serial
                return NEWS_NOT_NEWER
            self.long[new.number] = new
            for number in sorted(self.long)[:-PAST_MAX]:
                del self.long[number]
            log.info("news%s: the long notes of %s are here", self.tag, new.name)
            self.keep()
            return 0
        if self.current is not None:
            if new.blob == self.current.blob:
                return 0  # the same once more: the answer to the first one was lost
            if new.serial <= self.current.serial:
                log.info("news%s: an announcement was refused: not newer than the one here", self.tag)
                self.refused_serial = self.current.serial
                return NEWS_NOT_NEWER
        self.current = new
        if new.number:  # what changed in it, for the players who miss it (PAST); taking the message away leaves them
            old = self.past.get(new.number)
            if old is None or new.serial > old.serial:
                self.past[new.number] = new
            for number in sorted(self.past)[:-PAST_MAX]:
                del self.past[number]
        log.info("news%s: %s", self.tag, "%s is announced" % new.name if new.number else "nothing is announced any more")
        self.keep()
        return 0

    def keep(self):
        if self.path is None:
            return
        try:
            if self.current is not None:  # (a long announcement can come first)
                with open(self.path + ".new", "wb") as file:
                    file.write(self.current.blob)
                os.replace(self.path + ".new", self.path)
            for name, kept in ((".past", self.past), (".long", self.long)):
                with open(self.path + name + ".new", "wb") as file:
                    for number in sorted(kept):
                        blob = kept[number].blob
                        file.write(struct.pack(">H", len(blob)) + blob)
                os.replace(self.path + name + ".new", self.path + name)
        except OSError as error:
            log.warning("news%s: the announcement is only kept until the server stops: %s", self.tag, error)
            self.path = None


class Release:
    """A beta's files, as its signed root says. The list is read once it is there (read_list). Raises ValueError if something is not as it should be."""

    def __init__(self, blob, pack=PACK_LUMINOUS):
        size = RELEASE_ROOT.size
        if len(blob) != size + 256:
            raise ValueError("not a release's root")
        (magic, form, zero, self.number, self.serial, self.oldest, self.list_size, self.list_hash, *self.bytes, _name) = RELEASE_ROOT.unpack_from(blob)
        if magic != ROOT_MAGIC or form != 1 or zero != 0 or self.number == 0 or not 1 <= self.oldest <= self.number:
            raise ValueError("not a release's root")
        if not RELEASE_LIST.size < self.list_size <= RELEASE_LIST.size + FILES_MAX * RELEASE_FILE.size:
            raise ValueError("the list is too long")
        if not signature_fits(blob[:size], blob[size:], pack):
            raise ValueError("not signed with the pack's key")
        self.blob = blob
        self.wanted = {self.list_hash: self.list_size}  # SHA-256 -> size, of everything that belongs to it

    def read_list(self, data):
        magic, form, count, number, _zero = RELEASE_LIST.unpack_from(data)
        if magic != LIST_MAGIC or form != 1 or number != self.number or len(data) != RELEASE_LIST.size + count * RELEASE_FILE.size:
            raise ValueError("not a release's list")
        wanted = dict(self.wanted)
        for i in range(count):
            _region, _kind, _zero, size, sha, _sha1, _path = RELEASE_FILE.unpack_from(data, RELEASE_LIST.size + i * RELEASE_FILE.size)
            if wanted.get(sha, size) != size or (size == 0) != (sha == EMPTY_HASH):
                raise ValueError("a file's size makes no sense")
            if size > FILE_BYTES_MAX:
                raise ValueError("a file is larger than the game takes")
            if size != 0:  # an empty one, such as a track's place that is free again, has no parts to send
                wanted[sha] = size
        if sum(wanted.values()) > RELEASE_BYTES_MAX:
            raise ValueError("too large")
        self.wanted = wanted


def map_file(path, size):
    """A file on the disk as a read-only buffer (mmap: it is read from the disk as it is used, and the system's cache keeps what it can), or None
    if it doesn't have that size."""
    with open(path, "rb") as file:
        if os.fstat(file.fileno()).st_size != size or size == 0:
            return None
        return mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ)


def close_file(data):
    if isinstance(data, mmap.mmap):
        data.close()


class Upload:
    """A file that is on its way: in memory, or with a path in a file next to where it goes (path + ".part"), part by part."""

    def __init__(self, size, path=None):
        self.size = size
        self.missing = set(range((size + PART_SIZE - 1) // PART_SIZE))
        self.path = path
        self.data = self.file = None
        if path is None:
            self.data = bytearray(size)
        else:
            self.file = open(path + ".part", "w+b")
            self.file.truncate(size)

    def write(self, start, part):
        if self.file is None:
            self.data[start:start + len(part)] = part
        else:
            self.file.seek(start)
            self.file.write(part)

    def finish(self, sha):
        """All parts are here: the file (bytes, or mapped from its place), or None if it is wrong (and gone)."""
        if self.file is None:
            data = bytes(self.data)
            return data if hashlib.sha256(data).digest() == sha else None
        self.file.close()
        self.file = None
        part = self.path + ".part"
        data = map_file(part, self.size)
        right = data is not None and hashlib.sha256(data).digest() == sha
        close_file(data)
        if not right:
            os.remove(part)
            return None
        os.replace(part, self.path)
        return map_file(self.path, self.size)

    def drop(self):
        if self.file is not None:
            self.file.close()
            self.file = None
            try:
                os.remove(self.path + ".part")
            except OSError:
                pass


class Releases:
    """The release the games are given, and the one being uploaded. With a folder, both survive a restart."""

    def __init__(self, folder, pack=PACK_LUMINOUS):
        self.folder = folder  # None: in memory only
        self.pack = pack  # whose: its roots are signed with that pack's key
        self.tag = pack_tag(pack)
        self.files = {}  # the first ID_SIZE bytes of a SHA-256 -> the file: mapped from the folder (map_file), or bytes without one
        self.current = None
        self.offered = None
        self.uploads = {}
        self.upload_pass = None
        self.secret = os.urandom(32)  # for the games' passes
        if folder is None:
            return
        try:
            os.makedirs(os.path.join(folder, "files"), exist_ok=True)
            with open(os.path.join(folder, "release.bin"), "rb") as file:
                release = Release(file.read(4096), pack)
        except FileNotFoundError:
            return
        except (OSError, ValueError) as error:
            log.warning("release%s: the kept one can't be used: %s", self.tag, error)
            return
        try:
            if self.load(release):
                raise ValueError("files are missing")
            self.current = release
        except (OSError, ValueError) as error:
            log.warning("release%s: the kept one can't be used: %s", self.tag, error)

    def path(self, sha):
        return os.path.join(self.folder, "files", sha.hex())

    def load(self, release):
        """Takes what there is of it from the disk; the SHA-256s of what isn't there."""
        for step in range(2):  # the list first, then what it names
            for sha, size in release.wanted.items():
                if sha[:ID_SIZE] not in self.files and self.folder is not None:
                    try:
                        data = map_file(self.path(sha), size)
                    except (OSError, ValueError):
                        continue
                    if data is not None and hashlib.sha256(data).digest() == sha:
                        self.files[sha[:ID_SIZE]] = data
                    else:
                        close_file(data)
            if step == 0:
                if release.list_hash[:ID_SIZE] not in self.files:
                    return [release.list_hash]
                release.read_list(self.files[release.list_hash[:ID_SIZE]])
        return [sha for sha in release.wanted if sha[:ID_SIZE] not in self.files]

    def game_pass(self, ip, hour):
        return hmac.new(self.secret, ("%s %d" % (ip, hour)).encode(), hashlib.sha256).digest()[:PASS_SIZE]

    def is_game_pass(self, ip, value):
        hour = int(time.monotonic() // 3600)
        return any(hmac.compare_digest(value, self.game_pass(ip, h)) for h in (hour, hour - 1))

    def offer(self, blob):
        """A new release's root: (0, what is still missing of it), or (why it is refused, None)."""
        if self.offered is None or self.offered.blob != blob:
            if self.current is not None and self.current.blob == blob:
                return 0, []  # the same once more: the answer to the last one was lost
            try:
                release = Release(blob, self.pack)
            except ValueError as error:
                log.info("release%s: an offer was refused: %s", self.tag, error)
                return NEWS_NOT_VALID, None
            if self.current is not None and release.serial <= self.current.serial:
                return NEWS_NOT_NEWER, None
            self.offered = release
            self.drop_uploads()
            self.upload_pass = os.urandom(PASS_SIZE)
        try:
            missing = self.load(self.offered)
        except ValueError as error:
            log.info("release%s: an offer was refused: %s", self.tag, error)
            self.offered = None
            return NEWS_NOT_VALID, None
        if not missing:
            self.take()
        return 0, missing

    def put(self, sha_id, index, part):
        """A part of an offered file: what to answer, or None if nobody wants it."""
        if self.offered is None:
            return None
        if sha_id in self.files:
            return PUT_COMPLETE
        sha = next((s for s in self.offered.wanted if s[:ID_SIZE] == sha_id), None)
        if sha is None:
            return None
        upload = self.uploads.get(sha_id)
        try:
            if upload is None:
                upload = self.uploads[sha_id] = Upload(self.offered.wanted[sha], self.path(sha) if self.folder is not None else None)
            start = index * PART_SIZE
            if start >= upload.size:
                return None
            if index in upload.missing:
                upload.write(start, part[:min(PART_SIZE, upload.size - start)])
                upload.missing.discard(index)
            if upload.missing:
                return PUT_NOTED
            del self.uploads[sha_id]
            data = upload.finish(sha)
        except OSError as error:  # the disk: no answer, and the maker gives up after a while
            log.warning("release%s: an upload can't be written: %s", self.tag, error)
            if upload is not None:
                upload.drop()
            self.uploads.pop(sha_id, None)
            return None
        if data is None:
            return PUT_WRONG
        self.files[sha_id] = data
        return PUT_COMPLETE

    def drop_uploads(self):
        for upload in self.uploads.values():
            upload.drop()
        self.uploads = {}

    def close(self):
        """The server stops: the files are let go (Windows keeps a mapped file from being deleted)."""
        self.drop_uploads()
        for data in self.files.values():
            close_file(data)
        self.files = {}
        self.current = self.offered = None

    def write(self, path, data):
        if path is None:
            return
        try:
            with open(path + ".new", "wb") as file:
                file.write(data)
            os.replace(path + ".new", path)
        except OSError as error:
            log.warning("release%s: only kept until the server stops: %s", self.tag, error)
            self.folder = None

    def take(self):
        """The offered release is complete: the games are given this one from now on. The files of the one before stay, for downloads that are running."""
        self.drop_uploads()
        before, self.current, self.offered = self.current, self.offered, None
        log.info("release%s: the files of beta %d are here: %d, %d KB", self.tag, self.current.number, len(self.current.wanted) - 1,
                 sum(self.current.wanted.values()) >> 10)
        if self.folder is not None:
            self.write(os.path.join(self.folder, "release.bin"), self.current.blob)
        kept = set(self.current.wanted) | (set(before.wanted) if before is not None else set())
        ids = {sha[:ID_SIZE] for sha in kept}
        for sha_id in [i for i in self.files if i not in ids]:
            close_file(self.files.pop(sha_id))  # (a TCP download of it that is still running ends: FileServer)
        if self.folder is None:
            return
        try:
            names = {sha.hex() for sha in kept}
            for name in os.listdir(os.path.join(self.folder, "files")):
                if name not in names:
                    os.remove(os.path.join(self.folder, "files", name))
        except OSError as error:
            log.warning("release%s: old files can't be deleted: %s", self.tag, error)


class Room:
    __slots__ = ("addr", "public", "room_key", "pid", "token", "proven", "last_seen")

    def __init__(self, addr, public, room_key, pid, token, proven, now):
        self.addr = addr  # where the server sees the host: its own sends go there
        self.public = public  # where guests are told the host is (public_endpoint)
        self.room_key = room_key
        self.pid = pid
        self.token = token  # the host's token, 0 for a game from before the tokens
        self.proven = proven  # registered from the public address its code stands for
        self.last_seen = now

    def is_host(self, addr, pid, token):
        """Whether a REGISTER or UNREGISTER for this room comes from its host."""
        if pid != self.pid:
            return False
        if self.token != 0:
            return token == self.token
        return addr[0] == self.addr[0]  # no token: only from the address it was registered from


class Seeker:
    """A game that looks for a worldwide room, or hosts one."""
    __slots__ = ("addr", "public", "lan", "room_key", "pool", "pid", "token", "group_id", "players", "flags", "order",
                 "last_seen", "closed_since", "room_since", "hosts", "hosts_since", "roster", "roster_group", "roster_at", "roster_flags")

    def __init__(self, order):
        self.order = order  # who came first: of two that look, the newer joins the older
        self.closed_since = None
        self.room_since = None  # wall clock: since when it has had a room of 2 or more
        self.hosts = None  # the group id of the room it says it hosts, and since when it has said so
        self.hosts_since = 0.0
        self.roster = None  # who plays there (ROSTER): [{"name", "fc", "rating"}], of the room roster_group, at roster_at
        self.roster_group = 0
        self.roster_at = 0.0
        self.roster_flags = 0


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
    WW_HOST, WW_CLOSED, WW_POOLS, ROSTER_VOTING, ROSTER_RACING = WW_HOST, WW_CLOSED, WW_POOLS, ROSTER_VOTING, ROSTER_RACING  # for djrooms.py

    def __init__(self, ttl, max_rooms, limiter, news=None, releases=None, classic_news=None, classic_releases=None, tracks=None):
        self.ttl = ttl
        self.max_rooms = max_rooms
        self.limiter = limiter
        # each pack's announcements and release (the header's pack picks them); news and releases are Luminous Redux's, as before
        self.news = news if news is not None else News(None)
        self.releases = releases if releases is not None else Releases(None)
        self.packs = {PACK_LUMINOUS: (self.news, self.releases),
                      PACK_CLASSIC: (classic_news if classic_news is not None else News(None, PACK_CLASSIC),
                                     classic_releases if classic_releases is not None else Releases(None, PACK_CLASSIC))}
        self.tracks = tracks  # djtracks.Tracks, or None: each pack's track updates, as packs of their own for the games
        for channel, updates in (tracks.packs() if tracks is not None else {}).items():
            self.packs[channel] = (None, updates)
            news = self.packs[PACK_LUMINOUS if channel == djtracks.LUMINOUS else PACK_CLASSIC][0]
            updates.newest_beta = lambda news=news: news.current.number if news.current is not None else 0
        self.publish_limiter = RateLimiter(2.0, 10.0)  # for all addresses together, per pack: checking a signature takes time
        self.get_limiter = RateLimiter(2000.0, 500.0)  # a download's parts: about 2 MB a second for one address
        self.rooms = {}  # room code -> Room
        self.live = djrooms.LiveRooms(self) if djrooms is not None else None
        self.transport = None
        self.counts = {"registers": 0, "lookups": 0, "found": 0, "ignored": 0, "worldwide": 0, "introduced": 0,
                       "refused": 0, "news": 0, "parts": 0, "classic news": 0, "classic parts": 0}
        self.owners = {}  # room code -> when the address it stands for last registered it
        self.max_owners = 200000
        self.seekers = {}  # (room key, pool, pid, the address it sends from) -> Seeker
        self.seeker_order = 0
        self.ww_ttl = 30.0  # seconds a game is kept without a STATUS
        self.ww_patience = 150.0  # seconds a closed room keeps the others waiting for it
        self.ww_alive = 8.0  # seconds after a STATUS during which only the same token may speak for that game
        self.secret = secrets.token_bytes(16)  # for public_id

    def connection_made(self, transport):
        self.transport = transport

    def error_received(self, exc):
        # an ICMP error for an earlier send (a player that went away): nothing to do
        log.debug("socket error: %s", exc)

    def datagram_received(self, data, addr):
        now = time.monotonic()
        if self.live is not None and data[:4] == djrooms.TAG:  # by its mark: other messages can be as long
            if not self.limiter.allow(addr[0], now) or not self.live.on_packet(addr, data, now, public_endpoint):
                self.counts["ignored"] += 1
            return
        if len(data) == GET_SIZE:
            self.on_get(addr, data, now)
            return
        if len(data) == PUT_SIZE:
            self.on_put(addr, data)
            return
        if len(data) in ROSTER_SIZES:
            if self.limiter.allow(addr[0], now):
                self.on_roster(addr, data, now)
            else:
                self.counts["ignored"] += 1
            return
        if len(data) not in (PACKET.size, WW_PACKET.size, NEWS_QUESTION) or not self.limiter.allow(addr[0], now):
            self.counts["ignored"] += 1
            return
        if len(data) == WW_PACKET.size:
            self.on_worldwide(addr, data, now)
            return
        if len(data) == NEWS_QUESTION:
            self.on_news(addr, data, now)
            return
        magic, version, ptype, token_hi, room_key, pid, code_hi, code_lo, ip, port, token_lo = PACKET.unpack(data)
        code = (code_hi << 32) | code_lo
        token = (token_hi << 16) | token_lo
        if magic != MAGIC or version != VERSION or code >= MAX_CODE:
            self.counts["ignored"] += 1
            return
        if ptype == REGISTER:
            self.on_register(addr, public_endpoint(addr, ip, port), room_key, pid, token, code, now)
        elif ptype == LOOKUP:
            self.on_lookup(addr, public_endpoint(addr, ip, port), room_key, pid, code, now)
        elif ptype == UNREGISTER:
            self.on_unregister(addr, pid, token, code)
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

    def may_take(self, room, addr, pid, code, proven, now):
        """Whether a sender that is not the room's host may open the room of this code (room: the one open now, or
        None). proven: it sends from the public address the code stands for."""
        if room is None:
            # nobody's right now, but a code that its own address has opened lately is kept for that address
            return proven or now - self.owners.get(code, -OWNER_MEMORY) >= OWNER_MEMORY
        if proven and not room.proven:
            return True  # the code's own address, and the room was opened from elsewhere
        if room.proven and not proven:
            return False
        # the host's own next session (a game started again has another token), once the old one has gone quiet
        if now - room.last_seen <= STALE_ROOM or pid != room.pid:
            return False
        return proven or addr[0] == room.addr[0]

    # --- room codes for djrooms.py: a room there has one like any other room ---

    def keep_code(self, code, addr, public, room_key, pid, token, now):
        """A REGISTER without its answer: whether the code leads to this host now."""
        if not 0 < code < MAX_CODE:
            return False
        return self.register(addr, public, room_key, pid, token, code, now)

    def move_code(self, code, old_token, addr, public, room_key, pid, token, now):
        """The room of this code has another host: whether the code leads to that one now. Not when the code was opened anew with another token: the
        address it stands for has another room."""
        if not 0 < code < MAX_CODE:
            return False
        room = self.live_room(code, now)
        if room is not None and room.token != old_token:
            return False
        self.rooms[code] = Room(addr, public, room_key, pid, token, False, now)
        return True

    def close_code(self, code, token):
        room = self.rooms.get(code)
        if room is not None and room.token == token:
            del self.rooms[code]

    def on_register(self, addr, public, room_key, pid, token, code, now):
        self.counts["registers"] += 1
        if self.register(addr, public, room_key, pid, token, code, now):
            self.send(addr, REGISTER_ACK, room_key, pid, code, public)
        else:
            self.send(addr, REGISTER_TAKEN, room_key, 0, code)

    def register(self, addr, public, room_key, pid, token, code, now):
        """Whether this sender's room is the one of this code now."""
        stands_for = code_address(code)
        proven = (stands_for is not None and stands_for == ip_to_int(public[0]) and is_public(public[0]))
        room = self.live_room(code, now)
        if room is not None and room.is_host(addr, pid, token):
            if room.token == 0:
                room.token = token  # its game has tokens now: the room is kept by one from here on
            room.addr = addr  # the host's router may have given it another port meanwhile
            room.public = public
            room.room_key = room_key
            room.proven = proven
            room.last_seen = now
        else:
            if not self.may_take(room, addr, pid, code, proven, now) or (room is None and len(self.rooms) >= self.max_rooms):
                self.counts["refused"] += 1
                return False
            log.debug("room %012d %s", code, "opened" if room is None else "opened anew by its host")
            self.rooms[code] = Room(addr, public, room_key, pid, token, proven, now)
        if proven and (code in self.owners or len(self.owners) < self.max_owners):
            self.owners[code] = now
        return True

    def on_lookup(self, addr, public, room_key, pid, code, now):
        self.counts["lookups"] += 1
        room = self.live_room(code, now)
        if room is None or room.room_key != room_key:
            self.send(addr, LOOKUP_FAIL, room_key, pid, code)
            return
        self.counts["found"] += 1
        if self.live is not None:
            self.live.on_code(code, addr[0], pid, now)
        self.send(addr, LOOKUP_ACK, room_key, 0, code, room.public)  # where the host is, and nothing else about it
        self.send(room.addr, PUNCH_REQUEST, room_key, 0, code, public)

    def on_unregister(self, addr, pid, token, code):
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
         wanted, _self_port, _count, token) = WW_PACKET.unpack(data)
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
        if seeker.players < 2:
            seeker.room_since = None
        elif seeker.room_since is None:
            seeker.room_since = time.time()
        seeker.flags = flags
        seeker.last_seen = now
        hosts = group_id if flags & WW_HOST and seeker.players >= 2 else None
        if seeker.hosts != hosts:
            seeker.hosts, seeker.hosts_since = hosts, now
        if flags & WW_CLOSED:
            if seeker.closed_since is None:
                seeker.closed_since = now
        else:
            seeker.closed_since = None
        if not flags & WW_WANT:
            self.ww_send(addr, WW_OK, 0, 0, pool_key, pid, 0, None, None, public, token)
            return
        if flags & WW_ONE_ROOM and self.live is not None:
            best = self.live.worldwide_host(wanted, room_key, pool, now)
            if best is None or best.pid == pid:
                self.ww_send(addr, WW_NONE, 0, WW_GONE, pool_key, pid, 0, None, None, public, token)
                return
            is_full = not self.ww_has_place(best, seeker, now)
            if best.flags & WW_CLOSED or is_full:
                self.ww_send(addr, WW_NONE, best.players, WW_BUSY | (WW_FULL if is_full else 0), pool_key, pid, 0, None, None, public, token)
                return
        else:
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

    def on_roster(self, addr, data, now):
        """Who plays in a room, or who looks alone (ROSTER, since Beta 113): kept with the entry of its STATUS, for the API."""
        (magic, version, ptype, count, flags, room_key, pid, pool, group_id, _ip, _port, _lan_port, _lan_ip,
         _self_ip, _self_port, _count, token) = WW_PACKET.unpack_from(data)
        if magic != WW_MAGIC or version != WW_VERSION or ptype != WW_ROSTER or pid == 0 or \
                WW_PACKET.size + count * ROSTER_ENTRY.size != len(data):
            self.counts["ignored"] += 1
            return
        seeker = self.seekers.get((room_key, pool, pid, addr[0]))
        if seeker is None or seeker.token != token or seeker.addr != addr:  # only the game behind that entry's STATUS
            self.counts["ignored"] += 1
            return
        members = []
        for i in range(count):
            fc, _pid, rating, players, _aid, _zero, name1, name2, _zero2 = ROSTER_ENTRY.unpack_from(data, WW_PACKET.size + i * ROSTER_ENTRY.size)
            members.append({"name": roster_name(name1), "fc": friend_code(fc), "rating": rating if 0 < rating <= MAX_RATING else None})
            if players >= 2:  # split screen: the second player has no license of its own
                members.append({"name": roster_name(name2), "fc": "", "rating": None})
        seeker.roster, seeker.roster_group, seeker.roster_at, seeker.roster_flags = members, group_id, now, flags

    def roster_of(self, seeker, now):
        """Who plays in a room by its host's last ROSTER, and that one's flags: nobody without a ROSTER of this very room."""
        if seeker.roster is None or now - seeker.roster_at > ROSTER_MAX_AGE or seeker.roster_group != seeker.group_id:
            return [], 0
        return seeker.roster, seeker.roster_flags

    def ww_has_place(self, room, asker, now):
        """Whether everybody at the asker's console fits into that room. STATUS counts consoles; a split screen's second player is only in the ROSTER."""
        there = max(room.players, len(self.roster_of(room, now)[0]))
        return there + (2 if len(self.roster_of(asker, now)[0]) == 2 else 1) <= WW_MAX_PLAYERS

    def ww_rooms(self, now, room_key=None):
        """The worldwide rooms: (room key, pool, group id) -> the entry of its host. Two can say that they host the same one: a host who left without a word
        next to the room's new one, or somebody who only says so. Whoever said it first has it, as long as it is heard from."""
        rooms = {}
        for seeker in self.seekers.values():
            if seeker.hosts is None or now - seeker.last_seen > self.ww_ttl or (room_key is not None and seeker.room_key != room_key):
                continue
            key = (seeker.room_key, seeker.pool, seeker.group_id)
            is_heard = now - seeker.last_seen <= WW_HEARD
            rank = (is_heard, -seeker.hosts_since if is_heard else seeker.last_seen, -seeker.order)
            if key not in rooms or rank > rooms[key][0]:
                rooms[key] = (rank, seeker)
        return {key: seeker for key, (_, seeker) in rooms.items()}

    def public_id(self, group_id):
        """A room's number for the API: not its real one."""
        return int.from_bytes(hashlib.blake2b(group_id.to_bytes(4, "big"), key=self.secret, digest_size=4).digest(), "big")

    def worldwide_report(self, now):
        """The rooms and the games that look alone, for the API (the notes' "The worldwide API")."""
        rooms, searching = [], {}
        hosts = self.ww_rooms(now)
        for seeker in list(hosts.values()) + [s for s in self.seekers.values() if s.hosts is None]:
            if now - seeker.last_seen > self.ww_ttl:
                continue
            named = seeker.roster is not None and now - seeker.roster_at <= ROSTER_MAX_AGE
            mode = pool_mode(seeker.pool)
            if seeker.hosts is not None:
                named = named and seeker.roster_group == seeker.group_id
                closed = bool(seeker.flags & WW_CLOSED)
                racing = named and bool(seeker.roster_flags & ROSTER_RACING)
                voting = named and bool(seeker.roster_flags & ROSTER_VOTING)
                state = "racing" if racing else "voting" if voting else "starting" if closed else "open"  # the room is closed while it votes
                rooms.append({"id": "DC-%08X" % self.public_id(seeker.group_id), "mode": mode, "players": seeker.players, "closed": closed,
                              "state": state, "since": iso_time(seeker.room_since), "named": named, "members": list(seeker.roster) if named else []})
            elif seeker.flags & (WW_WANT | WW_HOST):
                entry = searching.setdefault(mode, {"mode": mode, "players": [], "unnamed": 0})
                if named:
                    entry["players"].extend(seeker.roster[:2])
                else:
                    entry["unnamed"] += 1
        return {"updated": iso_time(time.time()), "rooms": sorted(rooms, key=lambda r: (r["since"] or "", r["id"])),
                "searching": sorted(searching.values(), key=lambda e: e["mode"])}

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
                if other.flags & WW_ONE_ROOM:  # it waits for a room it has picked
                    continue
                if other.order < asker.order and (lone is None or other.order < lone.order):
                    lone = other
                continue
            if not other.flags & WW_HOST or not self.ww_has_place(other, asker, now):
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

    # --- news ---

    def news_send(self, addr, ptype, nonce, content=b"", pack=PACK_LUMINOUS):
        self.transport.sendto(NEWS_HEADER.pack(NEWS_MAGIC, NEWS_VERSION, ptype, len(content), nonce, pack) + content, addr)

    def on_news(self, addr, data, now):
        magic, version, ptype, length, nonce, pack = NEWS_HEADER.unpack_from(data)
        if magic != NEWS_MAGIC or version != NEWS_VERSION or length > NEWS_QUESTION - NEWS_HEADER.size or pack not in self.packs:
            self.counts["ignored"] += 1
            return
        news, releases = self.packs[pack]
        if news is None and ptype != ROOT:  # track updates have no announcements, and come in over HTTP (djtracks.py)
            self.counts["ignored"] += 1
            return
        if ptype in (NEWS_ASK, NEWS_PAST):
            # ASK: [u32 the newest format the game understands]; PAST: u32 the beta, [u32 that format]. Games from before Beta 112 send no format: 1
            values = struct.unpack_from(">%dI" % min(length // 4, 2), data, NEWS_HEADER.size)
            if ptype == NEWS_PAST and not values:
                self.counts["ignored"] += 1
                return
            self.count_news(pack)
            form = values[-1] if len(values) == (1 if ptype == NEWS_ASK else 2) else ANNOUNCEMENT_FORMAT
            said = news.answer(values[0] if ptype == NEWS_PAST else None, form)
            if said is None:
                self.news_send(addr, NEWS_NONE, nonce, pack=pack)
            else:
                self.news_send(addr, NEWS_NEWS, nonce, said.blob, pack)
        elif ptype == NEWS_PUBLISH and self.publish_limiter.allow(("all", pack), now):
            why = news.take(data[NEWS_HEADER.size:NEWS_HEADER.size + length])
            if why == NEWS_NOT_NEWER:
                self.news_send(addr, NEWS_REFUSED, nonce, struct.pack(">BI", why, news.refused_serial), pack)
            elif why:
                self.news_send(addr, NEWS_REFUSED, nonce, bytes([why]), pack)
            else:
                self.news_send(addr, NEWS_PUBLISHED, nonce, bytes([1 if news.path is not None else 0]), pack)
        elif ptype == ROOT:
            release = releases.current
            game_pass = releases.game_pass(addr[0], int(now // 3600))
            self.news_send(addr, ROOTIS, nonce, game_pass + (release.blob if release is not None else b""), pack)
        elif ptype == OFFER and self.publish_limiter.allow(("offer", pack), now):
            self.on_offer(addr, data[NEWS_HEADER.size:NEWS_HEADER.size + length], nonce, releases, pack)
        else:
            self.counts["ignored"] += 1

    def count_news(self, pack):
        self.counts["news"] += 1
        if pack == PACK_CLASSIC:
            self.counts["classic news"] += 1

    # --- releases ---

    def on_offer(self, addr, blob, nonce, releases, pack):
        why, missing = releases.offer(blob)
        if why == NEWS_NOT_NEWER:
            self.news_send(addr, NEWS_REFUSED, nonce, struct.pack(">BI", why, releases.current.serial), pack)
        elif why:
            self.news_send(addr, NEWS_REFUSED, nonce, bytes([why]), pack)
        elif missing:
            ids = b"".join(sha[:ID_SIZE] for sha in missing[:(NEWS_QUESTION - NEWS_HEADER.size - PASS_SIZE) // ID_SIZE])
            self.news_send(addr, WANTED, nonce, releases.upload_pass + ids, pack)
        else:
            self.news_send(addr, NEWS_PUBLISHED, nonce, bytes([1 if releases.folder is not None else 0]), pack)

    def on_get(self, addr, data, now):
        magic, version, ptype, _length, nonce, pack = NEWS_HEADER.unpack_from(data)
        if magic != NEWS_MAGIC or version != NEWS_VERSION or ptype != GET or pack not in self.packs or not self.get_limiter.allow(addr[0], now):
            self.counts["ignored"] += 1
            return
        releases = self.packs[pack][1]
        at = NEWS_HEADER.size
        game_pass, sha_id = data[at:at + PASS_SIZE], data[at + PASS_SIZE:at + PASS_SIZE + ID_SIZE]
        index = int.from_bytes(data[at + PASS_SIZE + ID_SIZE:at + PASS_SIZE + ID_SIZE + 4], "big")
        if not releases.is_game_pass(addr[0], game_pass):
            self.news_send(addr, GONE, nonce, bytes([GONE_PASS]), pack)
            return
        file = releases.files.get(sha_id)
        if file is None or index * PART_SIZE >= len(file):
            self.news_send(addr, GONE, nonce, bytes([GONE_FILE]), pack)
            return
        self.counts["parts"] += 1
        if pack == PACK_CLASSIC:
            self.counts["classic parts"] += 1
        self.news_send(addr, PART, nonce, struct.pack(">I", index) + file[index * PART_SIZE:(index + 1) * PART_SIZE], pack)

    def on_put(self, addr, data):
        magic, version, ptype, _length, nonce, pack = NEWS_HEADER.unpack_from(data)
        at = NEWS_HEADER.size
        upload_pass, sha_id = data[at:at + PASS_SIZE], data[at + PASS_SIZE:at + PASS_SIZE + ID_SIZE]
        releases = self.packs[pack][1] if pack in self.packs and self.packs[pack][0] is not None else None
        if magic != NEWS_MAGIC or version != NEWS_VERSION or ptype != PUT or releases is None or releases.upload_pass is None \
                or not hmac.compare_digest(upload_pass, releases.upload_pass):
            self.counts["ignored"] += 1
            return
        index = int.from_bytes(data[at + PASS_SIZE + ID_SIZE:at + PASS_SIZE + ID_SIZE + 4], "big")
        state = releases.put(sha_id, index, data[PUT_SIZE - PART_SIZE:])
        if state is not None:
            self.news_send(addr, HAVE, nonce, sha_id[:8] + struct.pack(">IB", index, state), pack)

    def sweep(self, now):
        for code in [code for code, room in self.rooms.items() if now - room.last_seen > self.ttl]:
            del self.rooms[code]
        for key in [key for key, seeker in self.seekers.items() if now - seeker.last_seen > self.ww_ttl]:
            del self.seekers[key]
        for code in [code for code, since in self.owners.items() if now - since >= OWNER_MEMORY]:
            del self.owners[code]
        if self.live is not None:
            self.live.sweep(now)
        self.limiter.forget_idle(now, 120.0)
        self.get_limiter.forget_idle(now, 120.0)


class FileServer:
    """The releases' files over TCP (the notes' "Files over TCP"), for the games from Beta 112 on: far faster than 1 KB UDP parts."""

    def __init__(self, server):
        self.server = server  # the RoomServer, whose packs' releases these are
        self.total = 0
        self.connections = {}  # address -> its connections now
        self.sent = {}  # address -> [hour, bytes sent to it in that hour]
        self.counts = {"files": 0, "bytes": 0, "busy": 0}

    def is_over(self, ip, hour):
        sent = self.sent.get(ip)
        return sent is not None and sent[0] == hour and sent[1] >= TCP_ADDRESS_BYTES_HOUR

    def note_sent(self, ip, hour, size):
        sent = self.sent.get(ip)
        if sent is None or sent[0] != hour:
            sent = self.sent[ip] = [hour, 0]
        sent[1] += size
        self.counts["bytes"] += size

    async def handle(self, reader, writer):
        peer = writer.get_extra_info("peername")
        ip = peer[0] if peer else "?"
        hour = int(time.monotonic() // 3600)
        if self.total >= TCP_CONNECTIONS_MAX or self.connections.get(ip, 0) >= TCP_ADDRESS_CONNECTIONS_MAX or self.is_over(ip, hour):
            self.counts["busy"] += 1
            writer.write(TCP_ANSWER.pack(TCP_MAGIC, 1, TCP_BUSY, 0, 0, 0))
            await self.close(writer)
            return
        self.total += 1
        self.connections[ip] = self.connections.get(ip, 0) + 1
        try:
            while True:
                question = await asyncio.wait_for(reader.readexactly(TCP_QUESTION.size), TCP_WAIT_QUESTION)
                magic, version, qtype, _zero, pack, _zero2, sha_id, start, length = TCP_QUESTION.unpack(question)
                if magic != TCP_MAGIC or version != 1 or qtype != TCP_FILE or pack not in self.server.packs:
                    break
                hour = int(time.monotonic() // 3600)
                data = self.server.packs[pack][1].files.get(sha_id)
                if self.is_over(ip, hour):
                    writer.write(TCP_ANSWER.pack(TCP_MAGIC, 1, TCP_BUSY, 0, 0, 0))
                    break
                if data is None or start >= len(data):
                    writer.write(TCP_ANSWER.pack(TCP_MAGIC, 1, TCP_NO_FILE, 0, 0, 0))
                    await asyncio.wait_for(writer.drain(), TCP_WAIT_TAKEN)
                    continue
                end = len(data) if length == 0 else min(len(data), start + length)
                writer.write(TCP_ANSWER.pack(TCP_MAGIC, 1, TCP_HERE, 0, end - start, len(data)))
                self.counts["files"] += 1
                for at in range(start, end, TCP_CHUNK):
                    chunk = data[at:min(end, at + TCP_CHUNK)]  # ValueError once the release is two releases old (closed)
                    writer.write(chunk)
                    self.note_sent(ip, hour, len(chunk))
                    await asyncio.wait_for(writer.drain(), TCP_WAIT_TAKEN)
        except (asyncio.TimeoutError, asyncio.IncompleteReadError, ConnectionError, OSError, ValueError):
            pass
        finally:
            try:
                await self.close(writer)  # it counts until it is gone
            finally:
                self.total -= 1
                left = self.connections.get(ip, 1) - 1
                if left > 0:
                    self.connections[ip] = left
                else:
                    self.connections.pop(ip, None)

    @staticmethod
    async def close(writer):
        try:
            writer.close()
            await asyncio.wait_for(writer.wait_closed(), 5.0)
        except (asyncio.TimeoutError, ConnectionError, OSError):
            writer.transport.abort()  # it doesn't take the rest: without this the connection would stay open for good

    def sweep(self, now):
        hour = int(now // 3600)
        for ip in [ip for ip, sent in self.sent.items() if sent[0] != hour]:
            del self.sent[ip]


class ApiServer:
    """GET /worldwide for a program on this machine, the pack's Discord bot (the notes' "The worldwide API"): HTTP/1.1, one answer a
    connection."""

    def __init__(self, server, clock=None):
        self.server = server  # the RoomServer
        self.clock = clock or time.monotonic  # the server's (tests give their own)

    async def handle(self, reader, writer):
        try:
            head = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 5.0)
            words = head.split(b"\r\n", 1)[0].decode("latin-1").split()
            tracks = self.server.tracks
            if len(words) >= 2 and words[0] == "GET" and words[1].split("?")[0] == "/worldwide":
                body, status = json.dumps(self.server.worldwide_report(self.clock()), ensure_ascii=False).encode("utf-8"), "200 OK"
            elif len(words) >= 2 and words[0] == "GET" and words[1].split("?")[0] == "/tracks/events" and tracks is not None:
                after = words[1].partition("?after=")[2]
                body, status = json.dumps(tracks.events_after(int(after) if after.isdigit() else 0), ensure_ascii=False).encode("utf-8"), "200 OK"
            else:
                body, status = b'{"error": "not found"}', "404 Not Found"
            writer.write(("HTTP/1.1 %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n"
                          % (status, len(body))).encode("ascii") + body)
            await asyncio.wait_for(writer.drain(), 5.0)
        except (asyncio.TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError, ConnectionError, OSError, ValueError):
            pass
        finally:
            writer.close()


class PublicApiServer:
    """The worldwide list for anyone (the notes' "The public worldwide list"): ApiServer's report, cached and rate limited per address."""

    CACHE_SECONDS = 2.0
    HEAD_MAX = 8192
    TOTAL_MAX = 200  # connections of all addresses together
    CLOSE_SECONDS = 30.0  # for the last of an answer

    def __init__(self, server, clock=None, rate=2.0, burst=4.0, connections=8):
        self.server = server
        self.clock = clock or time.monotonic
        self.limiter = RateLimiter(rate, burst)
        self.connections = connections
        self.open = {}
        self.body = None
        self.body_at = None

    def report_body(self, now):
        if self.body is None or now - self.body_at >= self.CACHE_SECONDS:
            self.body = json.dumps(self.server.worldwide_report(now), ensure_ascii=False).encode("utf-8")
            self.body_at = now
        return self.body

    async def handle(self, reader, writer):
        peer = writer.get_extra_info("peername")
        ip = peer[0] if peer else "?"
        if self.open.get(ip, 0) >= self.connections or sum(self.open.values()) >= self.TOTAL_MAX:
            writer.close()
            return
        self.open[ip] = self.open.get(ip, 0) + 1
        try:
            head = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 5.0)
            if len(head) > self.HEAD_MAX:
                return
            now = self.clock()
            lines = head.decode("latin-1").split("\r\n")
            words = lines[0].split()
            if len(words) >= 2 and self.server.tracks is not None and self.server.tracks.is_ours(words[1]):
                headers = {name.strip().lower(): value.strip() for name, _, value in (line.partition(":") for line in lines[1:] if line)}
                await self.server.tracks.handle(ip, words[0], words[1], headers, reader, writer, now)
                return
            if not self.limiter.allow(ip, now):
                body, status = b'{"error": "too many requests"}', "429 Too Many Requests"
            elif len(words) >= 2 and words[0] == "GET" and words[1].split("?")[0] == "/worldwide":
                body, status = self.report_body(now), "200 OK"
            else:
                body, status = b'{"error": "not found"}', "404 Not Found"
            writer.write(("HTTP/1.1 %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %d\r\nCache-Control: max-age=2\r\n"
                          "Access-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n" % (status, len(body))).encode("ascii") + body)
            await asyncio.wait_for(writer.drain(), 5.0)
        except (asyncio.TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError, ConnectionError, OSError, ValueError):
            pass
        finally:
            try:
                writer.close()
                await asyncio.wait_for(writer.wait_closed(), self.CLOSE_SECONDS)
            except (asyncio.TimeoutError, ConnectionError, OSError):
                writer.transport.abort()  # a client that doesn't read: it counts as one of its address's until here
            finally:
                self.open[ip] -= 1
                if self.open[ip] <= 0:
                    del self.open[ip]


async def serve(args):
    loop = asyncio.get_running_loop()
    classic = args.classic or None  # CTGP Classic's announcements and files, in a folder of their own
    if classic is not None:
        try:
            os.makedirs(classic, exist_ok=True)
        except OSError as error:
            log.warning("CTGP Classic's folder can't be made, its announcements and files are only kept until the server stops: %s", error)
            classic = None
    if djrooms is None:
        log.warning("friend rooms can't be followed to another host: djrooms.py can't be used: %r", djrooms_error)
    tracks = None
    if djtracks is None:
        log.warning("no track updates: djtracks.py can't be used: %r", djtracks_error)
    elif args.tracks:
        try:
            tracks = djtracks.Tracks(args.tracks, {djtracks.LUMINOUS: pack_key(PACK_LUMINOUS), djtracks.CLASSIC: pack_key(PACK_CLASSIC)})
        except Exception as error:  # as above
            log.warning("no track updates: %r", error)
    server = RoomServer(args.ttl, args.max_rooms, RateLimiter(args.rate, args.burst), News(args.news or None), Releases(args.releases or None),
                        News(os.path.join(classic, "news.bin") if classic else None, PACK_CLASSIC), Releases(classic, PACK_CLASSIC), tracks)
    transport, _ = await loop.create_datagram_endpoint(lambda: server, local_addr=(args.host, args.port))
    log.info("Direct Join room server listening on UDP %s:%d", args.host, args.port)
    files = FileServer(server)
    if tracks is not None:  # what an address may have in an hour: over TCP and over HTTP together
        tracks.is_over = lambda ip: files.is_over(ip, int(time.monotonic() // 3600))
        tracks.note_sent = lambda ip, size: files.note_sent(ip, int(time.monotonic() // 3600), size)
    tcp = None
    if args.tcp_port:
        try:
            tcp = await asyncio.start_server(files.handle, args.host, args.tcp_port, backlog=100)
            log.info("the releases' files also on TCP %s:%d", args.host, args.tcp_port)
        except OSError as error:
            log.warning("no files over TCP (the games take the UDP parts): %s", error)
    api = None
    if args.api:
        try:
            api_host, api_port = args.api.rsplit(":", 1)
            api = await asyncio.start_server(ApiServer(server).handle, api_host, int(api_port))
            log.info("the worldwide API on %s (GET /worldwide)", args.api)
        except (OSError, ValueError) as error:
            log.warning("no worldwide API on %s: %s", args.api, error)
    public = None
    if args.public_api:
        try:
            public_host, public_port = args.public_api.rsplit(":", 1)
            public = await asyncio.start_server(PublicApiServer(server).handle, public_host, int(public_port), limit=PublicApiServer.HEAD_MAX)
            log.info("the public worldwide list on %s (GET /worldwide)", args.public_api)
        except (OSError, ValueError) as error:
            log.warning("no public worldwide list on %s: %s", args.public_api, error)
    for pack, (news, releases) in server.packs.items():
        if news is None:
            log.info("tracks%s: %s", releases.tag, "%s is live" % releases.current.name if releases.current is not None else "no update yet")
            continue
        current, release, tag = news.current, releases.current, pack_tag(pack)
        log.info("news%s: %s%s", tag, "%s is announced" % current.name if current is not None and current.number else "nothing is announced",
                 "" if news.path is not None else " (no file for it: an announcement is only kept until the server stops)")
        log.info("release%s: %s%s", tag, "the files of beta %d are here" % release.number if release is not None else "no files to download",
                 "" if releases.folder is not None else " (no folder for them: files are only kept until the server stops)")
    last_report = time.monotonic()
    try:
        while True:
            await asyncio.sleep(10)
            now = time.monotonic()
            server.sweep(now)
            files.sweep(now)
            if tracks is not None:
                tracks.sweep(now)
            if now - last_report >= args.report:
                c, f = server.counts, files.counts
                hosting = sum(1 for s in server.seekers.values() if s.players >= 2)
                log.info("rooms open %d, worldwide rooms %d, looking %d | last %d min: registers %d, lookups %d"
                         " (found %d), worldwide messages %d (introductions %d), news asked %d (CTGP Classic %d), file parts sent %d (CTGP Classic %d),"
                         " files over TCP %d (%d MB, busy %d), refused %d, ignored %d",
                         len(server.rooms), hosting, len(server.seekers) - hosting, round((now - last_report) / 60),
                         c["registers"], c["lookups"], c["found"], c["worldwide"], c["introduced"], c["news"], c["classic news"], c["parts"],
                         c["classic parts"], f["files"], f["bytes"] >> 20, f["busy"], c["refused"], c["ignored"])
                for counts in (c, f):
                    for key in counts:
                        counts[key] = 0
                last_report = now
    finally:
        transport.close()
        if tcp is not None:
            tcp.close()
        if api is not None:
            api.close()
        if public is not None:
            public.close()


def main():
    parser = argparse.ArgumentParser(description="Direct Join room server (introduces hosts and guests).")
    parser.add_argument("--host", default="0.0.0.0", help="address to listen on (default: all)")
    parser.add_argument("--port", type=int, default=47800, help="UDP port to listen on (default: 47800)")
    parser.add_argument("--tcp-port", type=int, default=-1, help="TCP port for the releases' files (default: the same number as --port; 0: none)")
    parser.add_argument("--api", default="127.0.0.1:47801",
                        help="address:port of the worldwide API for the pack's Discord bot (default: 127.0.0.1:47801, this machine only; \"\": none)")
    parser.add_argument("--public-api", default="",
                        help="address:port of the public worldwide list for the launcher's Direct Connection tab, and of the track updates (default: none; e.g. 0.0.0.0:47802)")
    parser.add_argument("--ttl", type=float, default=180.0, help="seconds a room is kept without a keep-alive")
    parser.add_argument("--max-rooms", type=int, default=20000, help="most rooms kept at once")
    parser.add_argument("--rate", type=float, default=20.0, help="packets a second allowed per address")
    parser.add_argument("--burst", type=float, default=40.0, help="packets at once allowed per address")
    parser.add_argument("--report", type=float, default=600.0, help="seconds between activity lines in the log")
    state = os.environ.get("STATE_DIRECTORY", "").split(":")[0]  # systemd's, from djserver.service
    parser.add_argument("--news", default=os.path.join(state, "news.bin") if state else "",
                        help="file that keeps the announced beta (default: news.bin in systemd's state directory; else none)")
    parser.add_argument("--releases", default=state, help="folder that keeps the newest beta's files (default: systemd's state directory; else none)")
    parser.add_argument("--classic", default=os.path.join(state, "classic") if state else "",
                        help="folder that keeps CTGP Classic's announced beta and files (default: classic in systemd's state directory; else none)")
    parser.add_argument("--tracks", default=os.path.join(state, "tracks") if state else "",
                        help="folder that keeps both packs' track updates (default: tracks in systemd's state directory; else none)")
    parser.add_argument("--verbose", action="store_true", help="log every room opened and closed")
    args = parser.parse_args()
    if args.tcp_port < 0:
        args.tcp_port = args.port
    logging.basicConfig(level=logging.DEBUG if args.verbose else logging.INFO,
                        format="%(asctime)s %(levelname)s %(message)s")
    try:
        asyncio.run(serve(args))
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
