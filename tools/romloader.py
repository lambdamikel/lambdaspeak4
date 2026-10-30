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

Pick one image, then press Upload on the slot it should go into. There is no
ROM-number field: a slot keeps the number it already answers to, and a silent
slot takes its own number plus one. Both are shown on the slot's row, because
the old box moved a working ROM from 1 to 6 without being asked to.

The images that live in the sibling repos are offered directly, so the usual
job -- put the vector head back -- is two clicks and no file dialog.

    python3 tools/romloader.py [port]
"""
import os, sys, re, json, time, threading, queue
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
]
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
    """The first of a built-in's candidate paths that is actually there."""
    for c in cands:
        full = c if os.path.isabs(c) else os.path.normpath(os.path.join(ROOT, c))
        if os.path.isfile(full):
            return full
    return None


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
        threading.Thread(target=self._run, daemon=True).start()

    def submit(self, fn, *a):
        self.jobs.put((fn, a))

    def _say(self, kind, payload):
        self.out.put((kind, payload))

    def _open(self, name):
        if self.port and self.port.port == name and self.port.is_open:
            return self.port
        if self.port:
            try: self.port.close()
            except Exception: pass
        self.port = serial.Serial(name, 115200, timeout=0.3)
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

    def __init__(self, master, card, port):
        super().__init__(master, padding=10)
        self.card     = card
        self.slot_rom = {}                 # slot -> ROM number, or None
        self.row      = {}                 # slot -> widgets
        self.shown    = {}                 # slot -> what its pulldown shows
        self.path     = {}                 # slot -> the image believed to be in it
        self.want     = {}                 # slot -> the number it holds or would
        self.db       = known_load()       # fingerprint -> files seen before
        self.busy     = False
        self.grid(sticky='nsew')
        master.columnconfigure(0, weight=1); master.rowconfigure(0, weight=1)
        self.columnconfigure(0, weight=1)

        #  Only the images that are actually there. A pulldown entry that
        #  cannot load is worse than a missing one, because changing to it is
        #  what triggers the load.
        self.have = [(k, note, builtin_path(c)) for k, note, c in BUILTINS
                     if builtin_path(c)]
        self.notes = {k: note for k, note, _ in self.have}
        self.paths = {k: full for k, _, full in self.have}
        self.values = [EMPTY] + [k for k, _, _ in self.have] + [FILE]

        bar = ttk.Frame(self); bar.grid(row=0, column=0, sticky='ew', pady=(0, 10))
        ttk.Label(bar, text='Port').pack(side='left')
        self.port = ttk.Combobox(bar, values=ports(), width=18)
        self.port.set(port if port in ports() else ports()[0])
        self.port.pack(side='left', padx=6)
        ttk.Button(bar, text='Rescan', command=self.rescan).pack(side='left')
        ttk.Button(bar, text='Read card', command=self.refresh).pack(side='left', padx=6)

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
                 '   the images in the sibling repos\n'
                 '  ' + FILE + '    any 16 KB CPC ROM on disk\n'
                 'Reset the CPC afterwards: it reads the ROM list only at boot.\n')
        self.after(80, self.pump)
        self.refresh()

    # ---- helpers ---------------------------------------------------------
    def say(self, t):
        self.log.insert('end', t if t.endswith('\n') else t + '\n')
        self.log.see('end')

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
        return (self.slot_rom.get(slot) is not None
                and not self.path.get(slot))

    def lock(self, on):
        self.busy = on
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

        try:
            data = open(path, 'rb').read()
        except OSError as e:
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
        self.start(slot, data, self.number_for(slot), pick, path)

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
        path = self.path.get(slot)
        if num == self.slot_rom.get(slot):
            return                           # already there; nothing to do
        try:
            data = open(path, 'rb').read()
        except OSError as e:
            self.say(f'!! {e}')
            self.row[slot]['num'].set(str(self.slot_rom.get(slot) or slot + 1))
            return
        names, note = rom_info(data)
        if not names:
            self.say(f'{os.path.basename(path)}: {note} -- not sending it')
            return
        label = self.shown.get(slot, '')
        self.say(f'slot {slot}: moving '
                 f'{os.path.basename(path) if label == FILE else (label or "it")}'
                 f' to ROM {num}')
        self.start(slot, data, num, self.shown.get(slot, os.path.basename(path)), path)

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
        return [str(n) for n in range(16) if n not in taken or n == mine]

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
            return fingerprint(open(path, 'rb').read()) == (r['header'], r['table'])
        except OSError:
            return False

    def show_slots(self, rows):
        """Set each row from the card: which image, which number, and what the
        number pulldown may offer. Armed slots are read first, so the numbers
        they hold are already taken when the silent ones get a proposal --
        which is what keeps the four proposals distinct."""
        marks = {}
        for k, _, full in self.have:
            try:
                marks[fingerprint(open(full, 'rb').read())] = k
            except OSError:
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
            why = RESERVED.get(self.want[n])
            self.row[n]['what'].config(
                text=(f'{note} \u2014 silent, would be stored as ROM '
                      f'{self.want[n]}' if silent else
                      f'{note} \u2014 answers to ROM {r["rom"]}')
                     + (f'  ({why} wants {self.want[n]})' if why else ''),
                foreground='#666' if silent else 'black')

    def pump(self):
        try:
            while True:
                kind, payload = self.card.out.get_nowait()
                if kind == 'slots':
                    rows, sel, _ = payload
                    self.show_slots(rows)
                    if sel:
                        self.say(f'ROM numbers the CPC has asked for: {sel}')
                elif kind == 'progress':
                    self.bar['value'] = payload
                elif kind == 'done':
                    self.bar['value'] = 1.0
                    self.say(payload.strip())
                    self.lock(False)
                    self.refresh()
                elif kind == 'error':
                    self.say(f'!! {payload}')
                    self.lock(False)
        except queue.Empty:
            pass
        try:
            self.after(80, self.pump)
        except tk.TclError:
            pass            # the window has gone; nothing left to pump into


if __name__ == '__main__':
    root = tk.Tk()
    root.title('LambdaSpeak AI \u2014 ROM loader')
    App(root, Card(), sys.argv[1] if len(sys.argv) > 1 else ports()[0])
    root.mainloop()
