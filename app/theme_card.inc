/* SPDX-License-Identifier: MPL-2.0 */
/* The card build's palettes (included by pages.c): the files beside PROJ and FACTORY, one palette in RAM. The name
 * under the knob follows the turn; the palette is read when the knob rests (app.c). selected.txt stays on the card
 * so a theme's place in the list can change without changing what was picked. */
#define THEME_DIR CS_DIR "/THEMES"
#define THEME_ID_MAX 24u
#define THEME_FILE_MAX 192u
#define THEME_PREF THEME_DIR "/selected.txt"
#define THEME_BAK THEME_DIR "/selected.bak"
#define THEME_TMP THEME_DIR "/selected.new"
#define THEME_SETTLE_MS 220u
static theme_t card_theme;
static char card_theme_id[THEME_ID_MAX + 1u];          /* (the applied palette's name) */
static char card_theme_cursor[THEME_ID_MAX + 1u];      /* (the knob's name while turning, or on a bad file) */
static uint8_t card_theme_ok, card_theme_any, card_theme_pending;
static uint8_t card_theme_unsaved;                   /* (its palette in RAM, its name not written) */
static uint32_t card_theme_turn;

static int theme_card_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}
static const char *theme_card_skip(const char *p, const char *end)
{
    while (p != end && theme_card_space(*p))
        ++p;
    return p;
}
static int theme_card_id_ok(const char *p, const char *end)
{
    if (p == end || (size_t)(end - p) > THEME_ID_MAX)
        return 0;
    for (; p != end; ++p) {
        const char c = *p;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return 0;
    }
    return 1;
}
static int theme_card_hex(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}
static int theme_card_share(const char **p, const char *end, uint8_t *out)
{
    const char *s = theme_card_skip(*p, end);
    unsigned v = 0, n = 0;
    while (s != end && *s >= '0' && *s <= '9') {
        if (++n > 2u)
            return 0;
        v = v * 10u + (unsigned)(*s++ - '0');
    }
    if (!n || v > 16u || (s != end && !theme_card_space(*s)))
        return 0;
    *out = (uint8_t)v;
    *p = s;
    return 1;
}
static int theme_card_parse(const char *p, const char *end, theme_t *t)
{
    static const char magic[] = "LOOMTHEME1";
    uint16_t *const out[] = {&t->bg, &t->panel, &t->panel2, &t->line, &t->faint, &t->dim,
                             &t->text, &t->now_m, &t->rec, &t->aux};
    if ((size_t)(end - p) <= sizeof magic - 1u || memcmp(p, magic, sizeof magic - 1u) ||
        !theme_card_space(p[sizeof magic - 1u]))
        return 0;
    p += sizeof magic - 1u;
    for (unsigned i = 0; i < 10u + NTRK; ++i) {
        unsigned rgb = 0;
        p = theme_card_skip(p, end);
        if (end - p < 7 || *p++ != '#')
            return 0;
        for (unsigned j = 0; j < 6u; ++j) {
            int h = theme_card_hex(*p++);
            if (h < 0)
                return 0;
            rgb = (rgb << 4) | (unsigned)h;
        }
        if (p == end || !theme_card_space(*p))
            return 0;
        *(i < 10u ? out[i] : &t->ink[i - 10u]) = RGB(rgb >> 16, (rgb >> 8) & 255u, rgb & 255u);
    }
    return theme_card_share(&p, end, &t->tint) && theme_card_share(&p, end, &t->mid) &&
           theme_card_skip(p, end) == end;
}
static int theme_card_read(const char *path, char *buf, UINT cap)    /* (a full buffer: too long) */
{
    FIL f;
    UINT n = 0;
    if (f_open(&f, path, FA_READ) != FR_OK)
        return -1;
    const int ok = f_read(&f, buf, cap, &n) == FR_OK;
    return f_close(&f) == FR_OK && ok && n < cap ? (int)n : -1;
}
static char theme_card_lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : c;
}
static int theme_card_cmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        ++a, ++b;
    return (unsigned char)*a - (unsigned char)*b;
}
/* The next name in either direction (an empty anchor: the first or last). The list isn't held in RAM; the scan
 * reads directory entries only. */
static int theme_card_neighbour(const char *anchor, int d, char *best)
{
    DIR dir;
    FILINFO fi;
    best[0] = 0;
    FRESULT rc = f_opendir(&dir, THEME_DIR);
    if (rc != FR_OK)
        return rc == FR_NO_PATH || rc == FR_NO_FILE ? 0 : -1;
    while ((rc = f_readdir(&dir, &fi)) == FR_OK && fi.fname[0]) {
        unsigned n = 0;
        if (fi.fattrib & (AM_DIR | AM_HID | AM_SYS))
            continue;
        while (n < sizeof fi.fname && n <= THEME_ID_MAX + 4u && fi.fname[n])
            ++n;
        if (n >= sizeof fi.fname || n < 5u || n > THEME_ID_MAX + 4u || fi.fname[n - 4u] != '.' ||
            theme_card_lower(fi.fname[n - 3u]) != 't' || theme_card_lower(fi.fname[n - 2u]) != 'h' ||
            theme_card_lower(fi.fname[n - 1u]) != 'm' || !theme_card_id_ok(fi.fname, fi.fname + n - 4u))
            continue;
        n -= 4u;
        fi.fname[n] = 0;
        for (unsigned k = 0; k < n; ++k)
            fi.fname[k] = theme_card_lower(fi.fname[k]);
        if ((!*anchor || d * theme_card_cmp(fi.fname, anchor) > 0) &&
            (!*best || d * theme_card_cmp(fi.fname, best) < 0))
            memcpy(best, fi.fname, n + 1u);
    }
    const FRESULT closed = f_closedir(&dir);
    return rc == FR_OK && closed == FR_OK ? (*best != 0) : -1;
}
static int theme_card_file(const char *id, theme_t *next)
{
    static const char dir[] = THEME_DIR "/";
    char buf[THEME_FILE_MAX + 1u], path[sizeof dir + THEME_ID_MAX + sizeof ".thm" - 1u];
    unsigned n = 0;
    while (n < THEME_ID_MAX && id[n])
        ++n;
    if (id[n] || !theme_card_id_ok(id, id + n))
        return 0;
    memcpy(path, dir, sizeof dir - 1u);
    memcpy(path + sizeof dir - 1u, id, n);
    memcpy(path + sizeof dir - 1u + n, ".thm", sizeof ".thm");
    const int len = theme_card_read(path, buf, sizeof buf);
    return len >= 0 && theme_card_parse(buf, buf + len, next);
}
static int theme_card_read_id(const char *path, char *id)
{
    char buf[THEME_ID_MAX + 3u];
    int n = theme_card_read(path, buf, sizeof buf);
    while (n > 0 && (buf[n - 1] == '\r' || buf[n - 1] == '\n'))
        --n;
    if (n <= 0 || !theme_card_id_ok(buf, buf + n))
        return 0;
    for (int k = 0; k < n; ++k)
        id[k] = theme_card_lower(buf[k]);
    id[n] = 0;
    return 1;
}
static int theme_card_save_id(const char *id)
{
    FIL f;
    FILINFO fi;
    UINT n = 0, wrote = 0;
    while (id[n])
        ++n;
    if (f_open(&f, THEME_TMP, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return 0;
    const int ok = f_write(&f, id, n, &wrote) == FR_OK && wrote == n;
    if (f_close(&f) != FR_OK || !ok)
        return 0;
    FRESULT rc = f_stat(THEME_PREF, &fi);
    if (rc == FR_OK) {
        if (fi.fattrib & AM_DIR)
            return 0;
        rc = f_unlink(THEME_BAK);
        if ((rc != FR_OK && rc != FR_NO_FILE) || f_rename(THEME_PREF, THEME_BAK) != FR_OK)
            return 0;
    } else if (rc != FR_NO_FILE)
        return 0;
    if (f_rename(THEME_TMP, THEME_PREF) != FR_OK)
        return 0;                                   /* keep previous selector in .bak */
    f_unlink(THEME_BAK);
    return 1;
}
static void theme_card_apply(const char *id, theme_t *next)
{
    unsigned k = 0;
    do {
        card_theme_id[k] = id[k];
    } while (id[k++]);
    next->name = card_theme_id;
    card_theme = *next;
    card_theme_ok = 1;
}
static void theme_card_clear(void)
{
    card_theme_ok = card_theme_any = card_theme_pending = card_theme_unsaved = 0;
    card_theme_cursor[0] = 0;
}
static void theme_card_mount(void)
{
    char id[THEME_ID_MAX + 1u];
    theme_t next = {0};
    card_theme_any = theme_card_neighbour("", 1, id) > 0;
    if (card_theme_any && (theme_card_read_id(THEME_PREF, id) || theme_card_read_id(THEME_BAK, id)) &&
        theme_card_file(id, &next))
        theme_card_apply(id, &next);
}
