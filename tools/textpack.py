# SPDX-License-Identifier: MPL-2.0
"""The packing of LOOM-8's texts (gen_cards.py; the firmware unpacks them: app/pages.c bpe_next).

A text is written as pieces: a character, or a longer one that is often used (a word, a part of one, a few). A longer
piece is written in pieces itself, once, past the texts. A piece is written in a prefix code of 2-bit digits, the ones
used most in the fewest. There are three codes, as what is likely differs: past a letter or a digit that is a piece (1),
past a longer piece that ends in one (2), and the rest (0: a text's or a longer piece's start, past a space ...). A code
is canonical: how many pieces have each length says it whole. The pieces are numbered in the first's order; the others'
orders are tables. Of a length, the longer pieces that are written in as many digits lie together: how many they are
says where each is.

Writing chooses the pieces: first pairs of them that are often side by side, from single characters up (grow); then, at
random, one piece less, more, longer or shorter, which stays if all of it gets smaller (search). The same texts give the
same pool."""
import bisect
import collections
import heapq
import itertools
import math
import random

NUM = 10                                # the bits of a piece's number in the other codes' orders
CHANGES = 20000                         # how many the search tries (10 s): twice as many save some 50 B more


PAST = frozenset(range(48, 58)) | frozenset(range(65, 91))


def past(s):
    """the code of what follows the piece s"""
    return 1 + (len(s) > 1) if s[-1] in PAST else 0


def lengths(cnt):
    """each piece's digits in the best code (Huffman's, of 4) for its uses"""
    q = [(n, i, (s,)) for i, (s, n) in enumerate(sorted(cnt.items(), key=lambda x: (-x[1], x[0])))]
    while len(q) % 3 != 1 or len(q) < 4:
        q.append((0, len(q), ()))
    k, out = len(q), dict.fromkeys(cnt, 0)
    heapq.heapify(q)
    while len(q) > 1:
        g = [heapq.heappop(q) for _ in range(4)]
        under = sum((x[2] for x in g), ())
        for s in under:
            out[s] += 1
        heapq.heappush(q, (sum(x[0] for x in g), k, under))
        k += 1
    return out


def bits(x):
    """log2(x) in 1024ths of a bit: whole numbers add up to the same on every computer, in any order"""
    return round(1024 * math.log2(x))


NLOG = [0, *(n * bits(n) for n in range(1, 1 << 16))]


def digits(seq, size):
    """how many digits the pieces take one after the other (size[k]: how many each has in code k)"""
    k = n = 0
    for s in seq:
        n += size[k][s]
        k = past(s)
    return n


class Writing:
    """the texts in pieces (.seq[number]), and the longer pieces used in others (.seq[piece]); .cost[k]: the pieces that
    code k may have, each with its bits; .size: the bits all takes, in codes as good as can be"""

    def __init__(self, texts):
        self.texts, self.seq, self.size, self.was = texts, {}, 0, []
        self.uses, self.total = ({}, {}, {}), [0, 0, 0]
        self.where = collections.defaultdict(set)     # the texts and the longer pieces that a piece is used in
        self.all, self.starts, self.names = b"", [], []
        self.chars = sorted({t[i:i + 1] for t in texts for i in range(len(t))})
        self.allow([dict.fromkeys(self.chars, 6 * 1024)] * 3)
        self.write(range(len(texts)))

    def allow(self, cost):
        self.cost, self.heads = cost, {s[:n] for c in cost for s in c for n in range(1, len(s) + 1)}

    def spell(self, x):
        """the text or the longer piece x in the pieces that cost least"""
        text = x if isinstance(x, bytes) else self.texts[x]
        n, most = len(text), len(text) - (text is x)
        best = [[0] * (n + 1), [0] * (n + 1)]         # from each place on: past a character, past a longer piece
        to = [[0] * n, [0] * n]
        for i in range(n - 1, -1, -1):
            after = i and text[i - 1] in PAST
            for r in (0, 1):
                c = self.cost[1 + r if after else 0]
                b, e, j = c.get(text[i:i + 1], 1 << 30) + best[0][i + 1], i + 1, i + 2
                while j <= n and text[i:j] in self.heads:
                    if text[i:j] in c and c[text[i:j]] + best[1][j] < b and j - i <= most:
                        b, e = c[text[i:j]] + best[1][j], j
                    j += 1
                best[r][i], to[r][i] = b, e
                if not after:
                    best[1][i], to[1][i] = b, e
                    break
        out, i, r = [], 0, 0
        while i < n:
            j = to[r][i]
            out.append(text[i:j])
            i, r = j, int(j - i > 1)
        return out

    def put(self, x, seq):
        """x is written as seq now (nothing: a piece not used)"""
        if x not in self.seq:
            self.starts.append(len(self.all))
            self.names.append(x)
            self.all += (x if isinstance(x, bytes) else self.texts[x]) + b"\1"
        old = self.seq.pop(x, [])
        self.was.append((x, old))
        for d, of in (-1, old), (1, seq):
            k = 0
            for s in of:
                n, t = self.uses[k].pop(s, 0), self.total[k]
                if n + d:
                    self.uses[k][s] = n + d
                if k and not n * (n + d):
                    self.size += d * NUM * 1024
                self.total[k] = t + d
                self.size += NLOG[t + d] - NLOG[t] + NLOG[n] - NLOG[n + d]
                k = past(s)
        for s in old:
            self.where[s].discard(x)
        for s in seq:
            self.where[s].add(x)
        if seq:
            self.seq[x] = seq

    def write(self, xs):
        """each x anew, and the pieces that are used now or no longer"""
        todo = [*xs]
        while todo:
            x = todo.pop()
            old, seq = self.seq.get(x, []), [] if isinstance(x, bytes) and not self.where[x] else self.spell(x)
            if seq != old:
                self.put(x, seq)
                todo += [s for s in {*old, *seq} if len(s) > 1 and (s in self.seq) != bool(self.where[s])]

    def back(self):
        for x, old in self.was[::-1]:
            self.put(x, old)

    def change(self, new, worse=0):
        """other pieces ((code, piece): its bits, None: no longer), if .size gets no more than so much worse by them"""
        size, cost, xs, self.was = self.size, {}, set(), []
        for (k, s), c in new.items():
            if c is None or s not in self.cost[k]:
                cost[k, s] = self.cost[k].pop(s, None)
                xs |= self.where[s]
            if c is not None and (k, s) in cost:
                self.cost[k][s] = c
                self.heads.update(s[:n] for n in range(2, len(s) + 1))
                i = self.all.find(s)
                while i >= 0:                         # (what it is in)
                    x = self.names[bisect.bisect(self.starts, i) - 1]
                    if x in self.seq:
                        xs.add(x)
                    i = self.all.find(s, i + 1)
        self.write(xs)
        if self.size <= size + worse:
            return True
        self.back()
        for (k, s), c in cost.items():
            self.cost[k].pop(s, None)
            if c is not None:
                self.cost[k][s] = c

    def settle(self, known=()):
        """what each piece costs by its uses now (known: others to have, dear), and all anew if that is smaller"""
        self.allow([{**dict.fromkeys(self.chars, 14 * 1024), **dict.fromkeys(known, bits(t) + 1024),
                     **{s: bits(t / n) for s, n in of.items()}} for of, t in zip(self.uses, self.total)])
        size, self.was = self.size, []
        self.write([*self.seq])
        if self.size > size:
            self.back()

    def grow(self):
        """the pieces that may be worth a place: the pairs side by side whose own piece saves the most bits, over and over"""
        known = {}
        while True:
            pairs, new = collections.defaultdict(lambda: [0, 0, 0]), []
            for x in range(len(self.texts)):
                k, was = 0, None
                for p in zip(self.seq[x], self.seq[x][1:]):
                    was = None if p == was and p[0] == p[1] else p      # ("---": one pair of '-', not two)
                    if was:
                        pairs[p][k] += 1
                    k = past(p[0])
            for (a, b), n in pairs.items():
                if sum(n) > 1 and a + b not in known:
                    other = self.cost[past(a)][b]
                    saves = sum(m * (self.cost[k][a] + other - bits(self.total[k] / m)) for k, m in enumerate(n) if m)
                    if saves > 3 * 1024:
                        new.append((-saves, a + b))
            if not new:
                return sorted(known)
            new = dict.fromkeys((s for _, s in sorted(new)[:8 + len(known) // 8]), 9 * 1024)
            known.update(new)
            self.allow([{**c, **new} for c in self.cost])
            self.write(range(len(self.texts)))
            self.settle(known)

    def search(self, known):
        rng = random.Random(1)

        def pick(of):
            return of[int(rng.random() * len(of))]

        for n in range(CHANGES):
            if n % 1000 == 0:
                self.settle()
                pieces = sorted(x for x in self.seq if isinstance(x, bytes))
            s, what, new = pick(pieces), rng.random(), {}
            ks = [k for k in range(3) if s in self.cost[k]]
            if what < 0.3:                            # one less
                new = {(k, s): None for k in ks}
            elif what < 0.45:                         # in one code more or less
                k = pick((1, 2))
                new = {(k, s): None if k in ks else 9 * 1024}
            elif what < 0.7:                          # one more: a known one or some characters of a text
                t = pick(self.texts)
                i = int(rng.random() * len(t))
                s = pick((pick(known), t[i:i + 2 + int(rng.expovariate(0.2))]))
                if len(s) > 1 and self.all.count(s) > 1:
                    new = dict.fromkeys(pick((((0, s),), ((0, s), (1, s)), ((0, s), (2, s)))), 11 * 1024)
            elif self.where[s]:                       # one longer, by what is beside it somewhere, or shorter
                seq = self.seq[pick(sorted(self.where[s], key=str))]
                i = seq.index(s) - pick((0, 1))
                to = seq[i] + seq[i + 1] if 0 <= i < len(seq) - 1 else pick((s[1:], s[:-1]))
                if len(to) > 1:
                    new = {(k, to): self.cost[k][s] for k in ks}
                    new.update({(k, s): None for k in ks} if pick((0, 1)) else {})
            # (a change for the worse now and then, less and less so: the way to a better one may be past it)
            self.change(new, int(-1024 * (1 - n / CHANGES) * math.log(1 - rng.random())))
        self.settle()


class Pack:
    """texts (bytes: letters as capitals' codes) packed: .digits[i] text i's, .own the longer pieces'; .count[k][n]: how
    many of code k's pieces have n + 1 digits (the last of the first's: those only the others have); .numbers: the
    others' orders. .groups: for each of the first's lengths how many pieces, where in .own, where in .runs: there, how
    many are characters, those, the fewest digits of a longer one, how many have as many, one more ..."""

    def __init__(self, texts):
        w = Writing(texts)
        w.search(w.grow())
        size = [lengths(of) for of in w.uses]
        seqs, own = [w.seq[i] for i in range(len(texts))], {s: seq for s, seq in w.seq.items() if isinstance(s, bytes)}
        long = {s: digits(seq, size) for s, seq in own.items()}
        every = {**{s: 99 for z in size for s in z}, **size[0]}         # (99: in the others only)
        order = [sorted(z, key=lambda s: (z[s], long.get(s, 0), s)) for z in (every, *size[1:])]
        at = {s: i for i, s in enumerate(order[0])}
        assert len(at) <= 1 << NUM, "too many pieces for their numbers"
        self.pieces = len(at)
        self.count = [[sum(w == n for w in z.values()) for n in range(1, max(z.values()) + 1)] for z in size]
        self.numbers = [at[s] for z in order[1:] for s in z]
        self.groups, self.runs, place = [], [], 0
        for w in (*range(1, len(self.count[0]) + 1), 99):
            of = [s for s in order[0] if every[s] == w]
            n = [long[s] for s in of if s in long]
            self.groups.append((len(of), place, len(self.runs)))
            self.runs += [len(of) - len(n), *(s[0] for s in of if s not in long)] if of else []
            self.runs += [n[0], *(n.count(i) for i in range(n[0], n[-1] + 1))] if n else []
            place += sum(n)
        assert max(self.runs) < 256 and self.groups[-1][2] < 256, "BPE_RUN or BPE_RUNS is past what a byte can say"
        assert max(map(len, self.count)) <= 9, "a code longer than bpe_next can read at once"
        self.count[0] = [g[0] for g in self.groups]
        code = []
        for z, o in zip(size, order):
            v, n, words = 0, 0, {}
            for s in o[:len(z)]:
                v <<= 2 * (z[s] - n)
                n = z[s]
                words[s] = [v >> 2 * i & 3 for i in range(n - 1, -1, -1)]
                v += 1
            code.append(words)

        def coded(seq):
            k, out = 0, []
            for s in seq:
                out += code[k][s]
                k = past(s)
            return out

        self.own = [d for s in order[0] if s in own for d in coded(own[s])]
        self.digits = [coded(seq) for seq in seqs]
        depth = {}
        for s in sorted(own, key=len):
            depth[s] = 1 + max(depth.get(x, 0) for x in own[s])
        self.stack = max(depth.values())

    def packed_numbers(self):
        v = sum(n << NUM * i for i, n in enumerate(self.numbers))
        return list(v.to_bytes(len(self.numbers) * NUM // 8 + 2, "little"))

    def read(self, data, n, own):
        """as bpe_next: the characters from digit n on, up to a 0, and the place past it (own: where the pieces are)"""
        out, stack, k, end = bytearray(), [], 0, None
        while True:
            v = s = 0
            for m in self.count[k]:
                v = v << 2 | data[n >> 2] >> (~n & 3) * 2 & 3
                n += 1
                if v < m:
                    break
                v -= m
                s += m
            s += v
            if k:
                s = self.numbers[s + (k > 1) * sum(self.count[1])]
            for m, p, i in self.groups:
                if s < m:
                    break
                s -= m
            chars = self.runs[i]
            if s >= chars:
                s, i, size = s - chars, i + chars + 2, self.runs[i + chars + 1]
                while s >= self.runs[i]:
                    s, p, i, size = s - self.runs[i], p + self.runs[i] * size, i + 1, size + 1
                stack.append((n, end))
                assert len(stack) <= self.stack
                n, k = own + p + s * size, 0
                end = n + size
                continue
            k = 1
            while n == end:                           # (the last of a longer piece, or of more than one)
                n, end = stack.pop()
                k = 2
            out.append(self.runs[i + 1 + s])
            if not out[-1]:
                return bytes(out), n
            k *= out[-1] in PAST
