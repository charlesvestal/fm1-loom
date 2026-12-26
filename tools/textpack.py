# SPDX-License-Identifier: MPL-2.0
"""The packing of LOOM-8's texts (gen_cards.py; the firmware unpacks them: app/pages.c bpe_next).

A text is written as pieces: a character, or a pair of pieces (its halves), so that a word used often is one piece.
A piece is written in a prefix code of 2-bit digits, the ones used most in the fewest. There are two codes: one for what
comes past a letter or a digit, one for the rest (a text's start, past a space ...): what is likely there differs.
A code is canonical: how many pieces have each length says it whole. The first's pieces are numbered in its order; the
second's order is a table.

pack() chooses the pieces: from single characters up, the pair whose piece saves the most bits, the texts now and then
written anew in the pieces that cost least; then the pieces that do not pay for their place are dropped again."""
import collections
import heapq
import math

NUM = 10                                # the bits of a piece's number in the tables: two for a piece, one for its place
NONE = (1 << NUM) - 1                   # in the second code. A character's second half: none
START = 18.0                            # the least a new piece saves, in bits (its two halves cost 20; the pieces that
                                        # it leads to may save more, and refine() drops those that did not)


PAST = frozenset(range(48, 58)) | frozenset(range(65, 91))


def past(s):
    """the code of what follows the piece s"""
    return int(s[-1] in PAST)


def nlog(x):
    return x * math.log2(x) if x > 0 else 0.0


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


def uses(seqs):
    out = ({}, {})
    for seq in seqs:
        k = 0
        for s in seq:
            out[k][s] = out[k].get(s, 0) + 1
            k = past(s)
    return out


def spell(texts, cost, k=0):
    """each text in the pieces that cost least (cost[k]: a piece's bits in code k): its bits, its pieces"""
    starts = {s[:n] for c in cost for s in c for n in range(1, len(s) + 1)}
    for text in texts:
        n = len(text)
        best, to = [0.0] * (n + 1), [0] * n
        for i in range(n - 1, -1, -1):
            c, best[i], j = cost[past(text[i - 1:i]) if i else k], 1e9, i + 1
            while j <= n and text[i:j] in starts:
                w = c.get(text[i:j])
                if w is not None and w + best[j] < best[i]:
                    best[i], to[i] = w + best[j], j
                j += 1
        out, i = [], 0
        while i < n and to[i]:
            out.append(text[i:to[i]])
            i = to[i]
        yield best[0], out


def grow(texts):
    """the texts in pieces, and each pair's halves"""
    chars = sorted({t[i:i + 1] for t in texts for i in range(len(t))})
    halves, seqs, new = {}, [[t[i:i + 1] for i in range(len(t))] for t in texts], 0
    while True:
        if new % 30 == 0:                             # (the texts anew, in the pieces there are)
            for _ in range(2 if new else 0):
                cnt = uses(seqs)
                cost = [{s: math.log2(max(1, sum(c.values()))) + 1 for s in (*chars, *halves)} for c in cnt]
                for w, c in zip(cost, cnt):
                    w.update((s, math.log2(sum(c.values()) / n)) for s, n in c.items())
                seqs = [x for _, x in spell(texts, cost)]
            cnt, pairs, where = ({}, {}), {}, collections.defaultdict(set)
            for i, seq in enumerate(seqs):
                count(cnt, pairs, seq, 1, where, i)
        total = [sum(c.values()) for c in cnt]
        most, pick = START, None
        for (a, b), n in pairs.items():
            t = n[0] + n[1]
            if t < 2 or 40 * t + START < most:
                continue
            y, known = past(a), a + b in halves
            at_most = t * (math.log2(total[y] / cnt[y][b]) + 3) + known * START + sum(
                n[k] * math.log2(total[k] / cnt[k][a]) for k in (0, 1) if n[k])
            if at_most < most:
                continue
            g = known * START                         # (its place is paid already)
            for k in (0, 1):
                d = {a: -n[k], a + b: n[k]} if n[k] else {}
                if k == y:
                    d[b] = d.get(b, 0) - t
                g += nlog(total[k]) - nlog(total[k] + sum(d.values()))
                g += sum(nlog(cnt[k].get(s, 0) + x) - nlog(cnt[k].get(s, 0)) for s, x in d.items())
            if g > most + 1e-6:
                most, pick = g, (a, b)
        if not pick:
            return seqs, halves, chars
        a, b = pick
        halves.setdefault(a + b, pick)
        for i in sorted(where.pop(pick)):
            seq, out, j = seqs[i], [], 0
            count(cnt, pairs, seq, -1)
            while j < len(seq):
                if seq[j] == a and seq[j + 1:j + 2] == [b]:
                    out.append(a + b)
                    j += 2
                else:
                    out.append(seq[j])
                    j += 1
            seqs[i] = out
            count(cnt, pairs, out, 1, where, i)
        new += 1


def count(cnt, pairs, seq, n, where=None, i=0):
    """a text's pieces and pairs of them counted n times more, by the code that the piece, the pair's first, is in"""
    k, was, last = 0, None, None
    for s in seq:
        if was is not None:
            p = was, s
            if p == last and was == s:                # ("---": one pair of '-', not two)
                last = None
            else:
                pairs.setdefault(p, [0, 0])[at] += n
                last = p
                if where is not None:
                    where[p].add(i)
        cnt[k][s] = cnt[k].get(s, 0) + n
        was, at, k = s, k, past(s)


def pieces(cnt, halves):
    """the pieces used and the halves they need"""
    out, todo = set(), [*cnt[0], *cnt[1]]
    while todo:
        s = todo.pop()
        if s not in out:
            out.add(s)
            todo += halves[s] if len(s) > 1 else ()
    return out


def bits(seqs, halves):
    cnt = uses(seqs)
    return (sum(2 * n * w for c in cnt for (_, n), w in zip(sorted(c.items()), (x for _, x in sorted(lengths(c).items()))))
            + (2 * len(pieces(cnt, halves)) + len(cnt[1])) * NUM)


def refine(texts, seqs, halves, chars):
    """the pieces that do not pay for their place dropped, the texts anew in the rest: the best of 20 rounds"""
    best = (bits(seqs, halves), seqs)
    for _ in range(20):
        cnt = uses(seqs)
        cost = [{s: w + math.log2(sum(c.values()) / c[s]) / 2 for s, w in lengths(c).items()} for c in cnt]
        inside = collections.Counter(h for s in pieces(cnt, halves) if len(s) > 1 for h in halves[s])
        drop = []
        for s in sorted(s for s in {*cnt[0], *cnt[1]} if len(s) > 1):
            g = [0.0, 0.0]
            for k in (0, 1):
                w = cost[k].pop(s, None)
                if w is not None:
                    g[k] = cnt[k][s] * (other(s, cost, k) - w) - k * NUM
                    cost[k][s] = w
            if sum(g) < (0 if inside[s] else 2 * NUM):
                drop.append((sum(g) - (0 if inside[s] else 2 * NUM), s, (0, 1)))
            else:
                drop += [(g[k], s, (k,)) for k in (0, 1) if g[k] < 0]
        drop.sort()
        for _, s, ks in drop[:max(4, len(drop) // 2)]:
            for k in ks:
                cost[k].pop(s, None)
        for c in cost:
            for s in chars:
                c.setdefault(s, 14)
        seqs = [x for _, x in spell(texts, cost)]
        b = bits(seqs, halves)
        if b < best[0]:
            best = (b, seqs)
    return best[1]


def other(text, cost, k):
    """the bits of a piece's characters in other pieces, in code k at first (spell() for one short text)"""
    best = [0.0]
    for i in range(len(text) - 1, -1, -1):
        c = cost[past(text[i - 1:i]) if i else k]
        best.insert(0, min((c[text[i:j]] + best[j - i - 1] for j in range(i + 1, len(text) + 1) if text[i:j] in c), default=1e9))
    return best[0]


class Pack:
    """texts (bytes: letters as capitals' codes) packed: .digits[i] text i's; .count[k][n]: how many of code k's pieces
    have n + 1 digits; .numbers: the second code's pieces in its order, then every piece's two halves"""

    def __init__(self, texts):
        seqs, halves, chars = grow(texts)
        seqs = refine(texts, seqs, halves, chars)
        cnt = uses(seqs)
        size = [lengths(c) for c in cnt]
        order = [sorted(w, key=lambda s: (w[s], len(s) > 1, s)) for w in size]
        order[0] += sorted(pieces(cnt, halves) - set(order[0]), key=lambda s: (len(s) > 1, s))
        at = {s: i for i, s in enumerate(order[0])}
        assert len(at) < NONE, "too many pieces for their numbers"
        self.pieces = len(at)
        self.count = [[sum(w == n for w in s.values()) for n in range(1, max(s.values()) + 1)] for s in size]
        self.second = len(order[1])
        self.numbers = [at[s] for s in order[1]]
        for s in order[0]:
            self.numbers += [at[h] for h in halves[s]] if len(s) > 1 else [s[0], NONE]
        code = []
        for k in (0, 1):
            v, n, words = 0, 0, {}
            for s in order[k][:len(size[k])]:
                v <<= 2 * (size[k][s] - n)
                n = size[k][s]
                words[s] = [v >> 2 * i & 3 for i in range(n - 1, -1, -1)]
                v += 1
            code.append(words)
        self.digits = []
        for seq in seqs:
            k, out = 0, []
            for s in seq:
                out += code[k][s]
                k = past(s)
            self.digits.append(out)
        depth = {}
        for s in sorted(at, key=len):
            depth[s] = 1 + max(depth[halves[s][0]] - 1, depth[halves[s][1]]) if len(s) > 1 else 1
        self.stack = max(depth.values()) + 2

    def packed_numbers(self):
        v = sum(n << NUM * i for i, n in enumerate(self.numbers))
        return list(v.to_bytes(len(self.numbers) * NUM // 8 + 2, "little"))

    def read(self, data, n):
        """as bpe_next: the characters from digit n on, up to a 0, and the place past it"""
        out, stack, k = bytearray(), [], 0
        while True:
            if stack:
                s = stack.pop()
            else:
                v = s = i = 0
                while True:
                    v = v << 2 | data[n >> 2] >> (~n & 3) * 2 & 3
                    n += 1
                    if v < self.count[k][i]:
                        break
                    v -= self.count[k][i]
                    s += self.count[k][i]
                    i += 1
                s += v
                if k:
                    s = self.numbers[s]
            a, b = self.numbers[self.second + 2 * s:][:2]
            if b != NONE:
                stack += [b, a]
                assert len(stack) <= self.stack
                continue
            out.append(a)
            if not a:
                return bytes(out), n
            k = past(out)
