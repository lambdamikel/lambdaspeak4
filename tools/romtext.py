#!/usr/bin/env python3
"""Check rom/lsairom.asm's printed strings against the screen they land on.

    romtext.py [rom/lsairom.asm]

MODE 1 is 40 columns and is the CPC's default, so a message printed in passing
has to fit in 40 or it wraps mid-word over whatever the user was looking at.

The exceptions are the routines that own the screen for as long as they run --
|LSAIHELP, |LSINFO, |BIGCLOCK and |PIANO all set MODE 2 and clear it first, so
their text gets 80. Changing the mode to print two lines of explanation would
be worse than wrapping: it wipes the display to deliver the explanation.

Exit status is 1 if anything incidental is too wide, so this can go in a
build. LambdaSpeak 4, GPL-3.
"""
import io, re, sys

WIDE = {'helptext', 'infotext', 'pianotext', 'msg_keys', 'pn_tmsg', 'pianobye'}
LIMIT = 40

def main():
    path = sys.argv[1] if len(sys.argv) > 1 else 'rom/lsairom.asm'
    src = io.open(path, encoding='utf-8').read()
    label, bad, wide = None, [], 0
    for line in src.split('\n'):
        m = re.match(r'^(\w+):', line)
        if m:
            label = m.group(1)
        if 'db "' not in line or line.strip().startswith(';'):
            continue
        text = ''.join(re.findall(r'"([^"]*)"', line))
        if len(text) <= LIMIT:
            continue
        if label in WIDE:
            wide += 1
        else:
            bad.append((label, len(text), text))

    print(f'{wide} wide lines in MODE 2 text, which is allowed')
    for lab, n, t in bad:
        print(f'  FAIL {lab}: {n} columns -- {t[:48]}')
    print('all incidental messages fit %d columns' % LIMIT if not bad
          else f'{len(bad)} do not')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
