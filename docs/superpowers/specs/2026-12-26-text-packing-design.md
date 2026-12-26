# Packed texts: every name and string in one pool (2026-12-26)

Before this, the help cards and the UI's longer strings were packed (128 byte pairs and back-references), and the names
were not: tables of `const char *` (4 bytes of address each) with their texts plain in flash. Now all of them are in one
pool, in a denser format. With the letters, stored more densely too, it frees 18.7 KB of flash and changes no pixel and no spoken word.

Files: `app/names.h` (the macros, and the short version of this), `tools/gen_cards.py` (finds the texts, writes the
headers), `tools/textpack.py` (the format), `app/pages.c` from `bpe_next()` to `nm_at()` (the reader).

## Working with it

There is nothing to maintain beside the C. A build reads the texts from the source, packs them and writes
`app/build/gen/cards.h` and `names_at.h` (not committed). About 4 s when a text changed, 0.1 s when none did.

| You want | Write |
| --- | --- |
| A table of names | `NAMES(TAIL_NAME, NTAIL, "cut", "1 beat", "1 bar", "2 bars");` and read it with `nm_at(TAIL_NAME, i)`. In a header `NAMES_H`, to use one defined elsewhere `NAMES_EXT` |
| A struct's name | a `name_t` field, `NM(low_cut)` in it ("low cut"), `TXT(p->name)` to read it |
| A short text in the code | `T(low_cut)`, anywhere a `const char *` goes to a text function. `_` is a space, a last `_pc` is " %" |
| A text with punctuation, or a long one | a line in `gen_cards.py`: `('S_NO_FILTER', ': no filter. Choose one on Filter')`, then `TXT(S_NO_FILTER)`. `STRS_CORE` is in every build, `STRS_CARD` in the SD Card one, `STRS_OPT` in those with a USB drive or host |
| To change a text | change it where it is written |
| A MIDI controller's name | `NM_CC(74)`, a `name_t` that reads "cc 74": spelled in code, no text of its own |
| A one-off, a symbol, the simulator's own | `"plain"` still works everywhere. It costs its bytes, and its address in the code |

`app/words.tsv` is as before: it holds words, not places, so it changes only when what is said does.

What stops a mistake:

| Mistake | What happens |
| --- | --- |
| A table with a name too many or too few | the compiler: `TAIL_NAME: a name for each` |
| A macro or an expression among a table's names | `gen_cards.py`: `pages.c: TAIL_NAME has more than plain texts` |
| A character that the pool has no code for (`é`, `[`, `_`) | `gen_cards.py`: `not a character of the pool's: 'cut é'` |
| `T(X)` where X is also a macro | the compiler: `undeclared identifier 'NM_8'`. Make it an `S_` string |
| A text that would not read back exactly, in any build's pool | `gen_cards.py` stops: it reads every one back |
| **A packed text read by the character without `txt()`** | **the simulator crashes at once; the FM-1 shows garbage. Nothing sees it at build time** |

The last one is the thing to look for in a review. A function that only hands a text on (`s_cat`, `kv`, `ui_t`, `say`,
`sp_text` ...) needs nothing. One that does `s[0]`, `*s++` or `strcmp`, and any call into `base/`, needs
`txt(s, buf)` (`char buf[TXT_MAX]`) or `txt0(s)` first.

## How it works

**A place is an address.** `T(low_cut)` is a `const char *` whose value is the text's place in the pool, 16 signed bits:
an address within 32 K of 0. No memory is there on the FM-1, nor on a computer; for the browser's build, where it is,
2^31 is added. So `txt_packed(s)` is one comparison, a text function takes packed and plain texts alike, and a struct
keeps a name in 2 bytes. NULL stays NULL: the generator checks that no text is at place 0.

**A place costs what the CPU needs to load it**: 2 bytes up to 255, 4 for the rest of the signed 16 bits, 6 past those
(why they are signed). So the 40 strings that the code says most lie first in the pool ("off", "on", " of " ...).

**A table is a run.** Its texts lie one after another, so it needs no address but the first. `nm_at(t, i)` reads past `i`
texts, and goes on from the last one asked for, so that a list costs one pass. Two equal tables are one run.

**A text is pieces.** A piece is a character or two smaller pieces: `PATTERN`, `ING`, ` TO `. There are 880. Each is
written in a prefix code, the most used in the fewest digits, a digit being 2 bits. There are two codes: one for what
comes after a letter or a digit, one for the rest, because what is likely differs. "attack" is two pieces, `ATTACK` and the end:
6 digits, 1.5 bytes for 7.

**A word is stored once, whatever its casing**, and what is all in capitals is set where it is used. `T(LOW_CUT)` and
`T(low_cut)` are one text in the pool with two places: the second is `BPE_UP` further, past the pool's end, and the
reader raises what it reads from there. Only a text that mixes casings has it inside: a code before a letter says "a
capital", another "a word in capitals". The casing that shows is what the source says: SEL lists keep names in capitals
and values in lowercase.

**A string that ends another is that one's end**, when it starts a word there.

**The parts** are in the order of the builds: what all have, what only the SD Card build has, what only USB drive, host
and diagnostic builds have. A build leaves out what it does not use.

`textpack.py` picks the pieces greedily (the pair that saves the most bits, all texts written anew every 30), then for
20 rounds drops those that do not pay for their place. The output depends only on the texts.

The texts: 2,987 (29.3 KB with their ends), 2,185 of them different (24.8 KB). Packed: 8,940 B of text, 2,458 B of dictionary, 24 B of code
lengths.

## The letters

The five faces (Barlow Semi Condensed, 16 greys) took 13.2 KB of the image: the pixels Huffman-coded by the one before,
and 7 bytes of tables a letter. `tools/gen_font.py` writes them more densely now, `loom_text()` in `app/gfx_loom.c`
decodes them as it draws. No letter is left out and no pixel differs.

- **Pixels** are yes/no choices in a range coder: is it the one above it? if not, 0? else 15? else its 4 bits. The
  chances come from one table for all faces (285 B), by what lies at the left, above and above left.
- **Tables** are a byte a letter (how long its bits are) and 5 bits (its advance). Its box is in the coded bits.
- The biggest face's data is in the resource region, as before, and its tables now too.
- Letters wholly above the strip being drawn are skipped by their length. They were decoded and thrown away; this pays
  for the slower decoder: on an FM-1, drawing takes as long as without the change (list, page and knob tour, above).

| Face | Before | Now |
| --- | ---: | ---: |
| XS, 12 px | 2,646 B | 1,731 B |
| S, 15 px | 3,170 B | 2,107 B |
| B, 15 px bold | 3,250 B | 2,080 B |
| M, 23 px, no lowercase | 3,471 B | 2,191 B |
| L, 31 px (and 6,514 B in the region, now 4,323 B) | 665 B | 0 B |
| The chances | | 285 B |

**Leaving out letters that no text uses** gives little and is not safe: names of samples, presets, kits and SD Card files
reach every face, with any character. The 14 marks that no fixed text has are 804 B in XS, S and B, the 19 that M would
not need 548 B; a preset called "a&b" would show "a?b". `DROPPED` in `gen_font.py` does it, if wanted. 8 greys instead
of 16 would be 1,408 B, with slightly different edges.

## What it saves

Exact, against `main` (`8abaf54`), release images (`main` is 582,100 B and 670,700 B):

| | Standard | SD Card |
| --- | ---: | ---: |
| `main` | 582,100 B | 670,700 B |
| Names packed with the help texts, new format | -10,508 B | -10,352 B |
| One set of text functions | -740 B | -700 B |
| Texts in the code | -2,020 B | -2,012 B |
| A place in 16 signed bits | -268 B | -348 B |
| Casing where a text is used | -48 B | -44 B |
| The texts said most first | -148 B | -144 B |
| "cc 0" to "cc 119" spelled in code | -380 B | -388 B |
| The letters | -4,676 B | -4,680 B |
| **All** | **-18,788 B** | **-18,668 B** |

Inside the first three, measured one at a time while building it (Standard, before the rebase onto this `main`, so
the sum is 116 B off):

| Step | Saves |
| --- | ---: |
| Tables of names in the pool, no addresses | 4,176 B |
| Casing as codes | 992 B |
| 2-byte names in structs, equal tables once | 2,128 B |
| Prefix codes in place of bytes | 3,372 B |
| One set of text functions | 724 B |
| Texts in the code, the samples' names; the 303's names that nothing read | 2,052 B |
| Asking less often for the same names | -60 B |

## What was tried

Casing, all in the final format (text and dictionary):

| Way | Size | |
| --- | ---: | --- |
| Exact, no rule | 12,951 B | "Project" and "project" share nothing |
| A code: the next letter is a capital | 13,148 B | worse: PATTERN needs seven |
| + a code: a word in capitals | 11,816 B | |
| + a code: the whole text in capitals | 11,810 B | |
| Word codes, texts all in capitals by their place | 11,527 B | the first step |
| **Word codes, texts all in capitals from the lowercase ones** | **11,362 B** | **chosen**: a second place, which the source's casing picks |
| + a text's first letter a capital by its place | 11,338 B | built: 12 B less in the image, as such a text can end no other |
| + words in capitals inside a sentence free of cost | 11,215 B | a bound: nothing does that for free |
| No casing at all | 10,989 B | the floor |

The format, on the texts of this branch:

| Way | Size | |
| --- | ---: | --- |
| **2-bit digits, two codes** | **11,537 B** | **chosen** |
| 1-bit digits | 11,481 B | 56 B less, but 71,244 places: no longer 2 bytes for one |
| 3-bit digits | 11,902 B | |
| 4-bit digits | 12,421 B | |
| One code | 12,133 B | |
| Three codes | 35 B less text | its third table costs more than that |
| Pieces kept from 14 bits saved, or from 24 (18 chosen) | 11,608 B, 11,637 B | |
| No shared endings | 12,040 B | |

Left out:

- **Texts cut into parts that point at other texts**, each part cased as a whole: 134 B at most with 16-bit places and an
  8-bit code (102 parts), before the code to read them. A phrase said twice is a piece already, whose code is shorter
  than a place. Only shared ends, with the pieces chosen again: 48 to 68 B, about what their code takes.
- **Copies of earlier phrases on top of the pieces**: about 220 B by a model, before the code to read them.
- **Texts in the resource region**, as the help cards' were for a while: 1,664 B are free in it on Standard, 560 B on SD
  Card. A build without the region would have no texts.
- **Arithmetic coding**: 128 B at most with these pieces (the text is 8,984 B, its entropy 8,856 B), before its code.
- **A general compressor** (zlib 10,484 B, xz 9,791 B for all in one block): a text could not be read alone, and all of
  it unpacked is 25 KB of RAM.
- **One-letter texts and symbols** in the pool: 36 to 52 B each way, for code that is harder to read.
- **Longer words with it.** The wording is a change of its own.

## What it costs

- **Time to draw.** Measured on an FM-1 with a timer around the UI's frame, the same tour twice: a frame while pages are
  changed takes 2.7 ms instead of 2.1 to 2.4, while a list is scrolled 7.7 instead of 7.1, while a knob turns 2.5 instead
  of 2.0 to 2.1.
- **Time for the sound.** None. The audio unpacks nothing: a count inside `app_render()` stayed at 0 through all 207 scenarios. (It did at first: `menv_target_ok()`, which a mod envelope or an
  LFO on a knob asks at each block, read a name's first letter to see "-". It compares the place now, `NM_IS_NONE()`.)
- **Stack.** The main stack's deepest use on an FM-1 grew by 208 B; 9,484 B are never used.
- **RAM.** None: 16 B more are free (24 B on SD Card).
- **A rule to know**: `txt()` before reading a letter (above).

## How it was checked

- 456 screenshots of all scenarios and both layout sweeps, and 52 page shots in both type sizes: identical to `main`'s.
- 11,441 lines of the screen reader in a long scripted run: identical. The words' id is the same.
- `tests/run_tests.sh`, `tests/card/run.sh`; both simulators under AddressSanitizer.
- Each commit builds and passes the same comparisons.
- An independent review: every packed text followed through the compiler's own intermediate code to each place that
  reads it, in both simulators, four FM-1 builds and the browser's (four planted mistakes were all found); each text
  unpacked at every limit into a buffer of just that size; 400,000 `nm_at()` in random order; every text of `app/`
  compared with `main`'s. Nothing found that this brings in.
- An FM-1, both versions with the same songs and tests: six screens the same to the pixel, every page and list opened,
  no dropout, guard trip or crash. The CPU in eight songs, light to very dense: within 0.5 points (82.9 % at the densest,
  82.8 % before), or less. In a sweep of 13 engines: +0.2 points on average, +0.5 at most.

## Checkpoints

Each is a branch of `gabrii/fm1-loom-control` on `main` (`8abaf54`), built, compared and run on an FM-1, to pick up and
push further on its own. Sizes are those of the release images.

| Branch | What it adds | Standard | SD Card |
| --- | --- | ---: | ---: |
| (`main`) | | 582,100 B | 670,700 B |
| `pack-names-1-casing-marks` | the pool, the text functions, the texts in the code; capitals marked in the texts | 568,832 B | 657,636 B |
| `pack-names-2-casing-at-use` | signed places, casing chosen where a text is used, the most said texts first | 568,368 B | 657,100 B |
| `pack-names-3-letters` | the controllers' names spelled in code; the fonts' letters in a denser format | 563,312 B | 652,032 B |
| `fonts-packed` | the fonts alone, without any packed text: -4.6 KB | 577,496 B | 666,100 B |

Built or modelled, and without a branch as they were not worth one: a text's first letter a capital by its place
(built, -12 B), and what is under "Left out" above (modelled).

## For a reviewer

Worth a hard look:

1. Any read of a text by the character that lacks `txt()`, above all code only in the SD Card or USB host builds, and
   calls into `base/`. The one missed at first was `mapp_call()`, in the SD Card build only.
2. Buffers: every `txt()` buffer is `TXT_MAX`; a shorter one is an overflow.
3. `nm_at()`'s memory of its last call is static: right only while the main loop alone calls it. The audio must not (it
   does not, see above); `txt()` and `txt0()` keep nothing between calls. Two tables that `synth_prepare()` and the audio
   may ask for are made with it when first needed (`eknob_init()`, `fact_init()`): `app_init()` has made both before the
   sound starts, in both builds (checked).
4. The browser's build: compiled with a stand-in for zig, and its addresses tried in the simulator, but not run. There
   `TXT(0)` is not NULL (its addresses start at 2^31): keep a missing name as `NM_NONE` or a NULL text, as now.

Where more could be, none of it measured yet:

- The dictionary is 2,530 B, 10 bits a number. Halves could be written relative to their piece.
- `gen_cards.py` splits texts between `S_` strings and `T()`. One way for both would be simpler; `T()` cannot hold
  punctuation.
- A check at build time for `s[0]` on a `const char *` that may be packed (a type of its own for packed texts would do
  it, and touch every text function).
