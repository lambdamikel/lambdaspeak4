#!/usr/bin/env python3
"""LambdaSpeak AI ROM loader — a front end for the card's USB console.  GPL-3.

The card holds four 16 KB ROM images in its own flash and each slot answers
to one CPC ROM number, so a CPC can carry four expansion ROMs on one board
and they can be swapped without a programmer, a PROM, or opening the case.

It talks to the firmware's console, the same one that answers 'd' and 't':

    n                                 report the slots
    ROM <slot> <number> <16384 bytes> store an image and arm the slot
    ROM <slot> 255      <16384 bytes> store it and arm nothing

A ROM number of 255 is the firmware's "answer to nothing", which is how a
slot is silenced -- and how a card that has hung a CPC is recovered without
touching the hardware.

    python3 tools/romloader.py [port]
"""
import os, sys, re, threading, queue
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

try:
    import serial
    import serial.tools.list_ports as list_ports
except ImportError:
    sys.exit("pyserial is needed:  pip install pyserial")

ROM_SIZE  = 16384
SLOTS     = 4
NONE      = 255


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

    def send_rom(self, name, slot, number, data):
        import time
        s = self._open(name)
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
    def __init__(self, master, card, port):
        super().__init__(master, padding=10)
        self.card, self.rom = card, None
        self.grid(sticky='nsew')
        master.columnconfigure(0, weight=1); master.rowconfigure(0, weight=1)
        self.columnconfigure(0, weight=1)

        bar = ttk.Frame(self); bar.grid(row=0, column=0, sticky='ew', pady=(0, 8))
        ttk.Label(bar, text='Port').pack(side='left')
        self.port = ttk.Combobox(bar, values=ports(), width=18)
        self.port.set(port if port in ports() else ports()[0])
        self.port.pack(side='left', padx=6)
        ttk.Button(bar, text='Rescan', command=self.rescan).pack(side='left')
        ttk.Button(bar, text='Read card', command=self.refresh).pack(side='left', padx=6)

        self.tree = ttk.Treeview(self, columns=('rom', 'header', 'table'),
                                 show='tree headings', height=4,
                                 selectmode='browse')
        self.tree.heading('#0', text='Slot')
        self.tree.heading('rom', text='Answers to ROM')
        self.tree.heading('header', text='Header')
        self.tree.heading('table', text='Name table')
        self.tree.column('#0', width=60, stretch=False)
        self.tree.column('rom', width=130, anchor='center', stretch=False)
        self.tree.column('header', width=130, anchor='center', stretch=False)
        self.tree.column('table', width=100, anchor='center', stretch=False)
        self.tree.grid(row=1, column=0, sticky='ew')

        pick = ttk.LabelFrame(self, text='Image', padding=8)
        pick.grid(row=2, column=0, sticky='ew', pady=10)
        pick.columnconfigure(1, weight=1)
        ttk.Button(pick, text='Choose…', command=self.choose).grid(row=0, column=0)
        self.file = ttk.Label(pick, text='no file chosen', foreground='#666')
        self.file.grid(row=0, column=1, sticky='w', padx=8)
        self.about = ttk.Label(pick, text='', foreground='#444', wraplength=520,
                               justify='left')
        self.about.grid(row=1, column=0, columnspan=2, sticky='w', pady=(6, 0))

        go = ttk.Frame(self); go.grid(row=3, column=0, sticky='ew')
        ttk.Label(go, text='into slot').pack(side='left')
        self.slot = ttk.Combobox(go, values=list(range(SLOTS)), width=4, state='readonly')
        self.slot.set(0); self.slot.pack(side='left', padx=6)
        self.slot.bind('<<ComboboxSelected>>', self.on_slot)
        ttk.Label(go, text='as ROM number').pack(side='left')
        # Default to the slot's current number if it has one, so re-uploading
        # an image does not silently move it somewhere else. That happened:
        # a ROM at 1 came back as 6 because this box was pre-set to 6, and
        # the command that used to work no longer existed.
        self.num = ttk.Spinbox(go, from_=0, to=255, width=5); self.num.set(1)
        self.num.pack(side='left', padx=6)
        self.upload = ttk.Button(go, text='Upload', command=self.send, state='disabled')
        self.upload.pack(side='left', padx=(12, 0))
        ttk.Button(go, text='Silence this slot', command=self.silence).pack(side='left', padx=6)

        self.bar = ttk.Progressbar(self, mode='determinate', maximum=1.0)
        self.bar.grid(row=4, column=0, sticky='ew', pady=(10, 4))
        self.log = tk.Text(self, height=9, wrap='word', font=('monospace', 9))
        self.log.grid(row=5, column=0, sticky='nsew')
        self.rowconfigure(5, weight=1)

        self.say('Read card to see what is in the four slots.\n'
                 'A ROM number of 255 means "answer to nothing" — that is how a\n'
                 'slot is silenced, and how a card that has hung a CPC is recovered.\n')
        self.after(80, self.pump)
        self.refresh()

    def say(self, t):
        self.log.insert('end', t if t.endswith('\n') else t + '\n')
        self.log.see('end')

    def refresh(self):
        self.card.submit(Card.read_slots, self.port.get())

    def rescan(self):
        found = ports()
        self.port['values'] = found
        if self.port.get() not in found and found:
            self.port.set(found[0])
        self.say('ports: ' + ', '.join(port_label(d) for d in found))

    def choose(self):
        p = filedialog.askopenfilename(
            title='CPC ROM image',
            filetypes=[('ROM images', '*.ROM *.rom *.bin'), ('All files', '*')])
        if not p:
            return
        data = open(p, 'rb').read()
        names, note = rom_info(data)
        self.file.config(text=os.path.basename(p), foreground='black')
        self.about.config(text=note, foreground='#444' if names else '#a00')
        if names:
            self.rom = data
            self.upload.config(state='normal')
            self.say(f'{os.path.basename(p)}: {note}')
            if len(names) > 1:
                self.say('  ' + '  '.join('|' + n for n in names[1:12])
                         + ('  …' if len(names) > 12 else ''))
        else:
            self.rom = None
            self.upload.config(state='disabled')
            self.say(f'{os.path.basename(p)}: {note}')

    def on_slot(self, _evt=None):
        """Follow the slot selection: show what that slot already answers
        to, so an upload defaults to leaving it where it is."""
        try:
            row = self.tree.get_children()[int(self.slot.get())]
        except (IndexError, ValueError):
            return
        cur = self.tree.item(row, 'values')[0]
        if isinstance(cur, str) and cur.isdigit():
            self.num.set(cur)

    def send(self, number=None):
        if self.rom is None and number != NONE:
            return
        try:
            num = NONE if number == NONE else int(self.num.get())
        except ValueError:
            messagebox.showerror('ROM number', 'Give a number from 0 to 255.')
            return
        slot = int(self.slot.get())
        data = self.rom if self.rom is not None else bytes(ROM_SIZE)
        what = 'silencing' if num == NONE else f'as ROM {num}'
        self.say(f'slot {slot}: {what}, 16384 bytes…')
        self.bar['value'] = 0
        self.upload.config(state='disabled')
        self.card.submit(Card.send_rom, self.port.get(), slot, num, data)

    def silence(self):
        if self.rom is None:
            if not messagebox.askokcancel(
                    'Silence slot',
                    'No image chosen, so this writes 16 KB of zeros into the slot '
                    'as well as silencing it.\n\nCarry on?'):
                return
        self.send(number=NONE)

    def pump(self):
        try:
            while True:
                kind, payload = self.card.out.get_nowait()
                if kind == 'slots':
                    rows, sel, _ = payload
                    for i in self.tree.get_children():
                        self.tree.delete(i)
                    for r in rows:
                        self.tree.insert('', 'end', text=str(r['slot']),
                                         values=('— silent —' if r['rom'] is None
                                                 else r['rom'],
                                                 r['header'], r['table']))
                    if sel:
                        self.say(f'ROM numbers the CPC has asked for: {sel}')
                elif kind == 'progress':
                    self.bar['value'] = payload
                elif kind == 'done':
                    self.bar['value'] = 1.0
                    self.say(payload.strip())
                    self.upload.config(state='normal' if self.rom else 'disabled')
                    self.refresh()
                elif kind == 'error':
                    self.say(f'!! {payload}')
                    self.upload.config(state='normal' if self.rom else 'disabled')
        except queue.Empty:
            pass
        self.after(80, self.pump)


if __name__ == '__main__':
    root = tk.Tk()
    root.title('LambdaSpeak AI — ROM loader')
    App(root, Card(), sys.argv[1] if len(sys.argv) > 1 else ports()[0])
    root.mainloop()
