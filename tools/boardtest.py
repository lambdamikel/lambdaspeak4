#!/usr/bin/env python3
"""Test a freshly built LambdaSpeak AI card over USB, and keep the result.

  tools/boardtest.py                 the whole test, for the card on USB
  tools/boardtest.py --name "JLC 3"  ...and remember what the card is called
  tools/boardtest.py --smoke         only the bring-up half
  tools/boardtest.py --card          only the half with the card's firmware
  tools/boardtest.py --auto          no questions: what the PC can judge alone
  tools/boardtest.py --report        every card tested so far, one line each

The card must be OUT of the CPC, or in one that is switched off. One card on
USB at a time: they all look alike there until they have been asked.

Two halves, each with its own firmware, flashed by this script:

1. firmware/smoke -- the module, the solder joints between it and the bus
   chips, the LEDs, the audio path, MIDI through one cable, the clock.
2. firmware/ -- the card's own firmware: its self-test, the memory it found,
   the ROM slots, both speech engines.

What it cannot see is anything on the CPC's side of the bus chips: J1, R27 to
R34, and shorts between lines. That needs a CPC, and docs/bring-up.md, stage 7.

Results go to ~/.local/share/lambdaspeak4/boards.jsonl, one line per run,
under the module's serial number. They stay on this PC.
"""
import argparse, datetime, glob, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import kitloader                                    # noqa: E402

SMOKE = os.path.join(ROOT, 'firmware/smoke/build/ls4_smoke.uf2')
CARD  = os.path.join(ROOT, 'firmware/build/lambdaspeak4.uf2')
LOG   = os.path.expanduser('~/.local/share/lambdaspeak4/boards.jsonl')

PASS, FAIL, SKIP, NOTE = 'pass', 'FAIL', 'skip', 'note'

# The chip sets inside "Core2350B, 8 MB PSRAM" so far, by the flash's maker.
CHIPSETS = {'85': 'Puya flash, as on the first cards',
            '20': 'XMC flash: no card has run with this one yet, so also test a '
                  'ROM upload, a disc store and settings'}


class Stop(Exception):
    """The test cannot go on: says why."""


# ---- USB --------------------------------------------------------------------

def card_port():
    """The one card on USB, as (device, serial number), or None."""
    from serial.tools import list_ports
    found = [p for p in list_ports.comports() if p.vid == 0x2E8A]
    if len(found) > 1:
        raise Stop('more than one Pico on USB: ' +
                   ', '.join(f'{p.device} ({p.serial_number})' for p in found) +
                   '. Leave only the card to test.')
    return (found[0].device, found[0].serial_number) if found else None


def boot_drive():
    """Where the RP2350 boot drive is mounted, or None."""
    user = os.environ.get('USER', '')
    for d in (f'/media/{user}/RP2350', f'/run/media/{user}/RP2350',
              '/Volumes/RP2350'):
        if os.path.exists(os.path.join(d, 'INFO_UF2.TXT')):
            return d
    return None


def wait_for(what, fn, seconds):
    t0 = time.time()
    while time.time() - t0 < seconds:
        got = fn()
        if got:
            return got
        time.sleep(0.2)
    raise Stop(f'{what} did not appear within {seconds} s')


def open_card():
    import serial
    dev, _ = wait_for('the card', card_port, 25)
    for _ in range(20):                  # the port exists before it opens
        try:
            s = serial.Serial(dev, 115200, timeout=0.1, write_timeout=5)
            s.dtr = True
            time.sleep(0.3)
            return s
        except (OSError, serial.SerialException):
            time.sleep(0.25)
    raise Stop(f'{dev} is there but will not open')


def flash(uf2):
    """Any firmware -> this one. The boot drive, or a 1200-baud touch first."""
    if not os.path.exists(uf2):
        raise Stop(f'{os.path.relpath(uf2, ROOT)} is not built yet')
    if not boot_drive():
        at = card_port()
        if not at:
            raise Stop('no card on USB. A new module: hold SW4 (BOOTSEL) '
                       'while plugging it in.')
        subprocess.run(['stty', '-F', at[0], '1200'],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    where = wait_for('the RP2350 drive', boot_drive, 25)
    data = open(uf2, 'rb').read()
    for attempt in range(12):            # mounted a moment before writable
        try:
            with open(os.path.join(where, os.path.basename(uf2)), 'wb') as f:
                f.write(data); f.flush(); os.fsync(f.fileno())
            break
        except OSError:
            if not boot_drive() and attempt:
                break                    # it took it, and has rebooted
            time.sleep(0.5)
    wait_for('the card after flashing', card_port, 25)
    time.sleep(1.0)


def ask_card(s, key, quiet=0.6, limit=8.0):
    s.reset_input_buffer()
    s.write(key.encode()); s.flush()
    return kitloader._drain(s, quiet=quiet, limit=limit)


# ---- the record -------------------------------------------------------------

class Run:
    def __init__(self, auto):
        self.auto, self.rows, self.facts = auto, [], {}

    def add(self, name, result, detail=''):
        self.rows.append((name, result, detail))
        mark = {PASS: ' ok ', FAIL: 'FAIL', SKIP: ' -- ', NOTE: 'note'}[result]
        print(f'  [{mark}] {name}' + (f': {detail}' if detail else ''))

    def check(self, name, good, detail=''):
        self.add(name, PASS if good else FAIL, detail)
        return good

    def ask(self, name, question):
        """y, n or s. --auto skips everything a person has to judge."""
        if self.auto:
            return self.add(name, SKIP, 'needs a person')
        while True:
            a = input(f'         {question} [y/n/s=skip] ').strip().lower()[:1]
            if a == 'y':
                return self.add(name, PASS)
            if a == 'n':
                return self.add(name, FAIL, input('         what was wrong? ').strip())
            if a == 's':
                return self.add(name, SKIP)

    def ready(self, name, what):
        """False if the person wants to skip a test that needs something."""
        if self.auto:
            self.add(name, SKIP, 'needs a person')
            return False
        if input(f'         {what} [Enter, or s=skip] ').strip().lower()[:1] == 's':
            self.add(name, SKIP)
            return False
        return True

    def failed(self):
        return [r for r in self.rows if r[1] == FAIL]


# ---- half 1: the bring-up firmware ------------------------------------------

def judge_smoke_id(run, info, ids):
    run.check('the chip is an RP2350B', 'PACKAGE_SEL=0' in info,
              '' if 'PACKAGE_SEL=0' in info else 'a 30-GPIO part cannot drive this board')
    m = re.search(r'revision (\d+)', info)
    run.facts['chip_revision'] = int(m.group(1)) if m else None
    m = re.search(r'sys clock\s*:\s*(\d+)', info)
    mhz = int(m.group(1)) / 1e6 if m else 0
    run.check('system clock', mhz == 150, f'{mhz:g} MHz')
    f = re.search(r'flash: JEDEC (\w\w) (\w\w) (\w\w)\s+(\d+) MB', ids)
    p = re.search(r'psram: KGD (\w\w) EID (\w\w)\s+(\d+) MB', ids)
    run.check('flash', bool(f) and f.group(4) == '16',
              f'{f.group(4)} MB, JEDEC {" ".join(f.groups()[:3])}' if f else 'no ID')
    run.check('PSRAM', bool(p) and p.group(3) == '8',
              f'{p.group(3)} MB, ID {p.group(1)} {p.group(2)}' if p else 'no answer')
    key = (''.join(f.groups()[:3]) if f else '', ''.join(p.groups()[:2]) if p else '')
    run.facts['flash'], run.facts['psram'] = key
    run.add('module chip set', NOTE, CHIPSETS.get(key[0][:2], 'a flash '
            'not seen before: also test a ROM upload, a disc store and settings'))


def judge_joints(run, text):
    m = re.search(r'joints: (\d+) checked, (\d+) open, control (\w+)', text)
    if not m:
        why = 'the control lines read high: is a CPC on?' if 'Not run' in text \
              else 'no answer'
        return run.add('solder joints, module to bus chips', FAIL, why)
    if m.group(3) != 'ok':
        return run.add('solder joints, module to bus chips', FAIL,
                       'the control pin GP29 is held: check GP29 and U5 pin 1 '
                       'for a short, the rest of this check means nothing')
    bad = re.findall(r'joint GP(\d+)\s+(\S+)\s+(\S+)\s+OPEN', text)
    run.check('solder joints, module to bus chips', not bad and m.group(2) == '0',
              f'{m.group(1)} good' if not bad else 'OPEN: ' +
              ', '.join(f'GP{g} ({n}, {at})' for g, n, at in bad))


def smoke_half(run):
    print('\n1. The board, with the bring-up firmware')
    flash(SMOKE)
    s = open_card()
    try:
        ask_card(s, 'o')                              # stops nothing, but quiet
        info = ask_card(s, 's') + ask_card(s, 'i')
        if 'smoke test' not in info:
            raise Stop('the bring-up firmware does not answer')
        judge_smoke_id(run, info, ask_card(s, 'I'))
        judge_joints(run, ask_card(s, 'J'))

        if not run.auto:
            print('         Watch the bar and the two LEDs.')
            ask_card(s, 'b', quiet=1.0, limit=8)
            run.ask('LED bar', 'Did all ten segments light, one by one, left to right?')
            ask_card(s, 'a', quiet=1.5, limit=5)
            run.ask('READ and WRITE LEDs', 'Did green (READ) and yellow (WRITE) blink in turn?')
        else:
            run.ask('LED bar', ''); run.ask('READ and WRITE LEDs', '')

        if run.ready('line out', 'Amplifier on J9 (line out), volume low, then'):
            ask_card(s, 't', quiet=3.5, limit=6)
            run.ask('line out: 1 kHz', 'A clean tone for 3 seconds, in both speakers?')
            ask_card(s, 'g', quiet=1.0, limit=8)
            run.ask('line out: sweep', '13 rising tones, all about equally loud?')

        idle = ask_card(s, 'L', limit=6)
        m = re.search(r'midi loop: (\d+) sent, (\d+) back, (\d+) wrong', idle)
        if m and int(m.group(2)) == 0:
            if run.ready('MIDI out and in', 'MIDI cable from the card\'s J7 (OUT) to its J6 (IN), then'):
                m = re.search(r'midi loop: (\d+) sent, (\d+) back, (\d+) wrong',
                              ask_card(s, 'L', limit=6))
                ok = bool(m) and m.group(1) == m.group(2) and m.group(3) == '0'
                run.check('MIDI out and in', ok, f'{m.group(2)} of {m.group(1)} bytes back, '
                          f'{m.group(3)} wrong' if m else 'no answer')
        else:
            ok = bool(m) and m.group(1) == m.group(2) and m.group(3) == '0'
            run.check('MIDI out and in', ok, 'the cable was already in' if ok else
                      'bytes come back damaged')
        i2c = ask_card(s, 'c', limit=6)
        if '0x68' in i2c.lower():
            run.add('clock module', PASS, 'answers at 0x68')
        else:
            run.add('clock module', SKIP, 'none fitted, or it does not answer')
        ask_card(s, 'o')
    finally:
        s.close()


# ---- half 2: the card's own firmware ----------------------------------------

def judge_card(run, d, m, n, h):
    f = re.search(r'psram: \d+ bytes fitted -- (\d+) MB', m)
    run.check('firmware: memory', bool(f) and f.group(1) == '8',
              f'{f.group(1)} MB' if f else 'no PSRAM')
    dirpin = re.search(r'DIR=(\d)', d)
    run.check('firmware: bus buffer faces the card', bool(dirpin) and dirpin.group(1) == '1')
    driven = len(re.findall(r'DRIVEN (?:LOW|HIGH) by U4', d))
    run.check('firmware: control lines', driven == 5, f'{driven} of 5 held by U4')
    run.check('firmware: ROMDIS released', 'external ROMs are free' in d)
    run.check('firmware: ROM slots', len(re.findall(r'^\s+slot \d: ', n, re.M)) == 8)
    lines = re.findall(r'^\s+(SSA-1 SP0|DK SP0|SSA-1 Emu|DK Emu|after load)\b.*?(ok|FAIL\S*)?\s*$',
                       h, re.M)
    good = [x for x, r in lines if r == 'ok']
    run.check('firmware: self-test (h)', len(good) == 5, f'{len(good)} of 5 timelines')


def card_half(run):
    print("\n2. The card's own firmware")
    flash(CARD)
    if not run.auto:
        print('         The greeting is playing: DECtalk, then the SP0256 chip voice, then a gong.')
    s = open_card()
    try:
        # h refuses while the greeting is still busy, so it is the clock here.
        t0 = time.time()
        while True:
            h = ask_card(s, 'h', quiet=0.8, limit=5)
            if 'mode restored' in h or time.time() - t0 > 60:
                break
            time.sleep(2)
        if not kitloader.cpc_is_off(s):
            raise Stop('the CPC looks switched on: test the card outside, or switch it off')
        run.ask('greeting', 'Did both voices and the gong sound right?')
        judge_card(run, ask_card(s, 'd', quiet=0.8), ask_card(s, 'M'),
                   ask_card(s, 'n'), h)
        ask_card(s, 'w', quiet=0.2, limit=0.6)
        peak = 0
        for _ in range(6):
            g = re.search(r'dectalk peak\s+(\d+)', ask_card(s, 'a', quiet=0.2, limit=1))
            peak = max(peak, int(g.group(1)) if g else 0)
        run.check('firmware: DECtalk makes sound', peak > 500, f'peak {peak}')
        t = re.search(r'clock: (.*)', ask_card(s, 'T'))
        if t and re.search(r'20\d\d-\d\d-\d\d', t.group(1)):
            run.add('firmware: clock', NOTE, t.group(1).strip())
    finally:
        s.close()


# ---- keeping and showing results --------------------------------------------

def save(run, serial_no, name, halves):
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    git = subprocess.run(['git', '-C', ROOT, 'describe', '--tags', '--always', '--dirty'],
                         capture_output=True, text=True).stdout.strip()
    rec = {'when': datetime.datetime.now().isoformat(timespec='seconds'),
           'serial': serial_no, 'name': name, 'halves': halves, 'tree': git,
           'facts': run.facts, 'rows': run.rows}
    with open(LOG, 'a') as f:
        f.write(json.dumps(rec) + '\n')


def load():
    try:
        with open(LOG) as f:
            return [json.loads(x) for x in f if x.strip()]
    except FileNotFoundError:
        return []


def report():
    """The latest result of every check, card by card, whichever run it was in."""
    cards = {}
    for r in load():
        c = cards.setdefault(r['serial'], {'name': None, 'rows': {}, 'facts': {}, 'when': ''})
        c['name'] = r['name'] or c['name']
        c['when'] = r['when']
        c['facts'].update(r['facts'])
        for name, result, detail in r['rows']:
            if result != SKIP or name not in c['rows']:
                c['rows'][name] = (result, detail)
    if not cards:
        print('no card tested yet'); return
    for sn, c in cards.items():
        res = [r for r, _ in c['rows'].values()]
        bad = [n for n, (r, _) in c['rows'].items() if r == FAIL]
        left = [n for n, (r, _) in c['rows'].items() if r == SKIP]
        print(f"{c['name'] or '(no name)':14s} {sn}  {c['when'][:16]}  "
              f"{res.count(PASS)} passed, {len(bad)} failed, {len(left)} not tested")
        if bad:
            print('               failed: ' + ', '.join(bad))
        if left:
            print('               not tested: ' + ', '.join(left))


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--name', help='what to call this card, e.g. "JLC 3"')
    ap.add_argument('--smoke', action='store_true', help='only the bring-up half')
    ap.add_argument('--card', action='store_true', help="only the card's firmware")
    ap.add_argument('--auto', action='store_true', help='ask nothing')
    ap.add_argument('--report', action='store_true', help='list the cards tested')
    a = ap.parse_args()
    if a.report:
        return report()
    halves = [h for h, on in (('smoke', a.smoke), ('card', a.card)) if on] or ['smoke', 'card']
    run, serial_no = Run(a.auto), None
    try:
        at = card_port()
        if at and not boot_drive():
            import serial
            with serial.Serial(at[0], 115200, timeout=0.1) as s:
                s.dtr = True
                time.sleep(0.3)
                lines = kitloader.bus_lines(s)
            if lines and lines != (0, 0, 0):
                raise Stop('the CPC looks switched on: switch it off first')
        if not a.auto:
            input('The card is out of the CPC, or the CPC is off? [Enter] ')
        for h in halves:
            {'smoke': smoke_half, 'card': card_half}[h](run)
            serial_no = card_port()[1]
    except Stop as e:
        run.add('stopped', FAIL, str(e))
        at = None
        try: at = card_port()
        except Stop: pass
        serial_no = serial_no or (at[1] if at else 'unknown')
    save(run, serial_no, a.name, halves)
    bad = run.failed()
    skipped = [r for r in run.rows if r[1] == SKIP]
    print(f'\n{a.name or "card"} {serial_no}: ' +
          (f'{len(bad)} FAILED' if bad else 'nothing failed') +
          (f', {len(skipped)} not tested' if skipped else ''))
    if not bad and 'card' in halves:
        print('Next: in the CPC, docs/bring-up.md, stage 7.')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
