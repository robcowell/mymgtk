"""Throwaway parser/re-writer for maxYMiser .MYS/.MYV/.MYI/.SND files.

Run: python3 -I mymfmt.py <files...>   (reads only; prints checks)
All multi-byte values are big-endian (68000).
"""
import struct
import sys

be32 = lambda d, o: struct.unpack_from('>I', d, o)[0]
be16 = lambda d, o: struct.unpack_from('>H', d, o)[0]

ROW = 8
ROWS = 64
PATT = ROW * ROWS          # 512
SEQ = 128                  # 63 words + len byte + repeat byte
INSTBLK = 0x828            # 'MYM1INST' + 32*64 instruments + 8*4 digiparams
SONGBLK = 0x44A            # 'MYM0TRAK' + 64 state + 1024 song + len + repeat
SEQFX = b'LAVMNFI'         # effects the editor counts as sequence references


# ---------------------------------------------------------------- patterns
def split_patterns(stream):
    """Replayer's gen_patterntab: rows until sum(1+rle) >= 64, until end."""
    pats, o = [], 0
    while o < len(stream):
        start, n = o, 0
        while True:
            n += 1 + stream[o + 7]
            o += 8
            if n >= 64:
                break
        assert n == 64, ('pattern overruns 64 lines', len(pats), n)
        pats.append(stream[start:o])
    assert o == len(stream), 'stream not a whole number of rows'
    return pats


def unpack(stream):
    """Editor's sub_36012: copy row, clear its byte 7, then emit byte7 empty rows."""
    out = bytearray()
    for o in range(0, len(stream), 8):
        row = bytearray(stream[o:o + 8])
        n = row[7]
        row[7] = 0
        out += row + bytes(8 * n)
    return bytes(out)


def pack(unpacked, last):
    """Editor's sub_35f5c: patterns 0..last; row 0 always kept; a row is
    'empty' iff all 8 bytes are 0; byte 7 of each kept row = following empties."""
    out = bytearray()
    for p in range(last + 1):
        base = p * PATT
        rows = [unpacked[base + r * 8: base + r * 8 + 8] for r in range(64)]
        out += rows[0]
        run = 0
        for r in range(1, 64):
            if any(rows[r]):
                out[-1] = run
                out += rows[r]
                run = 0
            else:
                run += 1
        out[-1] = run
    return bytes(out)


# ---------------------------------------------------------------- song
def parse_song(blk):
    assert blk[:8] == b'MYM0TRAK', blk[:8]
    st = blk[8:72]
    song = blk[72:72 + 1024]
    return dict(state=st, song=song, length=blk[0x448], repeat=blk[0x449])


def editor_last_pattern(s, unpacked=None):
    """sub_3776e/sub_37726: highest pattern < $F0 referenced."""
    used = set()
    st, song, ln = s['state'], s['song'], s['length']
    ste = st[49] != 0
    for e in range(ln if ln else 256):
        for t in range(4 if ste else 3):
            p = song[e * 4 + t]
            if p < 0xF0:
                used.add(p)
    for t in range(4 if ste else 3):
        used.add(st[4 + t])
    used = [p for p in used if p < 0xF0]
    return max(used) if used else 0


def editor_seq_count(s, unpacked, instruments):
    """sub_37846/sub_377fe: highest used sequence + 1 (seq 0 always counts)."""
    used = {0}

    def scan(p):
        if (p + 1) * PATT > len(unpacked):
            return
        for r in range(64):
            row = unpacked[p * PATT + r * 8: p * PATT + r * 8 + 8]
            if row[3] in SEQFX:
                used.add(row[4])
            if row[5] in SEQFX:
                used.add(row[6])
    song = s['song']
    for e in range(s['length']):
        for t in range(3):
            p = song[e * 4 + t]
            if p < 0xF0:
                scan(p)
    for t in range(3):
        scan(s['state'][4 + t])
    for ins in instruments:
        used.update(ins[48:56])
    return max(used) + 1


def parse_mys(d):
    s = parse_song(d[:SONGBLK])
    s['stream'] = d[SONGBLK:]
    s['patterns'] = split_patterns(s['stream'])
    return s


# ---------------------------------------------------------------- voices
def parse_voice(d, base, digi_block_end_check=None):
    """base = offset of digi0point. Works for MYV (base 0) and SNDH."""
    ptr = [base + i * 4 + be32(d, base + i * 4) for i in range(8)]
    ib = base + 32
    assert d[ib:ib + 8] in (b'MYM1INST',), d[ib:ib + 8]
    inst = [d[ib + 8 + i * 64: ib + 8 + i * 64 + 64] for i in range(32)]
    dp = ib + 8 + 2048
    lens = [be16(d, dp + i * 4) for i in range(8)]
    dpres = [d[dp + i * 4 + 2: dp + i * 4 + 4] for i in range(8)]
    return dict(ptr=ptr, inst=inst, lens=lens, dpres=dpres, seqstart=ib + INSTBLK)


def parse_myv(d):
    v = parse_voice(d, 0)
    tag = v['ptr'][0] - 8
    assert d[tag:tag + 8] == b'MYM1DIGI', d[tag:tag + 8]
    nseq_b = tag - v['seqstart']
    assert nseq_b % SEQ == 0
    v['nseq'] = nseq_b // SEQ
    v['seqs'] = [d[v['seqstart'] + i * SEQ: v['seqstart'] + (i + 1) * SEQ] for i in range(v['nseq'])]
    # each sample is len+1 bytes, contiguous
    o = v['ptr'][0]
    for i in range(8):
        assert v['ptr'][i] == o, ('digi pointer', i, hex(v['ptr'][i]), hex(o))
        o += v['lens'][i] + 1
    v['end'] = o
    v['samples'] = [d[v['ptr'][i]: v['ptr'][i] + v['lens'][i] + 1] for i in range(8)]
    return v


def build_digi_ptrs(first, lens):
    """first = value of digi0point; then p[i+1] = p[i] + len_i + 1 - 4."""
    out, p = [], first
    for i in range(8):
        out.append(p)
        if i < 7:
            p = p + lens[i] + 1 - 4
    return b''.join(struct.pack('>I', x & 0xFFFFFFFF) for x in out)


def build_myv(v, instblk, seqbytes):
    nseqb = len(seqbytes)
    first = 0x28 + INSTBLK + nseqb
    return (build_digi_ptrs(first, v['lens']) + instblk + seqbytes + b'MYM1DIGI'
            + b''.join(v['samples']))


def build_mys(songblk, stream):
    return songblk + stream


# ---------------------------------------------------------------- SNDH
def sndh_tags(d):
    o = d.find(b'SNDH')
    end = d.find(b'HDNS')
    return d[o:end + 4], o, end


def find_inst(d):
    o = 0
    while True:
        o = d.find(b'INST', o + 1)
        if o < 0:
            return -1
        if o % 2 == 0 and d[o - 4:o - 2] == b'MY':
            return o - 4


def parse_snd(d):
    it = find_inst(d)
    base = it - 32                      # digi0point
    vdp = base - 8                      # voicedatapoint
    tdp = base - 4                      # trakerdatapoint
    r = dict(code_len=vdp + 4, voicedatapoint=be32(d, vdp), trakerdatapoint=be32(d, tdp))
    trak = tdp + r['trakerdatapoint']
    assert d[trak:trak + 8] == b'MYM0TRAK', d[trak:trak + 8]
    v = parse_voice(d, base)
    nseqb = trak - v['seqstart']
    assert nseqb % SEQ == 0
    v['nseq'] = nseqb // SEQ
    digitag = v['ptr'][0] - 8
    assert d[digitag:digitag + 8] == b'MYM1DIGI'
    songblk = d[trak:trak + SONGBLK]
    stream = d[trak + SONGBLK:digitag]
    o = v['ptr'][0]
    for i in range(8):
        assert v['ptr'][i] == o
        o += v['lens'][i] + 1
    r.update(base=base, trak=trak, digitag=digitag, voice=v, songblk=songblk,
             stream=stream, tail=d[o:], samples=[d[v['ptr'][i]:v['ptr'][i] + v['lens'][i] + 1] for i in range(8)],
             instblk=d[base + 32: base + 32 + INSTBLK], seqbytes=d[v['seqstart']:trak])
    return r


# ---------------------------------------------------------------- pretty
NOTES = ['C-', 'C#', 'D-', 'D#', 'E-', 'F-', 'F#', 'G-', 'G#', 'A-', 'A#', 'B-']


def cell(row):
    n, i, v, f1, p1, f2, p2, rle = row
    ns = '---' if n == 0 else ('OFF' if n == 1 else '%3d' % n)
    fx = lambda t, p: '...' if t == 0 else '%s%02X' % (chr(t), p)
    return '%s %s %s %s %s |%d' % (ns, '..' if i == 0 else '%02X' % i, '.' if v == 0 else '%X' % (v & 15),
                                 fx(f1, p1), fx(f2, p2), rle)


def main(paths):
    mys = {}
    for p in paths:
        d = open(p, 'rb').read()
        name = p.split('/')[-1]
        print('=' * 70)
        print(name, len(d))
        up = name.upper()
        if up.endswith('.MYS'):
            s = parse_mys(d)
            st = s['state']
            print(' state: songpos=%d pattpos=%d curpatts=%s speed=%d timerC=%d timers=%d mutes=%d ste=%d recording=%d patternplay=%d playing=%d seqeditpos=%d'
                  % (st[0], st[1], list(st[4:8]), st[13], st[14], st[36], st[37], st[49], st[26], st[27], st[25], st[30]))
            print(' state hex:', st.hex())
            print(' length=%d repeat=%d' % (s['length'], s['repeat']))
            print(' order:', [tuple(s['song'][e * 4:e * 4 + 4]) for e in range(s['length'])])
            print(' song bytes beyond length all zero:', not any(s['song'][s['length'] * 4:]))
            print(' patterns stored:', len(s['patterns']), 'rows:', [len(x) // 8 for x in s['patterns']])
            upk = unpack(s['stream'])
            assert len(upk) == len(s['patterns']) * PATT
            last = editor_last_pattern(s)
            print(' editor rule last pattern = %d (stored-1 = %d) %s' % (last, len(s['patterns']) - 1,
                                                                          'OK' if last == len(s['patterns']) - 1 else 'MISMATCH'))
            rp = pack(upk, len(s['patterns']) - 1)
            print(' repack identical:', rp == s['stream'])
            print(' rebuild identical:', build_mys(d[:SONGBLK], rp) == d)
            # all row byte-7 in stream consistent? empty kept rows (non-first)?
            bad = 0
            for pt in s['patterns']:
                for r in range(1, len(pt) // 8):
                    if not any(pt[r * 8:r * 8 + 7]):
                        bad += 1
            print(' kept non-first rows that are empty:', bad)
            fx = {}
            for o in range(0, len(upk), 8):
                for t in (upk[o + 3], upk[o + 5]):
                    if t:
                        fx[chr(t)] = fx.get(chr(t), 0) + 1
            print(' effects used:', dict(sorted(fx.items())))
            print(' pattern 0..1 first 16 lines:')
            for pn in (0, 1):
                for r in range(16):
                    print('   P%02X L%02d %s' % (pn, r, cell(upk[pn * PATT + r * 8: pn * PATT + r * 8 + 8])))
            mys[up[:-4]] = (s, upk)
        elif up.endswith('.MYV'):
            v = parse_myv(d)
            print(' digi ptr targets:', [hex(x) for x in v['ptr']], 'lens:', v['lens'], 'digiparam reserved:', [x.hex() for x in v['dpres']])
            print(' sequences stored:', v['nseq'], ' end==len:', v['end'] == len(d))
            print(' sample trailing bytes:', [s[-1] for s in v['samples']])
            for i, ins in enumerate(v['inst']):
                if any(ins):
                    nm = ins[:16].split(b'\0')[0].decode('latin1')
                    print('  inst %02X %-15r flags=%s params=%s seqs=%s res22=%s res42=%s res56=%s' % (
                        i + 1, nm, ins[16:22].hex(), ins[32:42].hex(), list(ins[48:56]),
                        ins[22:32].hex(), ins[42:48].hex(), ins[56:64].hex()))
                    if any(ins[16 + len(nm):16]):
                        pass
            for i, sq in enumerate(v['seqs'][:6]):
                L, R = sq[126], sq[127]
                words = [be16(sq, k * 2) for k in range(63)]
                print('  seq %02X len=%d rep=%d data=%s' % (i, L, R, [hex(w) for w in words[:max(L, 1)]]))
            lens_nonstd = [(i, sq[126], sq[127]) for i, sq in enumerate(v['seqs']) if not any(sq[:126]) and (sq[126], sq[127]) != (1, 0)]
            print('  empty-data seqs with len/rep != (1,0):', lens_nonstd[:10])
            # data beyond length nonzero?
            beyond = [i for i, sq in enumerate(v['seqs']) if any(sq[2 * sq[126]:126])]
            print('  seqs with nonzero words beyond length:', beyond[:20])
            rebuilt = build_myv(v, d[32:32 + INSTBLK], d[v['seqstart']:v['seqstart'] + v['nseq'] * SEQ])
            print(' rebuild identical:', rebuilt == d)
            key = up[:-4]
            if key in mys:
                s, upk = mys[key]
                n = editor_seq_count(s, upk, v['inst'])
                print(' editor rule seq count = %d (stored %d) %s' % (n, v['nseq'], 'OK' if n == v['nseq'] else 'MISMATCH'))
        elif up.endswith('.SND'):
            if d[:4] == b'ICE!':
                print(' ICE packed - skip'); continue
            tags, so, eo = sndh_tags(d)
            print(' branches:', d[:12].hex(), 'SNDH@', so, 'HDNS@', eo)
            print(' tags:', tags)
            print(' zync byte @%d = %02x, next: %r' % (eo + 4, d[eo + 4], d[eo + 5:eo + 12]))
            r = parse_snd(d)
            v = r['voice']
            print(' code+header len (incl voicedatapoint) = 0x%x' % r['code_len'])
            print(' voicedatapoint=%d trakerdatapoint=0x%x expect 0x%x' % (r['voicedatapoint'], r['trakerdatapoint'], v['nseq'] * 128 + 0x84c))
            first = be32(d, r['base'])
            print(' digi0point=0x%x expect trak+packed+0x44e = 0x%x' % (first, r['trakerdatapoint'] + len(r['stream']) + 0x44E))
            print(' digi ptr chain == builder:', build_digi_ptrs(first, v['lens']) == d[r['base']:r['base'] + 32])
            print(' nseq=%d lens=%s tail=%r' % (v['nseq'], v['lens'], r['tail'][:20]))
            s = parse_song(r['songblk'])
            pats = split_patterns(r['stream'])
            upk = unpack(r['stream'])
            last = editor_last_pattern(s)
            print(' len=%d rep=%d speed=%d tc=%d patterns=%d editor-last=%d %s; repack identical %s' % (
                s['length'], s['repeat'], s['state'][13], s['state'][14], len(pats), last,
                'OK' if last == len(pats) - 1 else 'MISMATCH', pack(upk, len(pats) - 1) == r['stream']))
            n = editor_seq_count(s, upk, v['inst'])
            print(' editor rule seq count = %d (stored %d) %s' % (n, v['nseq'], 'OK' if n == v['nseq'] else 'MISMATCH'))
            st = s['state']
            print(' state: recording=%d patternplay=%d mutes=%d seqeditpos=%d playing=%d ste=%d' % (st[26], st[27], st[37], st[30], st[25], st[49]))
            # equivalent MYV/MYS
            myv = build_myv(dict(lens=v['lens'], samples=r['samples']), r['instblk'], r['seqbytes'])
            open('/dev/null', 'wb').write(myv)
            print(' SNDH->MYV size %d, SNDH->MYS size %d' % (len(myv), SONGBLK + len(r['stream'])))


if __name__ == '__main__':
    main(sys.argv[1:])
