#!/usr/bin/env python3
"""Detokenise Locomotive BASIC (Amstrad CPC) back to text.

Written to recover the LambdaSpeak 3 demo programs from their .DSK images so
they could be ported, and kept because reading CPC BASIC off a disk is useful
on its own.

Line format: a 2-byte length including itself, a 2-byte line number, the
tokens, then 0x00. A length of 0 ends the program.

Two details cost the most time when working this out by hand:

  * A variable reference is 0x02-0x0D, then a 2-byte address slot that BASIC
    fills in at run time, then the name -- and the name has no length. It ends
    at the first byte with bit 7 set, which is part of the name. So "pages" is
    `70 61 67 65 F3`, where F3 is 's' | 0x80. Read as plain ASCII it looks
    like the operator `<=`.

  * 0x1C is hexadecimal, not decimal. `AA 20 1C FF 11` is `MEMORY &11FF`, not
    `MEMORY 4607` -- and &11FF is exactly the sort of value a program sets
    HIMEM to before LOADing a 35 KB sample at &1200.
"""
import sys, struct

KW = {
 0x80:'AFTER',0x81:'AUTO',0x82:'BORDER',0x83:'CALL',0x84:'CAT',0x85:'CHAIN',
 0x86:'CLEAR',0x87:'CLG',0x88:'CLOSEIN',0x89:'CLOSEOUT',0x8A:'CLS',
 0x8B:'CONT',0x8C:'DATA',0x8D:'DEF',0x8E:'DEFINT',0x8F:'DEFREAL',
 0x90:'DEFSTR',0x91:'DEG',0x92:'DELETE',0x93:'DIM',0x94:'DRAW',0x95:'DRAWR',
 0x96:'EDIT',0x97:'ELSE',0x98:'END',0x99:'ENT',0x9A:'ENV',0x9B:'ERASE',
 0x9C:'ERROR',0x9D:'EVERY',0x9E:'FOR',0x9F:'GOSUB',0xA0:'GOTO',0xA1:'IF',
 0xA2:'INK',0xA3:'INPUT',0xA4:'KEY',0xA5:'LET',0xA6:'LINE',0xA7:'LIST',
 0xA8:'LOAD',0xA9:'LOCATE',0xAA:'MEMORY',0xAB:'MERGE',0xAC:'MID$',
 0xAD:'MODE',0xAE:'MOVE',0xAF:'MOVER',0xB0:'NEXT',0xB1:'NEW',0xB2:'ON',
 0xB3:'ON BREAK',0xB4:'ON ERROR GOTO',0xB5:'SQ',0xB6:'OPENIN',
 0xB7:'OPENOUT',0xB8:'ORIGIN',0xB9:'OUT',0xBA:'PAPER',0xBB:'PEN',
 0xBC:'PLOT',0xBD:'PLOTR',0xBE:'POKE',0xBF:'PRINT',0xC0:"'",0xC1:'RAD',
 0xC2:'RANDOMIZE',0xC3:'READ',0xC4:'RELEASE',0xC5:'REM',0xC6:'RENUM',
 0xC7:'RESTORE',0xC8:'RESUME',0xC9:'RETURN',0xCA:'RUN',0xCB:'SAVE',
 0xCC:'SOUND',0xCD:'SPEED',0xCE:'STOP',0xCF:'SYMBOL',0xD0:'TAG',
 0xD1:'TAGOFF',0xD2:'TROFF',0xD3:'TRON',0xD4:'WAIT',0xD5:'WEND',
 0xD6:'WHILE',0xD7:'WIDTH',0xD8:'WINDOW',0xD9:'WRITE',0xDA:'ZONE',
 0xDB:'DI',0xDC:'EI',0xDD:'FILL',0xDE:'GRAPHICS',0xDF:'MASK',0xE0:'FRAME',
 0xE1:'CURSOR',0xE3:'ERL',0xE4:'FN',0xE5:'SPC',0xE6:'STEP',0xE7:'SWAP',
 0xEA:'TAB',0xEB:'THEN',0xEC:'TO',0xED:'USING',
 0xEE:'>',0xEF:'=',0xF0:'>=',0xF1:'<',0xF2:'<>',0xF3:'<=',0xF4:'+',
 0xF5:'-',0xF6:'*',0xF7:'/',0xF8:'^',0xF9:'\\',0xFA:'AND',0xFB:'MOD',
 0xFC:'OR',0xFD:'XOR',0xFE:'NOT',
}

# 0xFF-prefixed functions
FN = {
 0x00:'ABS',0x01:'ASC',0x02:'ATN',0x03:'CHR$',0x04:'CINT',0x05:'COS',
 0x06:'CREAL',0x07:'EXP',0x08:'FIX',0x09:'FRE',0x0A:'INKEY',0x0B:'INP',
 0x0C:'INT',0x0D:'JOY',0x0E:'LEN',0x0F:'LOG',0x10:'LOG10',0x11:'LOWER$',
 0x12:'PEEK',0x13:'REMAIN',0x14:'SGN',0x15:'SIN',0x16:'SPACE$',0x17:'SQ',
 0x18:'SQR',0x19:'STR$',0x1A:'TAN',0x1B:'UNT',0x1C:'UPPER$',0x1D:'VAL',
 0x40:'EOF',0x41:'ERR',0x42:'HIMEM',0x43:'INKEY$',0x44:'PI',0x45:'RND',
 0x46:'TIME',0x47:'XPOS',0x48:'YPOS',0x49:'DERR',
 0x71:'BIN$',0x72:'DEC$',0x73:'HEX$',0x74:'INSTR',0x75:'LEFT$',
 0x76:'MAX',0x77:'MIN',0x78:'POS',0x79:'RIGHT$',0x7A:'ROUND',
 0x7B:'STRING$',0x7C:'TEST',0x7D:'TESTR',0x7E:'COPYCHR$',0x7F:'VPOS',
}


def name_at(d, i):
    """A variable or RSX name: ASCII, ending at the byte with bit 7 set."""
    out = ''
    while i < len(d):
        b = d[i]; i += 1
        out += chr(b & 0x7F)
        if b & 0x80:
            break
    return out, i


def detokenise(d):
    # skip a 128-byte AMSDOS header if there is one
    if len(d) > 128 and d[0] in (0, 1, 2) and d[18] in (0, 1, 2):
        hdr = d[:128]
        if sum(hdr[:67]) & 0xFFFF == struct.unpack_from('<H', hdr, 67)[0]:
            d = d[128:]
    out, i = [], 0
    while i + 4 <= len(d):
        ln = struct.unpack_from('<H', d, i)[0]
        if ln == 0:
            break
        num = struct.unpack_from('<H', d, i + 2)[0]
        body, end = d[i + 4: i + ln], i + ln
        s, j = '', 0
        while j < len(body):
            b = body[j]; j += 1
            if b == 0:
                break
            if b == 0x01:
                s += ':'
            elif 0x02 <= b <= 0x0D:
                j += 2                      # the run-time address slot
                nm, j = name_at(body, j)
                s += nm
            elif 0x0E <= b <= 0x18:
                s += str(b - 0x0E)
            elif b == 0x19:
                s += str(body[j]); j += 1
            elif b == 0x1A:
                s += str(struct.unpack_from('<H', body, j)[0]); j += 2
            elif b == 0x1B:
                s += '&X' + format(struct.unpack_from('<H', body, j)[0], 'b'); j += 2
            elif b == 0x1C:
                s += '&' + format(struct.unpack_from('<H', body, j)[0], 'X'); j += 2
            elif b == 0x1D:
                s += str(struct.unpack_from('<H', body, j)[0]); j += 2
            elif b == 0x1E:
                s += str(struct.unpack_from('<H', body, j)[0]); j += 2
            elif b == 0x1F:
                # 5-byte Locomotive float: 4 mantissa bytes then a biased exponent
                m = struct.unpack_from('<I', body, j)[0]; e = body[j + 4]; j += 5
                if e == 0:
                    s += '0'
                else:
                    sign = -1 if m & 0x80000000 else 1
                    val = sign * (m | 0x80000000) / 2.0**32 * 2.0**(e - 128)
                    s += repr(round(val, 9)).rstrip('0').rstrip('.') if val else '0'
            elif b == 0x7C:
                j += 1                      # the RSX's own address slot
                nm, j = name_at(body, j)
                s += '|' + nm
            elif b == 0xFF:
                s += FN.get(body[j], f'<fn{body[j]:02X}>'); j += 1
            elif b >= 0x80:
                s += KW.get(b, f'<{b:02X}>')
            else:
                s += chr(b)
        out.append(f'{num} {s}')
        i = end
    return '\n'.join(out)


if __name__ == '__main__':
    for p in sys.argv[1:]:
        if len(sys.argv) > 2:
            print(f'----- {p.split("/")[-1]} -----')
        print(detokenise(open(p, 'rb').read()))
