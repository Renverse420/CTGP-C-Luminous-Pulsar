"""
Track updates (since Beta 159 and CTGP Classic v5 Beta 47): the part of djserver.py that keeps each pack's newest tracks, race tracks and battle
arenas with their cups, names, music and expert ghosts, for the games, the PC launcher and the project managers' program (the Track Tool).

A track update never has code in it, and the games take nothing but track files from one. So a pack's tracks can change without a new
CodeR.pul, whose hash Retro WFC would have to learn first.

Who may publish. The pack's maker has the pack's main key (announce.ps1's), which signs a CERTIFICATE for each project manager: a name, the pack,
and the public half of a key of their own. An update is signed with that key and carries the certificate. The games check both; this server also has the
list of the certificates that count (ACCESS, signed with the main key): taking somebody's certificate off it ends their access at once.
This server has no private key: whoever got into it could keep an update back, but not make one.

All numbers are big-endian, as the console's. "Pack" is the pack's channel here: 0x129A Luminous Redux, 0x129C CTGP Classic.

ROOT, 0x80 bytes, then its signature (RSA 2048, SHA-256, PKCS #1 1.5) by the project manager's key:
   0 'LUTR'   4 u16 format 1   6 u16 zero   8 u32 pack   C u32 revision (1, 2, 3...)   10 u32 time (unix)   14 u32 the oldest revision whose
   tracks it can be put on   18 u32 the oldest beta that can use it   1C u32 the list's size   20 the list's SHA-256   40 name[24] "Track
   Update 7"   58 u32 the track list's fingerprint, as the games compare it in a room   5C zero
LIST: 0x20 bytes, the certificate, the files, the notes:
   0 'LUTL'   4 u16 format 1   6 u16 how many files   8 u32 revision   C u32 pack   10 u32 the certificate's size   14 u32 the notes' size   18 zero
   a file, 0x60: 0 SHA-256   20 u32 size   24 u32 since: the revision that brought it, a pack whose tracks are that revision or newer has it
      28 u8 kind: 1 a file, 2 gone (the pack no longer has one there)   29 u8 zero   2A u16 zero   2C path[52] on the game's disc
   the notes, newest first: u32 revision, u16 the name's length, u16 the text's, name, text, then zeros up to a multiple of 4
   A list has every file that differs from revision 0, the tracks of the beta that brought all this.
CERTIFICATE, 0x250 bytes, then its signature by the main key:
   0 'LUTC'   4 u16 format 1   6 u16 zero   8 u32 pack   C u32 number   10 u32 made (unix)   14 u32 rights (1: track updates)   18 zero   20 name[32]
   40 the key as the console's RSAVerify wants it: u32 -1/n modulo 2^32, u32 n[64], u32 (2^4096 modulo n)[64], the lowest word first   244 zero
DOCUMENT, 0x20 bytes and its content, then its signature by the main key; the newest serial of each kind counts:
   0 'LUTD'   4 u16 format 1   6 u16 kind   8 u32 pack   C u32 serial   10 u32 the content's size   14 zero
   kind 1 ACCESS: JSON {"certificates": [{"number", "name", "created", "key": the first 32 hex digits of n's SHA-256}]}
   kind 2 BASE: revision 0, JSON (zlib): {"beta", "files": [[path, size, sha256]...], "config", "icons": [sha256, size] of files kept here, "arenas", "battleCups"}
   kind 3 PROGRAM: the newest Track Tool, JSON {"version": "1.2.3", "size", "sha": the program's SHA-256, "notes": [a line of what is new...]}; its serial is the version, a byte
      for each number (0x010203), so an older one never takes a newer one's place. Only the Track Tool asks for it: to the games the program is a file nobody told them about

The games: over UDP and TCP as for a beta (djserver.py's "Releases"), with the channel as the pack: ROOT, GET, a TCP question for a file.
HTTP, on the public port (djserver.py's --public-api), for the launcher and the Track Tool (<pack>: luminous or classic). Not encrypted: everything that matters is signed.
   GET  /tracks/<pack>                      JSON: the newest revision, who may publish, the base
   GET  /tracks/<pack>/revisions            JSON: all of them, newest first
   GET  /tracks/<pack>/revision/<n>         a revision: root, signature, list
   GET  /tracks/<pack>/base                 the BASE document; /tracks/<pack>/access the ACCESS one, /tracks/<pack>/program the PROGRAM one
   GET  /tracks/<pack>/file/<sha256>        a file
   POST /tracks/<pack>/offer                a new revision (root, signature, list): JSON {"token", "missing": [[sha256, size]...]}
   POST /tracks/<pack>/document             ACCESS, BASE or PROGRAM, the same answer
   PUT  /tracks/<pack>/upload/<token>/<sha256>   one of the missing files
   POST /tracks/<pack>/publish/<token>      everything is there: it is live from this moment on
   An error: {"error": what is wrong, in words, "code": a short name for it}
For the Discord bots, on this machine's API: GET /tracks/events?after=<id>: JSON {"last", "events": [{"id", "time", "pack", "what", ...}]}
The "text" of an update in /revisions and in the events is all of what changed, a line each ("- New: ..."), from the update's /Binaries/Tracks.txt. A list's note only has what the
game's window has room for.
"""
import asyncio
import hashlib
import hmac
import json
import logging
import mmap
import os
import re
import shutil
import struct
import time
import zlib

log = logging.getLogger("djserver")

LUMINOUS = 0x129A
CLASSIC = 0x129C
SLUGS = {"luminous": LUMINOUS, "classic": CLASSIC}
NAMES = {LUMINOUS: "Luminous Redux", CLASSIC: "CTGP Classic"}
# A pack that is out of beta: the number of its first version (CTGP Classic's v5.0.0, after v5 Beta 68), and the track update that one came with. Its players read a version for each track update, "v5.0.1.3": the
# third number counts the pack's versions, the last one the track updates since v5.0.0.0 (PulsarEngine/Update/VersionName.hpp). On the way between server, tool and games it stays "Track Update 7"
RELEASED = {CLASSIC: (69, 4)}


def version_name(pack, beta, revision):
    """What the players of a pack read for that track update when `beta` is the pack's newest version; "" for a pack that is in beta."""
    first, first_tracks = RELEASED.get(pack, (1 << 31, 0))
    return "v5.0.%d.%d" % (beta - first, min(max(revision - first_tracks, 0), 9999)) if beta >= first else ""


ROOT = struct.Struct(">4sHHIIIIII32s24sI36x")
LIST = struct.Struct(">4sHHIIII8x")
FILE = struct.Struct(">32sIIBBH52s")
CERTIFICATE = struct.Struct(">4sHHIIII8x32sI256s256s12x")
DOCUMENT = struct.Struct(">4sHHIII12x")
NOTE = struct.Struct(">IHH")
SIGNATURE = 256
assert (ROOT.size, LIST.size, FILE.size, CERTIFICATE.size, DOCUMENT.size) == (0x80, 0x20, 0x60, 0x250, 0x20)

KIND_FILE, KIND_GONE = 1, 2
DOC_ACCESS, DOC_BASE, DOC_PROGRAM = 1, 2, 3
DOC_FILES = {DOC_ACCESS: "access.bin", DOC_BASE: "base.bin", DOC_PROGRAM: "program.bin"}
RIGHT_TRACKS = 1
KEY_E = 65537
EMPTY = hashlib.sha256(b"").digest()

FILES_MAX = 1536  # as many as the games take
FILE_BYTES_MAX = 64 << 20
BINARY_BYTES_MAX = 2 << 20  # the four files in /Binaries, which the last look reads whole: a Config.pul has 100 KB, and the games take 2 MB of icons
GHOST_BYTES_MAX = 0x2800  # what the games have room for
UPDATE_BYTES_MAX = 1 << 30  # what one update may bring
LIST_BYTES_MAX = LIST.size + CERTIFICATE.size + SIGNATURE + FILES_MAX * FILE.size + (64 << 10)
DOCUMENT_BYTES_MAX = 512 << 10  # a BASE of 1500 files has about 80 KB
NOTES_NAME_MAX, NOTES_TEXT_MAX, NOTES_LINES_MAX, NOTES_LINE_MAX = 20, 600, 20, 32  # what the game's window has room for (UpdateClient.hpp)
FULL_TEXT_MAX = 40000  # letters of what changed, for the Track Tool's history and the bots: about 1000 lines
KEPT = 40  # revisions whose files stay here, for undoing
FREE_BYTES_MIN = 1 << 30  # of the disk: an upload that would leave less is refused
UPLOAD_LIFE = 3600.0  # seconds without anything new of it
# offers and documents that are read at once: they are in memory before anybody knows whose they are. All together so many bytes, not so many of them: a few addresses with
# unfinished ones would keep everybody else out
BODY_BYTES_ALL, ADDRESS_BODIES_MAX, BODY_SECONDS = 64 << 20, 2, 30.0
ID_SIZE = 16  # of a SHA-256, in the games' questions
PASS_SIZE = 8
EVENTS_KEPT = 200

# Everything a track update may have, and nothing else: the games refuse the rest too (Tracks/TrackUpdate.cpp)
NAME = r"[ !#-)+-.0-9;=@-\[\]-{}~]"  # a letter of a file's name: ASCII without the ones that Windows and SD cards can't store: " * / : < > ? \\ |
PATHS = re.compile(r"/Binaries/(?:Config\.pul|Arenas\.pul|CupIcons\.pul|Tracks\.txt)|/Race/Course/" + NAME + r"{1,34}\.szs"
                   r"|/Experts/\d{1,4}(?:_v\d{1,2})?_(?:150|200)F?\.rkg|/sound/strm/" + NAME + r"{1,30}_[nf]\.brstm", re.ASCII)
TRACK_PATH = re.compile(r"/Race/Course/(\d{1,4})(?:_(\d{1,2}))?\.szs", re.ASCII)
CONFIG, TRACKS_TXT, ARENAS, ICONS = "/Binaries/Config.pul", "/Binaries/Tracks.txt", "/Binaries/Arenas.pul", "/Binaries/CupIcons.pul"


class Refused(Exception):
    """What is wrong with something that was sent, in words for whoever sent it, and a short name for it."""

    def __init__(self, code, text):
        super().__init__(text)
        self.code, self.text = code, text


def write_file(path, data):
    """Whole or not at all, and there for good once this returns, also after a power cut."""
    with open(path + ".new", "wb") as file:
        file.write(data)
        file.flush()
        os.fsync(file.fileno())
    os.replace(path + ".new", path)
    keep_names(os.path.dirname(path))


def keep_names(folder):
    """Has the disk write down which files a folder has now."""
    if os.name != "posix":
        return
    try:
        fd = os.open(folder, os.O_RDONLY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)
    except OSError as error:
        log.warning("tracks: %s: %s", folder, error)


def rsa_fits(data, signature, n):
    """Whether it is an RSA signature (PKCS #1 1.5, SHA-256) of the data by the 2048-bit key n."""
    value = int.from_bytes(signature, "big")
    if len(signature) != SIGNATURE or value >= n:
        return False
    digest = b"\x30\x31\x30\x0d\x06\x09\x60\x86\x48\x01\x65\x03\x04\x02\x01\x05\x00\x04\x20" + hashlib.sha256(data).digest()
    wanted = b"\x00\x01" + b"\xff" * (SIGNATURE - 3 - len(digest)) + b"\x00" + digest
    return hmac.compare_digest(pow(value, KEY_E, n).to_bytes(SIGNATURE, "big"), wanted)


def words_to_int(raw):
    """A number as the console has it: words of 32 bits, the lowest first."""
    return int.from_bytes(b"".join(raw[i:i + 4] for i in range(len(raw) - 4, -1, -4)), "big")


def text_of(raw):
    return raw.split(b"\0")[0].decode("ascii", "replace")


def full_texts(tracks_txt):
    """All of what each update changed, by its name, from a Tracks.txt (the newest one has them all): "- New: ...", a line each."""
    texts = {}
    for match in re.finditer(rb"^#\d+ \S+\n([^\n]{1,40})\n((?:- [^\n]*(?:\n|\Z))+)", tracks_txt, re.M):
        text = match.group(2).decode("ascii", "replace").rstrip("\n")
        if len(text) > FULL_TEXT_MAX:
            kept = text[:max(text.rfind("\n", 0, FULL_TEXT_MAX), 0)] or text[:FULL_TEXT_MAX]
            text = "%s\n- and %d more" % (kept, text.count("\n") - kept.count("\n"))
        texts.setdefault(match.group(1).decode("ascii", "replace"), text)
    return texts


class Certificate:
    """A project manager's: who they are, and their key. Raises Refused if it isn't one of this pack signed with its main key."""

    def __init__(self, blob, pack, main_n):
        if len(blob) != CERTIFICATE.size + SIGNATURE:
            raise Refused("certificate", "This access file is damaged.")
        magic, form, zero, own_pack, self.number, self.created, self.rights, name, n0, n, square = CERTIFICATE.unpack_from(blob)
        if magic != b"LUTC" or form != 1 or zero != 0:
            raise Refused("certificate", "This access file is damaged.")
        if own_pack != pack:
            raise Refused("pack", "This access is for %s, not for %s." % (NAMES.get(own_pack, "another pack"), NAMES[pack]))
        if not rsa_fits(blob[:CERTIFICATE.size], blob[CERTIFICATE.size:], main_n):
            raise Refused("certificate", "This access was not made by the pack's owner.")
        self.name = text_of(name)
        self.n = words_to_int(n)
        # the two other numbers are what the console calculates with: wrong ones would make every game refuse the update
        if self.n.bit_length() != 2048 or n0 * (self.n & 0xFFFFFFFF) & 0xFFFFFFFF != 0xFFFFFFFF or words_to_int(square) != pow(2, 4096, self.n):
            raise Refused("certificate", "The key in this access file is damaged.")
        self.key_id = hashlib.sha256(self.n.to_bytes(SIGNATURE, "big")).hexdigest()[:32]


class Entry:
    """A file of a revision's list."""
    __slots__ = ("sha", "size", "since", "kind", "path")

    def __init__(self, sha, size, since, kind, path):
        self.sha, self.size, self.since, self.kind, self.path = sha, size, since, kind, path


class Revision:
    """One track update: its root, its signature and its list, checked. Raises Refused."""

    def __init__(self, blob, pack, main_n):
        if len(blob) < ROOT.size + SIGNATURE + LIST.size:
            raise Refused("format", "This is no track update.")
        self.blob = blob[:ROOT.size + SIGNATURE]  # what the games are given for ROOT
        self.list = blob[ROOT.size + SIGNATURE:]
        (magic, form, zero, own_pack, self.number, self.time, self.oldest, self.oldest_beta, list_size, self.list_sha, name, self.fingerprint) = ROOT.unpack_from(blob)
        if magic != b"LUTR" or form != 1 or zero != 0 or self.number == 0 or self.oldest >= self.number:
            raise Refused("format", "This is no track update.")
        if own_pack != pack:
            raise Refused("pack", "This update is for %s, not for %s." % (NAMES.get(own_pack, "another pack"), NAMES[pack]))
        if list_size != len(self.list) or len(self.list) > LIST_BYTES_MAX or hashlib.sha256(self.list).digest() != self.list_sha:
            raise Refused("damaged", "The update came damaged. Please try again.")
        magic, form, count, number, own_pack, certificate_size, notes_size = LIST.unpack_from(self.list)
        if magic != b"LUTL" or form != 1 or number != self.number or own_pack != pack or certificate_size != CERTIFICATE.size + SIGNATURE:
            raise Refused("format", "This is no track update.")
        files_at = LIST.size + certificate_size
        notes_at = files_at + count * FILE.size
        if count == 0 or count > FILES_MAX or notes_at + notes_size != len(self.list):
            raise Refused("format", "The update's list has %d files. %d is the most the games take." % (count, FILES_MAX))
        self.certificate = Certificate(self.list[LIST.size:files_at], pack, main_n)
        if not self.certificate.rights & RIGHT_TRACKS:
            raise Refused("access", "This access is not for track updates.")
        if not rsa_fits(blob[:ROOT.size], blob[ROOT.size:ROOT.size + SIGNATURE], self.certificate.n):
            raise Refused("signature", "The update's signature is wrong.")
        self.name = text_of(name)
        if self.name != "Track Update %d" % self.number:  # (the games cut it at 20 letters before they look at the signature)
            raise Refused("format", "The update has another name than \"Track Update %d\"." % self.number)
        self.files = []
        seen = set()
        for i in range(count):
            sha, size, since, kind, zero1, zero2, path = FILE.unpack_from(self.list, files_at + i * FILE.size)
            path = text_of(path)
            if not PATHS.fullmatch(path) or path.lower() in seen:
                raise Refused("path", "%s has no place in a track update." % path)
            if kind not in (KIND_FILE, KIND_GONE) or zero1 != 0 or zero2 != 0 or not self.oldest < since <= self.number:
                raise Refused("format", "The update's list is wrong at %s." % path)
            most = BINARY_BYTES_MAX if path.startswith("/Binaries/") else GHOST_BYTES_MAX if path.startswith("/Experts/") else FILE_BYTES_MAX
            if (size == 0) != (sha == EMPTY) or size > most or (kind == KIND_GONE and size != 0):
                raise Refused("size", "%s has an impossible size." % path)
            seen.add(path.lower())
            self.files.append(Entry(sha, size, since, kind, path))
        self.by_path = {entry.path.lower(): entry for entry in self.files}
        for needed in (CONFIG, TRACKS_TXT):
            entry = self.by_path.get(needed.lower())
            if entry is None or entry.kind != KIND_FILE or entry.size == 0:
                raise Refused("format", "The update is without %s." % needed)
        if self.by_path[TRACKS_TXT.lower()].since != self.number:
            raise Refused("format", "The update doesn't say which one it is.")
        self.notes = self.read_notes(self.list[notes_at:])
        if not self.notes or self.notes[0][0] != self.number:
            raise Refused("notes", "The update doesn't say what changed.")

    @staticmethod
    def read_notes(data):
        notes, at = [], 0
        while at + NOTE.size <= len(data):
            number, name_length, text_length = NOTE.unpack_from(data, at)
            at += NOTE.size
            name, text = data[at:at + name_length], data[at + name_length:at + name_length + text_length]
            at += (name_length + text_length + 3) & ~3
            if at > len(data) or not name or len(name) > NOTES_NAME_MAX or len(text) > NOTES_TEXT_MAX or any(not 32 <= c < 127 for c in name) \
                    or any(not 32 <= c < 127 and c != 10 for c in text) or text.count(b"\n") >= NOTES_LINES_MAX \
                    or any(len(line) > NOTES_LINE_MAX for line in text.split(b"\n")) or (notes and number >= notes[-1][0]):
                raise Refused("notes", "The text of what changed doesn't fit the game's window.")
            notes.append((number, name.decode("ascii"), text.decode("ascii")))
        if at != len(data):
            raise Refused("notes", "The text of what changed is damaged.")
        return notes

    def text(self):
        return self.notes[0][2]

    def brought(self):
        """The files this revision itself brought."""
        return [entry for entry in self.files if entry.since == self.number]


class Document:
    """Something the pack's maker signed: who may publish, revision 0, or a new version of the Track Tool. Raises Refused."""

    def __init__(self, blob, pack, main_n):
        if len(blob) < DOCUMENT.size + SIGNATURE or len(blob) > DOCUMENT_BYTES_MAX:
            raise Refused("format", "This is no document of a pack.")
        magic, form, self.kind, own_pack, self.serial, size = DOCUMENT.unpack_from(blob)
        if magic != b"LUTD" or form != 1 or self.kind not in DOC_FILES or own_pack != pack or len(blob) != DOCUMENT.size + size + SIGNATURE:
            raise Refused("format", "This is no document of %s." % NAMES[pack])
        if not rsa_fits(blob[:-SIGNATURE], blob[-SIGNATURE:], main_n):
            raise Refused("signature", "Only the pack's owner can do that.")
        self.blob = blob
        content = blob[DOCUMENT.size:-SIGNATURE]
        self.kept = {}  # the files that belong to it: SHA-256 -> size
        try:
            if self.kind == DOC_BASE:
                unpacker = zlib.decompressobj()
                content = unpacker.decompress(content, 8 << 20)
                if unpacker.unconsumed_tail:
                    raise ValueError("too large")
            self.data = json.loads(content.decode("utf-8"))
            if self.kind == DOC_ACCESS:
                self.allowed = {int(c["number"]): str(c["key"]) for c in self.data["certificates"]}
            elif self.kind == DOC_PROGRAM:
                numbers = re.fullmatch(r"(\d{1,3})\.(\d{1,3})\.(\d{1,3})", self.data["version"], re.ASCII)
                digest, size = bytes.fromhex(self.data["sha"]), int(self.data["size"])
                if numbers is None or self.serial != int.from_bytes(bytes(int(n) for n in numbers.groups()), "big") or len(digest) != 32 or not 0 < size <= FILE_BYTES_MAX:
                    raise ValueError("its version or its file")
                self.kept = {digest: size}
            else:
                self.kept = {bytes.fromhex(self.data[name][0]): int(self.data[name][1]) for name in ("config", "icons") if self.data.get(name)}
                self.files = {str(path).lower(): (int(size), bytes.fromhex(sha)) for path, size, sha in self.data["files"]}
        except (ValueError, KeyError, TypeError, zlib.error) as error:
            raise Refused("format", "The document is damaged (%s)." % error) from None


class FileStore:
    """The files, each named after its SHA-256. The games ask by its first 16 bytes: get() gives a read-only view of the whole file, mapped from the disk, or None."""

    def __init__(self, folder, most_open=96):
        self.folder = folder
        self.most_open = most_open
        self.names = {}  # the first 16 bytes -> the whole SHA-256
        self.open = {}  # the first 16 bytes -> its map, the one used last at the end
        os.makedirs(folder, exist_ok=True)
        for name in os.listdir(folder):
            if name.endswith(".part"):
                os.remove(os.path.join(folder, name))
            elif re.fullmatch(r"[0-9a-f]{64}", name):
                self.names[bytes.fromhex(name)[:ID_SIZE]] = bytes.fromhex(name)

    def path(self, sha):
        return os.path.join(self.folder, sha.hex())

    def has(self, sha, size):
        if self.names.get(sha[:ID_SIZE]) != sha:
            return False
        try:
            return os.path.getsize(self.path(sha)) == size
        except OSError:
            return False

    def get(self, sha_id):
        data = self.open.pop(sha_id, None)
        if data is None:
            sha = self.names.get(sha_id)
            if sha is None:
                return None
            try:
                with open(self.path(sha), "rb") as file:
                    if os.fstat(file.fileno()).st_size == 0:
                        return None
                    data = mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ)
            except (OSError, ValueError) as error:
                log.warning("tracks: %s can't be read: %s", sha.hex()[:12], error)
                return None
            while len(self.open) >= self.most_open:
                self.open.pop(next(iter(self.open)))  # (whoever still sends it has it; the memory goes with the last one)
        self.open[sha_id] = data
        return data

    def read(self, sha):
        with open(self.path(sha), "rb") as file:
            return file.read()

    def add(self, sha, part_path):
        os.replace(part_path, self.path(sha))
        self.names[sha[:ID_SIZE]] = sha

    def keep_only(self, wanted):
        return self.drop([sha for sha in self.names.values() if sha not in wanted])

    def drop(self, gone):
        gone = [sha for sha in gone if self.names.get(sha[:ID_SIZE]) == sha]
        for sha in gone:
            self.open.pop(sha[:ID_SIZE], None)
            try:
                os.remove(self.path(sha))
            except OSError as error:  # Windows keeps a file that is still being sent: next time
                log.info("tracks: %s stays for now: %s", sha.hex()[:12], error)
                continue
            del self.names[sha[:ID_SIZE]]
        return len(gone)

    def bytes_kept(self):
        total = 0
        for sha in self.names.values():
            try:
                total += os.path.getsize(self.path(sha))
            except OSError:
                pass
        return total


class Offer:
    """Something new whose files are on their way."""

    def __init__(self, what, missing, now):
        self.what = what  # a Revision or a Document
        self.whose = "document %d" % what.kind if isinstance(what, Document) else what.certificate.key_id
        self.missing = missing  # SHA-256 -> size
        self.last = now
        self.token = os.urandom(16).hex()


class TrackChannel:
    """One pack's track updates. Towards the games it looks as djserver.py's Releases: current, files, the pass."""

    def __init__(self, folder, pack, main_n, clock=time.time, on_event=None, is_told=None):
        self.newest_beta = lambda: 0  # the number of the beta that is announced; djserver.py knows it
        self.folder, self.pack, self.main_n, self.clock = folder, pack, main_n, clock
        self.tag = " (%s tracks)" % NAMES[pack]
        self.on_event = on_event or (lambda event: None)
        self.secret = os.urandom(32)
        self.upload_pass = None  # nothing comes in over UDP
        self.current = None  # the newest Revision, whose blob the games get
        self.access = self.base = self.program = None
        self.history = []  # [{"revision", "time", "name", "by", "number", "text", "bytes", "files", "fingerprint"}], newest first
        self.offers = {}
        self.crcs = {}  # the CRC-32 of files that were looked at: SHA-256 -> it
        self.old_binaries = {}  # revisions from before the KEPT ones -> the SHA-256s of their /Binaries files
        self.publishing = asyncio.Lock()
        os.makedirs(os.path.join(folder, "revisions"), exist_ok=True)
        self.files = FileStore(os.path.join(folder, "files"))
        for name in DOC_FILES.values():
            blob = self.read(name)
            if blob is not None:
                try:
                    document = Document(blob, pack, main_n)
                    if document.kind == DOC_PROGRAM and not all(self.files.has(sha, size) for sha, size in document.kept.items()):
                        raise Refused("missing", "its file isn't here")
                    self.take_document(document)
                except Refused as error:
                    log.warning("tracks%s: the kept %s can't be used: %s", self.tag, name, error)
        try:
            self.history = json.loads((self.read("history.json") or b"[]").decode("utf-8"))
        except ValueError as error:
            log.warning("tracks%s: the history can't be read: %s", self.tag, error)
        numbers = sorted((int(m.group(1)) for m in (re.fullmatch(r"(\d+)\.bin", name) for name in os.listdir(os.path.join(folder, "revisions"))) if m), reverse=True)
        for number in numbers:  # the newest one that is whole: a server that stopped in the middle of something goes on with the one before
            try:
                revision = Revision(self.read("revisions/%d.bin" % number), pack, main_n)
                lacking = [entry.path for entry in revision.files if entry.size != 0 and not self.files.has(entry.sha, entry.size)]
                if lacking:
                    raise Refused("missing", "%d of its files are missing" % len(lacking))
                self.current = revision
                break
            except (Refused, TypeError) as error:
                log.warning("tracks%s: revision %d can't be used: %s", self.tag, number, error)
        self.keep_list(self.current)
        if self.current is not None and not any(entry.get("revision") == self.current.number for entry in self.history):
            self.remember(self.current)  # the server was stopped between the revision and its place in the history
        self.complete_history()
        if self.history and self.current is not None and is_told is not None and not is_told(self.history[0], NAMES[pack]):
            self.tell(self.history[0])  # or before the bots knew

    # --- the disk ---

    def read(self, name):
        try:
            with open(os.path.join(self.folder, name), "rb") as file:
                return file.read()
        except FileNotFoundError:
            return None

    def write(self, name, data):
        write_file(os.path.join(self.folder, name), data)

    def keep_list(self, revision):
        """A revision's list is a file of its own for the games, which ask for it by its hash."""
        if revision is not None and not self.files.has(revision.list_sha, len(revision.list)):
            part = self.files.path(revision.list_sha) + ".part"
            with open(part, "wb") as file:
                file.write(revision.list)
                file.flush()
                os.fsync(file.fileno())
            self.files.add(revision.list_sha, part)

    # --- the games' side (djserver.py's Releases) ---

    def game_pass(self, ip, hour):
        return hmac.new(self.secret, ("%s %d" % (ip, hour)).encode(), hashlib.sha256).digest()[:PASS_SIZE]

    def is_game_pass(self, ip, value):
        hour = int(time.monotonic() // 3600)
        return any(hmac.compare_digest(value, self.game_pass(ip, h)) for h in (hour, hour - 1))

    # --- what comes in ---

    def take_document(self, document):
        if document.kind == DOC_ACCESS:
            self.access = document
        elif document.kind == DOC_PROGRAM:
            self.program = document
        else:
            self.base = document

    def document(self, kind):
        """The one that is there now, or None."""
        return {DOC_ACCESS: self.access, DOC_BASE: self.base, DOC_PROGRAM: self.program}[kind]

    def check_access(self, certificate):
        if self.access is None or self.access.allowed.get(certificate.number) != certificate.key_id:
            raise Refused("access", "%s has no access to %s's track updates (any more). The pack's owner can give it." % (certificate.name, NAMES[self.pack]))

    def check_document(self, document):
        """Whether it may take the place of what is there now."""
        old = self.document(document.kind)
        if old is not None and old.blob == document.blob:
            raise Refused("done", "The server has this already.")
        if old is not None and document.serial <= old.serial:
            raise Refused("newer", "The server has a newer one of these.")
        if document.kind == DOC_BASE and self.current is not None:
            raise Refused("base", "There are track updates already: their base can't change any more.")

    def offer(self, blob, now):
        """A new revision: the Offer, or Refused."""
        revision = Revision(blob, self.pack, self.main_n)
        self.check_access(revision.certificate)
        newest = self.current.number if self.current is not None else 0
        if self.current is not None and self.current.blob == revision.blob:
            raise Refused("done", "This update is live already.")
        if revision.number != newest + 1:
            raise Refused("newer", "Somebody else published an update in the meantime (%s). Load the newest tracks, then publish yours again."
                          % (self.current.name if self.current is not None else "none"))
        if self.current is not None:  # nothing of the updates before it may get lost
            for old in self.current.files:
                new = revision.by_path.get(old.path.lower())
                if new is None and old.since > revision.oldest or new is not None and new.since != revision.number and (new.sha, new.kind, new.since) != (old.sha, old.kind, old.since):
                    raise Refused("lost", "The update would lose %s of the updates before it." % old.path)
        missing = {entry.sha: entry.size for entry in revision.files if entry.size != 0 and not self.files.has(entry.sha, entry.size)}
        return self.add_offer(revision, missing, now)

    def offer_document(self, blob, now):
        document = Document(blob, self.pack, self.main_n)
        self.check_document(document)
        return self.add_offer(document, {sha: size for sha, size in document.kept.items() if not self.files.has(sha, size)}, now)

    def add_offer(self, what, missing, now):
        total = sum(missing.values())
        if total > UPDATE_BYTES_MAX:
            raise Refused("size", "The update has %d MB of new files. %d MB is the most." % (total >> 20, UPDATE_BYTES_MAX >> 20))
        if missing and shutil.disk_usage(self.folder).free - total < FREE_BYTES_MIN:
            raise Refused("disk", "The server's disk is too full for this update.")
        self.sweep(now)
        offer = Offer(what, missing, now)
        # one for each person, their newest: so nobody's open ones are in anybody's way, and least of all in the owner's
        for token in [token for token, other in self.offers.items() if other.whose == offer.whose]:
            del self.offers[token]
        self.offers[offer.token] = offer
        return offer

    def get_offer(self, token, now):
        offer = self.offers.get(token)
        if offer is None:
            raise Refused("token", "The upload took too long, the server was started again, or you have begun another one since. Please publish once more.")
        if isinstance(offer.what, Revision):
            self.check_access(offer.what.certificate)
        offer.last = now
        return offer

    async def publish(self, offer):
        """finish(), with the look at its files and at the older revisions in a thread: that can be hundreds of MB to read, and the rooms go on meanwhile. One at a time."""
        if isinstance(offer.what, Document) and offer.what.kind == DOC_ACCESS:
            self.finish(offer)  # at once: also an update that is looked at right now doesn't go live any more, if it is somebody's who has no access now
            return
        async with self.publishing:
            if isinstance(offer.what, Document):
                self.finish(offer)
                return
            self.check_turn(offer)
            await asyncio.to_thread(self.check_content, offer.what)
            kept = await asyncio.to_thread(self.kept_files, offer.what.number)
            self.finish(offer, True, kept)

    def check_turn(self, offer):
        """Whether an update can go live now, but for what is in its files."""
        if offer.missing:
            raise Refused("missing", "%d files are still missing." % len(offer.missing))
        what = offer.what
        self.check_access(what.certificate)
        if self.current is not None and self.current.blob == what.blob:
            raise Refused("done", "This update is live already.")
        if what.number != (self.current.number if self.current is not None else 0) + 1:
            raise Refused("newer", "Somebody else published an update in the meantime. Load the newest tracks, then publish yours again.")

    def finish(self, offer, is_checked=False, kept=None):
        """All of it is here: live from now on."""
        if offer.missing:
            raise Refused("missing", "%d files are still missing." % len(offer.missing))
        what = offer.what
        if isinstance(what, Document):
            self.check_document(what)  # once more: others may have gone live since it was offered
            if what.kind == DOC_PROGRAM:
                keep_names(self.files.folder)
            self.write(DOC_FILES[what.kind], what.blob)
            before = self.document(what.kind)
            self.take_document(what)
            self.offers.pop(offer.token, None)
            if what.kind == DOC_ACCESS:
                for token in [token for token, other in self.offers.items() if isinstance(other.what, Revision)
                              and what.allowed.get(other.what.certificate.number) != other.what.certificate.key_id]:
                    del self.offers[token]  # an update that somebody without access (any more) had begun to send
                self.note("access", names=[c.get("name", "") for c in what.data["certificates"]],
                          before=[c.get("name", "") for c in before.data["certificates"]] if before is not None else [])
            elif what.kind == DOC_PROGRAM and before is not None:
                self.files.drop(set(before.kept) - set(what.kept))  # 50 MB each (somebody who is loading it right now gets it whole: it is mapped)
            log.info("tracks%s: %s", self.tag, "%d may publish" % len(what.allowed) if what.kind == DOC_ACCESS else "Track Tool %s is here" % what.data["version"] if what.kind == DOC_PROGRAM
                     else "revision 0 is here (beta %s)" % what.data.get("beta"))
            return
        self.check_turn(offer)  # (once more after the thread)
        if not is_checked:
            self.check_content(what)
        self.keep_list(what)  # first: a revision that is live without it would be of no use to any game
        keep_names(self.files.folder)
        self.write("revisions/%d.bin" % what.number, what.blob + what.list)
        self.current = what
        self.offers.pop(offer.token, None)
        entry = self.remember(what)
        log.info("tracks%s: %s is live: %d files, %d KB, by %s", self.tag, what.name, entry["files"], entry["bytes"] >> 10, entry["by"])
        self.tell(entry)
        self.clean_up(kept)

    def tracks_txt(self, revision):
        entry = revision.by_path[TRACKS_TXT.lower()]
        try:
            return self.files.read(entry.sha)
        except OSError as error:
            log.warning("tracks%s: %s's Tracks.txt can't be read: %s", self.tag, revision.name, error)
            return b""

    def text_of(self, revision):
        return full_texts(self.tracks_txt(revision)).get(revision.name) or revision.text()

    def complete_history(self):
        """Until 2026-12-29 the history had only the window's text of each update, which ends with "- and 18 more" when there is more to say."""
        if self.current is None:
            return
        texts = full_texts(self.tracks_txt(self.current))
        for entry in self.history:
            entry["text"] = texts.get(entry.get("name")) or entry.get("text", "")

    def remember(self, what):
        """A revision's place in the history."""
        brought = what.brought()
        entry = {"revision": what.number, "time": int(self.clock()), "name": what.name, "by": what.certificate.name, "number": what.certificate.number,
                 "text": self.text_of(what), "bytes": sum(e.size for e in brought), "files": sum(e.kind == KIND_FILE for e in brought), "fingerprint": what.fingerprint}
        self.history.insert(0, entry)
        try:
            self.write("history.json", json.dumps(self.history, ensure_ascii=False).encode("utf-8"))
        except OSError as error:
            log.warning("tracks%s: the history can't be written: %s", self.tag, error)
        return entry

    def tell(self, entry):
        """The Discord bots' event."""
        self.note("published", version=version_name(self.pack, self.newest_beta(), entry["revision"]), **{key: value for key, value in entry.items() if key != "time"})

    def note(self, what, **more):
        self.on_event(dict({"pack": NAMES[self.pack], "what": what}, **more))

    def check_content(self, revision):
        """The last look before every player gets it: the config has to be one the games can start with, and to fit the track files that came."""
        config = self.files.read(revision.by_path[CONFIG.lower()].sha)
        try:
            tracks, info = read_config(config)
        except (ValueError, struct.error) as error:
            raise Refused("config", "The update's Config.pul can't be used (%s)." % error) from None
        if self.base is not None and self.base.data.get("config"):
            base_sha, base_size = bytes.fromhex(self.base.data["config"][0]), int(self.base.data["config"][1])
            if self.files.has(base_sha, base_size) and read_config(self.files.read(base_sha))[1] != info:
                raise Refused("config", "The update changes settings of the pack that a track update may not change.")
        text = self.files.read(revision.by_path[TRACKS_TXT.lower()].sha)
        if text.split(b"\n", 1)[0].strip() != b"%d %08X" % (revision.number, revision.fingerprint):
            raise Refused("format", "The update's Tracks.txt is another one's.")
        for index, (crc, variants) in enumerate(tracks):
            path = "/race/course/%d.szs" % index
            if crc != 0 and not self.is_there(revision, path):
                raise Refused("track", "Track %d is on the list, but its file is missing." % index)
            entry = revision.by_path.get(path)
            if entry is not None and entry.size != 0 and self.crc_of(entry.sha) != crc:
                raise Refused("track", "Track %d's file is not the one the list is about." % index)
            for variant in range(1, variants + 1):
                if not self.is_there(revision, "/race/course/%d_%d.szs" % (index, variant)):
                    raise Refused("track", "Variant %d of track %d is on the list, but its file is missing." % (variant, index))
        for path, entry in revision.by_path.items():
            match = TRACK_PATH.fullmatch(entry.path)
            if match and entry.size != 0 and (int(match.group(1)) >= len(tracks) or int(match.group(2) or 0) > tracks[int(match.group(1))][1]):
                raise Refused("track", "%s belongs to no track of the list." % entry.path)
        for path, what, read in ((ARENAS, "battle arenas", read_arenas), (ICONS, "cup icons", read_icons)):
            entry = revision.by_path.get(path.lower())
            if entry is None or entry.size == 0:
                continue
            try:
                names = read(self.files.read(entry.sha))
            except (ValueError, struct.error) as error:
                raise Refused("config", "The update's %s can't be used (%s)." % (what, error)) from None
            for name in names if path == ARENAS else ():
                if not self.is_there(revision, name):
                    raise Refused("track", "A battle arena is on the list, but %s is missing." % name)

    def is_there(self, revision, path):
        """Whether a pack with this revision has a file there that isn't empty: one of the update's, or one of revision 0's."""
        entry = revision.by_path.get(path.lower())
        if entry is not None:
            return entry.kind == KIND_FILE and entry.size != 0
        return self.base is None or self.base.files.get(path.lower(), (0, None))[0] != 0

    def crc_of(self, sha):
        crc = self.crcs.get(sha)  # (a file never changes: it has its SHA-256 as its name)
        if crc is None:
            crc = 0
            with open(self.files.path(sha), "rb") as file:
                while True:
                    chunk = file.read(1 << 20)
                    if not chunk:
                        break
                    crc = zlib.crc32(chunk, crc)
            self.crcs[sha] = crc
        return crc

    # --- order ---

    def get_revision(self, number):
        if self.current is not None and self.current.number == number:
            return self.current.blob + self.current.list
        return self.read("revisions/%d.bin" % number)

    def kept_files(self, newest):
        """The files of the KEPT revisions up to that one, without its own: SHA-256s. With their lists: a game that asked for the newest one just before asks for its list now.
        Of all revisions the files in /Binaries (about 100 KB each time): what the Track Tool needs to go on from an old draft, or to bring an old pack folder up to date."""
        kept = set()
        for number in range(1, max(1, newest - KEPT + 1)):
            if number not in self.old_binaries:
                try:
                    revision = Revision(self.read("revisions/%d.bin" % number), self.pack, self.main_n)
                    self.old_binaries[number] = [entry.sha for entry in revision.files if entry.path.startswith("/Binaries/")]
                except (Refused, TypeError):
                    self.old_binaries[number] = []
            kept.update(self.old_binaries[number])
        for number in range(max(1, newest - KEPT + 1), newest):
            try:
                revision = Revision(self.read("revisions/%d.bin" % number), self.pack, self.main_n)
            except (Refused, TypeError):
                continue
            kept.update(entry.sha for entry in revision.files)
            kept.add(revision.list_sha)
        return kept

    def clean_up(self, kept=None):
        """The files of the last KEPT revisions stay (for undoing), and revision 0's; an offer's that is on its way too."""
        wanted = set()
        if self.current is not None:
            wanted.update(self.kept_files(self.current.number) if kept is None else kept)
            wanted.update(entry.sha for entry in self.current.files)
            wanted.add(self.current.list_sha)
        for document in (self.base, self.program):
            if document is not None:
                wanted.update(document.kept)
        for offer in self.offers.values():
            if isinstance(offer.what, Revision):
                wanted.update(entry.sha for entry in offer.what.files)
            else:
                wanted.update(offer.what.kept)
        gone = self.files.keep_only(wanted)
        if gone:
            log.info("tracks%s: %d files of old updates deleted", self.tag, gone)
        for sha in [sha for sha in self.crcs if sha not in wanted]:
            del self.crcs[sha]

    def sweep(self, now):
        for token in [token for token, offer in self.offers.items() if now - offer.last > UPLOAD_LIFE]:
            del self.offers[token]

    def report(self):
        """GET /tracks/<pack>"""
        head, base = self.current, self.base
        return {
            "pack": NAMES[self.pack], "channel": self.pack, "revision": head.number if head is not None else 0, "name": head.name if head is not None else "",
            "time": self.history[0]["time"] if self.history else 0, "by": head.certificate.name if head is not None else "",
            "oldestBeta": head.oldest_beta if head is not None else 0, "bytes": sum(e.size for e in head.files) if head is not None else 0,
            "base": {"beta": base.data.get("beta"), "serial": base.serial} if base is not None else None,
            "access": {"serial": self.access.serial if self.access is not None else 0,
                       "certificates": [{"number": c.get("number"), "name": c.get("name"), "created": c.get("created")} for c in self.access.data["certificates"]] if self.access is not None else []},
            "newestBeta": max(self.newest_beta(), base.data.get("beta") or 0 if base is not None else 0),
            "tool": dict(TOOL_VERSIONS, newest=self.program.data["version"] if self.program is not None else ""),
        }


TOOL_VERSIONS = {"oldest": "1.0.0"}  # an older Track Tool says that it has to be replaced first


def read_config(data):
    """A Config.pul's tracks [(crc32, variants)] and its INFO section. ValueError if the games couldn't read it."""
    if len(data) < 0x20 or data[:4] != b"PULS" or struct.unpack_from(">i", data, 4)[0] != 3:
        raise ValueError("it is no config of version 3")
    info_at, cups_at, bmg_at = struct.unpack_from(">3I", data, 8)
    if not 0x20 <= info_at < cups_at < bmg_at < len(data) or data[info_at:info_at + 4] != b"INFO" or data[cups_at:cups_at + 4] != b"CUPS" or data[bmg_at:bmg_at + 8] != b"MESGbmg1":
        raise ValueError("its sections are wrong")
    version, size, cups = struct.unpack_from(">IIH", data, cups_at + 4)
    variants_total = struct.unpack_from(">I", data, cups_at + 0x18)[0]
    places = (cups + (cups & 1)) * 4
    if version != 3 or not 0 < cups <= 1900 or size != 0x1C + places * 8 + variants_total * 2 + places * 2 or cups_at + size != bmg_at:
        raise ValueError("its cups are wrong")
    tracks = [(struct.unpack_from(">I", data, cups_at + 0x1C + i * 8 + 4)[0], struct.unpack_from(">H", data, cups_at + 0x1C + i * 8 + 2)[0]) for i in range(places)]
    if sum(variants for _, variants in tracks) != variants_total or max(variants for _, variants in tracks) > 15:
        raise ValueError("its variants are wrong")
    alphabet = struct.unpack_from(">%dH" % places, data, bmg_at - places * 2)
    if max(alphabet) >= places or cups % 2 == 0 and sorted(i for i in alphabet if tracks[i][0]) != [i for i in range(places) if tracks[i][0]]:
        raise ValueError("its alphabetical order is wrong")  # (the places without a track are in it too, any number of times)
    length, sections = struct.unpack_from(">II", data, bmg_at + 8)
    if length < 0x20 or bmg_at + length > len(data) or not 3 <= sections <= 8:
        raise ValueError("its texts are wrong")
    if not any(crc for crc, _ in tracks):
        raise ValueError("it has no tracks")
    return tracks, data[info_at:cups_at]


def read_arenas(data):
    """Binaries/Arenas.pul, the battle arenas: 'LUPA', u16 version 1, u16 cups, zeros up to 0x10, then 5 places a cup of 0x60 bytes: name[40] of its track file
    (none: an empty place, or the game's own arena), name[40] of its music (none: its slot's own), u8 slot (the game's arena it runs as), u8 1: it is the game's own
    arena itself, zeros. The files it needs. ValueError"""
    magic, version, cups = struct.unpack_from(">4sHH", data)
    if magic != b"LUPA" or version != 1 or not 1 <= cups <= 16 or len(data) != 0x10 + cups * 5 * 0x60:
        raise ValueError("it is no list of arenas")
    needed, arenas = [], 0
    for i in range(cups * 5):
        name, music, slot, own = struct.unpack_from(">40s40sBB", data, 0x10 + i * 0x60)
        if not name[0] and not own:
            continue
        arenas += 1
        if not 0x20 <= slot <= 0x29 or 0 not in name or 0 not in music or own > 1 or own and (name[0] or music[0]):
            raise ValueError("arena %d is wrong" % i)
        if own:
            continue
        needed.append("/Race/Course/%s.szs" % text_of(name))
        if music[0]:
            needed.append("/sound/strm/%s_n.brstm" % text_of(music))
    if not arenas:
        raise ValueError("it has no arena")
    return needed


def read_icons(data):
    """Binaries/CupIcons.pul, the cup icons that aren't the ones of the pack's menus: 'LUPC', u16 version 1, u16 how many, u32 the file's size, zero, then for
    each u16 the cup (0x8000 and more: battle cup 0...), u16 zero, u32 offset, u32 size of its picture (TPL), u32 zero. ValueError"""
    magic, version, count, size = struct.unpack_from(">4sHHI", data)
    if magic != b"LUPC" or version != 1 or size != len(data) or 0x10 + count * 0x10 > size:
        raise ValueError("it is no file of icons")
    for i in range(count):
        _, _, offset, length = struct.unpack_from(">HHII", data, 0x10 + i * 0x10)
        if offset % 0x20 or offset + length > size or data[offset:offset + 4] != b"\x00\x20\xaf\x30":
            raise ValueError("icon %d is wrong" % i)
    return []


class Limiter:
    """So many a second for one address, and so many at once."""

    def __init__(self, rate, burst):
        self.rate, self.burst, self.known = rate, burst, {}

    def allow(self, key, now, cost=1.0):
        left, last = self.known.get(key, (self.burst, now))
        left = min(self.burst, left + (now - last) * self.rate)
        if left < cost:
            self.known[key] = (left, now)
            return False
        self.known[key] = (left - cost, now)
        return True

    def forget_idle(self, now):
        for key in [key for key, (_, last) in self.known.items() if now - last > 120.0]:
            del self.known[key]


class Tracks:
    """Both packs' track updates, and their HTTP side."""

    def __init__(self, folder, keys, clock=time.time):
        self.clock = clock
        self.events, self.events_path = [], os.path.join(folder, "events.json")
        os.makedirs(folder, exist_ok=True)
        try:
            with open(self.events_path, encoding="utf-8") as file:
                self.events = json.load(file)
        except FileNotFoundError:
            pass
        except (OSError, ValueError) as error:
            log.warning("tracks: the events can't be read: %s", error)
        self.channels = {}
        for slug, pack in SLUGS.items():
            self.channels[slug] = TrackChannel(os.path.join(folder, slug), pack, keys[pack], clock, self.add_event, self.is_told)
        for event in self.events:  # the same for the bots' events: one of them may not have asked for the newest ones yet
            channel = next((c for c in self.channels.values() if NAMES[c.pack] == event.get("pack")), None)
            if event.get("what") == "published" and channel is not None:
                event["text"] = next((e["text"] for e in channel.history if e.get("revision") == event.get("revision") and e.get("name") == event.get("name")), event.get("text", ""))
        self.questions = Limiter(40.0, 2000.0)  # one address's: a launcher that is far behind asks for a thousand small files in a row
        self.offers = Limiter(0.5, 10.0)  # one address's as well: checking signatures takes time. Nobody can use up anybody else's
        self.connections = {}
        self.bodies = {}  # address -> offers and documents that are being read from it now
        self.body_bytes = 0  # what all of those will have
        self.is_over = lambda ip: False  # whether an address has had its share of this hour, and what it gets of it: djserver.py's FileServer
        self.note_sent = lambda ip, size: None
        self.counts = {"questions": 0, "files": 0, "bytes": 0, "refused": 0}

    def packs(self):
        """What djserver.py's RoomServer serves the games: channel -> TrackChannel."""
        return {channel.pack: channel for channel in self.channels.values()}

    def add_event(self, event):
        event = dict({"id": (self.events[-1]["id"] if self.events else 0) + 1, "time": int(self.clock())}, **event)
        self.events = (self.events + [event])[-EVENTS_KEPT:]
        try:
            write_file(self.events_path, json.dumps(self.events, ensure_ascii=False).encode("utf-8"))
        except OSError as error:
            log.warning("tracks: the events can't be written: %s", error)

    def is_told(self, entry, pack):
        """Whether the bots have the event of this entry of a pack's history. Also when newer ones have pushed it out of the list. (Without any events the list was lost: then the
        newest updates are its first ones, which the bots take for old news.)"""
        if any(e.get("what") == "published" and e.get("pack") == pack and e.get("revision") == entry["revision"] for e in self.events):
            return True
        return bool(self.events) and self.events[-1]["time"] > entry["time"]

    def events_after(self, number):
        return {"last": self.events[-1]["id"] if self.events else 0, "events": [event for event in self.events if event["id"] > number]}

    def sweep(self, now):
        self.questions.forget_idle(now)
        self.offers.forget_idle(now)
        for channel in self.channels.values():
            channel.sweep(now)

    # --- HTTP ---

    @staticmethod
    def is_ours(target):
        return target.split("?")[0].split("/")[1:2] == ["tracks"]

    async def handle(self, ip, method, target, headers, reader, writer, now):
        """One request below /tracks/, whose head djserver.py has read. The connection ends after it."""
        self.counts["questions"] += 1
        self.connections[ip] = self.connections.get(ip, 0) + 1
        try:
            if self.connections[ip] > 8 or not self.questions.allow(ip, now):
                raise Refused("busy", "Too many questions at once. Try again in a moment.")
            await self.answer(ip, method, target.split("?")[0].strip("/").split("/")[1:], headers, reader, writer, now)
        except Refused as error:
            self.counts["refused"] += 1
            if method != "GET":
                log.info("tracks: refused (%s): %s", error.code, error.text)
            status = {"busy": "429 Too Many Requests", "not found": "404 Not Found"}.get(error.code, "409 Conflict")
            await self.send(writer, status, json.dumps({"error": error.text, "code": error.code}, ensure_ascii=False).encode("utf-8"))
        except OSError as error:
            if isinstance(error, (ConnectionError, asyncio.TimeoutError)):
                raise  # not the disk's (a TimeoutError is an OSError since Python 3.11): the connection is closed
            log.warning("tracks: %s %s: %s", method, target, error)
            await self.send(writer, "500 Internal Server Error", json.dumps({"error": "The server's disk had a problem: %s" % error.strerror, "code": "disk"}).encode("utf-8"))
        finally:
            self.connections[ip] -= 1
            if self.connections[ip] <= 0:
                del self.connections[ip]

    async def answer(self, ip, method, words, headers, reader, writer, now):
        channel = self.channels.get(words[0]) if words else None
        if channel is None:
            raise Refused("not found", "There is no such pack.")
        what = words[1] if len(words) > 1 else ""
        if method in ("GET", "HEAD"):
            if what == "" and len(words) == 1:
                await self.send_json(writer, channel.report())
            elif what == "revisions" and len(words) == 2:
                await self.send_json(writer, channel.history)
            elif what == "base" and len(words) == 2 and channel.base is not None:
                await self.send(writer, "200 OK", channel.base.blob, "application/octet-stream")
            elif what == "access" and len(words) == 2 and channel.access is not None:
                await self.send(writer, "200 OK", channel.access.blob, "application/octet-stream")
            elif what == "program" and len(words) == 2:
                if channel.program is None:
                    raise Refused("not found", "There is no Track Tool here yet.")
                await self.send(writer, "200 OK", channel.program.blob, "application/octet-stream")
            elif what == "revision" and len(words) == 3 and re.fullmatch(r"\d{1,6}", words[2]):
                blob = channel.get_revision(int(words[2]))
                if blob is None:
                    raise Refused("not found", "There is no such update.")
                await self.send(writer, "200 OK", blob, "application/octet-stream")
            elif what == "file" and len(words) == 3 and re.fullmatch(r"[0-9a-f]{64}", words[2]):
                sha = bytes.fromhex(words[2])
                data = channel.files.get(sha[:ID_SIZE]) if channel.files.names.get(sha[:ID_SIZE]) == sha else None
                if data is None:
                    raise Refused("not found", "The server doesn't have that file.")
                if self.is_over(ip):
                    raise Refused("busy", "You have downloaded very much in this hour. Try again in the next one.")
                self.counts["files"] += 1
                self.counts["bytes"] += len(data)
                await self.send(writer, "200 OK", data, "application/octet-stream", method == "HEAD", lambda size: self.note_sent(ip, size))
            else:
                raise Refused("not found", "There is no such page.")
            return
        if method == "POST" and what in ("offer", "document") and len(words) == 2:
            if not self.offers.allow(ip, now):
                raise Refused("busy", "Too many updates at once. Try again in a moment.")
            body = await self.read_body(ip, headers, reader, writer, ROOT.size + SIGNATURE + LIST_BYTES_MAX if what == "offer" else DOCUMENT_BYTES_MAX)
            offer = channel.offer(body, now) if what == "offer" else channel.offer_document(body, now)
            await self.send_json(writer, {"token": offer.token, "missing": [[sha.hex(), size] for sha, size in offer.missing.items()]})
        elif method == "PUT" and what == "upload" and len(words) == 4 and re.fullmatch(r"[0-9a-f]{64}", words[3]):
            await self.take_file(channel, channel.get_offer(words[2], now), bytes.fromhex(words[3]), headers, reader, writer, now)
        elif method == "POST" and what == "publish" and len(words) == 3:
            await channel.publish(channel.get_offer(words[2], now))
            await self.send_json(writer, {"revision": channel.current.number if channel.current is not None else 0})
        else:
            raise Refused("not found", "There is no such page.")

    @staticmethod
    def body_length(headers, most):
        length = headers.get("content-length", "")
        if not re.fullmatch(r"[0-9]{1,12}", length) or int(length) > most:
            raise Refused("size", "That is too large for the server.")
        return int(length)

    @staticmethod
    async def go_on(headers, writer):
        if headers.get("expect", "").lower() == "100-continue":
            writer.write(b"HTTP/1.1 100 Continue\r\n\r\n")
            await writer.drain()

    async def read_body(self, ip, headers, reader, writer, most):
        length = self.body_length(headers, most)
        if self.bodies.get(ip, 0) >= ADDRESS_BODIES_MAX or self.body_bytes + length > BODY_BYTES_ALL:
            raise Refused("busy", "Too many updates at once. Try again in a moment.")
        self.bodies[ip] = self.bodies.get(ip, 0) + 1
        self.body_bytes += length
        try:
            await self.go_on(headers, writer)
            return await asyncio.wait_for(reader.readexactly(length), BODY_SECONDS)
        finally:
            self.body_bytes -= length
            self.bodies[ip] -= 1
            if self.bodies[ip] <= 0:
                del self.bodies[ip]

    async def take_file(self, channel, offer, sha, headers, reader, writer, now):
        size = offer.missing.get(sha)
        if size is None:
            if sha in {entry.sha for entry in getattr(offer.what, "files", []) if isinstance(entry, Entry)} or sha in getattr(offer.what, "kept", {}):
                await self.discard(headers, reader, writer)  # here already: the answer to it was lost, or two tracks have the same file
                await self.send_json(writer, {"left": len(offer.missing)})
                return
            raise Refused("file", "The update has no such file.")
        if self.body_length(headers, FILE_BYTES_MAX) != size:
            raise Refused("size", "The file has another size than the update says.")
        await self.go_on(headers, writer)
        part = channel.files.path(sha) + "." + os.urandom(4).hex() + ".part"
        hasher, crc, left = hashlib.sha256(), 0, size
        try:
            with open(part, "wb") as file:
                while left > 0:
                    chunk = await asyncio.wait_for(reader.read(min(left, 256 << 10)), 60.0)
                    if not chunk:
                        raise ConnectionResetError("the upload ended in the middle")
                    hasher.update(chunk)
                    crc = zlib.crc32(chunk, crc)
                    file.write(chunk)
                    left -= len(chunk)
                file.flush()
                await asyncio.to_thread(os.fsync, file.fileno())  # a power cut after this may not leave a file that only looks whole
            if hasher.digest() != sha:
                raise Refused("damaged", "A file came damaged. Please try again.")
            channel.files.add(sha, part)
            channel.crcs[sha] = crc  # for the last look, which needn't read it again
        except BaseException:
            try:
                os.remove(part)
            except OSError:
                pass
            raise
        offer.missing.pop(sha, None)
        offer.last = now
        await self.send_json(writer, {"left": len(offer.missing)})

    async def discard(self, headers, reader, writer):
        left = self.body_length(headers, FILE_BYTES_MAX)
        await self.go_on(headers, writer)
        while left > 0:
            chunk = await asyncio.wait_for(reader.read(min(left, 256 << 10)), 60.0)
            if not chunk:
                return
            left -= len(chunk)

    async def send_json(self, writer, value):
        await self.send(writer, "200 OK", json.dumps(value, ensure_ascii=False).encode("utf-8"))

    @staticmethod
    async def send(writer, status, body, kind="application/json; charset=utf-8", head_only=False, note=None):
        writer.write(("HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n"
                      % (status, kind, len(body))).encode("ascii"))
        if not head_only:
            for at in range(0, len(body), 64 << 10):
                if note is not None:
                    note(min(64 << 10, len(body) - at))
                writer.write(body[at:at + (64 << 10)])
                await asyncio.wait_for(writer.drain(), 60.0)
        await asyncio.wait_for(writer.drain(), 60.0)
