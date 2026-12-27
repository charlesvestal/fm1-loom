/* SPDX-License-Identifier: MPL-2.0 */
/* The names (the engines', the effects', the pages', a knob's and its values'): packed with the help texts, 2 bytes to
 * point at one and none for those in a table. tools/gen_cards.py reads every NAMES(table, count, "a", "b", ...) and NM(id)
 * in app/, puts their texts in the pool (pages.c BPE_TEXT) and writes names_at.h: each one's place there.
 *   nm_at(table, i) the i-th name: a const char *, but into the pool, its bytes packed. Every text function (s_cat,
 *                   s_eq, hash_s, kv, ui_t, say, sp_text ...) takes one as it takes any text
 *   NM(low_cut)     "low cut" (a '_' for a space; NM(late_pc) "late %"), as a name_t: a struct's name; NM_NONE "-",
 *                   NM_BLANK ""; NM_IS_NONE(n): it is NM_NONE, nothing unpacked (not for a table's own "-")
 *   NM_CC(74)       "cc 74", a MIDI controller's name: txt() spells it
 *   TXT(n)          a name_t as nm_at() gives one; NAME_OF(s) the name_t of such a text
 *   T(low_cut)      "low cut" as nm_at() gives one: in place of the plain text, which would take its own bytes and a 4-byte
 *                   address in the code
 *   txt(s, b)       s to read by the character: unpacked into b (TXT_MAX) if it is packed, else s itself
 *   txt0(s)         its first letter (0: none, "")
 * NAMES_H(...): a table in a header; NAMES_EXT(table, count): one defined elsewhere; NAMES_RAM(k, table): a table of
 * texts made in RAM, the k-th of synth.c's NAMES_OWN.
 * Code that reads a packed name without txt() reads no text of its own: in the simulator it stops there.
 * The DSP's own tests (tests/host) have no pool: all of it is plain C there, a NM() or T() with its '_' (so in dsp/ T()
 * is for single words). */
#ifndef LOOM_NAMES_H
#define LOOM_NAMES_H
#include <stdint.h>
extern const char *const *const NAMES_OWN[];             /* synth.c: its tables made in RAM */

#if __has_include("names_at.h")                       /* the app's builds: tools/gen_cards.py ran */
typedef int16_t name_t;                               /* a text's place in the pool; signed, as the CPU loads 16 bits in */
typedef int16_t names_t;                              /* one short instruction. A table's place (nm_at() alone reads it) */
#ifdef PLAT_WEB                                       /* a packed text's address is its place in the pool: no memory of */
#define TXT_BASE (1u << 31)                           /* the FM-1's or a computer's is there, but the browser's is */
#else
#define TXT_BASE 0u
#endif
#define TXT_AT(at) ((const char *)((uintptr_t)TXT_BASE + (uintptr_t)(intptr_t)(int16_t)(at)))
#include "names_at.h"
#define NM(id) NM_##id
#define NM_IS_NONE(n) ((n) == NM_NONE)
#define TXT(n) TXT_AT(n)
#define T(id) TXT(NM(id))
#define NAME_OF(s) ((name_t)((uintptr_t)(s) - TXT_BASE))
#define NAMES_RAM0 0xFF00u
#define NM_CC0 0xFF00u                                /* (past every text's place) */
#define NM_CC(cc) ((name_t)(NM_CC0 + (cc)))
#define NAMES_RAM(k, t) ((names_t)(NAMES_RAM0 + (k)))
#define NAMES(t, n, ...) _Static_assert(t##_COUNT == (n), #t ": a name for each")
#define NAMES_H NAMES
#define NAMES_EXT(t, n) _Static_assert(t##_COUNT == (n), #t ": a name for each")
const char *nm_at(names_t t, uint32_t i);
const char *txt(const char *s, char b[static TXT_MAX]);
char txt0(const char *s);
#else
typedef const char *name_t;
typedef const char *const *names_t;
#define TXT_MAX 1
#define NM(id) #id
#define NM_NONE "-"
#define NM_IS_NONE(n) ((n)[0] == '-')
#define NM_BLANK ""
#define NM_CC(cc) ((void)(cc), "cc")
#define TXT(n) (n)
#define T(id) #id
#define NAME_OF(s) (s)
#define NAMES_RAM(k, t) (t)
#define NAMES(t, n, ...) const char *const t[n] = {__VA_ARGS__}
#define NAMES_H(t, n, ...) static NAMES(t, n, __VA_ARGS__)
#define NAMES_EXT(t, n) extern const char *const t[n]
static inline const char *nm_at(names_t t, uint32_t i) { return t[i]; }
static inline const char *txt(const char *s, char *b) { (void)b; return s; }
static inline char txt0(const char *s) { return s ? s[0] : 0; }
#endif
#endif
