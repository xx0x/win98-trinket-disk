#!/usr/bin/env python3
"""tunplus.py - make Tunneler Plus: TUNNELER 2.0 (Geoffrey Silverton, 1991) with
WASD controls and graphics that work under any code page.

Usage: python3 tunplus.py [original TUNNELER.EXE] [output TUNNELER.EXE]
Defaults: TUNNELER.EXE next to this script -> ../TUNNELER.EXE

No third-party modules needed. Steps:
  1. check that the input is the known original (SHA-1),
  2. expand the PKLITE 1.14 compression (the patched file is a plain DOS EXE),
  3. blue player's "down" key X -> S, and the instructions screen to match,
  4. make the graphics work under non-US code pages (e.g. 852),
     and add a "Plus mod (WASD, graphics fix) by xx0x" line to the title screen,
  5. update the game's self-check value ("This is a bad copy of TUNNELER.EXE"),
  6. write a new MZ header.
"""
import hashlib
import os
import struct
import sys

ORIG_SHA1 = 'ccfaf02fccbbc0b6221f30414aec58d0b36241dd'
ORIG_SIZE = 21345

# Segment layout of the expanded program (paragraphs, relative to the load segment):
# 0000 main program, 05EA..06F4 Turbo Pascal 4.0 units (06F4 = Crt), 075A System, 08D6 data.
SEG0_END = 0x5EA0          # main program code ends here (start of segment 05EA)
DATA = 0x8D60              # data segment (DS = 08D6)
CRT, SYSTEM = 0x6F4, 0x75A


def unpklite(exe):
    """Expand a PKLITE 1.14 (standard, small model) EXE. Returns image, relocs, (ss, sp, cs, ip)."""
    hp = struct.unpack_from('<H', exe, 8)[0] * 16
    img = exe[hp:]
    lens, offs = img[0x1A3:0x1B3], img[0x1B3:0x1D3]   # tables inside the decompressor stub
    src = img[0x1D0:]                                   # compressed stream
    st = {'si': 0}

    def word():
        w = struct.unpack_from('<H', src, st['si'])[0]
        st['si'] += 2
        return w

    def byte():
        b = src[st['si']]
        st['si'] += 1
        return b

    st['bp'], st['n'] = word(), 16

    def bit():
        b = st['bp'] & 1
        st['bp'] >>= 1
        st['n'] -= 1
        if st['n'] == 0:
            st['bp'], st['n'] = word(), 16
        return b

    out = bytearray()
    while True:
        if not bit():
            out.append(byte())
            continue
        bx = bit() << 1 | bit()
        if bx:
            bx = bx << 1 | bit()
            if bx >= 6:
                bx = bx << 1 | bit()
        count = lens[bx]
        if count == 10:
            b = byte()
            if b == 0xFF:
                break
            count += b
        hi = 0
        if count != 2 and not bit():
            bx = bit() << 2 | bit() << 1 | bit()
            if bx >= 2:
                bx = bx << 1 | bit()
                if bx >= 8:
                    bx = bx << 1 | bit()
                    if bx >= 0x17:
                        bx = bx << 1 | bit()
            hi = bx & 0xDF if bx >= 0x2E else offs[bx]
        dist = hi << 8 | byte()
        for _ in range(count):
            out.append(out[-dist])
    relocs = []
    while True:
        n = byte()
        if n == 0:
            break
        seg = word()
        relocs += [seg * 16 + word() for _ in range(n)]
    regs = (word(), word(), word(), word())   # ss, sp, cs, ip
    return out, relocs, regs


def self_check(img, limit=0x5AD3):
    """The game's tamper check: sums the text runs in its code segment, must equal the constant at 0x0C4E."""
    def text(c):
        return c == 0x20 or 0x61 <= c <= 0x7A or 0x41 <= c <= 0x5A or c in (0x2E, 0x2C, 0x21)
    s = p = run = 0
    while p <= limit:
        run = run + 1 if text(img[p]) else 0
        if run > 6:
            s += p
            p -= 6
            while text(img[p]):
                s += img[p] ^ ((p >> 3) & 0xC)
                p += 1
            run = 0
        p += 1
    return s & 0xFFFF


def put(img, off, old, new):
    if bytes(img[off:off + len(old)]) != old:
        sys.exit('unexpected bytes at %04X' % off)
    img[off:off + len(new)] = new


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, 'TUNNELER.EXE')
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, '..', 'TUNNELER.EXE')
    exe = open(src, 'rb').read()
    if len(exe) != ORIG_SIZE or hashlib.sha1(exe).hexdigest() != ORIG_SHA1:
        sys.exit('%s is not the original TUNNELER.EXE 2.0 (21345 bytes, SHA-1 %s)' % (src, ORIG_SHA1))

    img, relocs, (ss, sp, cs, ip) = unpklite(exe)
    assert self_check(img) == struct.unpack_from('<H', img, 0x0C4E)[0] == 0x27A2

    # 1. Key table (data segment): fire, up, down, right, left as words, [blue, green] each.
    #    Blue's down key is scancode 2Dh (X) -> 1Fh (S).
    put(img, DATA + 0x97, b'\x2D\x00\x50\x00', b'\x1F\x00\x50\x00')
    # 2. Instructions screen.
    put(img, 0x4905, b'<X> down', b'<S> down')

    # 3. Segment 0 is full, so a block with new code is inserted at its end and every
    #    later segment moves up. The block holds:
    #    a) the title screen line, centered under the author's name;
    #    b) a fix for non-US code pages. The 160x100 mode is text mode with 4 scan lines
    #       per row, and every pixel pair is character DDh (left half block). Under code
    #       page 852 (Czech, Polish, ...) DDh is a letter, so the screen came out striped.
    #       After its TextMode(3) call the game now loads its own DDh glyph (INT 10h
    #       AX=1100h, EGA/VGA). The next mode set, at exit, restores the code page font.
    text = b'Plus mod (WASD, graphics fix) by xx0x'

    def assemble(shift):
        crt, system = CRT + shift, SYSTEM + shift
        c, rel = bytearray(), []

        def far(seg, off):                 # call far seg:off, remember its relocation
            rel.append(SEG0_END + len(c) + 3)
            c.extend(b'\x9A' + struct.pack('<HH', off, seg))

        c.extend(bytes([len(text)]) + text)
        title = SEG0_END + len(c)
        # The author line was just written in TextColor(Red), so the color is still set.
        # GotoXY(xbase + x, 7), centered like the title (xbase + 40 is the middle)
        c.extend(b'\xA1\x2F\x13\x05' + struct.pack('<H', 40 - len(text) // 2) + b'\x50')
        c.extend(b'\xB0\x07\x50')
        far(crt, 0x0260)
        c.extend(b'\xBF\x94\x16\x1E\x57')                  # Write(Output, text)
        c.extend(b'\xBF' + struct.pack('<H', SEG0_END) + b'\x0E\x57\x31\xC0\x50')
        far(system, 0x16AD)
        far(system, 0x160B)
        c.extend(b'\xB0\x05\x50')                          # replaced code: TextColor(Magenta)
        far(crt, 0x02A4)
        c.extend(b'\xC3')                                  # ret
        font = SEG0_END + len(c)
        c.extend(b'\xB8\x03\x00\x50')                      # replaced code: TextMode(CO80)
        far(crt, 0x01B8)
        c.extend(b'\x55\x06')                              # push bp, es
        c.extend(b'\xB8\x40\x00\x8E\xC0')                  # es = 0040h
        c.extend(b'\x26\x8A\x3E\x85\x00\xB3\x00')          # bh = char height (0040:0085), bl = 0
        c.extend(b'\x0E\x07\xBD')                          # es:bp = glyph
        glyph_ref = len(c)
        c.extend(b'\0\0')
        c.extend(b'\xB9\x01\x00\xBA\xDD\x00')              # 1 character, DDh
        c.extend(b'\xB8\x00\x11\xCD\x10')                  # INT 10h AX=1100h
        c.extend(b'\x07\x5D\xCB')                          # pop es, bp; retf
        struct.pack_into('<H', c, glyph_ref, SEG0_END + len(c))
        c.extend(b'\xF0' * 32)                             # left half block, up to 32 lines
        return bytes(c), rel, title, font

    size = (len(assemble(0)[0]) + 15) & ~15
    shift = size // 16
    block, block_relocs, title, font = assemble(shift)

    # Hook in the graphics unit (segment 05EA, before it moves): TextMode(3) -> far call
    # to the font routine in segment 0.
    hook = SEG0_END + 0x31C
    put(img, hook, b'\xB8\x03\x00\x50\x9A\xB8\x01\xF4\x06',
        b'\x9A' + struct.pack('<HH', font, 0) + b'\x90' * 4)
    relocs.remove(hook + 7)
    relocs.append(hook + 3)

    for r in relocs:                       # move segment references past the insertion point
        w = struct.unpack_from('<H', img, r)[0]
        if w >= SEG0_END // 16:
            struct.pack_into('<H', img, r, w + shift)
    relocs = [r + size if r >= SEG0_END else r for r in relocs]
    ss += shift
    img[SEG0_END:SEG0_END] = block + b'\0' * (size - len(block))
    relocs += block_relocs

    # Hook: "mov al,5 / push ax / call far TextColor" after the author line -> title routine.
    hook = 0x40D0
    put(img, hook, b'\xB0\x05\x50\x9A\xA4\x02' + struct.pack('<H', CRT + shift),
        b'\xE8' + struct.pack('<h', title - (hook + 3)) + b'\x90' * 5)
    relocs.remove(hook + 6)

    # 4. Self-check value.
    struct.pack_into('<H', img, 0x0C4E, self_check(img))
    assert self_check(img) == struct.unpack_from('<H', img, 0x0C4E)[0]

    # 5. MZ header. Same minimum memory as the original: up to the top of the stack.
    hdr = (0x1C + 4 * len(relocs) + 15) // 16
    stack_top = ss * 16 + sp
    minalloc = (stack_top - len(img) + 15) // 16
    total = hdr * 16 + len(img)
    h = struct.pack('<2s13H', b'MZ', total % 512, (total + 511) // 512, len(relocs), hdr,
                    minalloc, 0xFFFF, ss, sp, 0, ip, cs, 0x1C, 0)
    h += b''.join(struct.pack('<HH', r & 15, r >> 4) for r in relocs)
    h += b'\0' * (hdr * 16 - len(h))
    open(dst, 'wb').write(h + bytes(img))
    print('wrote %s (%d bytes)' % (dst, total))


if __name__ == '__main__':
    main()
