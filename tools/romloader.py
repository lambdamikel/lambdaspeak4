#!/usr/bin/env python3
"""LambdaSpeak AI ROM loader — a front end for the card's USB console.  GPL-3.

The card holds eight 16 KB ROM images in its own flash and each slot answers
to one CPC ROM number, so a CPC can carry eight expansion ROMs on one board
and they can be swapped without a programmer, a PROM, or opening the case.

It talks to the firmware's console, the same one that answers 'd' and 't':

    n                                 report the slots
    ROM <slot> <number> <16384 bytes> store an image and arm the slot
    ROM <slot> 255      <16384 bytes> store it and arm nothing

A ROM number of 255 is the firmware's "answer to nothing", which is how a
slot is silenced -- and how a card that has hung a CPC is recovered without
touching the hardware.

One pulldown per slot: choosing an image there stores it there, at once --
there is no upload button. A slot keeps the ROM number it already answers to,
and a silent slot is offered the first free number nothing else wants; the
number has its own pulldown on the row, because an old version of this tool
moved a working ROM from 1 to 6 without being asked to.

The images that live in the sibling repos are offered directly, so the usual
job -- put the vector head back -- is two clicks and no file dialog. Without
a checkout of those repos beside this one, they are downloaded from GitHub
the first time they are picked, checked and cached -- tools/fetch.py. The
same goes for the speech discs and the DR-660 kits on the other two tabs.

    python3 tools/romloader.py [port]

**FutureOS...**, beside Read card, puts FutureOS on the card from its own
installer disc (or a folder of its FOSC-?.ROM files): four free ROM numbers,
four slots -- the ones already holding FutureOS, then empty ones, then silent
ones, each named in the confirmation -- the four ROMs renumbered exactly as
its installer does (tools/fosroms.py, unpatched), and the fast ROM select
(QS) switched on, which FutureOS needs to run from the card. See
docs/futureos.md.

The window has a second tab, **Flash discs**, which does the same for the
card's 54 flash disc slots: one pulldown per slot, offering every .dsk found
in disk/, emu/traces/ and ~/Downloads, `the drive's disc`, `empty` and
`file...`. It talks the protocol in tools/dskloader.py, on the same worker
thread, so a ROM upload and a disc store can never interleave.

The third, **Drum kit**, puts a folder of samples into the sample store the
way tools/kitloader.py does -- the DR-660 kit that SEQ.BAS and DRUMMER.BAS are
laid out for is offered by name. It needs the CPC switched off, and checks.
"""
import os, sys, re, json, time, threading, queue, zipfile
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

try:
    import serial
    import serial.tools.list_ports as list_ports
except ImportError:
    sys.exit("pyserial is needed:  pip install pyserial")

ROM_SIZE  = 16384
SLOTS     = 8
NONE      = 255

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)            # the lambdaspeak4 checkout
sys.path.insert(0, HERE)
import dskloader                        # the flash disc protocol, shared with the CLI
import kitloader                        # and the drum kit's
import fetch                            # favourites from GitHub, on first use
import fosroms                          # FutureOS's four ROMs, renumbered

#  What a slot can be set to, in the order the pulldown offers them, each
#  with the places its image is kept. The first path that exists wins, and an
#  entry that resolves nowhere is simply left out of the pulldown -- so
#  dropping LSAI.ROM into roms/ makes an `lsai` choice appear with no code
#  change, and nothing in the list is ever a dead option.
#
#  There is no SSA-1 ROM and there never was: the Amstrad SSA-1 shipped its
#  software on tape and disc, not in an expansion ROM. The entry is here
#  because an SSA-1-flavoured ROM is a thing Mike may yet build; DKSPEECH is
#  what makes a bare card speak from a ROM meanwhile.
BUILTINS = [
    ('head', 'vector head, |VH',
     ['../animated-speaking-cpc-vector-head/rom/VHLSAI.ROM', 'roms/VHLSAI.ROM']),
    ('ls3',  "TFM's LambdaSpeak 3 ROM",
     ['../LambdaSpeak3/cpc/tfm/LS3.ROM', 'roms/LS3.ROM']),
    ('dk',   "DK'tronics speech",
     ['../LambdaSpeak3/cpc/dktronics/DKSPEECH.ROM', 'roms/DKSPEECH.ROM']),
    ('lsai', 'LambdaSpeak AI', ['roms/LSAI.ROM']),
    ('ssa1', 'SSA-1',          ['roms/SSA1.ROM']),
    #  The disc ROMs. A path may name a ROM inside a zip, `archive.zip::MEMBER`,
    #  because that is how system ROMs are distributed and kept.
    ('amsdos',  'AMSDOS 0.5, the disc ROM',
     ['roms/AMSDOS.ROM', '~/Downloads/CPC SYSTEM ROMS/AMSDOS_0.5.zip::AMSDOS_0.5.ROM']),
    ('parados', 'Parados, the disc ROM',
     ['roms/PARADOS.ROM', '~/Downloads/CPC SYSTEM ROMS/Parados.zip::PARADOS.ROM']),
]

#  **One disc ROM, at 7.** Every CPC with a drive has its disc ROM there --
#  AMSDOS in the DDI-1, the 664 and the 6128 -- and Parados is made to replace
#  it there. Two at once both patch the cassette jumpblock and both claim
#  memory, so the loader enforces it: a disc ROM always goes in as 7, choosing
#  one silences any other, and 7 is not offered to anything else.
DISC_ROMS = ('amsdos', 'parados')
DISC_ROM  = 7
EMPTY = 'empty'
FILE  = 'file\u2026'

#  Which ROM numbers to propose, in order of preference.
#
#  The card has eight slots and the CPC asks for one number at a time, so the
#  mapping has to be injective: two slots answering to the same number means
#  two ROMs replying to one select, and the bus has no way to arbitrate that.
#  It is enforced by construction -- a slot's pulldown only offers numbers no
#  other slot holds -- rather than checked afterwards.
#
#  Three numbers are never proposed. 0 is BASIC. 4 is FutureOS, which wants
#  it. 7 is AMSDOS on a 464 with a DDI-1. All three can still be chosen
#  deliberately, because a machine without FutureOS has 4 going spare and it
#  is not this tool's business to forbid it.
RESERVED = {0: 'BASIC', 4: 'FutureOS', 7: 'AMSDOS'}
PROPOSE  = [n for n in range(1, 16) if n not in RESERVED]


KNOWN = os.path.join(ROOT, 'roms', 'known.json')


def known_load():
    """Fingerprint -> the files that have been put in a slot under it.

    The card reports a header and a name-table address and nothing else, so
    that is all there is to recognise an image by, and it is only six bytes.
    Plenty to tell the three built-ins apart -- they were checked -- but not a
    strong identity in general: type 1, version 1.0, name table at &C009 is a
    very ordinary thing for a CPC ROM to be. So an entry is a LIST, and a
    fingerprint that several different files answer to names none of them
    rather than guessing between them."""
    try:
        with open(KNOWN, encoding='utf-8') as f:
            db = json.load(f)
        return db if isinstance(db, dict) else {}
    except (OSError, ValueError):
        return {}


def known_add(db, data, path):
    """Remember that this file was stored, so a later run can name it."""
    key = '%s|%s' % fingerprint(data)
    at  = db.setdefault(key, [])
    full = os.path.abspath(path)
    if full in at:
        at.remove(full)
    at.insert(0, full)                     # most recently stored first
    db[key] = at[:8]
    try:
        os.makedirs(os.path.dirname(KNOWN), exist_ok=True)
        with open(KNOWN, 'w', encoding='utf-8') as f:
            json.dump({'_note': 'written by tools/romloader.py -- '
                                'fingerprint "header|name table" -> files '
                                'stored under it, newest first',
                       '_when': time.strftime('%Y-%m-%d %H:%M'),
                       **{k: v for k, v in db.items() if not k.startswith('_')}},
                      f, indent=1, sort_keys=True)
    except OSError:
        pass                               # naming slots is a convenience
    return db


def fingerprint(data):
    """The two things the card's own slot report shows -- the first four
    header bytes and the name-table address -- so an image on disk can be
    recognised in a slot without reading the slot back. That is what lets
    each pulldown come up showing what is actually in its slot."""
    return ('%02x %02x %02x %02x' % tuple(data[0:4]),
            '%04x' % (data[4] | (data[5] << 8)))


def builtin_path(cands):
    """The first of a built-in's candidate paths that is actually there --
    for `archive.zip::MEMBER`, a zip that holds that member."""
    for c in cands:
        zpart, _, member = os.path.expanduser(c).partition('::')
        full = zpart if os.path.isabs(zpart) else os.path.normpath(os.path.join(ROOT, zpart))
        if not os.path.isfile(full):
            continue
        if not member:
            return full
        try:
            with zipfile.ZipFile(full) as zf:
                if any(n.lower() == member.lower() for n in zf.namelist()):
                    return full + '::' + member
        except (OSError, zipfile.BadZipFile):
            pass
    #  Not beside us: a copy fetched earlier, or one that can be fetched when
    #  it is picked. See tools/fetch.py.
    for c in cands:
        if fetch.cached(c):
            return fetch.cached(c)
    for c in cands:
        if fetch.known(c):
            return fetch.PREFIX + c
    return None


def rom_fingerprint(path):
    """fingerprint() of a built-in, without downloading one that is not here
    yet: the manifest records it."""
    if fetch.is_remote(path):
        return tuple(fetch.entry(path[len(fetch.PREFIX):])['fingerprint'])
    return fingerprint(read_rom(path))


def read_rom(path):
    """An image's bytes, from a file or from inside a zip (`archive.zip::MEMBER`).
    A favourite not downloaded yet is downloaded first."""
    path = fetch.resolve(path)
    if '::' in path:
        z, member = path.split('::', 1)
        with zipfile.ZipFile(z) as zf:
            name = next((n for n in zf.namelist() if n.lower() == member.lower()), member)
            return zf.read(name)
    with open(path, 'rb') as f:
        return f.read()


def ports():
    """Every serial port the machine admits to, pyserial's way -- which is
    the only way that is the same on Windows, macOS and Linux. Globbing
    /dev/tty* finds nothing at all on Windows, where the card appears as
    COM3 or similar.

    The card is a Raspberry Pi USB CDC device, VID 0x2E8A, so it floats to
    the top of the list when it is there."""
    found = list(list_ports.comports())
    # A USB device has a vendor id; a motherboard's legacy 8250 ports do not,
    # and Linux offers 32 of those. Showing them would bury the one port
    # anybody wants.
    usb = [p for p in found if p.vid is not None]
    if not usb:
        # Nothing USB is attached. Listing the 32 legacy ports Linux offers
        # would be worse than useless, so offer the name the card will have
        # and let Rescan find it once it is plugged in.
        return ['COM3' if os.name == 'nt' else '/dev/ttyACM0']
    usb.sort(key=lambda p: (p.vid != 0x2E8A, p.device))
    return [p.device for p in usb]


def port_label(dev):
    for p in list_ports.comports():
        if p.device == dev and p.description and p.description != 'n/a':
            return f'{dev} — {p.description}'
    return dev


def rom_info(data):
    """What a CPC would make of this image: type, version, and the name
    table, whose first entry is the ROM's own name and the rest are RSX
    commands. Characters carry bit 7 on the last letter of each name."""
    if len(data) != ROM_SIZE:
        return None, f'{len(data)} bytes — a CPC ROM is exactly {ROM_SIZE}'
    kind = {0: 'foreground', 1: 'background', 2: 'extension'}.get(data[0])
    if kind is None:
        return None, f'type byte is {data[0]:#04x}, not 0, 1 or 2 — not a ROM?'
    off = (data[4] | (data[5] << 8)) - 0xC000
    names, cur = [], ''
    if 0 <= off < ROM_SIZE:
        while off < ROM_SIZE and data[off] and len(names) < 256:
            ch = data[off]
            cur += chr(ch & 0x7F)
            if ch & 0x80:
                names.append(cur); cur = ''
            off += 1
    if not names:
        return None, f'{kind} ROM, but no name table at {data[4]|(data[5]<<8):#06x}'
    return names, (f'{names[0]!r} — {kind} ROM v{data[2]}.{data[3]}, '
                   f'{len(names)-1} RSX command' + ('s' if len(names) != 2 else ''))


class Card:
    """All serial access happens on one worker thread; the UI only ever
    posts requests and reads results out of a queue."""
    def __init__(self):
        self.port = None
        self.jobs = queue.Queue()
        self.out  = queue.Queue()
        self.cancel = threading.Event()   # the disc tab's Cancel button
        threading.Thread(target=self._run, daemon=True).start()

    def submit(self, fn, *a):
        self.jobs.put((fn, a))

    def _say(self, kind, payload):
        self.out.put((kind, payload))

    def _step(self, kind, payload):
        """_say, from a progress callback -- which is where Cancel bites,
        since every stream and every wait calls one."""
        if self.cancel.is_set():
            raise dskloader.Cancelled()
        self._say(kind, payload)

    def _open(self, name):
        if self.port and self.port.port == name and self.port.is_open:
            return self.port
        if self.port:
            try: self.port.close()
            except Exception: pass
        self.port = serial.Serial(name, 115200, timeout=0.3, write_timeout=5)
        self.port.dtr = True
        return self.port

    def _run(self):
        while True:
            fn, a = self.jobs.get()
            try:
                fn(self, *a)
            except Exception as e:
                self._say('error', str(e))

    # ---- operations ----------------------------------------------------
    def read_slots(self, name):
        s = self._open(name)
        s.reset_input_buffer()
        s.write(b'n')
        text = b''
        import time; t0 = time.time()
        while time.time() - t0 < 2.0:
            text += s.read(4096)
            if b'numbers asked for' in text:
                break
        text = text.decode('utf-8', 'replace')
        rows = []
        for m in re.finditer(r'slot (\d+): (no ROM number -- silent|answers to ROM (\d+))'
                             r'\s+header ([0-9a-f ]+)\s+name table ([0-9a-f]+)', text):
            rows.append({'slot': int(m.group(1)),
                         'rom': None if m.group(3) is None else int(m.group(3)),
                         'header': m.group(4).strip(),
                         'table': m.group(5)})
        sel = re.search(r'last numbers asked for:([0-9 ]+)', text)
        self._say('slots', (rows, sel.group(1).strip() if sel else '', text))

    def wait_idle(self, s, tries=20):
        """True once DECtalk's ring is empty and nothing is playing.

        Not politeness. A flash write calls multicore_lockout_start_blocking(),
        which parks core 1 -- and core 1 is DECtalk. A 16 KB image is four
        erase-and-program cycles, each stalling the speech core for tens of
        milliseconds, so uploading while the card is talking chops the speech
        to pieces. That artefact got mistaken for a firmware regression and
        cost half an hour of bisecting."""
        import time
        for _ in range(tries):
            s.reset_input_buffer()
            s.write(b'a'); s.flush()
            t0, out = time.time(), b''
            while time.time() - t0 < 0.6:
                out += s.read(2048)
            txt = out.decode('utf-8', 'replace')
            if 'dectalk ring: 0 queued' in txt and 'dectalk peak     0' in txt:
                return True
            time.sleep(0.3)
        return False

    def set_number(self, name, slot, number):
        """N<slot><number>: what a slot answers to, without re-sending 16 KB."""
        import time
        s = self._open(name)
        s.reset_input_buffer()
        s.write(b'N' + bytes([slot & 0xFF, number & 0xFF])); s.flush()
        t0, out = time.time(), b''
        while time.time() - t0 < 2.0 and b'\n' not in out:
            out += s.read(256)
        self._say('note', out.decode('utf-8', 'replace').strip()
                  or f'slot {slot}: no answer to N')

    def send_rom(self, name, slot, number, data):
        import time
        s = self._open(name)
        if not self.wait_idle(s):
            self._say('done', 'the card is still speaking -- not writing flash '
                              'while it is, or the speech comes out chopped. '
                              'Try again in a moment.')
            return
        s.reset_input_buffer()
        s.write(b'ROM' + bytes([slot & 0xFF, number & 0xFF]))
        time.sleep(0.3)
        for i in range(0, len(data), 256):
            s.write(data[i:i+256]); s.flush()
            time.sleep(0.012)
            self._say('progress', (i + 256) / len(data))
        text = b''; t0 = time.time()
        while time.time() - t0 < 15:
            text += s.read(4096)
            if b'stored' in text or b'timed out' in text or b'spell it' in text:
                break
        self._say('done', text.decode('utf-8', 'replace'))


    def fos_install(self, name, jobs):
        """FutureOS: its four ROMs one after another, then the fast ROM select.

        `jobs` is [(slot, number, data, label)]. The select matters as much as
        the images: FutureOS's cross-ROM stubs jump into the new ROM 1.5-2 us
        after the OUT, and only the PIO + DMA select is that fast -- without
        it the desktop comes up garbled (docs/futureos.md, gotcha 1)."""
        import time
        s = self._open(name)
        if not self.wait_idle(s):
            self._say('done', 'the card is still speaking -- not writing flash '
                              'while it is. Try again in a moment.')
            return
        for i, (slot, number, data, label) in enumerate(jobs):
            s.reset_input_buffer()
            s.write(b'ROM' + bytes([slot & 0xFF, number & 0xFF]))
            time.sleep(0.3)
            for k in range(0, len(data), 256):
                s.write(data[k:k + 256]); s.flush()
                time.sleep(0.012)
                self._say('progress', (i + (k + 256) / len(data)) / (len(jobs) + 1))
            text = b''; t0 = time.time()
            while time.time() - t0 < 15:
                text += s.read(4096)
                if b'stored' in text or b'timed out' in text or b'spell it' in text:
                    break
            t = text.decode('utf-8', 'replace')
            if 'stored' not in t:
                self._say('done', f'slot {slot}: the card did not take {label} '
                                  f'-- stopped here:\n{t.strip()}')
                return
            self._say('note', f'slot {slot}: {label} as ROM {number} -- stored')

        s.reset_input_buffer()
        s.write(b'n'); s.flush()
        text = b''; t0 = time.time()
        while time.time() - t0 < 2.5:
            text += s.read(4096)
            if b'numbers asked for' in text:
                break
        t = text.decode('utf-8', 'replace')
        m = re.search(r'ROM select applied by: ([^\r\n]*)', t)
        if not m or 'unavailable' in m.group(1):
            msg = ("this card's firmware has no fast ROM select -- FutureOS will "
                   "not run from its slots until the firmware is updated "
                   "(docs/futureos.md)")
        elif m.group(1).startswith('PIO + DMA'):
            msg = 'the fast ROM select was already on'
        else:
            s.reset_input_buffer()
            s.write(b'QS'); s.flush()
            out = b''; t0 = time.time()
            while time.time() - t0 < 2.5 and b'selects applied' not in out:
                out += s.read(512)
            o = out.decode('utf-8', 'replace').strip()
            msg = ('the fast ROM select is now on, and remembered'
                   if 'PIO + DMA' in o else f'could not switch the fast ROM select on: {o!r}')
        self._say('done', f'FutureOS is on the card; {msg}.\n'
                          f'Power the CPC on and type |OS.')

    # ---- flash discs: see tools/dskloader.py for the protocol -------------
    def read_discs(self, name):
        self._say('discs', dskloader.listing(self._open(name)))

    def _follow(self, s, what, verify=None):
        """Wait for the card's job, passing every listing on, and report.
        verify(port) -> the words for a job that says it is done."""
        try:
            code = dskloader.wait_job(s, lambda r: self._step('djob', r))
        except dskloader.Cancelled:
            self._say('ddone', '%s: stopped waiting -- the card still has the '
                      'job and finishes it when the CPC lets it; Rescan shows '
                      'when it has' % what)
            return
        msg = dskloader.REASONS.get(code, 'failed, status %d' % code)
        if code == 0 and verify:
            msg = verify(s)
        self._say('ddone', '%s: %s' % (what, msg))

    def store_disc(self, name, slot, data, label):
        s = self._open(name)
        try:
            out = dskloader.upload_slot(s, slot, data, label,
                                        lambda f: self._step('dprogress', 0.5 * f))
        except dskloader.Cancelled:
            self._say('ddone', 'cancelled -- nothing stored, flash disc %d is as it was' % slot)
            return
        if '-> ok' not in out:
            self._say('ddone', out.strip() or 'the card did not answer')
            return
        self._say('dphase', 'writing it to flash')

        def check(s):
            """Done means the card says so AND the slot reads back as sent."""
            got = {x['slot']: x for x in dskloader.listing(s)['slots']}.get(slot)
            if got and got['len'] == len(data) and got['sum'] == dskloader.sum32(data):
                return 'done \u2713  %d bytes, checksum matches' % len(data)
            return 'FAILED -- the slot does not read back as what was sent'
        self._follow(s, 'flash disc %d' % slot, check)

    def disc_cmd(self, name, cmd, slot, what):
        s = self._open(name)
        reply = dskloader.command(s, cmd, slot)
        if '-> ok' not in reply:
            self._say('ddone', reply or 'the card did not answer')
            return
        if 'writing the old disc back' in reply:
            self._say('dphase', 'writing the changed disc back to its slot first')
        self._follow(s, what)

    def download_disc(self, name, slot, path):
        """A disc back to the PC: flash disc `slot`, or 0 for the drive."""
        s = self._open(name)
        what = "the drive's disc" if slot == 0 else 'flash disc %d' % slot
        try:
            data, label, changed = dskloader.download(
                s, slot, lambda f: self._say('dprogress', f))
        except IOError as e:
            self._say('ddone', '%s: %s' % (what, e))
            return
        with open(path, 'wb') as f:
            f.write(data)
        self._say('ddone', '%s -> %s, %d bytes%s' % (
            what, path, len(data),
            ' -- the CPC wrote to it meanwhile, so save it again' if changed else ''))

    def drive_disc(self, name, data):
        s = self._open(name)
        try:
            out = dskloader.upload_drive(s, data, lambda f: self._step('dprogress', f))
        except dskloader.Cancelled:
            self._say('ddone', 'cancelled -- the drive is empty now')
            return
        self._say('ddone', 'the drive: ' + ('loaded \u2713' if 'loaded' in out
                  else (out.strip() or 'the card did not answer')))

    # ---- drum kits: see tools/kitloader.py for the protocol ----------------
    def send_kit(self, name, kit, rate, root):
        s = self._open(name)
        self._say('kphase', 'checking that the CPC is off')
        if not kitloader.cpc_is_off(s):
            self._say('kdone', 'Not sent: the CPC is on. Receiving a kit stops the '
                               'card serving the bus, and a CPC running from one of '
                               'its ROMs goes down with it. Switch the CPC off, then '
                               'upload again.')
            return
        if not self.wait_idle(s):
            self._say('kdone', 'Not sent: the card is still speaking, and the flash '
                               'writes would chop it up. Try again in a moment.')
            return
        self._say('kphase', 'sending %d bytes' % (kitloader.pages_used(kit) * kitloader.PAGE))
        said = kitloader.upload(s, kit, rate, root,
                                progress=lambda f: self._say('kprogress', f),
                                line=lambda t: self._say('kline', t))
        self._say('kdone', 'the kit is in the store and the table saved'
                  if 'table saved' in said else
                  'the card did not confirm the kit -- see its answer above')


#  ---- the disc images on this machine ----------------------------------
#
#  Where to look, in the order the pulldown offers them. The repo's own discs
#  first, then ~/Downloads, which is where CPC images collect. Paths only:
#  these are other people's discs, and like roms/known.json the record of the
#  ones picked with `file...` keeps paths and never the bytes.
DISC_DIRS = [os.path.join(ROOT, 'disk'), os.path.join(ROOT, 'emu', 'traces'),
             os.path.expanduser('~/Downloads')]
KNOWN_DISCS = os.path.join(ROOT, 'disk', 'known.json')

#  Discs offered by name, first in every pulldown: the speech software and
#  games this card exists for, from the LambdaSpeak 3 repo beside this one,
#  and the CP/M system discs. Paths only, like the ROM built-ins -- an entry
#  whose file is not there is simply left out.
DISC_BUILTINS = [
    ('SSA-1 software',                 '../LambdaSpeak3/cpc/ssa1/SSA-1.DSK'),
    ('DK\u2019tronics speech software', '../LambdaSpeak3/cpc/dktronics/SPEECH.DSK'),
    #  One entry per disc, not per file: LambdaSpeak3 keeps Roland in Space
    #  four times -- SSA-1 and DK, "side A" and "side B" -- and all four are
    #  the same image, as are its two copies of World Pool. Both games drive
    #  either synthesiser.
    ('Roland in Space, SSA-1 or DK',   '../LambdaSpeak3/cpc/ssa1/speechgames/Roland in Space (Side A).dsk'),
    ('Alex Higgins World Pool, SSA-1 or DK (S or SHIFT+S: speech)',
     '../LambdaSpeak3/cpc/ssa1/speechgames/Alex Higgins World Pool (UK) (1985) [Original].dsk'),
    ('Jump Jet, DK',                   '../LambdaSpeak3/cpc/dktronics/speechgames/jumpjet.dsk'),
    ('3D Stunt Rider, SSA-1',          '../LambdaSpeak3/cpc/ssa1/speechgames/3D_STUNT.DSK'),
    ('Tubaruba, SSA-1',                '../LambdaSpeak3/cpc/ssa1/speechgames/Tubaruba (UK) (1986) [Original].dsk'),
    ('Schneider CPC 464 welcome tape, on disc (RUN"WELCOME")',
     '../LambdaSpeak3/cpc/schneider/Schneider_Demo.dsk'),
    #  CP/M 2.2's BIOS is in the disc ROM: |CPM needs AMSDOS or Parados at 7.
    #  The DDI-1's own two system discs, byte for byte CPCWiki's set; both
    #  boot under AMSDOS 0.5 and Parados. NOT ~/Downloads/DSK/CPM4.DSK, whose
    #  track 1 lacks sector &41, nor the Gotek's patched CP/M disc.
    ('CP/M 2.2 system disc, DDI-1 (|CPM)', '~/Downloads/DSK/464DDI1_1.DSK'),
    ('Dr. LOGO and Help, DDI-1 (|CPM)',    '~/Downloads/DSK/464DDI1_2.DSK'),
    ('CP/M 2.2 + Dr. LOGO, WordStar',      '~/Downloads/cpc-games-2026-11-04/CPM22_DrLOGO_WordStar.dsk'),
    ('Zork I, on CP/M 2.2 (|CPM)',     '~/Downloads/cpc-games-2026-11-04/Zork_I_CPM.dsk'),
    ('CP/M Plus system disc 1 (6128)', '~/Downloads/DSK/CPM1.DSK'),
    ('CP/M Plus system disc 2 (6128)', '~/Downloads/DSK/CPM2.DSK'),
]
DRIVE = 'the drive\u2019s disc'
TO_PC = 'save to the PC\u2026'


def known_discs_load():
    try:
        with open(KNOWN_DISCS, encoding='utf-8') as f:
            got = json.load(f)
        return [p for p in got if isinstance(p, str)] if isinstance(got, list) else []
    except (OSError, ValueError):
        return []


def known_discs_add(path):
    have = known_discs_load()
    path = os.path.abspath(path)
    if path in have:
        return
    try:
        with open(KNOWN_DISCS, 'w', encoding='utf-8') as f:
            json.dump([path] + have[:199], f, indent=1)
    except OSError:
        pass


def find_discs():
    """Every .dsk the card could mount, as dicts of name, path, len and sum.

    The length and byte sum are what the card's slot header holds, so they
    are what identifies a slot's contents -- by measurement, the way the ROM
    tab names an image by its header rather than by remembering. Names are
    the file names, with the folder added where two would read the same."""
    named, remote = {}, []
    for name, rel in DISC_BUILTINS:
        p = os.path.expanduser(rel)
        p = p if os.path.isabs(p) else os.path.normpath(os.path.join(ROOT, p))
        if not os.path.isfile(p):
            p = fetch.cached(rel)          # fetched on an earlier run
        if p:
            named[os.path.realpath(p)] = name
        elif fetch.known(rel):             # or fetched when it is picked
            e = fetch.entry(rel)
            remote.append({'name': name + '  (downloads on first use)',
                           'path': fetch.PREFIX + rel,
                           'len': e['size'], 'sum': e['dsk_sum']})
    paths = [p for p in named]
    for top in DISC_DIRS:
        if not os.path.isdir(top):
            continue
        depth0 = top.rstrip(os.sep).count(os.sep)
        for d, subs, files in os.walk(top):
            subs[:] = [s for s in subs if not s.startswith('.')]
            if d.count(os.sep) - depth0 >= 3:
                subs[:] = []
            paths += [os.path.join(d, f) for f in sorted(files)
                      if f.lower().endswith('.dsk')]
    paths += [p for p in known_discs_load() if os.path.isfile(p)]

    seen, out = set(), []
    for p in paths:
        real = os.path.realpath(p)
        if real in seen:
            continue
        seen.add(real)
        try:
            if os.path.getsize(p) > 1024 * 1024:
                continue
            data = open(p, 'rb').read()
        except OSError:
            continue
        if not dskloader.check_image(data)[0]:
            continue
        out.append({'name': named.get(real, os.path.basename(p)), 'path': p,
                    'len': len(data), 'sum': dskloader.sum32(data)})
    out += remote
    count = {}
    for d in out:
        count[d['name']] = count.get(d['name'], 0) + 1
    for d in out:
        if count[d['name']] > 1:
            d['name'] += '  (%s)' % os.path.basename(os.path.dirname(d['path']))
    return out


class App(ttk.Frame):
    """Four slots, one pulldown each. Changing a pulldown changes the slot.

    Nothing to choose twice: no image picker to set first, no slot to pick
    afterwards, no ROM number. A pulldown comes up showing what is in its
    slot, and setting it to something else puts that something else there.
    `empty` silences the slot, `file...` asks for an image.

    The ROM number is not a decision. A slot keeps the number it already
    answers to, and a silent one takes its slot number plus one, which keeps
    all four clear of AMSDOS at 7. The field that used to ask was a trap: it
    remembered a number from a previous session and moved a working ROM from
    1 to 6 without being asked to."""

    def __init__(self, master, card, port_box):
        super().__init__(master, padding=10)
        self.card     = card
        self.others   = []                 # other panels' message handlers
        self.slot_rom = {}                 # slot -> ROM number, or None
        self.row      = {}                 # slot -> widgets
        self.shown    = {}                 # slot -> what its pulldown shows
        self.path     = {}                 # slot -> the image believed to be in it
        self.want     = {}                 # slot -> the number it holds or would
        self.db       = known_load()       # fingerprint -> files seen before
        self.busy     = False
        self.columnconfigure(0, weight=1)

        #  Only the images that are actually there. A pulldown entry that
        #  cannot load is worse than a missing one, because changing to it is
        #  what triggers the load.
        self.have = [(k, note, builtin_path(c)) for k, note, c in BUILTINS
                     if builtin_path(c)]
        self.notes = {k: note + ('  (downloads on first use)' if fetch.is_remote(full) else '')
                      for k, note, full in self.have}
        self.paths = {k: full for k, _, full in self.have}
        self.values = [EMPTY] + [k for k, _, _ in self.have] + [FILE]

        self.port = port_box               # shared with the disc tab
        bar = ttk.Frame(self); bar.grid(row=0, column=0, sticky='ew', pady=(0, 10))
        ttk.Button(bar, text='Read card', command=self.refresh).pack(side='left')
        ttk.Button(bar, text='FutureOS\u2026', command=self.futureos).pack(side='left', padx=(8, 0))
        ttk.Label(bar, text='      Disc ROM, answering to 7:').pack(side='left')
        self.disc_box = ttk.Combobox(
            bar, width=10, state='readonly',
            values=['none'] + [k for k in DISC_ROMS if k in self.paths])
        self.disc_box.pack(side='left', padx=6)
        self.disc_box.bind('<<ComboboxSelected>>', lambda e: self.disc_rom_changed())
        self.disc_note = ttk.Label(bar, text='', foreground='#666')
        self.disc_note.pack(side='left')

        slots = ttk.LabelFrame(self, text='Slots', padding=8)
        slots.grid(row=1, column=0, sticky='ew')
        slots.columnconfigure(4, weight=1)
        for n in range(SLOTS):
            ttk.Label(slots, text=f'Slot {n}',
                      font=('TkDefaultFont', 9, 'bold')).grid(row=n, column=0,
                                                              sticky='w', pady=3)
            box = ttk.Combobox(slots, values=self.values, width=10,
                               state='readonly')
            box.grid(row=n, column=1, padx=8)
            box.bind('<<ComboboxSelected>>', lambda e, k=n: self.changed(k))
            ttk.Label(slots, text='ROM').grid(row=n, column=2)
            num = ttk.Combobox(slots, values=[str(i) for i in range(16)],
                               width=3, state='readonly')
            num.grid(row=n, column=3, padx=(4, 10))
            num.bind('<<ComboboxSelected>>', lambda e, k=n: self.num_changed(k))
            what = ttk.Label(slots, text='reading the card\u2026', foreground='#666')
            what.grid(row=n, column=4, sticky='w')
            self.row[n] = {'box': box, 'num': num, 'what': what}

        self.bar = ttk.Progressbar(self, mode='determinate', maximum=1.0)
        self.bar.grid(row=2, column=0, sticky='ew', pady=10)
        self.log = tk.Text(self, height=9, wrap='word', font=('monospace', 9))
        self.log.grid(row=3, column=0, sticky='nsew')
        self.rowconfigure(3, weight=1)

        self.say('Set a slot\'s pulldown and it loads, there and then.\n'
                 '  empty   silences the slot -- the gentle way out of a ROM\n'
                 '          that hangs the CPC at boot\n'
                 '  ' + ', '.join(k for k, _, _ in self.have) +
                 '   the images it knows -- sibling repos or GitHub, roms/,\n'
                 '          and the disc ROMs from the system-ROM zips\n'
                 'Disc ROM above puts AMSDOS or Parados at 7 and silences\n'
                 '  the other: one disc ROM at a time, and 7 is only for it.\n'
                 '  ' + FILE + '    any 16 KB CPC ROM on disk\n'
                 'FutureOS... puts FutureOS on the card from its installer disc:\n'
                 '  four slots, free ROM numbers, and the fast ROM select on.\n'
                 'Reset the CPC afterwards: it reads the ROM list only at boot.\n')
        self.after(80, self.pump)
        self.refresh()

    # ---- helpers ---------------------------------------------------------
    def say(self, t):
        self.log.insert('end', t if t.endswith('\n') else t + '\n')
        self.log.see('end')

    def fetching(self, path):
        """Say so before a favourite is downloaded, since the window waits."""
        if fetch.is_remote(path) and not fetch.path(path[len(fetch.PREFIX):]):
            e = fetch.entry(path[len(fetch.PREFIX):])
            self.say(f'downloading {os.path.basename(e["path"])} from GitHub\u2026')
            self.update_idletasks()

    def number_for(self, slot):
        """Whatever that slot's ROM box shows. It is set from the card on
        every read, so it cannot hold a number from a previous session --
        which is the whole difference between this and the single box it
        replaces, the one that remembered 6 and moved a ROM off 1."""
        try:
            return int(self.row[slot]['num'].get())
        except (ValueError, KeyError):
            cur = self.slot_rom.get(slot)
            return cur if cur is not None else slot + 1

    def num_locked(self, slot):
        """A ROM number can be set freely on an empty slot -- it is where the
        next image will land -- and on one holding an image we can re-send.
        It is locked only on a slot holding an image we cannot reproduce,
        because the console stores a number only together with 16 KB."""
        return False      # N<slot><number> needs no image: nothing is locked

    def lock(self, on):
        self.busy = on
        self.disc_box.config(state='disabled' if on else 'readonly')
        for n in range(SLOTS):
            self.row[n]['box'].config(state='disabled' if on else 'readonly')
            self.row[n]['num'].config(
                state='disabled' if (on or self.num_locked(n)) else 'readonly')

    def refresh(self):
        self.card.submit(Card.read_slots, self.port.get())

    def rescan(self):
        found = ports()
        self.port['values'] = found
        if self.port.get() not in found and found:
            self.port.set(found[0])
        self.say('ports: ' + ', '.join(port_label(d) for d in found))

    # ---- the one action --------------------------------------------------
    def changed(self, slot):
        """A pulldown moved, so load it. Programmatic .set() does not come
        through here, which is why reading the card back cannot upload
        anything by itself."""
        pick = self.row[slot]['box'].get()
        if self.busy:
            self.row[slot]['box'].set(self.shown.get(slot, ''))
            return

        if pick == EMPTY:
            self.start(slot, bytes([0xFF]) * ROM_SIZE, NONE, 'empty', None)
            return

        if pick == FILE:
            path = filedialog.askopenfilename(
                title=f'CPC ROM image for slot {slot}',
                filetypes=[('ROM images', '*.ROM *.rom *.bin'), ('All files', '*')])
            if not path:                       # cancelled: put it back
                self.row[slot]['box'].set(self.shown.get(slot, ''))
                return
        else:
            path = self.paths[pick]
        self.fetching(path)

        try:
            data = read_rom(path)
        except (OSError, KeyError, zipfile.BadZipFile) as e:
            self.say(f'!! {e}')
            self.row[slot]['box'].set(self.shown.get(slot, ''))
            return
        names, note = rom_info(data)
        if not names:
            self.say(f'{os.path.basename(path)}: {note} -- not sending it')
            self.row[slot]['box'].set(self.shown.get(slot, ''))
            return
        self.say(f'{os.path.basename(path)}: {note}')
        if len(names) > 1:
            self.say('  ' + '  '.join('|' + n for n in names[1:12])
                     + ('  \u2026' if len(names) > 12 else ''))
        if pick in DISC_ROMS:
            #  A disc ROM goes in as 7, and nothing else may stay there.
            self.silence_disc_roms(keep=slot)
            number = DISC_ROM
        else:
            number = self.number_for(slot)
            if number == DISC_ROM:          # 7 is the disc ROM's
                taken = {v for k, v in self.want.items() if k != slot and v is not None}
                number = self.propose(slot, taken | {DISC_ROM})
        self.start(slot, data, number, pick, path)

    def num_changed(self, slot):
        """A ROM number moved. The console only stores a number together with
        an image -- `ROM <slot> <number> <16384 bytes>` -- so there is nothing
        to change on its own: the image goes back under the new number.

        Which needs the image, and the card does not hand one back. It is
        known when the slot holds one of the built-ins, which is recognised
        by its header, or when this session put it there. Otherwise the box
        is disabled and says so, rather than offering a move it cannot make."""
        if self.busy or self.num_locked(slot):
            self.row[slot]['num'].set(str(self.slot_rom.get(slot) or slot + 1))
            return
        num = self.number_for(slot)
        self.want[slot] = num
        for n in range(SLOTS):               # nobody else may offer it now
            if n != slot and 'num' in self.row[n]:
                self.row[n]['num']['values'] = self.offer(n)
        if self.slot_rom.get(slot) is None:
            #  Nothing in the slot yet, so there is nothing to re-store: this
            #  is just where the next image will go. Say so and wait for it.
            self.row[slot]['what'].config(
                text=f'{self.shown.get(slot) or "empty"} \u2014 silent, '
                     f'would be stored as ROM {num}')
            return
        if num == self.slot_rom.get(slot):
            return                           # already there; nothing to do
        #  The console's N moves a number without the image, so any slot can
        #  be renumbered -- including one holding an image nobody recognises.
        label = self.shown.get(slot, '')
        self.say(f'slot {slot}: {label or "its ROM"} now answers to ROM {num}')
        self.card.submit(Card.set_number, self.port.get(), slot, num)
        self.refresh()

    def start(self, slot, data, number, label, path=None):
        nice = os.path.basename(path) if label == FILE and path else label
        self.say(f'slot {slot}: ' + ('silencing' if number == NONE
                 else f'{nice} as ROM {number}') + ', 16384 bytes\u2026')
        self.shown[slot] = label
        self.path[slot]  = path
        if label == FILE and path:
            self.db = known_add(self.db, data, path)
        self.bar['value'] = 0
        self.lock(True)
        self.card.submit(Card.send_rom, self.port.get(), slot, number, data)

    # ---- FutureOS --------------------------------------------------------
    def futureos(self):
        """FutureOS from its installer disc, in one go.

        Its four ROMs (A-D) must be renumbered together -- every ROM carries
        the physical numbers of all four in its API page -- so they are not
        slot pulldown entries: this picks four free ROM numbers (1-6 first,
        ROM A below 8 for the 464's ROM walk, never 7, which is the disc
        ROM's), four slots (those already holding FutureOS, then empty ones,
        then silent ones -- the confirmation says what each replaces),
        renumbers them exactly as the installer does (tools/fosroms.py, no
        patches), stores them, and switches the fast ROM select on."""
        if self.busy:
            return
        #  Start where the last FutureOS disc was: it is remembered with the
        #  disc tab's discs (below), newest first.
        last = next((p for p in known_discs_load() if os.path.basename(p).upper()
                     .startswith(('OS_', 'FUTUREOS')) and os.path.isfile(p)), None)
        path = filedialog.askopenfilename(
            title="FutureOS: its installer disc, or one of its FOSC-?.ROM files",
            initialdir=os.path.dirname(last) if last else os.path.expanduser('~/Downloads'),
            filetypes=[('FutureOS installer disc, or FOSC-A.ROM', '*.dsk *.DSK *.rom *.ROM'),
                       ('all files', '*')])
        if not path:
            return
        src = path if path.lower().endswith('.dsk') else os.path.dirname(path)
        try:
            imgs = fosroms.sources(src)
        except (fosroms.FosError, OSError, ValueError, KeyError) as e:
            messagebox.showerror('FutureOS', str(e))
            return
        if src.lower().endswith('.dsk'):
            #  And offered on the Flash discs tab from now on, so the same
            #  installer disc is one pulldown away when it is wanted in the
            #  drive (the tab looks in ~/Downloads, disk/ and emu/traces/).
            known_discs_add(src)
        rows = {r['slot']: r for r in getattr(self, 'rows_seen', [])}
        if not rows:
            messagebox.showerror('FutureOS', 'Read the card first.')
            return

        #  FutureOS's own ROMs say who they are: type 1, and the version byte
        #  is the logical ROM, &0A-&0D for A-D.
        fos_slot = {}
        for n in sorted(rows):
            hb = rows[n]['header'].split()
            if len(hb) >= 2 and hb[0] == '01' and hb[1] in ('0a', '0b', '0c', '0d'):
                fos_slot.setdefault('ABCD'[int(hb[1], 16) - 10], n)
        others = {n: r for n, r in rows.items() if n not in fos_slot.values()}
        used = {r['rom'] for r in others.values() if r['rom'] is not None}
        free = ([x for x in range(1, 7) if x not in used]
                + [x for x in range(8, 16) if x not in used])
        if len(free) < 4 or free[0] > 7:
            messagebox.showerror('FutureOS', 'Not enough free ROM numbers: '
                                 'silence a slot first.')
            return
        nums = dict(zip('ABCD', free[:4]))
        spare = ([n for n in sorted(others) if others[n]['header'].startswith('ff ff ff ff')]
                 + [n for n in sorted(others) if others[n]['rom'] is None
                    and not others[n]['header'].startswith('ff ff ff ff')])
        plan = []
        for rom in 'ABCD':
            if rom in fos_slot:
                plan.append((rom, fos_slot[rom]))
            elif spare:
                plan.append((rom, spare.pop(0)))
            else:
                messagebox.showerror('FutureOS', 'Not enough free slots: empty '
                                     'or silence one first.')
                return
        try:
            built, lines = fosroms.renumber(imgs, nums)
        except fosroms.FosError as e:
            messagebox.showerror('FutureOS', str(e))
            return

        def holds(slot):
            """What the slot's row says it holds, for the confirmation: a silent
            slot can hold something wanted (VDOS, waiting for |VORTEX)."""
            r = rows[slot]
            if r['header'].startswith('ff ff ff ff'):
                return 'empty'
            name = self.shown.get(slot, '')
            what = (name if name and name not in (FILE, EMPTY) else
                    f'an unnamed image (header {r["header"]}, name table {r["table"]})')
            return what + (', silent' if r['rom'] is None else f', ROM {r["rom"]}')
        listing = '\n'.join(
            f'  FutureOS {rom}  ->  slot {slot}, as ROM {nums[rom]}'
            + ('' if rom in fos_slot else f'   -- replaces {holds(slot)}')
            for rom, slot in plan)
        if not messagebox.askokcancel('FutureOS',
                f'From {os.path.basename(path)}, renumbered as its installer does:\n\n'
                f'{listing}\n\nThe fast ROM select (QS) goes on as well -- FutureOS '
                f'needs it to run from the card.\n\nSwitch the CPC off first.'):
            return
        jobs = []
        for rom, slot in plan:
            label = f'{os.path.basename(path)}::FOSC-{rom}.ROM, ROM {nums[rom]}'
            self.db = known_add(self.db, built[rom], os.path.join(os.path.dirname(path), label))
            jobs.append((slot, nums[rom], built[rom], f'FutureOS {rom}'))
            self.shown[slot] = FILE
        self.say(f'FutureOS from {os.path.basename(path)}: '
                 + ', '.join(f'{rom} slot {slot} ROM {nums[rom]}' for rom, slot in plan))
        self.bar['value'] = 0
        self.lock(True)
        self.card.submit(Card.fos_install, self.port.get(), jobs)

    # ---- the disc ROM ----------------------------------------------------
    def silence_disc_roms(self, keep=None):
        """Every slot but `keep` that answers to 7, or holds an armed disc
        ROM, goes silent -- its image stays, only its number goes."""
        for n in sorted(self.row):
            if n == keep or self.slot_rom.get(n) is None:
                continue
            if self.slot_rom.get(n) == DISC_ROM or self.shown.get(n) in DISC_ROMS:
                self.say(f'slot {n}: silencing {self.shown.get(n) or "its ROM"} '
                         f'-- one disc ROM at a time')
                self.card.submit(Card.set_number, self.port.get(), n, NONE)
                self.slot_rom[n] = None

    def show_disc_rom(self):
        at7 = [n for n in sorted(self.row) if self.slot_rom.get(n) == DISC_ROM]
        if not at7:
            self.disc_box.set('none')
            self.disc_note.config(text='no disc ROM -- the CPC has no AMSDOS')
            return
        n = at7[0]
        pick = self.shown.get(n)
        self.disc_box.set(pick if pick in DISC_ROMS else '')
        self.disc_note.config(
            text=f'slot {n}' + ('' if pick in DISC_ROMS else
                                f' -- {pick or "an image this tool does not recognise"}')
                 + ('   (several slots answer to 7!)' if len(at7) > 1 else ''))

    def disc_rom_changed(self):
        """Make one disc ROM the CPC's, or none. Reuses a slot already holding
        it -- only its number changes -- and otherwise stores it, into an empty
        slot, else the slot answering to 7, else a silent one."""
        pick = self.disc_box.get()
        if self.busy:
            return self.show_disc_rom()
        if pick == 'none':
            self.silence_disc_roms()
            self.refresh()
            return
        have = [n for n in sorted(self.row) if self.shown.get(n) == pick]
        if have:
            n = have[0]
            self.silence_disc_roms(keep=n)
            if self.slot_rom.get(n) != DISC_ROM:
                self.say(f'slot {n}: {pick} now answers to ROM {DISC_ROM}')
                self.card.submit(Card.set_number, self.port.get(), n, DISC_ROM)
            self.refresh()
            return
        at7   = [n for n in sorted(self.row) if self.slot_rom.get(n) == DISC_ROM]
        empty = [n for n in sorted(self.row) if self.shown.get(n) == EMPTY]
        quiet = [n for n in sorted(self.row) if self.slot_rom.get(n) is None]
        #  An empty slot first, so the disc ROM it displaces stays resident
        #  (silenced) and switching back later is only a renumbering. The slot
        #  at 7 -- replacing its ROM, after asking -- only when none is empty.
        target = (empty or at7 or quiet or [None])[0]
        if target is None:
            self.say(f'no slot for {pick}: every slot answers to a ROM number. '
                     f'Set one to empty first.')
            return self.show_disc_rom()
        if target not in empty and not messagebox.askyesno(
                'Replace a ROM?', f'Slot {target} holds '
                f'{self.shown.get(target) or "a ROM"}. Put {pick} there instead?'):
            return self.show_disc_rom()
        self.fetching(self.paths[pick])
        try:
            data = read_rom(self.paths[pick])
        except (OSError, KeyError, zipfile.BadZipFile) as e:
            self.say(f'!! {e}')
            return self.show_disc_rom()
        self.silence_disc_roms(keep=target)
        self.row[target]['box'].set(pick)
        self.start(target, data, DISC_ROM, pick, self.paths[pick])

    # ---- what came back --------------------------------------------------
    def propose(self, slot, taken):
        """The first number nobody else holds, preferring the ones no CPC ROM
        of its own wants."""
        for n in PROPOSE:
            if n not in taken:
                return n
        for n in range(16):
            if n not in taken:
                return n
        return slot + 1                     # eight slots, sixteen numbers

    def offer(self, slot):
        """What that slot's ROM pulldown may show: every number no OTHER slot
        holds. Its own stays, so re-reading the card never empties its box."""
        taken = {v for k, v in self.want.items() if k != slot and v is not None}
        mine  = self.want.get(slot)
        if self.shown.get(slot) in DISC_ROMS:
            return [str(DISC_ROM)]           # a disc ROM answers to 7, only
        return [str(n) for n in range(16)
                if (n not in taken and n != DISC_ROM) or n == mine]

    def mine(self, slot, r):
        """True if the file this session loaded into that slot is still what
        the slot reports. Same test the built-ins get -- the header bytes and
        the name-table address -- so naming it is a measurement, not a memory:
        if the slot was written by uprom.py behind our back, or the file on
        disk has changed since, the fingerprints differ and the claim is
        dropped rather than made wrongly."""
        path = self.path.get(slot)
        return bool(path) and self.shown.get(slot) == FILE and self.matches(path, r)

    def identify(self, slot, r, empty, known):
        """What is in a slot: the pulldown value, the words for the row, and
        the image on disk if we know which one it is.

        Four ways of knowing, strongest first. The built-ins are matched by
        fingerprint. This session's own uploads are remembered and re-checked.
        The database names an image stored under that fingerprint in an
        earlier run. And if several different files answer to one fingerprint
        -- six bytes is not much -- it says so and names none, because a
        wrong name here would be re-sent under a new ROM number."""
        if empty:
            return EMPTY, 'empty', None
        if known:
            return known, self.notes[known], self.paths[known]
        if self.mine(slot, r):
            return FILE, os.path.basename(self.path[slot]), self.path[slot]

        key = '%s|%s' % (r['header'], r['table'])
        cands = [p for p in self.db.get(key, [])
                 if os.path.isfile(p) and self.matches(p, r)]
        if len(cands) == 1:
            return FILE, os.path.basename(cands[0]) + '  (from an earlier run)', cands[0]
        if len(cands) > 1:
            names = ' or '.join(os.path.basename(c) for c in cands[:3])
            return '', f'{names} \u2014 same header, so which one is unknown', None
        return '', 'an image this tool does not recognise', None

    @staticmethod
    def matches(path, r):
        try:
            return rom_fingerprint(path) == (r['header'], r['table'])
        except (OSError, KeyError, zipfile.BadZipFile):
            return False

    def show_slots(self, rows):
        """Set each row from the card: which image, which number, and what the
        number pulldown may offer. Armed slots are read first, so the numbers
        they hold are already taken when the silent ones get a proposal --
        which is what keeps the four proposals distinct."""
        marks = {}
        for k, _, full in self.have:
            try:
                marks[rom_fingerprint(full)] = k
            except (OSError, KeyError, zipfile.BadZipFile):
                pass

        by_slot = {r['slot']: r for r in rows if r['slot'] in self.row}
        self.want = {}
        taken = {r['rom'] for r in by_slot.values() if r['rom'] is not None}

        for n in sorted(by_slot):                 # armed slots keep theirs
            if by_slot[n]['rom'] is not None:
                self.want[n] = by_slot[n]['rom']
        for n in sorted(by_slot):                 # then the silent ones
            if by_slot[n]['rom'] is None:
                p = self.propose(n, taken)
                self.want[n] = p
                taken.add(p)

        for n in sorted(by_slot):
            r = by_slot[n]
            self.slot_rom[n] = r['rom']
            silent = r['rom'] is None
            empty  = r['header'].startswith('ff ff ff ff')
            known  = marks.get((r['header'], r['table']))
            pick, note, path = self.identify(n, r, empty, known)
            self.shown[n] = pick
            self.row[n]['box'].set(pick)
            #  A path is kept only while we know WHICH image is in there: one
            #  we cannot reproduce cannot be re-sent under a new number, so
            #  its ROM box stays disabled rather than lying about what it can
            #  do.
            self.path[n] = path
            self.row[n]['num']['values'] = self.offer(n)
            self.row[n]['num'].set(str(self.want[n]))
            self.row[n]['num'].config(
                state='disabled' if self.num_locked(n) else 'readonly')
            why = None if pick in DISC_ROMS else RESERVED.get(self.want[n])
            self.row[n]['what'].config(
                text=(f'{note} \u2014 silent, would be stored as ROM '
                      f'{self.want[n]}' if silent else
                      f'{note} \u2014 answers to ROM {r["rom"]}')
                     + (f'  ({why} wants {self.want[n]})' if why else ''),
                foreground='#666' if silent else 'black')
        self.show_disc_rom()

    def pump(self):
        try:
            while True:
                kind, payload = self.card.out.get_nowait()
                if kind == 'slots':
                    rows, sel, _ = payload
                    self.rows_seen = rows
                    self.show_slots(rows)
                    if sel:
                        self.say(f'ROM numbers the CPC has asked for: {sel}')
                elif kind == 'progress':
                    self.bar['value'] = payload
                elif kind == 'note':
                    self.say(payload)
                elif kind == 'done':
                    self.bar['value'] = 1.0
                    self.say(payload.strip())
                    self.lock(False)
                    self.refresh()
                elif kind == 'error':
                    self.say(f'!! {payload}')
                    self.lock(False)
                    for h in self.others:
                        h(kind, payload)
                else:
                    for h in self.others:
                        h(kind, payload)
        except queue.Empty:
            pass
        try:
            self.after(80, self.pump)
        except tk.TclError:
            pass            # the window has gone; nothing left to pump into


class DiscPanel(ttk.Frame):
    """The card's 54 flash discs, one pulldown each -- the ROM tab's way of
    working, for .dsk images.

    A slot's pulldown comes up showing what is in it, and setting it to
    something else puts that something else there: one of the images found
    on this machine, any `.dsk` with `file...`, `the drive's disc` to save
    what the CPC has been writing to, or `empty` to erase it. Anything that
    would destroy a disc asks first, because a flash disc may hold the only
    copy of something saved on the CPC.

    What a slot holds is identified by its length and byte sum, which the
    card keeps in the slot's header -- so a slot is named by the file it
    matches, or by its label if it matches none (a disc saved from the drive
    has been changed since it was any file).

    The drive line above the slots says which disc the CPC is using; its
    pulldown puts another one in, and a disc that has changed is written
    back to its slot first, as |LOADFLASHDISC does."""

    def __init__(self, master, card, port_box):
        super().__init__(master, padding=10)
        self.card, self.port = card, port_box
        self.busy  = False
        self.state = None
        self.shown = {}
        self.images  = find_discs()
        self.by_name = {d['name']: d for d in self.images}
        self.by_mark = {}
        for d in self.images:
            self.by_mark.setdefault((d['len'], d['sum']), d)
        #  The actions first, then the images: with every .dsk under
        #  ~/Downloads there are hundreds, and file... at the bottom of
        #  them was a long scroll for the commonest pick (Mike, 2026-11-06).
        self.values = [EMPTY, FILE, DRIVE, TO_PC] + [d['name'] for d in self.images]
        self.columnconfigure(0, weight=1)
        self.rowconfigure(1, weight=1)

        drv = ttk.LabelFrame(self, text='The drive', padding=8)
        drv.grid(row=0, column=0, sticky='ew')
        drv.columnconfigure(1, weight=1)
        self.drive_txt = ttk.Label(drv, text='reading the card\u2026')
        self.drive_txt.grid(row=0, column=0, columnspan=4, sticky='w')
        ttk.Label(drv, text='Put in the drive:').grid(row=1, column=0, sticky='w', pady=(6, 0))
        self.drive_box = ttk.Combobox(drv, state='readonly', width=40)
        self.drive_box.grid(row=1, column=1, sticky='w', padx=6, pady=(6, 0))
        self.drive_box.bind('<<ComboboxSelected>>', lambda e: self.insert())
        self.save_btn = ttk.Button(drv, text='Save it back to its slot',
                                   command=self.save_back)
        self.save_btn.grid(row=1, column=2, padx=6, pady=(6, 0))
        self.only_btn = ttk.Button(drv, text='A .dsk into the drive only\u2026',
                                   command=self.drive_only)
        self.only_btn.grid(row=1, column=3, pady=(6, 0))
        self.topc_btn = ttk.Button(drv, text='Save the drive\u2019s disc to the PC\u2026',
                                   command=lambda: self.to_pc(0))
        self.topc_btn.grid(row=2, column=2, columnspan=2, sticky='e', pady=(6, 0))

        lf = ttk.LabelFrame(self, text='Flash discs \u2014 54 slots of 256 KB', padding=4)
        lf.grid(row=1, column=0, sticky='nsew', pady=(10, 0))
        lf.columnconfigure(0, weight=1)
        lf.rowconfigure(0, weight=1)
        self.canvas = tk.Canvas(lf, height=360, highlightthickness=0)
        sb = ttk.Scrollbar(lf, orient='vertical', command=self.canvas.yview)
        self.canvas.configure(yscrollcommand=sb.set)
        self.canvas.grid(row=0, column=0, sticky='nsew')
        sb.grid(row=0, column=1, sticky='ns')
        inner = ttk.Frame(self.canvas)
        self.canvas.create_window((0, 0), window=inner, anchor='nw')
        inner.bind('<Configure>', lambda e: self.canvas.configure(
            scrollregion=self.canvas.bbox('all')))
        #  The wheel scrolls the list while the pointer is over it -- and only
        #  then, so it does not fight the pulldowns' own wheel handling.
        self.canvas.bind('<Enter>', lambda e: self.wheel(True))
        self.canvas.bind('<Leave>', lambda e: self.wheel(False))

        self.rows = {}
        for n in range(1, dskloader.SLOTS + 1):
            name = ttk.Label(inner, text=f'Disc {n}', width=9,
                             font=('TkDefaultFont', 9, 'bold'))
            name.grid(row=n, column=0, sticky='w', pady=2)
            box = ttk.Combobox(inner, values=self.values, width=34,
                               state='readonly', height=20)
            box.grid(row=n, column=1, padx=8)
            box.bind('<<ComboboxSelected>>', lambda e, k=n: self.changed(k))
            what = ttk.Label(inner, text='', foreground='#666')
            what.grid(row=n, column=2, sticky='w')
            self.rows[n] = {'name': name, 'box': box, 'what': what}

        prog = ttk.Frame(self)
        prog.grid(row=2, column=0, sticky='ew', pady=10)
        prog.columnconfigure(0, weight=1)
        self.bar = ttk.Progressbar(prog, mode='determinate', maximum=1.0)
        self.bar.grid(row=0, column=0, sticky='ew')
        #  Stops a stream (nothing is stored: the card drops a stream that
        #  stops) or the wait for a job (the card still finishes it).
        self.cancellable = False
        self.cancel_btn = ttk.Button(prog, text='Cancel', state='disabled',
                                     command=self.cancel)
        self.cancel_btn.grid(row=0, column=1, padx=(8, 0))
        self.log = tk.Text(self, height=7, wrap='word', font=('monospace', 9))
        self.log.grid(row=3, column=0, sticky='ew')
        self.say('Set a disc\'s pulldown and it is stored there, there and then:\n'
                 '  one of the %d .dsk images found here, or file\u2026 for any other\n'
                 '  %s   saves what the CPC has been writing to\n'
                 '  empty   erases the slot (it asks first)\n'
                 '  save to the PC\u2026   copies that disc back into a file\n'
                 'The CPC can stay on. The card writes flash only while the CPC is not\n'
                 'running code from one of its ROMs, so a store may wait for that.'
                 % (len(self.images), DRIVE))
        self.after(400, self.refresh)

    # ---- helpers ---------------------------------------------------------
    def say(self, t):
        self.log.insert('end', t if t.endswith('\n') else t + '\n')
        self.log.see('end')

    def wheel(self, on):
        if on:
            self.canvas.bind_all('<Button-4>', lambda e: self.canvas.yview_scroll(-3, 'units'))
            self.canvas.bind_all('<Button-5>', lambda e: self.canvas.yview_scroll(3, 'units'))
            self.canvas.bind_all('<MouseWheel>', lambda e: self.canvas.yview_scroll(
                -1 if e.delta > 0 else 1, 'units'))
        else:
            for ev in ('<Button-4>', '<Button-5>', '<MouseWheel>'):
                self.canvas.unbind_all(ev)

    def refresh(self):
        self.card.submit(Card.read_discs, self.port.get())

    def lock(self, on):
        self.busy = on
        st = 'disabled' if on else 'readonly'
        for n, r in self.rows.items():
            r['box'].config(state='disabled' if (on or self.covered(n)) else 'readonly')
        self.drive_box.config(state=st)
        self.save_btn.config(state='disabled' if (on or not self.home()) else 'normal')
        self.only_btn.config(state='disabled' if on else 'normal')
        self.topc_btn.config(state='disabled' if on else 'normal')
        self.cancel_btn.config(state='normal' if (on and self.cancellable) else 'disabled')

    def cancel(self):
        self.card.cancel.set()
        self.cancel_btn.config(state='disabled')
        self.say('  cancelling\u2026')

    def slots(self):
        return {s['slot']: s for s in (self.state or {}).get('slots', [])}

    def covered(self, n):
        """The slot inside a bigger disc that starts before it, or 0."""
        for k, s in self.slots().items():
            if k < n < k + s['span']:
                return k
        return 0

    def home(self):
        return (self.state or {}).get('drive', 0)

    def describe(self, s):
        """(what the pulldown shows, what the row says) for a used slot.
        Named by the file it matches if it matches one; otherwise by the
        label the card keeps for it, which is what it was called when it
        went in -- the file name, or what it was saved from."""
        d = self.by_mark.get((s['len'], s['sum']))
        size = '%d KB' % ((s['len'] + 1023) // 1024)
        span = ', %d slots' % s['span'] if s['span'] > 1 else ''
        if d:
            return d['name'], f'{size}{span}'
        return (s['label'] or f'disc {s["slot"]}',
                f'{size}{span} \u2014 changed since it was a file here, or never was one')

    def revert(self, n):
        self.rows[n]['box'].set(self.shown.get(n, ''))

    # ---- showing the card ------------------------------------------------
    def show(self, r):
        self.state = r
        used = self.slots()
        drive = r['drive']
        if r['empty']:
            txt = 'In the drive: nothing'
        elif drive:
            s = used.get(drive)
            what = self.describe(s)[0] if s else ''
            txt = f'In the drive: flash disc {drive}' + (f' \u2014 {what}' if what else '')
            if r['changed']:
                txt += ' \u2014 CHANGED, not saved back yet'
        else:
            txt = 'In the drive: a disc from the PC, in no slot'
            if r['changed']:
                txt += ' \u2014 written to since; save it into a slot to keep it'
        if r['job'] not in ('idle', '?'):
            txt += f'   [card busy: {r["job"]}]'
        self.drive_txt.config(text=txt)

        choices = []
        for k in sorted(used):
            name, note = self.describe(used[k])
            choices.append(f'{k}: {name}')
        self.drive_box['values'] = choices
        self.drive_box.set(next((c for c in choices if c.startswith(f'{drive}:')), ''))

        for n, row in self.rows.items():
            k = self.covered(n)
            row['name'].config(text=f'Disc {n}' + ('  \u25c0' if n == drive else ''))
            if n in used:
                name, note = self.describe(used[n])
                self.shown[n] = name
                row['box'].set(name)
                row['what'].config(text=note + ('   \u2190 in the drive' if n == drive else ''),
                                   foreground='black')
            elif k:
                self.shown[n] = ''
                row['box'].set('')
                row['what'].config(text=f'part of disc {k}', foreground='#666')
            else:
                self.shown[n] = EMPTY
                row['box'].set(EMPTY)
                row['what'].config(text='free', foreground='#999')
        self.lock(self.busy)

    def handle(self, kind, payload):
        if kind == 'discs':
            self.show(payload)
        elif kind == 'dprogress':
            self.bar['value'] = payload
        elif kind == 'dphase':
            self.say('  ' + payload + '\u2026')
        elif kind == 'djob':
            r = payload
            if r['job'] == 'saving' and r['job_total']:
                base = 0.5 if self.bar['value'] >= 0.5 else 0.0
                self.bar['value'] = base + (1.0 - base) * r['job_done'] / r['job_total']
            #  A job that is not moving says why, once: the gate line names
            #  the condition the card is waiting on.
            key = (r['job'], r['job_done'])
            if key == getattr(self, '_last_key', None):
                self._stuck = getattr(self, '_stuck', 0) + 1
                if self._stuck == 10 and r['gate']:
                    self.say('  waiting \u2014 ' + r['gate'])
            else:
                self._last_key, self._stuck = key, 0
        elif kind == 'ddone':
            self.bar['value'] = 1.0
            self.say(payload)
            self.lock(False)
            self.refresh()
        elif kind == 'error':
            #  Said here too: the ROM tab's log is not where anybody looking
            #  at a disc job is looking, and without it the tab just stopped
            #  at "... bytes..." -- which read as a hang.
            if self.busy:
                self.say('!! ' + str(payload))
            self.lock(False)

    # ---- the actions -----------------------------------------------------
    def confirm(self, n, doing):
        """Ask before anything that would destroy the disc in slot n."""
        s = self.slots().get(n)
        if not s:
            return True
        name = self.describe(s)[0]
        return messagebox.askyesno(
            'Replace a flash disc?',
            f'Flash disc {n} holds {name}.\n\n{doing}, and what is on it now '
            f'is gone -- including anything the CPC saved to it.\n\nGo ahead?')

    def changed(self, n):
        pick = self.rows[n]['box'].get()
        if self.busy:
            return self.revert(n)
        if pick == self.shown.get(n):
            return
        port = self.port.get()

        if pick == TO_PC:
            self.revert(n)                  # an action, not something to show
            if n not in self.slots():
                self.say(f'flash disc {n} is empty -- nothing to save')
                return
            return self.to_pc(n)

        if pick == EMPTY:
            if n not in self.slots() or not self.confirm(n, 'It will be erased'):
                return self.revert(n)
            self.go(f'erasing flash disc {n}')
            self.card.submit(Card.disc_cmd, port, b'LX', n, f'flash disc {n} erased')
            return

        if pick == DRIVE:
            if (self.state or {}).get('empty', True):
                self.say('the drive is empty -- nothing to save')
                return self.revert(n)
            if n != self.home() and not self.confirm(n, 'The drive\u2019s disc goes in its place'):
                return self.revert(n)
            self.go(f'saving the drive into flash disc {n}')
            self.card.submit(Card.disc_cmd, port, b'LW', n, f'the drive saved into flash disc {n}')
            return

        if pick == FILE:
            path = filedialog.askopenfilename(
                title=f'A .dsk image for flash disc {n}',
                filetypes=[('CPC disc images', '*.dsk *.DSK'), ('All files', '*')])
            if not path:
                return self.revert(n)
        else:
            path = self.by_name[pick]['path']
        try:
            if fetch.is_remote(path):
                self.say(f'downloading {pick.split("  (")[0]} from GitHub\u2026')
                self.update_idletasks()
                path = fetch.resolve(path)
            data = open(path, 'rb').read()
        except OSError as e:
            self.say(f'!! {e}')
            return self.revert(n)
        ok, why = dskloader.check_image(data)
        if not ok:
            self.say(f'{os.path.basename(path)}: {why} -- not sending it')
            return self.revert(n)
        if not self.confirm(n, f'{os.path.basename(path)} goes in its place'):
            return self.revert(n)
        if pick == FILE:
            known_discs_add(path)
        self.go(f'{os.path.basename(path)} \u2192 flash disc {n}, {len(data)} bytes')
        self.card.submit(Card.store_disc, port, n, data, os.path.basename(path))

    def insert(self):
        pick = self.drive_box.get()
        if self.busy or not pick:
            return
        n = int(pick.split(':')[0])
        r = self.state or {}
        if n == r.get('drive'):
            return
        if r.get('changed') and not r.get('drive') and not messagebox.askyesno(
                'Lose the changes?',
                'The disc in the drive came from the PC and is in no slot, and the '
                'CPC has written to it. Putting another disc in loses that.\n\n'
                'Go ahead?'):
            self.drive_box.set('')
            return
        self.go(f'putting flash disc {n} in the drive')
        self.card.submit(Card.disc_cmd, self.port.get(), b'LG', n,
                         f'flash disc {n} in the drive')

    def save_back(self):
        if self.busy or not self.home():
            return
        self.go(f'saving the drive back into flash disc {self.home()}')
        self.card.submit(Card.disc_cmd, self.port.get(), b'LW', 0, 'saved back')

    def drive_only(self):
        if self.busy:
            return
        path = filedialog.askopenfilename(
            title='A .dsk straight into the drive (in no slot)',
            filetypes=[('CPC disc images', '*.dsk *.DSK'), ('All files', '*')])
        if not path:
            return
        data = open(path, 'rb').read()
        ok, why = dskloader.check_image(data)
        if not ok:
            self.say(f'{os.path.basename(path)}: {why}')
            return
        self.go(f'{os.path.basename(path)} \u2192 the drive only')
        self.card.submit(Card.drive_disc, self.port.get(), data)

    def to_pc(self, n):
        """Flash disc n, or 0 for the drive's working copy, into a file."""
        if self.busy:
            return
        r = self.state or {}
        if n == 0 and r.get('empty', True):
            self.say('the drive is empty -- nothing to save')
            return
        s = self.slots().get(n if n else r.get('drive', 0))
        base = (self.describe(s)[0] if s else ('drive' if n == 0 else f'flashdisc-{n}'))
        base = re.sub(r'[^\w.+-]+', '_', base).strip('_') or 'disc'
        if not base.lower().endswith('.dsk'):
            base += '.dsk'
        path = filedialog.asksaveasfilename(
            title="The drive's disc, to a file" if n == 0 else f'Flash disc {n}, to a file',
            initialfile=base, defaultextension='.dsk',
            filetypes=[('CPC disc images', '*.dsk *.DSK'), ('All files', '*')])
        if not path:
            return
        #  Not cancellable: the card prints the disc a line per pass and
        #  would go on printing it into whatever was asked next.
        self.go(("the drive's disc" if n == 0 else f'flash disc {n}') + f' \u2192 {path}',
                cancellable=False)
        self.card.submit(Card.download_disc, self.port.get(), n, path)

    def go(self, what, cancellable=True):
        self.say(what + '\u2026')
        self.bar['value'] = 0
        self.card.cancel.clear()
        self.cancellable = cancellable
        self.lock(True)


#  ---- drum kits -------------------------------------------------------------
#
#  Folders offered by name, like the disc built-ins: paths only, and an entry
#  whose folder is not there is left out. The rate goes with the folder.
KIT_BUILTINS = [
    ('Boss DR-660, 16 kHz — what SEQ and DRUMMER expect',
     '../LambdaSpeak3/cpc/samples/lambdadrum boss dr660/16khz for cpc', 16000),
    ('Boss DR-660, 11 kHz',
     '../LambdaSpeak3/cpc/samples/lambdadrum boss dr660/11khz for cpc', 11025),
]
FOLDER = 'folder…'
#  What else lives in the store, as the demo disc puts it there, so a kit
#  that reaches it can say so before it is sent.
OTHER_SAMPLES = [('PIANO.BAS’s piano', 140, 171),
                 ('GHOST.BAS’s Ghostbusters sample', 180, 247)]


class KitPanel(ttk.Frame):
    """A folder of samples into the card's sample store, as a LambdaDrum kit.

    Pick a folder and the panel lays the kit out exactly as it will land --
    voice by voice, start page and length -- before anything is sent, because
    the programs that play a kit by page number only work with the layout
    they were written for. Upload replaces the store from page 1 up and the
    whole sample table."""

    def __init__(self, master, card, port_box):
        super().__init__(master, padding=10)
        self.card, self.port = card, port_box
        self.busy, self.kit = False, None
        self.columnconfigure(0, weight=1)
        self.rowconfigure(1, weight=1)

        top = ttk.LabelFrame(self, text='Samples', padding=8)
        top.grid(row=0, column=0, sticky='ew')
        top.columnconfigure(1, weight=1)
        ttk.Label(top, text='Folder:').grid(row=0, column=0, sticky='w')
        self.known = []
        for n, p, r in KIT_BUILTINS:
            d = fetch.dir_path(p)          # beside us, or fetched before
            if d:
                self.known.append((n, d, r))
            elif fetch.known_dir(p):       # or fetched when it is picked
                self.known.append((n + '  (downloads on first use)',
                                   fetch.PREFIX + p, r))
        self.folder = None
        self.folder_box = ttk.Combobox(top, state='readonly', width=56,
                                       values=[n for n, _, _ in self.known] + [FOLDER])
        self.folder_box.grid(row=0, column=1, columnspan=5, sticky='w', padx=6)
        self.folder_box.bind('<<ComboboxSelected>>', lambda e: self.pick())

        ttk.Label(top, text='Rate (Hz):').grid(row=1, column=0, sticky='w', pady=(6, 0))
        self.rate = ttk.Combobox(top, width=7, values=['16000', '11025', '8000', '22050'])
        self.rate.set('16000')
        self.rate.grid(row=1, column=1, sticky='w', padx=6, pady=(6, 0))
        self.rate.bind('<<ComboboxSelected>>', lambda e: self.lay_out())
        self.rate.bind('<Return>', lambda e: self.lay_out())
        ttk.Label(top, text='Root note:').grid(row=1, column=2, sticky='e', pady=(6, 0))
        self.root_note = ttk.Spinbox(top, from_=0, to=127, width=5, command=self.lay_out)
        self.root_note.set(60)
        self.root_note.grid(row=1, column=3, sticky='w', padx=6, pady=(6, 0))
        self.trim = tk.BooleanVar(value=True)
        ttk.Checkbutton(top, text='trim trailing silence', variable=self.trim,
                        command=self.lay_out).grid(row=1, column=4, sticky='w', pady=(6, 0))

        mid = ttk.LabelFrame(self, text='How it will sit in the store', padding=4)
        mid.grid(row=1, column=0, sticky='nsew', pady=(10, 0))
        mid.columnconfigure(0, weight=1)
        mid.rowconfigure(0, weight=1)
        cols = ('voice', 'start', 'pages', 'ms')
        self.tree = ttk.Treeview(mid, columns=cols, show='headings', height=13)
        for c, w in zip(cols, (120, 90, 90, 90)):
            self.tree.heading(c, text={'voice': 'voice', 'start': 'start page',
                                       'pages': 'pages', 'ms': 'ms'}[c])
            self.tree.column(c, width=w, anchor='w' if c == 'voice' else 'e')
        self.tree.grid(row=0, column=0, sticky='nsew')
        self.sum = ttk.Label(mid, text='', wraplength=680, justify='left')
        self.sum.grid(row=1, column=0, sticky='w', pady=(6, 0))

        act = ttk.Frame(self)
        act.grid(row=2, column=0, sticky='ew', pady=(10, 0))
        act.columnconfigure(1, weight=1)
        self.send_btn = ttk.Button(act, text='Upload to the card', command=self.send,
                                   state='disabled')
        self.send_btn.grid(row=0, column=0)
        self.bar = ttk.Progressbar(act, mode='determinate', maximum=1.0)
        self.bar.grid(row=0, column=1, sticky='ew', padx=(10, 0))

        self.log = tk.Text(self, height=8, wrap='word', font=('monospace', 9))
        self.log.grid(row=3, column=0, sticky='ew', pady=(10, 0))
        self.say('Choose a folder of samples: headerless unsigned 8-bit PCM, 127 is\n'
                 'silence -- which is what the DR-660 files are, despite .wav -- or real\n'
                 'WAVs of the same. The table shows where each voice will land.\n'
                 'Uploading replaces the store from page 1 up and the whole sample table.\n'
                 'SWITCH THE CPC OFF FIRST: receiving a kit stops the card serving the\n'
                 'bus. The upload checks, and will not send while the CPC is running.')
        if self.known:
            self.folder_box.set(self.known[0][0])
            self.pick()

    def say(self, t):
        self.log.insert('end', t if t.endswith('\n') else t + '\n')
        self.log.see('end')

    def lock(self, on):
        self.busy = on
        self.folder_box.config(state='disabled' if on else 'readonly')
        self.send_btn.config(state='disabled' if (on or not self.kit) else 'normal')

    def pick(self):
        name = self.folder_box.get()
        if name == FOLDER:
            path = filedialog.askdirectory(title='A folder of drum samples')
            if not path:
                self.folder_box.set(next((n for n, p, _ in self.known
                                          if p == self.folder), ''))
                return
            self.folder = path
            self.folder_box.set(path)
        else:
            hit = next(((p, r) for n, p, r in self.known if n == name), None)
            if not hit:
                return
            if fetch.is_remote(hit[0]):
                self.say('downloading the kit from GitHub\u2026')
                self.update_idletasks()
                try:
                    hit = (fetch.get_dir(hit[0][len(fetch.PREFIX):]), hit[1])
                except OSError as e:
                    self.say(f'!! {e}')
                    self.folder_box.set('')
                    return
            self.folder = hit[0]
            self.rate.set(str(hit[1]))
        self.lay_out()

    def numbers(self):
        try:
            rate, root = int(self.rate.get()), int(self.root_note.get())
        except ValueError:
            return None
        if not (2000 <= rate <= 65535 and 0 <= root <= 127):
            return None
        return rate, root

    def lay_out(self):
        self.tree.delete(*self.tree.get_children())
        self.kit = None
        nums = self.numbers()
        if not self.folder or not nums:
            self.sum.config(text='a rate of 2000-65535 Hz and a root note of 0-127, please'
                            if self.folder else '')
            return self.lock(self.busy)
        rate, _ = nums
        try:
            kit = kitloader.build(self.folder, rate, no_trim=not self.trim.get())
        except (ValueError, OSError) as e:
            self.sum.config(text=str(e), foreground='#b00')
            return self.lock(self.busy)
        for i, (n, st, pg, d) in enumerate(kit):
            self.tree.insert('', 'end', values=(n, st, pg, len(d) * 1000 // rate))
        used = kitloader.pages_used(kit)
        note = f'{used} of {kitloader.PAGES - 1} pages, {kitloader.PAGES - 1 - used} spare'
        over = [w for w, a, b in OTHER_SAMPLES if used >= a]
        if over:
            note += ' — reaches ' + ' and '.join(over) + '; their programs put them back'
        self.sum.config(text=note, foreground='black')
        self.kit = kit
        self.lock(self.busy)

    def send(self):
        nums = self.numbers()
        if self.busy or not self.kit or not nums:
            return
        used = kitloader.pages_used(self.kit)
        if not messagebox.askyesno(
                'Replace the drum kit?',
                f'{len(self.kit)} voices into pages 1 to {used} of the sample store, '
                f'and a new sample table.\n\nWhatever is in those pages now is '
                f'gone. Is the CPC switched off?'):
            return
        self.say(f'{os.path.basename(self.folder)}: {len(self.kit)} voices, {used} pages\u2026')
        self.bar['value'] = 0
        self.lock(True)
        self.card.submit(Card.send_kit, self.port.get(), self.kit, *nums)

    def handle(self, kind, payload):
        if kind == 'kprogress':
            self.bar['value'] = payload
        elif kind == 'kphase':
            self.say('  ' + payload + '\u2026')
        elif kind == 'kline':
            self.say('  ' + payload)
        elif kind == 'kdone':
            self.say(payload)
            self.lock(False)
        elif kind == 'error':
            self.lock(False)


def main():
    root = tk.Tk()
    root.title('LambdaSpeak AI \u2014 ROMs and discs')
    root.columnconfigure(0, weight=1)
    root.rowconfigure(1, weight=1)
    card = Card()
    want = sys.argv[1] if len(sys.argv) > 1 else ports()[0]

    #  One port for both tabs: they talk to the same card, through the same
    #  worker thread, so a ROM upload and a disc store can never interleave.
    top = ttk.Frame(root, padding=(10, 10, 10, 0))
    top.grid(row=0, column=0, sticky='ew')
    ttk.Label(top, text='Port').pack(side='left')
    port_box = ttk.Combobox(top, values=ports(), width=18)
    port_box.set(want if want in ports() else ports()[0])
    port_box.pack(side='left', padx=6)

    def rescan():
        found = ports()
        port_box['values'] = found
        if port_box.get() not in found and found:
            port_box.set(found[0])
        #  And read the card again. The CPC changes things behind our back --
        #  |LOADFLASHDISC puts another disc in the drive -- and nothing tells
        #  us, so without this the drive line showed whatever was in it when
        #  the tool last looked (Mike, 2026-11-06: "disc 29" while CP/M ran).
        roms.refresh()
        discs.refresh()
    ttk.Button(top, text='Rescan', command=rescan).pack(side='left')

    nb = ttk.Notebook(root)
    nb.grid(row=1, column=0, sticky='nsew', padx=10, pady=10)
    roms = App(nb, card, port_box)
    discs = DiscPanel(nb, card, port_box)
    kits = KitPanel(nb, card, port_box)
    roms.others.append(discs.handle)
    roms.others.append(kits.handle)
    nb.add(roms, text='ROM slots')
    nb.add(discs, text='Flash discs')
    nb.add(kits, text='Drum kit')
    #  Opening the disc tab is when the drive line gets looked at, so read
    #  it then. Not on a timer: LL is a few KB of console output, and there
    #  is no reason to have the card printing it while a game loads.
    nb.bind('<<NotebookTabChanged>>',
            lambda e: discs.refresh() if nb.select() == str(discs) else None)
    root.mainloop()


if __name__ == '__main__':
    main()
