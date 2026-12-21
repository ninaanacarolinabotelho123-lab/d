/* Together Play - chat, amigos e biblioteca de jogos para PS2 (gsKit + libpad).
 * Interface suave: fonte Inter anti-aliased, cantos arredondados, avatares redondos. */
#include <tamtypes.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <libpad.h>
#include <libmc.h>
#include <libcdvd.h>
#include <sbv_patches.h>
#include <dirent.h>
#include <ctype.h>
#include "qrcodegen.h"
/* flags de abertura do cartão de memória (iguais aos do FIO) */
#define FIO_O_RDONLY 0x0001
#define FIO_O_WRONLY 0x0002
#define FIO_O_CREAT  0x0200
#define FIO_O_TRUNC  0x0400
#include "assets.h"
#include "avatars.h"

#define SCR_W 640
#define SCR_H 448
#define C(r,g,b) GS_SETREG_RGBAQ((r),(g),(b),0x80,0x00)

static GSGLOBAL *gs;
static GSTEXTURE atlas, avtex;
static char padBuf[256] __attribute__((aligned(64)));

#define COL_WHITE C(240,242,248)
#define COL_DIM   C(160,152,142)
#define COL_GREEN C(80,214,138)
#define COL_CARD  C(22,56,46)

/* ---------- temas ---------- */
typedef struct { const char *name; u32 bg, side, surf, surf2, line, acc; } Theme;
static const Theme themes[] = {
    { "Laranja", 0x120d09, 0x1c140e, 0x2a1e14, 0x3a2918, 0x4d3720, 0xff8a1f },
    { "Azul",    0x0a1020, 0x0f1832, 0x172646, 0x1f3361, 0x2a407a, 0x3d9bff },
    { "Roxo",    0x110d18, 0x1a1428, 0x241b38, 0x30244c, 0x3d2e5e, 0xa66bff },
    { "Vidro",   0x070b14, 0x0e1424, 0x161f35, 0x1f2b49, 0x2a3a5f, 0x4f8cff },
    { "Espaço",  0x04050a, 0x0a0c18, 0x131728, 0x1c2238, 0x272f4d, 0x5b8dff },
    { "Cristal", 0x0b1418, 0x112127, 0x182f37, 0x20404a, 0x2c5360, 0x55d6ff },
};
#define NTHEMES (int)(sizeof(themes)/sizeof(themes[0]))
static struct { u64 bg, bgtop, side, input, sel, line, accent; } th;
static int cur_theme = 0;
static u64 hexc(u32 h) { return C((h >> 16) & 255, (h >> 8) & 255, h & 255); }
static u32 lighten(u32 h, int d)
{
    int r = ((h >> 16) & 255) + d, g = ((h >> 8) & 255) + d, b = (h & 255) + d;
    if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
    return (r << 16) | (g << 8) | b;
}
static const u32 acc_colors[8] = { 0xff8a1f, 0x4f8cff, 0x3ddc84, 0xff6fa8, 0xa66bff, 0x55d6ff, 0xff5a5f, 0xffd23d };
static const char *acc_names[9] = { "Padrão", "Laranja", "Azul", "Verde", "Rosa", "Roxo", "Ciano", "Vermelho", "Amarelo" };
static int accent_idx = 0;
static void set_theme(int i)
{
    const Theme *t = &themes[cur_theme = i % NTHEMES];
    th.bg = hexc(t->bg); th.bgtop = hexc(lighten(t->side, 10)); th.side = hexc(t->side);
    th.input = hexc(t->surf); th.sel = hexc(t->surf2); th.line = hexc(t->line);
    th.accent = hexc(accent_idx > 0 ? acc_colors[accent_idx - 1] : t->acc);
}

/* ---------- primitivas ---------- */
static int nspr = 0;
static void chk(void) { if (++nspr > 700) { gsKit_queue_exec(gs); nspr = 0; } }
static void rect(int x1, int y1, int x2, int y2, u64 col)
{
    if (x2 <= x1 || y2 <= y1) return;
    gsKit_prim_sprite(gs, x1, y1, x2, y2, 0, col); chk();
}
static void tspr(int x, int y, int u, int v, int w, int h, u64 col)
{
    gsKit_prim_sprite_texture(gs, &atlas, x, y, u, v, x + w, y + h, u + w, v + h, 0, col); chk();
}

static const Circ *circ_for(int r)
{
    const Circ *best = &circs[0];
    for (int i = 0; i < N_CIRCS; i++) if (circs[i].r <= r) best = &circs[i];
    return best;
}
static void fill_circle(int cx, int cy, int r, u64 col)
{
    const Circ *c = circ_for(r); r = c->r;
    tspr(cx - r, cy - r, c->u, c->v, 2 * r, 2 * r, col);
}
static void rrect(int x, int y, int w, int h, int r, u64 col)
{
    int m = (w < h ? w : h) / 2;
    if (r > m) r = m;
    const Circ *c = circ_for(r); r = c->r;
    rect(x + r, y, x + w - r, y + h, col);
    rect(x, y + r, x + r, y + h - r, col);
    rect(x + w - r, y + r, x + w, y + h - r, col);
    tspr(x,         y,         c->u,     c->v,     r, r, col);
    tspr(x + w - r, y,         c->u + r, c->v,     r, r, col);
    tspr(x,         y + h - r, c->u,     c->v + r, r, r, col);
    tspr(x + w - r, y + h - r, c->u + r, c->v + r, r, r, col);
}
static void icon(int id, int x, int y, u64 col)
{
    tspr(x, y, icon_pos[id].u, icon_pos[id].v, ICON_SIZE, ICON_SIZE, col);
}

/* ---------- texto (UTF-8, fonte suave) ---------- */
static int utf8_next(const char **ps)
{
    const unsigned char *s = (const unsigned char *)*ps;
    int c = s[0];
    if (c < 0x80) { *ps += 1; return c; }
    if ((c & 0xE0) == 0xC0 && s[1]) { *ps += 2; return ((c & 0x1F) << 6) | (s[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && s[1] && s[2]) { *ps += 3; return ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); }
    *ps += 1; return '?';
}
static int utf8_put(char *d, int cp)
{
    if (cp < 0x80) { d[0] = (char)cp; return 1; }
    if (cp < 0x800) { d[0] = (char)(0xC0 | (cp >> 6)); d[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    d[0] = (char)(0xE0 | (cp >> 12)); d[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); d[2] = (char)(0x80 | (cp & 0x3F)); return 3;
}
static const Glyph *find_glyph(const Face *f, int cp)
{
    int lo = 0, hi = f->n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f->g[mid].cp == cp) return &f->g[mid];
        if (f->g[mid].cp < cp) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}
static int text_w(int face, const char *s)
{
    const Face *f = &faces[face]; int w16 = 0;
    while (*s) {
        const Glyph *g = find_glyph(f, utf8_next(&s));
        if (!g) g = find_glyph(f, '?');
        if (g) w16 += g->adv16;
    }
    return (w16 + 8) / 16;
}
static int draw_text(int face, int x, int y, u64 col, const char *s)
{
    const Face *f = &faces[face]; int pen = x * 16;
    while (*s) {
        const Glyph *g = find_glyph(f, utf8_next(&s));
        if (!g) g = find_glyph(f, '?');
        if (!g) continue;
        if (g->w) tspr((pen + 8) / 16 + g->bx, y + g->by, g->u, g->v, g->w, g->h, col);
        pen += g->adv16;
    }
    return (pen - x * 16 + 8) / 16;
}
static void text_c(int face, int cx, int y, u64 col, const char *s)
{
    draw_text(face, cx - text_w(face, s) / 2, y, col, s);
}
static void text_fit(int face, int x, int y, u64 col, const char *s, int maxw)
{
    char buf[96]; int n = 0;
    if (text_w(face, s) <= maxw) { draw_text(face, x, y, col, s); return; }
    const char *p = s;
    while (*p && n < 90) {
        const char *q = p; utf8_next(&q);
        char tmp[96]; memcpy(tmp, buf, n); memcpy(tmp + n, p, q - p); tmp[n + (q - p)] = 0;
        strcat(tmp, "…");
        if (text_w(face, tmp) > maxw) break;
        memcpy(buf + n, p, q - p); n += (int)(q - p); p = q;
    }
    buf[n] = 0; strcat(buf, "…");
    draw_text(face, x, y, col, buf);
}
#define LH(face) (faces[face].height)

/* ---------- avatares e status ---------- */
static void avatar_img(int cx, int cy, int r, int id)
{
    int u = (id % AV_COLS) * 64, v = (id / AV_COLS) * 64;
    gsKit_prim_sprite_texture(gs, &avtex, cx - r, cy - r, u, v, cx + r, cy + r, u + 64, v + 64, 0, C(128, 128, 128));
    chk();
}
static u64 st_color(int st)
{
    switch (st) {
        case ST_ONLINE: return COL_GREEN;
        case ST_AWAY:   return C(245, 176, 40);
        case ST_DND:    return C(237, 66, 69);
        default:        return C(128, 134, 148);
    }
}
static void st_icon(int st, int big, int x, int y)       /* big=0: 12px, big=1: 16px */
{
    int n = big ? 16 : 12;
    tspr(x, y, st_pos[big][st].u, st_pos[big][st].v, n, n, st_color(st));
}
static void st_badge(int cx, int cy, int st, u64 back)
{
    fill_circle(cx, cy, 8, back);
    st_icon(st, 0, cx - 6, cy - 6);
}
static const char *st_label[4]   = { "Disponível", "Ausente", "Não perturbar", "Invisível" };
static const char *st_label_f[4] = { "Online", "Ausente", "Não perturbar", "Offline" };

/* ---------- relogio do PS2 (RTC) ---------- */
#define BCD(x) ((((x) >> 4) & 15) * 10 + ((x) & 15))
static int rtc_ok = 0, rtc_tried = 0, from_cdrom = 0;
static void rtc_init_once(void)
{
    if (rtc_tried) return;
    rtc_tried = 1;
    if (from_cdrom) return;               /* aberto por ISO (OPL simula o CDVD): nao mexe no relogio */
    sceCdInit(SCECdINoD);
    rtc_ok = 1;
}
static u32 rng_state = 0x9E3779B9u;
static u32 rng(void) { rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5; return rng_state; }
static int days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int)doe - 719468;
}
static void civil_from_days(int z, int *y, int *m, int *d)
{
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int yy = (int)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = yy + (*m <= 2);
}
static u32 rtc_minutes(u32 *secs)        /* minutos desde 01/01/2000; 0 = relogio indisponivel */
{
    sceCdCLOCK c;
    if (secs) *secs = 0;
    rtc_init_once();
    if (!rtc_ok || !sceCdReadClock(&c)) return 0;
    if (secs) *secs = (u32)BCD(c.second);
    int days = days_from_civil(2000 + BCD(c.year), BCD(c.month), BCD(c.day)) - 10957;
    if (days < 0) return 0;
    return (u32)days * 1440u + (u32)BCD(c.hour) * 60u + (u32)BCD(c.minute);
}
static void fmt_duration(u32 min, char *out, int n)
{
    if (min >= 60) snprintf(out, n, "%u h %02u min", (unsigned)(min / 60), (unsigned)(min % 60));
    else snprintf(out, n, "%u min", (unsigned)min);
}
static void fmt_date(u32 min, char *out, int n)
{
    int y, m, d; civil_from_days((int)(min / 1440) + 10957, &y, &m, &d);
    snprintf(out, n, "%02d/%02d/%04d", d, m, y);
}

/* ---------- dados ---------- */
enum { AV_SHARK, AV_CAT, AV_LIZARD, AV_WARRIOR, AV_COOL, AV_SOLDIER, AV_RACER, AV_ROBOT };
typedef struct { const char *name, *game, *custom; int st, av; } Friend;
static const Friend friends[] = {
    { "Lena",  "God of War 2",   "",         ST_ONLINE, AV_CAT },
    { "Mika",  "Gran Turismo 4", "",         ST_DND,    AV_LIZARD },
    { "Bruno", "",               "Já volto", ST_AWAY,   AV_COOL },
    { "Diego", "",               "",         ST_INVIS,  AV_ROBOT },   /* offline */
};
#define NFRIENDS (int)(sizeof(friends)/sizeof(friends[0]))
#define NCH 4
#define NCHATS (NCH + NFRIENDS)          /* canais + conversas privadas */

typedef struct { const char *name, *time; char text[128]; int av, mine; } Msg;
#define MAXMSG 32
static const char *ch_name[NCH]  = { "boas-vindas", "regras", "geral", "jogos-ps2" };
static const char *ch_topic[NCH] = { "Comece por aqui.", "Leia antes de conversar.",
                                     "Seu grupo de PS2. Sua próxima grande noite.", "O que vocês estão jogando?" };
static Msg chat[NCHATS][MAXMSG];
static int nmsg[NCHATS];
static int dm_unread[NFRIENDS] = { 1, 1, 0, 0 };
static void add_msg(int ch, const char *n, const char *t, const char *txt, int av, int mine)
{
    if (nmsg[ch] >= MAXMSG) return;
    Msg *m = &chat[ch][nmsg[ch]++];
    m->name = n; m->time = t; m->av = av; m->mine = mine;
    strncpy(m->text, txt, 127); m->text[127] = 0;
}
static void init_data(void)
{
    add_msg(0, "Together Bot", "09:00", "Bem-vindo ao Together Play!", AV_ROBOT, 0);
    add_msg(0, "Together Bot", "09:01", "Veja seus jogos na aba Jogos.", AV_ROBOT, 0);
    add_msg(1, "Together Bot", "09:02", "1. Seja gentil com todo mundo.", AV_ROBOT, 0);
    add_msg(1, "Together Bot", "09:02", "2. Nada de spam nem trapaça.", AV_ROBOT, 0);
    add_msg(2, "Lena", "12:00", "Alguém topa God of War hoje?", AV_CAT, 0);
    add_msg(2, "Mika", "12:10", "Eu entro! Levo a galera.", AV_LIZARD, 0);
    add_msg(2, "", "12:40", "Entro às 8, abro a sala de voz.", 0, 1);
    add_msg(2, "", "12:59", "Te vejo na Voz Geral!", 0, 1);
    add_msg(3, "Lena", "11:20", "Shadow of the Colossus é lindo.", AV_CAT, 0);
    add_msg(3, "Mika", "11:25", "Gran Turismo 4 hoje à noite?", AV_LIZARD, 0);
    add_msg(NCH + 0, "Lena", "12:30", "Bora de God of War mais tarde?", AV_CAT, 0);
    add_msg(NCH + 0, "", "12:31", "Bora! Me dá dez minutinhos.", 0, 1);
    add_msg(NCH + 0, "Lena", "12:35", "Combinado, te espero no lobby.", AV_CAT, 0);
    add_msg(NCH + 1, "Mika", "11:50", "GT4 hoje às 9, topa?", AV_LIZARD, 0);
    add_msg(NCH + 2, "Bruno", "10:05", "Já volto, só 5 minutinhos.", AV_COOL, 0);
    add_msg(NCH + 3, "Diego", "ontem", "Valeu pela partida!", AV_ROBOT, 0);
    add_msg(NCH + 3, "", "ontem", "Sempre! Foi massa.", 0, 1);
}

/* ---------- meu perfil / configuracoes ---------- */
static char my_name[24] = "Alex";
static int my_av = AV_SHARK, my_status = ST_ONLINE, show_game = 1, show_time = 1;
static int density = 0;       /* 0 confortavel, 1 compacto */
static int key_speed = 1;     /* 0 rapida, 1 normal, 2 lenta */
static int sort_mode = 0;     /* biblioteca: 0 nome, 1 mais jogados */
static char custom_status[48] = "";
static int modal_open = 0, modal_sel = 0, about_open = 0;
static const char *dens_names[2] = { "Confortável", "Compacto" };
static const char *speed_names[3] = { "Rápida", "Normal", "Lenta" };
static const int rep_delay[3] = { 12, 18, 26 }, rep_rate[3] = { 2, 4, 6 };

/* conta (login por QR Code) */
static int acct_linked = 0, skip_login = 0;
static char acct_name[24] = "";
static u32 dev_id = 0;
static char pair_code[9] = "";

/* horas jogadas */
typedef struct { u32 key, minutes, last; char title[40]; } PlayStat;
#define MAXSTATS 64
static PlayStat stats[MAXSTATS];
static u32 pend_key = 0, pend_start = 0; static char pend_title[40] = "";
static PlayStat *stat_get(u32 key, int create)
{
    int free_i = -1, low = 0;
    for (int i = 0; i < MAXSTATS; i++) {
        if (stats[i].key == key && key) return &stats[i];
        if (!stats[i].key && free_i < 0) free_i = i;
        if (stats[i].minutes < stats[low].minutes) low = i;
    }
    if (!create) return NULL;
    PlayStat *s = &stats[free_i >= 0 ? free_i : low];
    memset(s, 0, sizeof(*s)); s->key = key;
    return s;
}
static void stats_add(u32 key, const char *title, u32 minutes, u32 now)
{
    PlayStat *s = stat_get(key, 1);
    s->minutes += minutes; s->last = now;
    strncpy(s->title, title, 39); s->title[39] = 0;
}
static u32 total_minutes(void) { u32 t = 0; for (int i = 0; i < MAXSTATS; i++) t += stats[i].minutes; return t; }

/* ---------- cartao de memoria ---------- */
typedef struct {
    u32 magic, version;
    char name[24], custom[48], acct[24];
    s32 av, status, theme, accent, show_game, show_time, density, key_speed, sort_mode, linked, skip_login;
    u32 dev_id, pend_key, pend_start;
    char pend_title[40];
    PlayStat stats[MAXSTATS];
} SaveData;
#define SAVE_MAGIC 0x32465350u
#define SAVE_VERSION 2
static int mc_ok = 0, mc_state = 0, mc_unfmt = 0;      /* mc_state: 0 sem dados/cartao, 1 salvo, 2 erro */
static SaveData last_saved, last_seen;
static int change_frame = 0;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static void pack_save(SaveData *d)
{
    memset(d, 0, sizeof(*d));
    d->magic = SAVE_MAGIC; d->version = SAVE_VERSION;
    strncpy(d->name, my_name, 23); strncpy(d->custom, custom_status, 47); strncpy(d->acct, acct_name, 23);
    d->av = my_av; d->status = my_status; d->theme = cur_theme; d->accent = accent_idx;
    d->show_game = show_game; d->show_time = show_time; d->density = density;
    d->key_speed = key_speed; d->sort_mode = sort_mode; d->linked = acct_linked; d->skip_login = skip_login;
    d->dev_id = dev_id; d->pend_key = pend_key; d->pend_start = pend_start; strncpy(d->pend_title, pend_title, 39);
    memcpy(d->stats, stats, sizeof(stats));
}
static void unpack_save(const SaveData *d)
{
    memcpy(my_name, d->name, 24); my_name[23] = 0;
    memcpy(custom_status, d->custom, 48); custom_status[47] = 0;
    memcpy(acct_name, d->acct, 24); acct_name[23] = 0;
    if (!my_name[0]) strcpy(my_name, "Alex");
    my_av = clampi(d->av, 0, AV_COUNT - 1); my_status = clampi(d->status, 0, 3);
    accent_idx = clampi(d->accent, 0, 8); set_theme(clampi(d->theme, 0, NTHEMES - 1));
    show_game = d->show_game != 0; show_time = d->show_time != 0;
    density = clampi(d->density, 0, 1); key_speed = clampi(d->key_speed, 0, 2); sort_mode = clampi(d->sort_mode, 0, 1);
    acct_linked = d->linked != 0; skip_login = d->skip_login != 0;
    dev_id = d->dev_id; pend_key = d->pend_key; pend_start = d->pend_start;
    memcpy(pend_title, d->pend_title, 40); pend_title[39] = 0;
    memcpy(stats, d->stats, sizeof(stats));
    for (int i = 0; i < MAXSTATS; i++) stats[i].title[39] = 0;
}
static int mc_card_ready(void)
{
    int type, free_, fmt, r = -9;
    if (!mc_ok) return 0;
    int g = mcGetInfo(0, 0, &type, &free_, &fmt);
    if (g < 0) { printf("TOGETHERPLAY mcGetInfo=%d\n", g); return 0; }
    mcSync(0, NULL, &r);
    mc_unfmt = (r == -2);          /* -2 = cartao nao formatado */
    return r >= -2 && r != -2;
}
static int mc_load(void)
{
    int fd = -1, r = 0; static SaveData d;
    if (!mc_card_ready()) return 0;
    mcOpen(0, 0, "TOGETHERPLAY/CONFIG.DAT", FIO_O_RDONLY); mcSync(0, NULL, &fd);
    if (fd < 0) return 0;
    mcRead(fd, &d, sizeof(d)); mcSync(0, NULL, &r);
    mcClose(fd); mcSync(0, NULL, &r);
    if (d.magic != SAVE_MAGIC || d.version != SAVE_VERSION) return 0;
    unpack_save(&d); mc_state = 1;
    return 1;
}
static int mc_format(void)
{
    int r = -9;
    if (!mc_ok) return 0;
    mcFormat(0, 0); mcSync(0, NULL, &r);
    mc_unfmt = 0;
    return r >= 0;
}
static int mc_save(const SaveData *d)
{
    int fd = -1, r = 0;
    if (!mc_card_ready()) { mc_state = 2; return 0; }
    mcMkDir(0, 0, "TOGETHERPLAY"); mcSync(0, NULL, &r);
    mcOpen(0, 0, "TOGETHERPLAY/CONFIG.DAT", FIO_O_WRONLY | FIO_O_CREAT | FIO_O_TRUNC); mcSync(0, NULL, &fd);
    if (fd < 0) { mc_state = 2; return 0; }
    mcWrite(fd, d, sizeof(*d)); mcSync(0, NULL, &r);
    int wr = r;
    mcClose(fd); mcSync(0, NULL, &r);
    mc_state = wr == (int)sizeof(*d) ? 1 : 2;
    printf("TOGETHERPLAY save %s\n", mc_state == 1 ? "ok" : "erro");
    return mc_state == 1;
}
static void autosave(int frame)
{
    static SaveData cur;
    pack_save(&cur);
    if (memcmp(&cur, &last_seen, sizeof(cur)) != 0) { last_seen = cur; change_frame = frame; }
    if (memcmp(&last_seen, &last_saved, sizeof(cur)) != 0 && frame - change_frame > 45) {
        mc_save(&last_seen); last_saved = last_seen;
    }
}
static void save_now(void)
{
    static SaveData d; pack_save(&d); mc_save(&d); last_saved = last_seen = d;
}
static void reset_defaults(void)
{
    strcpy(my_name, "Alex"); custom_status[0] = 0; my_av = AV_SHARK; my_status = ST_ONLINE;
    accent_idx = 0; set_theme(0); show_game = 1; show_time = 1; density = 0; key_speed = 1; sort_mode = 0;
}

/* ---------- biblioteca de jogos (USB / HD) ---------- */
typedef struct { char title[48]; char id[14]; char path[96]; u32 key; u8 dev, media, unit, pad; } Game;
#define MAXGAMES 128
static Game games[MAXGAMES];
static int ngames = 0, gorder[MAXGAMES];
static int lib_state = 0;            /* 0 ainda nao buscou, 1 buscando, 2 pronto */
static int game_sel = 0, game_scroll = 0, game_modal = 0;
static char launch_err[100] = "";

static u32 crc32_str(const char *s)
{
    u32 c = 0xFFFFFFFFu;
    for (; *s; s++) {
        c ^= (u8)tolower((unsigned char)*s);
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static int ends_iso(const char *n)
{
    int l = (int)strlen(n);
    return l > 4 && n[l - 4] == '.' && tolower((unsigned char)n[l - 3]) == 'i' &&
           tolower((unsigned char)n[l - 2]) == 's' && tolower((unsigned char)n[l - 1]) == 'o';
}
/* nomes no padrao do OPL: "SLUS_123.45.Titulo do Jogo.iso" */
static int parse_game_name(const char *fn, Game *g)
{
    char base[96];
    if (!ends_iso(fn)) return 0;
    int l = (int)strlen(fn) - 4; if (l > 90) l = 90;
    memcpy(base, fn, l); base[l] = 0;
    g->id[0] = 0;
    const char *title = base;
    if (l > 12 && isupper((unsigned char)base[0]) && isupper((unsigned char)base[1]) && isupper((unsigned char)base[2]) &&
        isupper((unsigned char)base[3]) && base[4] == '_' && isdigit((unsigned char)base[5]) && isdigit((unsigned char)base[6]) &&
        isdigit((unsigned char)base[7]) && base[8] == '.' && isdigit((unsigned char)base[9]) && isdigit((unsigned char)base[10]) &&
        base[11] == '.') {
        memcpy(g->id, base, 11); g->id[11] = 0; title = base + 12;
    }
    strncpy(g->title, title, 47); g->title[47] = 0;
    g->key = crc32_str(fn);
    return 1;
}
static void scan_unit(int unit, int dev)
{
    static const char *folders[2] = { "DVD", "CD" };
    for (int f = 0; f < 2; f++) {
        char dir[40];
        snprintf(dir, sizeof(dir), "mass%d:/%s", unit, folders[f]);
        DIR *d = opendir(dir);
        if (!d) continue;
        struct dirent *e;
        while ((e = readdir(d)) != NULL && ngames < MAXGAMES) {
            if (e->d_name[0] == '.') continue;
            Game *g = &games[ngames];
            memset(g, 0, sizeof(*g));
            if (!parse_game_name(e->d_name, g)) continue;
            snprintf(g->path, sizeof(g->path), "%s/%s", folders[f], e->d_name);
            g->dev = (u8)dev; g->media = (u8)f; g->unit = (u8)unit;
            ngames++;
        }
        closedir(d);
    }
}
static int game_minutes(const Game *g) { PlayStat *s = stat_get(g->key, 0); return s ? (int)s->minutes : 0; }
static int cmp_lower(const char *a, const char *b)
{
    while (*a && *b) { int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b); if (x != y) return x - y; a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static void sort_games(void)
{
    for (int i = 0; i < ngames; i++) gorder[i] = i;
    for (int i = 1; i < ngames; i++) {
        int v = gorder[i], j = i - 1;
        while (j >= 0) {
            int a = gorder[j], better;
            if (sort_mode == 1) { int ma = game_minutes(&games[a]), mv = game_minutes(&games[v]); better = (mv > ma) || (mv == ma && cmp_lower(games[v].title, games[a].title) < 0); }
            else better = cmp_lower(games[v].title, games[a].title) < 0;
            if (!better) break;
            gorder[j + 1] = gorder[j]; j--;
        }
        gorder[j + 1] = v;
    }
}

/* carregamento dos modulos USB/HD (embutidos no programa) e varredura, um passo por quadro */
extern unsigned char usbd_irx[], bdm_irx[], bdmfs_fatfs_irx[], usbmass_bd_irx[], ps2dev9_irx[], ata_bd_irx[];
extern unsigned int size_usbd_irx, size_bdm_irx, size_bdmfs_fatfs_irx, size_usbmass_bd_irx, size_ps2dev9_irx, size_ata_bd_irx;
static int scan_phase = 0, scan_wait = 0, usb_loaded = 0, ata_loaded = 0, unit_seen[5];
static const char *scan_msg = "USB";
static int load_irx(void *buf, unsigned size)
{
    int ret = 0, id = SifExecModuleBuffer(buf, size, 0, NULL, &ret);
    printf("TOGETHERPLAY irx id=%d ret=%d\n", id, ret);
    return id >= 0;
}
static int unit_present(int u)
{
    char p[16]; snprintf(p, sizeof(p), "mass%d:/", u);
    DIR *d = opendir(p);
    if (d) { closedir(d); return 1; }
    return 0;
}
static void scan_start(void)
{
    ngames = 0; memset(unit_seen, 0, sizeof(unit_seen));
    lib_state = 1; scan_phase = 1; scan_wait = 0; game_sel = 0; game_scroll = 0;
}
static void scan_step(void)
{
    switch (scan_phase) {
    case 1:
        scan_msg = "USB";
        if (!usb_loaded) {
            sbv_patch_enable_lmb();
            load_irx(usbd_irx, size_usbd_irx); load_irx(bdm_irx, size_bdm_irx);
            load_irx(bdmfs_fatfs_irx, size_bdmfs_fatfs_irx); load_irx(usbmass_bd_irx, size_usbmass_bd_irx);
            usb_loaded = 1;
        }
        scan_wait = 0; scan_phase = 2; break;
    case 2:
        scan_wait++;
        if ((scan_wait % 15 == 0 && unit_present(0)) || scan_wait > 240) scan_phase = 3;
        break;
    case 3:
        for (int u = 0; u < 5; u++) if (unit_present(u)) { unit_seen[u] = 1; scan_unit(u, 0); }
        scan_phase = 4; break;
    case 4:
        scan_msg = "HD";
        if (!ata_loaded) { load_irx(ps2dev9_irx, size_ps2dev9_irx); load_irx(ata_bd_irx, size_ata_bd_irx); ata_loaded = 1; }
        scan_wait = 0; scan_phase = 5; break;
    case 5:
        scan_wait++;
        if (scan_wait > 150) scan_phase = 6;
        else if (scan_wait % 15 == 0) for (int u = 0; u < 5; u++) if (!unit_seen[u] && unit_present(u)) { scan_phase = 6; break; }
        break;
    case 6:
        for (int u = 0; u < 5; u++) if (!unit_seen[u] && unit_present(u)) { unit_seen[u] = 1; scan_unit(u, 1); }
        scan_phase = 7; break;
    case 7:
        sort_games(); lib_state = 2; scan_phase = 0;
        printf("TOGETHERPLAY jogos encontrados=%d\n", ngames);
        break;
    default: break;
    }
}

/* lancador: Neutrino (preferido) ou OPL */
static const char *find_file(const char *const *list, int n)
{
    for (int i = 0; i < n; i++) { FILE *f = fopen(list[i], "rb"); if (f) { fclose(f); return list[i]; } }
    return NULL;
}
static const char *const neutrino_paths[] = { "mc0:/neutrino/neutrino.elf", "mc1:/neutrino/neutrino.elf", "mass:/neutrino/neutrino.elf",
    "mass0:/neutrino/neutrino.elf", "mass1:/neutrino/neutrino.elf", "mc0:/NEUTRINO/NEUTRINO.ELF", "mc1:/NEUTRINO/NEUTRINO.ELF" };
static const char *const opl_paths[] = { "mc0:/OPL/OPNPS2LD.ELF", "mc1:/OPL/OPNPS2LD.ELF", "mass:/OPL/OPNPS2LD.ELF",
    "mass0:/OPL/OPNPS2LD.ELF", "mass1:/OPL/OPNPS2LD.ELF", "mass:/OPNPS2LD.ELF", "mc0:/APPS/OPL/OPNPS2LD.ELF" };
#define NNEUTRINO (int)(sizeof(neutrino_paths) / sizeof(neutrino_paths[0]))
#define NOPL (int)(sizeof(opl_paths) / sizeof(opl_paths[0]))

static void launch_game(const Game *g)
{
    const char *elf = find_file(neutrino_paths, NNEUTRINO);
    if (!elf) { snprintf(launch_err, sizeof(launch_err), "Neutrino não encontrado. Coloque a pasta neutrino em mc0:/ ou no pendrive."); return; }
    pend_key = g->key; pend_start = rtc_minutes(NULL); strncpy(pend_title, g->title, 39); pend_title[39] = 0;
    save_now();                                   /* guarda o inicio da sessao antes de sair */
    static char a0[64], a1[24], a2[140];
    snprintf(a0, sizeof(a0), "%s", elf);
    snprintf(a1, sizeof(a1), "-bsd=%s", g->dev ? "ata" : "usb");
    snprintf(a2, sizeof(a2), "-dvd=mass:%s", g->path);
    char *argv[3] = { a0, a1, a2 };
    LoadExecPS2(elf, 3, argv);
    pend_key = 0; pend_start = 0;                 /* so chega aqui se falhou */
    snprintf(launch_err, sizeof(launch_err), "Não foi possível abrir o Neutrino.");
}
static void open_opl(void)
{
    const char *elf = find_file(opl_paths, NOPL);
    if (!elf) { snprintf(launch_err, sizeof(launch_err), "OPL não encontrado (procurei em mc0:/OPL e no pendrive)."); game_modal = 2; return; }
    static char a0[64]; snprintf(a0, sizeof(a0), "%s", elf);
    char *argv[1] = { a0 };
    save_now();
    LoadExecPS2(elf, 1, argv);
    snprintf(launch_err, sizeof(launch_err), "Não foi possível abrir o OPL."); game_modal = 2;
}

/* ---------- login por QR Code ---------- */
static int login_open = 0, qr_ok = 0, qr_size = 0, sess_open = 0;
static u32 sess_min = 0;
static uint8_t qr_buf[qrcodegen_BUFFER_LEN_MAX], qr_tmp[qrcodegen_BUFFER_LEN_MAX];
static void new_pair_code(void)
{
    static const char alpha[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   /* sem 0/O/1/I */
    u32 cnt; asm volatile("mfc0 %0, $9" : "=r"(cnt));          /* contador de ciclos da CPU */
    rng_state ^= cnt * 2654435761u; if (!rng_state) rng_state = 1;
    for (int i = 0; i < 8; i++) pair_code[i] = alpha[rng() % 32];
    pair_code[8] = 0;
    char payload[80];
    snprintf(payload, sizeof(payload), "togetherplay://pair?c=%s&d=%08X", pair_code, (unsigned)dev_id);
    qr_ok = qrcodegen_encodeText(payload, qr_tmp, qr_buf, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN,
                                 qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true);
    qr_size = qr_ok ? qrcodegen_getSize(qr_buf) : 0;
    printf("TOGETHERPLAY pareamento %s (qr %dx%d)\n", pair_code, qr_size, qr_size);
}
static void open_login(void) { login_open = 1; new_pair_code(); }

/* ---------- teclado virtual ---------- */
#define K_SHIFT (-1)
#define K_SPACE (-2)
#define K_DEL   (-3)
#define K_SEND  (-4)
typedef struct { int cp; int w; } Key;
static Key krow[6][10];
static int klen[6];
static int kb_open = 0, kb_mode = 0, kr = 1, kc = 0, shift = 0, kb_maxw = 300;
static char tbuf[128]; static int tlen = 0;

static void init_keys(void)
{
    static const char *rs[5] = { "1234567890", "qwertyuiop", "asdfghjklç", "zxcvbnm,.?", "áéíóúãõê-!" };
    for (int r = 0; r < 5; r++) {
        const char *p = rs[r];
        while (*p) { krow[r][klen[r]].cp = utf8_next(&p); krow[r][klen[r]++].w = 1; }
    }
    krow[5][0] = (Key){ K_SHIFT, 2 }; krow[5][1] = (Key){ K_SPACE, 4 };
    krow[5][2] = (Key){ K_DEL, 2 };   krow[5][3] = (Key){ K_SEND, 2 };
    klen[5] = 4;
}
static int to_upper(int cp)
{
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
    return cp;
}
#define KW 37
static int key_x(int r, int idx) { int x = 0; for (int i = 0; i < idx; i++) x += krow[r][i].w * KW; return x; }
static int key_at(int r, int cx)
{
    for (int i = 0; i < klen[r]; i++) { int x = key_x(r, i); if (cx >= x && cx < x + krow[r][i].w * KW) return i; }
    return klen[r] - 1;
}
static void kb_move(int dr, int dc)
{
    if (dc) { kc += dc; if (kc < 0) kc = 0; if (kc >= klen[kr]) kc = klen[kr] - 1; }
    if (dr) {
        int cx = key_x(kr, kc) + krow[kr][kc].w * KW / 2;
        kr += dr; if (kr < 0) kr = 0; if (kr > 5) kr = 5;
        kc = key_at(kr, cx);
    }
}
static void tb_append(int cp)
{
    char tmp[128]; char enc[4]; int n = utf8_put(enc, cp);
    if (tlen + n >= 120) return;
    memcpy(tmp, tbuf, tlen); memcpy(tmp + tlen, enc, n); tmp[tlen + n] = 0;
    if (text_w(F_BODY, tmp) > kb_maxw) return;
    memcpy(tbuf, tmp, tlen + n + 1); tlen += n;
}
static void tb_delete(void)
{
    if (tlen <= 0) return;
    tlen--; while (tlen > 0 && (tbuf[tlen] & 0xC0) == 0x80) tlen--;
    tbuf[tlen] = 0;
}
static void open_kb(int mode)       /* 0 = mensagem, 1 = apelido, 2 = status personalizado */
{
    kb_open = 1; kb_mode = mode; kr = 1; kc = 0; shift = 0;
    kb_maxw = mode == 0 ? 300 : (mode == 1 ? 150 : 230);
    tbuf[0] = 0;
    if (mode == 1) { strncpy(tbuf, my_name, 23); tbuf[23] = 0; }
    if (mode == 2) { strncpy(tbuf, custom_status, 47); tbuf[47] = 0; }
    tlen = (int)strlen(tbuf);
}
static void kb_close(void) { tlen = 0; tbuf[0] = 0; kb_open = 0; shift = 0; }
static void kb_commit(int ch)
{
    if (kb_mode == 0) { if (tlen > 0) { add_msg(ch, "", "agora", tbuf, 0, 1); kb_close(); } }
    else if (kb_mode == 1) { if (tlen > 0) { strncpy(my_name, tbuf, 23); my_name[23] = 0; kb_close(); } }
    else { strncpy(custom_status, tbuf, 47); custom_status[47] = 0; kb_close(); }
}
static void kb_press(int ch)
{
    int cp = krow[kr][kc].cp;
    if (cp > 0) { tb_append(shift ? to_upper(cp) : cp); shift = 0; }
    else if (cp == K_SHIFT) shift = !shift;
    else if (cp == K_SPACE) tb_append(' ');
    else if (cp == K_DEL)   tb_delete();
    else if (cp == K_SEND)  kb_commit(ch);
}

/* ---------- telas ---------- */
#define SEC_HOME 0
#define SEC_FRIENDS 1
#define SEC_DMS 2
#define SEC_CHAT 3
#define SEC_GAMES 4
#define SEC_SET 5
#define NSEC 6
static const int ch_y[NCH] = { 220, 244, 288, 312 };

static void draw_sidebar(int section, int ch)
{
    rrect(10, 10, 196, 392, 18, th.side);
    fill_circle(34, 34, 11, th.accent);
    draw_text(F_H18, 54, 23, COL_WHITE, "Together Play");

    for (int i = 0; i < NSEC; i++) {
        int cx = 34 + i * 30, cy = 72;
        fill_circle(cx, cy, 13, i == section ? th.accent : th.sel);
        icon(i, cx - 10, cy - 10, i == section ? COL_WHITE : COL_DIM);
    }

    draw_text(F_SM, 24, 96, COL_DIM, "SERVIDORES");
    rrect(22, 112, 170, 48, 14, COL_CARD);
    fill_circle(38, 127, 4, COL_GREEN);
    draw_text(F_SM, 48, 119, COL_GREEN, "Voz conectada");
    draw_text(F_SEMI, 32, 136, COL_WHITE, "Voz Geral");

    rrect(22, 168, 28, 28, 10, th.accent);
    draw_text(F_SEMI, 58, 168, COL_WHITE, "Galera do PS2");
    draw_text(F_SM, 58, 184, COL_DIM, "6 online");

    draw_text(F_SM, 24, 204, COL_DIM, "INFORMAÇÕES");
    draw_text(F_SM, 24, 272, COL_DIM, "COMUNIDADE");
    for (int i = 0; i < NCH; i++) {
        int y = ch_y[i], sel = (i == ch);
        if (sel) rrect(18, y, 180, 24, 12, th.sel);
        int ty = y + (24 - LH(F_BODY)) / 2;
        draw_text(F_BODY, 30, ty, sel ? th.accent : COL_DIM, "#");
        draw_text(F_BODY, 46, ty, sel ? COL_WHITE : COL_DIM, ch_name[i]);
    }

    rrect(18, 346, 180, 48, 16, th.sel);
    avatar_img(38, 370, 14, my_av);
    st_badge(49, 381, my_status, th.sel);
    text_fit(F_SEMI, 62, 350, COL_WHITE, my_name, 126);
    if (custom_status[0]) text_fit(F_SM, 62, 375, COL_DIM, custom_status, 128);
    else                  draw_text(F_SM, 62, 375, COL_DIM, st_label[my_status]);
}

static void header(const char *title, const char *sub)
{
    draw_text(F_H24, 234, 22, COL_WHITE, title);
    draw_text(F_SM, 234, 54, COL_DIM, sub);
    rect(234, 78, 612, 79, th.line);
}

static void draw_kb(int fy, int frame)
{
    rrect(234, fy, 378, 32, 16, th.input);
    int tw = draw_text(F_BODY, 250, fy + 16 - LH(F_BODY) / 2, COL_WHITE, tbuf);
    if ((frame / 30) % 2 == 0) rect(250 + tw + 2, fy + 8, 250 + tw + 4, fy + 24, th.accent);
    for (int r = 0; r < 6; r++) {
        for (int i = 0; i < klen[r]; i++) {
            const Key *k = &krow[r][i];
            int x = 238 + key_x(r, i), yy = fy + 40 + r * 23, kw = k->w * KW - 4;
            int sel = (r == kr && i == kc);
            u64 bg = sel ? th.accent : ((k->cp == K_SHIFT && shift) ? th.line : th.sel);
            rrect(x, yy, kw, 20, 8, bg);
            char lab[8] = { 0 }; const char *s = lab;
            u64 tc = sel ? COL_WHITE : COL_DIM;
            if (k->cp > 0) utf8_put(lab, shift ? to_upper(k->cp) : k->cp);
            else if (k->cp == K_SHIFT) s = "Aa";
            else if (k->cp == K_SPACE) s = "espaço";
            else if (k->cp == K_DEL)   s = "apagar";
            else { s = kb_mode == 0 ? "enviar" : "salvar"; if (!sel) tc = COL_GREEN; }
            if (k->cp > 0 && !sel) tc = COL_WHITE;
            text_c(F_BODY, x + kw / 2, yy + (20 - LH(F_BODY)) / 2, tc, s);
        }
    }
}
static void draw_kb_page(int frame)
{
    header(kb_mode == 1 ? "Apelido" : "Status personalizado", "Digite e aperte Start para salvar.");
    draw_kb(92, frame);
}

static void friend_line(const Friend *f, int x, int y)
{
    if (f->game[0]) { char s[64] = "Jogando "; strcat(s, f->game); draw_text(F_SM, x, y, COL_GREEN, s); }
    else if (f->custom[0]) draw_text(F_SM, x, y, COL_DIM, f->custom);
    else draw_text(F_SM, x, y, COL_DIM, st_label_f[f->st]);
}

static void draw_chat(int ch, int frame)
{
    if (ch < NCH) {
        int w = draw_text(F_H24, 234, 22, th.accent, "#");
        draw_text(F_H24, 234 + w + 6, 22, COL_WHITE, ch_name[ch]);
        draw_text(F_SM, 234, 54, COL_DIM, ch_topic[ch]);
        if (ch == 2) {
            rrect(522, 26, 90, 24, 12, COL_CARD);
            fill_circle(538, 38, 4, COL_GREEN);
            draw_text(F_SM, 548, 31, COL_GREEN, "2 na voz");
        }
    } else {
        const Friend *f = &friends[ch - NCH];
        avatar_img(252, 38, 17, f->av);
        st_badge(266, 52, f->st, th.side);
        draw_text(F_H24, 278, 18, COL_WHITE, f->name);
        friend_line(f, 278, 54);
    }
    rect(234, 78, 612, 79, th.line);

    int compact = density == 1;
    int pitch = compact ? 50 : 62, bh = compact ? 26 : 30, off = compact ? 18 : 20;
    int maxshow = kb_open ? 2 : (compact ? 5 : 4);
    int n = nmsg[ch], first = n > maxshow ? n - maxshow : 0, y = 88;
    if (n == 0) draw_text(F_BODY, 234, 96, COL_DIM, "Nenhuma mensagem ainda. Diga oi!");
    for (int i = first; i < n; i++, y += pitch) {
        const Msg *m = &chat[ch][i];
        const char *nm = m->mine ? my_name : m->name;
        avatar_img(250, y + 15, compact ? 14 : 16, m->mine ? my_av : m->av);
        int nw = draw_text(F_SEMI, 274, y - (compact ? 2 : 0), th.accent, nm);
        if (show_time) draw_text(F_SM, 274 + nw + 8, y + (compact ? 0 : 2), COL_DIM, m->time);
        int bw = text_w(F_BODY, m->text) + 26;
        rrect(274, y + off, bw, bh, bh / 2, th.input);
        draw_text(F_BODY, 287, y + off + (bh - LH(F_BODY)) / 2, COL_WHITE, m->text);
    }

    if (!kb_open) {
        rrect(234, 352, 378, 36, 18, th.input);
        fill_circle(254, 370, 11, th.accent);
        text_c(F_SEMI, 254, 370 - LH(F_SEMI) / 2, COL_WHITE, "X");
        draw_text(F_BODY, 276, 370 - LH(F_BODY) / 2, COL_DIM, "Escreva uma mensagem...");
    } else {
        draw_kb(218, frame);
    }
}

static void draw_friends(void)
{
    header("Amigos", "Veja o que todo mundo está jogando.");
    for (int i = 0; i < NFRIENDS; i++) {
        int y = 90 + i * 62;
        const Friend *f = &friends[i];
        rrect(234, y, 378, 54, 18, th.input);
        avatar_img(262, y + 27, 18, f->av);
        st_badge(276, y + 41, f->st, th.input);
        draw_text(F_SEMI, 292, y + 8, f->st == ST_INVIS ? COL_DIM : COL_WHITE, f->name);
        friend_line(f, 292, y + 29);
    }
}

static int dm_open = 0, dm_sel = 0;
static void draw_dm_list(void)
{
    header("Mensagens", "Suas conversas privadas.");
    for (int i = 0; i < NFRIENDS; i++) {
        int y = 90 + i * 62, sel = (i == dm_sel);
        const Friend *f = &friends[i];
        if (sel) rrect(233, y - 1, 380, 56, 19, th.accent);
        rrect(234, y, 378, 54, 18, th.input);
        avatar_img(262, y + 27, 18, f->av);
        st_badge(276, y + 41, f->st, th.input);
        draw_text(F_SEMI, 292, y + 8, COL_WHITE, f->name);
        int n = nmsg[NCH + i];
        if (n > 0) {
            const Msg *m = &chat[NCH + i][n - 1];
            char s[140] = "";
            if (m->mine) strcpy(s, "Você: ");
            strncat(s, m->text, 100);
            text_fit(F_SM, 292, y + 29, dm_unread[i] ? COL_WHITE : COL_DIM, s, 270);
        } else draw_text(F_SM, 292, y + 29, COL_DIM, "Sem mensagens");
        if (dm_unread[i]) fill_circle(596, y + 27, 6, th.accent);
    }
}

static void stat_card(int x, int y, const char *big, const char *label)
{
    rrect(x, y, 118, 74, 18, th.input);
    draw_text(F_H24, x + 16, y + 10, COL_WHITE, big);
    draw_text(F_SM, x + 16, y + 46, COL_DIM, label);
}
static const PlayStat *last_played(void)
{
    const PlayStat *best = NULL;
    for (int i = 0; i < MAXSTATS; i++) if (stats[i].key && (!best || stats[i].last > best->last)) best = &stats[i];
    return best;
}
static void draw_home(void)
{
    char sub[64] = "Bem-vindo de volta, "; strcat(sub, my_name); strcat(sub, ".");
    header("Início", sub);
    rrect(234, 92, 378, 112, 20, th.input);
    avatar_img(572, 148, 40, my_av);
    draw_text(F_SM, 254, 108, COL_DIM, "ÚLTIMO JOGO");
    const PlayStat *lp = last_played();
    if (lp) {
        char t[48]; strncpy(t, lp->title, 39); t[39] = 0;
        text_fit(F_H24, 254, 128, COL_WHITE, t, 270);
        char d[24], line[64]; fmt_duration(lp->minutes, d, sizeof(d));
        snprintf(line, sizeof(line), "%s jogados", d);
        fill_circle(260, 178, 4, COL_GREEN); draw_text(F_SM, 270, 170, COL_GREEN, line);
    } else {
        draw_text(F_H24, 254, 128, COL_DIM, "Nenhum jogo ainda");
        draw_text(F_SM, 254, 170, COL_DIM, "Abra a aba Jogos para começar.");
    }
    int online = 0, unread = 0;
    for (int i = 0; i < NFRIENDS; i++) { online += (friends[i].st != ST_INVIS); unread += dm_unread[i]; }
    char nb[8], nu[8], nh[24];
    nb[0] = (char)('0' + online % 10); nb[1] = 0; nu[0] = (char)('0' + unread % 10); nu[1] = 0;
    u32 tm = total_minutes();
    if (tm >= 60) snprintf(nh, sizeof(nh), "%u h", (unsigned)(tm / 60)); else snprintf(nh, sizeof(nh), "%u min", (unsigned)tm);
    stat_card(234, 220, nb, "Amigos online");
    stat_card(360, 220, nu, "Mensagens novas");
    stat_card(486, 220, nh, "Horas jogadas");
}

static void pill(int xr, int cy, const char *s);

/* ---------- jogos ---------- */
static const u64 tile_cols[6] = { C(214,96,60), C(66,140,214), C(86,176,110), C(166,110,210), C(214,170,60), C(60,170,170) };
static void tile(int x, int y, int s, const Game *g)
{
    rrect(x, y, s, s, 12, tile_cols[g->key % 6]);
    char ini[8] = { 0 }; int n = 0;
    const char *p = g->title;
    int c1 = *p ? utf8_next(&p) : '?';
    n += utf8_put(ini + n, to_upper(c1));
    while (*p == ' ') p++;
    const char *q = strchr(p, ' ');
    if (q) { q++; if (*q && isalnum((unsigned char)*q)) n += utf8_put(ini + n, to_upper((unsigned char)*q)); }
    ini[n] = 0;
    text_c(s > 50 ? F_H24 : F_SEMI, x + s / 2, y + s / 2 - LH(s > 50 ? F_H24 : F_SEMI) / 2, COL_WHITE, ini);
}
#define GVY 88
#define GVH 300
static void draw_game_row(int idx, int y, int sel)
{
    const Game *g = &games[idx];
    if (sel) rrect(233, y - 1, 380, 54, 19, th.accent);
    rrect(234, y, 378, 52, 18, th.input);
    tile(242, y + 4, 44, g);
    text_fit(F_SEMI, 298, y + 6, COL_WHITE, g->title, 210);
    char sub[64];
    snprintf(sub, sizeof(sub), "%s%s%s  ·  %s", g->id, g->id[0] ? "  ·  " : "", g->media ? "CD" : "DVD", g->dev ? "HD" : "USB");
    draw_text(F_SM, 298, y + 28, COL_DIM, sub);
    int m = game_minutes(g);
    char t[24]; if (m > 0) fmt_duration((u32)m, t, sizeof(t)); else strcpy(t, "Novo");
    int pw = text_w(F_SM, t) + 22;
    rrect(600 - pw, y + 13, pw, 26, 13, m > 0 ? th.sel : th.accent);
    text_c(F_SM, 600 - pw / 2, y + 13 + (26 - LH(F_SM)) / 2, m > 0 ? COL_WHITE : COL_WHITE, t);
}
static void draw_games(int frame)
{
    char sub[96];
    if (lib_state == 2 && ngames > 0) {
        char d[24]; fmt_duration(total_minutes(), d, sizeof(d));
        snprintf(sub, sizeof(sub), "%d jogos  ·  %s jogadas no total  ·  ordem: %s", ngames, d, sort_mode ? "mais jogados" : "nome");
    } else snprintf(sub, sizeof(sub), "Seus jogos do pendrive USB e do HD.");
    header("Jogos", sub);

    if (lib_state == 1) {
        rrect(234, 96, 378, 120, 22, th.input);
        text_c(F_H18, 423, 118, COL_WHITE, "Procurando jogos...");
        text_c(F_BODY, 423, 150, COL_DIM, scan_msg[0] == 'U' ? "Verificando o pendrive USB" : "Verificando o HD");
        for (int i = 0; i < 3; i++) fill_circle(403 + i * 20, 188, 5, ((frame / 15) % 3) == i ? th.accent : th.line);
        return;
    }
    if (lib_state == 0 || ngames == 0) {
        rrect(234, 96, 378, 168, 22, th.input);
        fill_circle(423, 144, 28, th.sel);
        icon(ICO_GAMES, 413, 134, th.accent);
        text_c(F_H18, 423, 184, COL_WHITE, lib_state == 0 ? "Seus jogos aparecem aqui" : "Nenhum jogo encontrado");
        text_c(F_SM, 423, 210, COL_DIM, lib_state == 0 ? "Conecte um pendrive ou HD com a pasta DVD (ISO)." : "Confira se as ISOs estão nas pastas DVD ou CD.");
        pill(500, 244, lib_state == 0 ? "X  Procurar jogos" : "X  Procurar de novo");
        return;
    }
    int total = ngames * 58;
    int top = game_sel * 58, bot = top + 54, target = game_scroll;
    if (top < game_scroll) target = top; else if (bot > game_scroll + GVH) target = bot - GVH;
    if (target > total - GVH) target = total - GVH;
    if (target < 0) target = 0;
    int dd = target - game_scroll;
    if (dd > -4 && dd < 4) game_scroll = target; else game_scroll += dd / 3;
    gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, SCR_W - 1, GVY - 2, GVY + GVH));
    for (int i = 0; i < ngames; i++) {
        int y = GVY + i * 58 - game_scroll;
        if (y + 54 < GVY - 4 || y > GVY + GVH + 4) continue;
        draw_game_row(gorder[i], y, i == game_sel);
    }
    gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, SCR_W - 1, 0, SCR_H - 1));
    if (total > GVH) {
        rrect(618, GVY, 4, GVH, 2, th.line);
        int th_h = GVH * GVH / total; if (th_h < 20) th_h = 20;
        rrect(618, GVY + (GVH - th_h) * game_scroll / (total - GVH), 4, th_h, 2, COL_DIM);
    }
}

/* ---------- configuracoes (lista com rolagem) ---------- */
enum { S_PHOTO, S_NAME, S_STATUS, S_CUSTOM, S_ACCOUNT, S_THEME, S_ACCENT, S_DENS, S_TIME, S_GAME, S_REPEAT, S_SAVE, S_RESET, S_ABOUT, S_EXIT };
typedef struct { int hdr; const char *title; int id; } SItem;
static const SItem sitems[] = {
    { 1, "PERFIL", 0 },       { 0, 0, S_PHOTO }, { 0, 0, S_NAME }, { 0, 0, S_STATUS }, { 0, 0, S_CUSTOM }, { 0, 0, S_ACCOUNT },
    { 1, "APARÊNCIA", 0 },    { 0, 0, S_THEME }, { 0, 0, S_ACCENT }, { 0, 0, S_DENS }, { 0, 0, S_TIME },
    { 1, "PRIVACIDADE", 0 },  { 0, 0, S_GAME },
    { 1, "SISTEMA", 0 },      { 0, 0, S_REPEAT }, { 0, 0, S_SAVE }, { 0, 0, S_RESET }, { 0, 0, S_ABOUT }, { 0, 0, S_EXIT },
};
#define NSITEMS (int)(sizeof(sitems)/sizeof(sitems[0]))
static int set_sel = 1, set_scroll = 0, armed = -1;
static int pick_open = 0, pick_sel = 0;
static int item_h(int i)     { return sitems[i].hdr ? 20 : (sitems[i].id == S_PHOTO ? 56 : 34); }
static int item_pitch(int i) { return sitems[i].hdr ? 26 : (sitems[i].id == S_PHOTO ? 62 : 38); }
static int item_y(int i)     { int y = 0; for (int k = 0; k < i; k++) y += item_pitch(k); return y; }
static void set_move(int d)
{
    int i = set_sel + d;
    while (i >= 0 && i < NSITEMS && sitems[i].hdr) i += d;
    if (i >= 0 && i < NSITEMS) { set_sel = i; armed = -1; }
}

static void row_bg(int y, int h, int sel, int r)
{
    if (sel) rrect(233, y - 1, 380, h + 2, r + 1, th.accent);
    rrect(234, y, 378, h, r, th.input);
}
static void toggle(int xr, int cy, int on)
{
    rrect(xr - 40, cy - 11, 40, 22, 11, on ? th.accent : th.line);
    fill_circle(xr - (on ? 11 : 29), cy, 8, COL_WHITE);
}
static void pill(int xr, int cy, const char *s)
{
    int pw = text_w(F_SEMI, s) + 30;
    rrect(xr - pw, cy - 13, pw, 26, 13, th.accent);
    text_c(F_SEMI, xr - pw / 2, cy - LH(F_SEMI) / 2, COL_WHITE, s);
}
static void draw_setting_item(int i, int y, int sel)
{
    const SItem *it = &sitems[i];
    if (it->hdr) { draw_text(F_SM, 240, y + 2, COL_DIM, it->title); return; }
    int id = it->id, h = item_h(i), vr = 596, cy = y + h / 2;
    if (id == S_PHOTO) {
        row_bg(y, h, sel, 20);
        avatar_img(268, y + h / 2, 22, my_av);
        draw_text(F_SEMI, 302, y + 8, COL_WHITE, "Foto de perfil");
        draw_text(F_SM, 302, y + 30, COL_DIM, av_names[my_av]);
        pill(vr, cy, "X  Escolher");
        return;
    }
    static const char *lab[] = { "", "Apelido", "Status", "Status personalizado", "Conta Together Play", "Tema", "Cor de destaque",
                                 "Densidade das mensagens", "Mostrar horário", "Compartilhar o jogo atual", "Repetição das teclas",
                                 "Salvar no cartão de memória", "Restaurar padrões", "Sobre", "Sair do aplicativo" };
    row_bg(y, h, sel, 17);
    const char *l = lab[id];
    u64 lc = COL_WHITE;
    if (armed == id) {
        l = id == S_EXIT ? "Aperte X de novo para sair" : (id == S_SAVE ? "Aperte X de novo para formatar" :
            (id == S_ACCOUNT ? "Aperte X de novo para sair da conta" : "Aperte X de novo para restaurar"));
        lc = C(255, 130, 130);
    }
    draw_text(F_SEMI, 252, y + (h - LH(F_SEMI)) / 2, lc, l);
    switch (id) {
        case S_NAME:   text_fit(F_BODY, vr - text_w(F_BODY, my_name), cy - LH(F_BODY) / 2, th.accent, my_name, 150); break;
        case S_STATUS:
            st_icon(my_status, 1, vr - 16, cy - 8);
            draw_text(F_BODY, vr - 24 - text_w(F_BODY, st_label[my_status]), cy - LH(F_BODY) / 2, COL_DIM, st_label[my_status]); break;
        case S_CUSTOM: {
            const char *v = custom_status[0] ? custom_status : "Nenhum";
            int w = text_w(F_BODY, v); if (w > 130) w = 130;
            text_fit(F_BODY, vr - w, cy - LH(F_BODY) / 2, custom_status[0] ? th.accent : COL_DIM, v, 130); break; }
        case S_ACCOUNT:
            if (acct_linked) { int w = text_w(F_BODY, acct_name[0] ? acct_name : "Conectada"); if (w > 130) w = 130;
                text_fit(F_BODY, vr - w, cy - LH(F_BODY) / 2, COL_GREEN, acct_name[0] ? acct_name : "Conectada", 130); }
            else pill(vr, cy, "Entrar com QR Code");
            break;
        case S_THEME:  pill(vr, cy, themes[cur_theme].name); break;
        case S_ACCENT:
            fill_circle(vr - 10, cy, 10, th.accent);
            draw_text(F_BODY, vr - 28 - text_w(F_BODY, acc_names[accent_idx]), cy - LH(F_BODY) / 2, COL_DIM, acc_names[accent_idx]); break;
        case S_DENS:   pill(vr, cy, dens_names[density]); break;
        case S_TIME:   toggle(vr, cy, show_time); break;
        case S_GAME:   toggle(vr, cy, show_game); break;
        case S_REPEAT: pill(vr, cy, speed_names[key_speed]); break;
        case S_SAVE: {
            const char *v = mc_state == 1 ? "Salvo" : (!mc_ok ? "Sem cartão" : (mc_unfmt ? "Não formatado" : (mc_state == 2 ? "Erro" : "Aguardando")));
            draw_text(F_BODY, vr - text_w(F_BODY, v), cy - LH(F_BODY) / 2, mc_state == 1 ? COL_GREEN : COL_DIM, v); break; }
        default: break;
    }
}
static void draw_settings(void)
{
    header("Config", "Deixe o app do seu jeito. Tudo é salvo sozinho.");
    const int VY = 88, VH = 300;
    int top = item_y(set_sel) - ((set_sel > 0 && sitems[set_sel - 1].hdr) ? item_pitch(set_sel - 1) : 0);
    int bot = item_y(set_sel) + item_h(set_sel);
    int target = set_scroll;
    if (top < set_scroll) target = top; else if (bot > set_scroll + VH) target = bot - VH;
    int total = item_y(NSITEMS - 1) + item_h(NSITEMS - 1);
    if (target > total - VH) target = total - VH;
    if (target < 0) target = 0;
    int d = target - set_scroll;
    if (d > -4 && d < 4) set_scroll = target; else set_scroll += d / 3;

    gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, SCR_W - 1, VY - 2, VY + VH));
    for (int i = 0; i < NSITEMS; i++) {
        int y = VY + item_y(i) - set_scroll;
        if (y + item_h(i) < VY - 4 || y > VY + VH + 4) continue;
        draw_setting_item(i, y, i == set_sel);
    }
    gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, SCR_W - 1, 0, SCR_H - 1));
    if (total > VH) {
        rrect(618, VY, 4, VH, 2, th.line);
        int th_h = VH * VH / total; if (th_h < 20) th_h = 20;
        rrect(618, VY + (VH - th_h) * set_scroll / (total - VH), 4, th_h, 2, COL_DIM);
    }
}
static void dim_screen_fwd(void);
static void change_value(int id, int d)
{
    switch (id) {
        case S_PHOTO:  my_av = (my_av + d + AV_COUNT) % AV_COUNT; break;
        case S_STATUS: my_status = (my_status + d + 4) % 4; break;
        case S_THEME:  set_theme((cur_theme + d + NTHEMES) % NTHEMES); break;
        case S_ACCENT: accent_idx = (accent_idx + d + 9) % 9; set_theme(cur_theme); break;
        case S_DENS:   density = !density; break;
        case S_TIME:   show_time = !show_time; break;
        case S_GAME:   show_game = !show_game; break;
        case S_REPEAT: key_speed = (key_speed + d + 3) % 3; break;
        default: break;
    }
}
static void setting_action(int id)      /* tecla X */
{
    if (id != S_RESET && id != S_EXIT && id != S_SAVE && id != S_ACCOUNT) armed = -1;
    switch (id) {
        case S_PHOTO:  pick_open = 1; pick_sel = my_av; break;
        case S_NAME:   open_kb(1); break;
        case S_CUSTOM: open_kb(2); break;
        case S_STATUS: modal_open = 1; modal_sel = my_status; break;
        case S_ACCOUNT:
            if (!acct_linked) { armed = -1; open_login(); }
            else if (armed == id) { acct_linked = 0; acct_name[0] = 0; armed = -1; }
            else armed = id;
            break;
        case S_SAVE:
            if (mc_unfmt && armed != id) { armed = id; break; }
            armed = -1;
            if (mc_unfmt) mc_format();
            save_now();
            break;
        case S_RESET: if (armed == id) { reset_defaults(); armed = -1; } else armed = id; break;
        case S_ABOUT: about_open = 1; break;
        case S_EXIT:
            if (armed == id) { save_now(); LoadExecPS2("rom0:OSDSYS", 0, NULL); Exit(0); }
            else armed = id;
            break;
        default: change_value(id, 1); break;
    }
}

/* ---------- seletor de foto de perfil (grade 8x3) ---------- */
static void pick_move(int dx, int dy)
{
    int n = pick_sel + dx + dy * 8;
    if (dx && (n / 8 != pick_sel / 8 || n < 0)) return;       /* nao pula de linha ao andar de lado */
    if (n >= 0 && n < AV_COUNT) pick_sel = n;
}
static void draw_avatar_picker(void)
{
    dim_screen_fwd();
    rrect(120, 52, 400, 336, 22, th.side);
    text_c(F_H18, 320, 66, COL_WHITE, "Escolha sua foto");
    rect(238, 98, 402, 99, th.line);
    for (int i = 0; i < AV_COUNT; i++) {
        int cx = 166 + (i % 8) * 44 + 22 - 22 + 22 - 0, cy = 134 + (i / 8) * 54;
        cx = 164 + (i % 8) * 44 + 22;
        if (i == pick_sel) fill_circle(cx, cy, 23, th.accent);
        avatar_img(cx, cy, 20, i);
    }
    text_c(F_H18, 320, 312, COL_WHITE, av_names[pick_sel]);
    text_c(F_SM, 320, 340, COL_DIM, "Personagens originais, inspirados em animes e jogos.");
}

/* ---------- janelas por cima da tela ---------- */
static void dim_screen(void) { rect(0, 0, SCR_W, SCR_H, GS_SETREG_RGBAQ(0, 0, 0, 0x58, 0)); }
static void dim_screen_fwd(void) { dim_screen(); }
static void draw_status_modal(void)
{
    dim_screen();
    rrect(170, 64, 300, 272, 22, th.side);
    text_c(F_H18, 320, 80, COL_WHITE, "Definir status");
    rect(238, 108, 402, 109, th.line);
    for (int i = 0; i < 4; i++) {
        int y = 116 + i * 40;
        if (modal_sel == i) rrect(182, y, 276, 36, 16, th.sel);
        st_icon(i, 1, 200, y + 10);
        draw_text(F_SEMI, 228, y + (36 - LH(F_SEMI)) / 2, COL_WHITE, st_label[i]);
        if (my_status == i) fill_circle(438, y + 18, 5, th.accent);
    }
    int y = 284;
    rrect(182, y, 276, 40, 16, modal_sel == 4 ? th.sel : th.input);
    fill_circle(207, y + 20, 10, COL_DIM);
    fill_circle(203, y + 17, 2, th.input); fill_circle(211, y + 17, 2, th.input);
    rect(202, y + 24, 212, y + 26, th.input);
    text_fit(F_BODY, 228, y + (40 - LH(F_BODY)) / 2, COL_WHITE,
             custom_status[0] ? custom_status : "Definir status personalizado", 218);
}
static void draw_about(void)
{
    dim_screen();
    rrect(130, 56, 380, 312, 22, th.side);
    avatar_img(320, 104, 32, AV_SHARK);
    text_c(F_H18, 320, 144, COL_WHITE, "Together Play");
    text_c(F_SM, 320, 168, COL_DIM, "Versão 1.0");
    text_c(F_BODY, 320, 192, COL_WHITE, "Jogue junto, converse e veja quem está online.");
    char id[40]; snprintf(id, sizeof(id), "ID do aparelho: %08X", (unsigned)dev_id);
    text_c(F_SM, 320, 220, COL_DIM, id);
    text_c(F_SM, 320, 240, COL_DIM, "Feito com ps2dev e gsKit");
    text_c(F_SM, 320, 258, COL_DIM, "Fonte Inter (SIL OFL 1.1)");
    text_c(F_SM, 320, 276, COL_DIM, "QR Code: Project Nayuki (MIT)");
    text_c(F_SM, 320, 294, COL_DIM, "Jogos: Neutrino, de rickgaiser (AFL-3.0)");
    pill(380, 340, "Fechar");
}
static void draw_game_modal(void)
{
    dim_screen();
    rrect(150, 64, 340, 300, 22, th.side);
    if (game_modal == 2) {
        text_c(F_H18, 320, 90, COL_WHITE, "Não foi possível abrir");
        int len = (int)strlen(launch_err), half = len > 40 ? 40 : len;
        char l1[64], l2[64]; strncpy(l1, launch_err, half); l1[half] = 0;
        int cut = half; while (cut > 20 && launch_err[cut] && launch_err[cut] != ' ') cut--;
        if (len > 40) { strncpy(l1, launch_err, cut); l1[cut] = 0; strncpy(l2, launch_err + cut + 1, 63); l2[63] = 0; } else l2[0] = 0;
        text_c(F_BODY, 320, 140, COL_DIM, l1); text_c(F_BODY, 320, 164, COL_DIM, l2);
        pill(390, 330, "Fechar");
        return;
    }
    const Game *g = &games[gorder[game_sel]];
    tile(290, 82, 60, g);
    {   /* titulo centralizado (com reticencias se for longo) */
        int tw = text_w(F_H18, g->title);
        if (tw <= 304) text_c(F_H18, 320, 152, COL_WHITE, g->title);
        else text_fit(F_H18, 168, 152, COL_WHITE, g->title, 304);
    }
    char line[64];
    snprintf(line, sizeof(line), "%s%s%s  ·  %s", g->id, g->id[0] ? "  ·  " : "", g->media ? "CD" : "DVD", g->dev ? "HD" : "USB");
    text_c(F_SM, 320, 180, COL_DIM, line);
    char t[24], when[32] = "nunca";
    PlayStat *s = stat_get(g->key, 0);
    fmt_duration(s ? s->minutes : 0, t, sizeof(t));
    if (s && s->last) { char dt[16]; fmt_date(s->last, dt, sizeof(dt)); snprintf(when, sizeof(when), "%s", dt); }
    rrect(170, 204, 140, 62, 16, th.input); rrect(330, 204, 140, 62, 16, th.input);
    text_c(F_SM, 240, 214, COL_DIM, "Tempo jogado"); text_c(F_SEMI, 240, 236, COL_WHITE, t);
    text_c(F_SM, 400, 214, COL_DIM, "Última vez"); text_c(F_SEMI, 400, 236, COL_WHITE, when);
    text_c(F_SM, 320, 280, COL_DIM, "O tempo é contado quando você volta ao Together Play.");
    rrect(180, 308, 140, 38, 19, th.accent); text_c(F_SEMI, 250, 308 + (38 - LH(F_SEMI)) / 2, COL_WHITE, "X  Jogar");
    rrect(330, 308, 140, 38, 19, th.sel);    text_c(F_SEMI, 400, 308 + (38 - LH(F_SEMI)) / 2, COL_WHITE, "Círculo  Voltar");
}
static void draw_session_modal(void)
{
    dim_screen();
    rrect(150, 80, 340, 270, 22, th.side);
    text_c(F_H18, 320, 100, COL_WHITE, "Bem-vindo de volta!");
    text_c(F_BODY, 320, 138, COL_DIM, "Você jogou");
    text_fit(F_SEMI, 190, 164, th.accent, pend_title[0] ? pend_title : "um jogo", 260);
    char t[24]; fmt_duration(sess_min, t, sizeof(t));
    text_c(F_H24, 320, 196, COL_WHITE, t);
    text_c(F_SM, 320, 236, COL_DIM, "Use ← → para ajustar de 5 em 5 minutos.");
    rrect(176, 276, 144, 40, 20, th.accent); text_c(F_SEMI, 248, 276 + (40 - LH(F_SEMI)) / 2, COL_WHITE, "X  Registrar");
    rrect(330, 276, 144, 40, 20, th.sel);    text_c(F_SEMI, 402, 276 + (40 - LH(F_SEMI)) / 2, COL_WHITE, "Círculo  Descartar");
}

/* ---------- tela de login (QR Code) ---------- */
static void draw_login(int frame)
{
    fill_circle(56, 56, 16, th.accent);
    draw_text(F_H24, 84, 40, COL_WHITE, "Together Play");
    draw_text(F_BODY, 40, 96, COL_DIM, "Entre com o seu celular para levar");
    draw_text(F_BODY, 40, 118, COL_DIM, "seus amigos e suas horas de jogo.");
    static const char *steps[3] = { "Abra o Together Play no celular", "Toque em Conectar ao PS2", "Escaneie o código ao lado" };
    for (int i = 0; i < 3; i++) {
        int y = 156 + i * 36;
        fill_circle(52, y + 11, 12, th.accent);
        char n[2] = { (char)('1' + i), 0 };
        text_c(F_SEMI, 52, y + 11 - LH(F_SEMI) / 2, COL_WHITE, n);
        draw_text(F_BODY, 76, y + 11 - LH(F_BODY) / 2, COL_WHITE, steps[i]);
    }
    rrect(40, 272, 300, 30, 15, th.input);
    fill_circle(58, 287, 5, ((frame / 30) % 2) ? COL_DIM : th.line);
    draw_text(F_SM, 72, 287 - LH(F_SM) / 2, COL_DIM, "Servidor ainda não disponível nesta versão");
    rrect(40, 316, 300, 36, 18, th.accent);
    text_c(F_SEMI, 190, 316 + (36 - LH(F_SEMI)) / 2, COL_WHITE, "X  Gerar novo código");
    rrect(40, 360, 300, 36, 18, th.sel);
    text_c(F_SEMI, 190, 360 + (36 - LH(F_SEMI)) / 2, COL_WHITE, "Start  Continuar sem conta");

    if (qr_ok) {
        int sc = qr_size <= 33 ? 6 : 5, q = 4, card = (qr_size + 2 * q) * sc;
        int cx0 = 378 + (222 - card) / 2, cy0 = 40 + (222 - card) / 2;
        rrect(cx0, cy0, card, card, 18, C(250, 250, 250));
        u64 dark = C(24, 20, 16);
        for (int y = 0; y < qr_size; y++) {
            int x = 0;
            while (x < qr_size) {
                if (!qrcodegen_getModule(qr_buf, x, y)) { x++; continue; }
                int x0 = x; while (x < qr_size && qrcodegen_getModule(qr_buf, x, y)) x++;
                rect(cx0 + (q + x0) * sc, cy0 + (q + y) * sc, cx0 + (q + x) * sc, cy0 + (q + y + 1) * sc, dark);
            }
        }
    }
    char code[16]; snprintf(code, sizeof(code), "%.4s-%.4s", pair_code, pair_code + 4);
    text_c(F_SM, 489, 282, COL_DIM, "CÓDIGO DE PAREAMENTO");
    text_c(F_H24, 489, 302, COL_WHITE, code);
    text_c(F_SM, 489, 338, COL_DIM, "Se a câmera não abrir, digite o código");
    text_c(F_SM, 489, 354, COL_DIM, "no app em Conectar ao PS2.");
}

static const char *hint_text(int section)
{
    if (pick_open) return "←→↑↓ Mover     X Escolher     Círculo Cancelar";
    if (sess_open) return "←→ Ajustar     X Registrar     Círculo Descartar";
    if (about_open) return "X Fechar     Círculo Fechar";
    if (game_modal) return game_modal == 2 ? "X Fechar     Círculo Fechar" : "X Jogar     Círculo Voltar";
    if (modal_open) return "↑↓ Selecionar     X Confirmar     Círculo Fechar";
    if (login_open) return "X Novo código     Start Continuar sem conta     Círculo Voltar";
    if (kb_open) return kb_mode == 0 ? "X Digitar     Quadrado Apagar     Start Enviar     Círculo Cancelar"
                                     : "X Digitar     Quadrado Apagar     Start Salvar     Círculo Cancelar";
    if (section == SEC_SET) return "↑↓ Selecionar     ←→ Alterar     X Editar     Círculo Voltar     Select Status";
    if (section == SEC_GAMES) return lib_state == 2 && ngames > 0
        ? "X Abrir     Quadrado Ordenar     Triângulo Atualizar     Start OPL     Select Status"
        : "X Procurar jogos     Start OPL     L1 R1 Seção     Select Status";
    if (section == SEC_DMS) return dm_open ? "X Escrever     Círculo Voltar     L1 R1 Seção     Select Status"
                                           : "↑↓ Selecionar     X Abrir     ←→ Seção     Select Status";
    return "←→ Seção     ↑↓ Selecionar     X Escrever     Select Status";
}
static void draw_hints(int section)
{
    rrect(10, 410, 620, 28, 14, th.side);
    draw_text(F_SM, 28, 410 + (28 - LH(F_SM)) / 2, COL_DIM, hint_text(section));
}

static void draw_bg(void)
{
    gsKit_prim_quad_gouraud(gs, 0, 0, SCR_W, 0, 0, SCR_H, SCR_W, SCR_H, 0, th.bgtop, th.bgtop, th.bg, th.bg);
}

/* ---------- modulos da BIOS + controle ---------- */
static int pad_ok = 0, use_x = 0;
static void load_pad_modules(void)
{
    SifInitRpc(0);
    use_x = SifLoadModule("rom0:XSIO2MAN", 0, NULL) >= 0;          /* BIOS novas usam os modulos "X" */
    if (!use_x) SifLoadModule("rom0:SIO2MAN", 0, NULL);
    pad_ok = SifLoadModule(use_x ? "rom0:XPADMAN" : "rom0:PADMAN", 0, NULL) >= 0;
}
static void load_mc_modules(void)
{
    int a = SifLoadModule(use_x ? "rom0:XMCMAN" : "rom0:MCMAN", 0, NULL);
    int b = SifLoadModule(use_x ? "rom0:XMCSERV" : "rom0:MCSERV", 0, NULL);
    mc_ok = (a >= 0 && b >= 0) && mcInit(use_x ? MC_TYPE_XMC : MC_TYPE_MC) >= 0;
    printf("TOGETHERPLAY modulos x=%d pad=%d mc=%d\n", use_x, pad_ok, mc_ok);
}
static void open_pad(void)
{
    if (!pad_ok) return;                      /* sem modulo de controle, padInit travaria */
    padInit(0);
    padPortOpen(0, 0, padBuf);
    for (int i = 0; i < 180; i++) {
        int st = padGetState(0, 0);
        if (st == PAD_STATE_STABLE || st == PAD_STATE_FINDCTP1) break;
        gsKit_vsync_wait();
    }
}
static u32 read_pad(void)
{
    struct padButtonStatus b;
    if (!pad_ok || padRead(0, 0, &b) == 0) return 0;
    return 0xffff ^ b.btns;
}

static void init_atlas(void)
{
    memset(&atlas, 0, sizeof(atlas));
    atlas.Width = ATLAS_W; atlas.Height = ATLAS_H; atlas.PSM = GS_PSM_CT32;
    atlas.Filter = GS_FILTER_NEAREST;
    u32 sz = gsKit_texture_size_ee(ATLAS_W, ATLAS_H, GS_PSM_CT32);
    u32 *p = (u32 *)memalign(128, sz);
    for (int i = 0; i < ATLAS_W * ATLAS_H; i++) p[i] = 0x00808080u | ((u32)atlas_a[i] << 24);   /* 0x80 = neutro na modulação */
    atlas.Mem = p;
    atlas.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(ATLAS_W, ATLAS_H, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
    gsKit_texture_upload(gs, &atlas);

    memset(&avtex, 0, sizeof(avtex));
    avtex.Width = AV_W; avtex.Height = AV_H; avtex.PSM = GS_PSM_CT32; avtex.Filter = GS_FILTER_LINEAR;
    u32 sz2 = gsKit_texture_size_ee(AV_W, AV_H, GS_PSM_CT32);
    u32 *q = (u32 *)memalign(128, sz2);
    memcpy(q, avatars_rgba, AV_W * AV_H * 4);
    avtex.Mem = q;
    avtex.Vram = gsKit_vram_alloc(gs, gsKit_texture_size(AV_W, AV_H, GS_PSM_CT32), GSKIT_ALLOC_USERBUFFER);
    gsKit_texture_upload(gs, &avtex);
}
#define ALPHA_NORMAL 0x44    /* Cs*As + Cd*(1-As), As=0x80 = opaco */
static void frame_begin(void)
{
    nspr = 0;
    gsKit_set_primalpha(gs, ALPHA_NORMAL, 0);
    gsKit_clear(gs, th.bg);
    draw_bg();
}

#ifdef DEMO_LIBRARY      /* so para gerar imagens de demonstracao; nao entra na versao final */
static void demo_library(void)
{
    static const char *names[] = { "SLUS_209.05.God of War II.iso", "SCUS_973.28.Gran Turismo 4.iso", "SCUS_972.99.Shadow of the Colossus.iso",
                                   "SLUS_210.07.Grand Theft Auto San Andreas.iso", "SCES_525.32.Jak and Daxter.iso", "SLUS_200.07.Tekken Tag Tournament.iso" };
    for (int i = 0; i < 6; i++) { Game *g = &games[ngames]; memset(g, 0, sizeof(*g)); parse_game_name(names[i], g);
        snprintf(g->path, sizeof(g->path), "DVD/%s", names[i]); g->dev = (u8)(i == 4); ngames++; }
    stats_add(games[0].key, games[0].title, 1535, 9000 * 1440); stats_add(games[1].key, games[1].title, 612, 9001 * 1440);
    stats_add(games[2].key, games[2].title, 95, 9002 * 1440);
    sort_games(); lib_state = 2; skip_login = 1; login_open = 0;
#ifdef DEMO_SESSION
    pend_key = games[3].key; strncpy(pend_title, games[3].title, 39); pend_start = 1; sess_min = 135; sess_open = 1;
#endif
}
#endif

/* ---------- tela de inicializacao: mostra cada etapa (se travar, a ultima linha diz onde) ---------- */
#define BOOT_MAX 16
static char boot_lines[BOOT_MAX][84];
static int boot_n = 0, boot_bad = 0;
static void boot_draw(void)
{
    frame_begin();
    fill_circle(56, 48, 16, th.accent);
    draw_text(F_H24, 84, 32, COL_WHITE, "Together Play");
    draw_text(F_SM, 40, 80, COL_DIM, "Iniciando... se esta tela parar, anote a ultima linha.");
    for (int i = 0; i < boot_n; i++)
        draw_text(F_BODY, 40, 108 + i * 20, strstr(boot_lines[i], "FALHOU") ? C(255, 130, 130) : COL_WHITE, boot_lines[i]);
    if (boot_bad) draw_text(F_SM, 40, 420, C(255, 190, 120), "Alguma etapa falhou. O app continua mesmo assim.");
    gsKit_queue_exec(gs);
    gsKit_sync_flip(gs);
}
static void boot_show(void) { boot_draw(); boot_draw(); }           /* 2 quadros: os dois buffers */
static void boot_add(const char *s)
{
    if (boot_n < BOOT_MAX) { strncpy(boot_lines[boot_n], s, 83); boot_lines[boot_n][83] = 0; boot_n++; }
    boot_show();
}
static void boot_begin(const char *s)
{
    if (boot_n < BOOT_MAX) { snprintf(boot_lines[boot_n], sizeof(boot_lines[0]), "%s ...", s); boot_n++; }
    printf("TOGETHERPLAY boot: %s\n", s);
    boot_show();
}
static void boot_end(int ok)
{
    if (boot_n) {
        char *l = boot_lines[boot_n - 1]; size_t n = strlen(l);
        if (n >= 4) l[n - 4] = 0;
        strncat(l, ok ? " ok" : " FALHOU", 83 - strlen(l));
        if (!ok) boot_bad = 1;
    }
    boot_show();
}
static void video_start(void)
{
    gs = gsKit_init_global();
    gs->PrimAlphaEnable = GS_SETTING_ON;       /* alpha da textura (fonte e cantos suaves) */
    gs->DoubleBuffering = GS_SETTING_ON;
    gs->ZBuffering      = GS_SETTING_OFF;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs);
    gsKit_mode_switch(gs, GS_ONESHOT);
    init_atlas();
}

#ifdef DIAG_MODE      /* ELF de diagnostico: mostra o que o seu console responde */
int main(int argc, char **argv)
{
    char b[84];
    from_cdrom = (argc > 0 && argv && argv[0] && strncmp(argv[0], "cdrom", 5) == 0);
    set_theme(cur_theme);
    video_start();
    boot_add("DIAGNOSTICO - Together Play (tire uma foto desta tela)");
    snprintf(b, sizeof(b), "Video: %dx%d  modo=%d  entrelacado=%d  regiao da BIOS='%c'", gs->Width, gs->Height, gs->Mode, gs->Interlace,
             *(volatile char *)0xBFC7FF52);
    boot_add(b);
    snprintf(b, sizeof(b), "Aberto de: %s", (argc > 0 && argv && argv[0]) ? argv[0] : "(desconhecido)");
    boot_add(b);
    boot_add(from_cdrom ? "Modo: ISO (disco virtual). Prefira abrir o .ELF." : "Modo: ELF direto (recomendado)");
    SifInitRpc(0);
    int r;
    boot_begin("Modulo de controle"); r = SifLoadModule("rom0:XSIO2MAN", 0, NULL); use_x = r >= 0;
    if (!use_x) r = SifLoadModule("rom0:SIO2MAN", 0, NULL);
    snprintf(b, sizeof(b), "BIOS %s (id=%d)", use_x ? "nova: modulos X" : "antiga: modulos normais", r);
    boot_end(r >= 0); boot_add(b);
    boot_begin(use_x ? "XPADMAN" : "PADMAN"); r = SifLoadModule(use_x ? "rom0:XPADMAN" : "rom0:PADMAN", 0, NULL); pad_ok = r >= 0; boot_end(pad_ok);
    boot_begin(use_x ? "XMCMAN + XMCSERV" : "MCMAN + MCSERV"); load_mc_modules(); boot_end(mc_ok);
    boot_begin("Lendo o cartao de memoria"); int ready = mc_card_ready(); boot_end(ready || mc_unfmt);
    snprintf(b, sizeof(b), "Cartao: %s", ready ? "pronto" : (mc_unfmt ? "sem formato" : "ausente"));
    boot_add(b);
    boot_begin("Abrindo o controle"); open_pad(); boot_end(pad_ok);
    if (from_cdrom) boot_add("Relogio: desligado no modo ISO (normal)");
    else {
        boot_begin("Relogio do PS2 (pode demorar)");
        u32 secs; u32 m = rtc_minutes(&secs);
        if (m) { char d[16]; fmt_date(m, d, sizeof(d)); snprintf(b, sizeof(b), "Relogio: %s %02u:%02u", d, (unsigned)((m % 1440) / 60), (unsigned)(m % 60)); boot_end(1); boot_add(b); }
        else boot_end(0);
    }
    boot_add("Fim do diagnostico. Esta tela fica parada.");
    for (;;) boot_draw();
    return 0;
}
#else
int main(int argc, char **argv)
{
    from_cdrom = (argc > 0 && argv && argv[0] && strncmp(argv[0], "cdrom", 5) == 0);
    init_data();
    init_keys();
    set_theme(cur_theme);

    video_start();                                  /* o video vem primeiro, antes de qualquer modulo do IOP */
    boot_begin("Video"); boot_end(1);
    boot_begin("Modulos de controle"); load_pad_modules(); boot_end(pad_ok);
    boot_begin("Cartao de memoria"); load_mc_modules(); boot_end(mc_ok);
    boot_begin("Lendo configuracoes"); int loaded = mc_load(); boot_end(1);
    printf("TOGETHERPLAY config carregada=%d\n", loaded);
    { u32 cnt; asm volatile("mfc0 %0, $9" : "=r"(cnt)); rng_state ^= cnt * 2246822519u + 0x1234567u; if (!rng_state) rng_state = 1; }
    if (!dev_id) { dev_id = rng(); if (!dev_id) dev_id = 1; }
    if (pend_key) {                                           /* voltou de uma partida */
        boot_begin("Relogio do PS2");
        u32 now0 = rtc_minutes(NULL);
        boot_end(now0 != 0);
        u32 el = (now0 > pend_start && pend_start) ? now0 - pend_start : 0;
        if (el > 0) { sess_min = el > 1440 ? 1440 : el; sess_open = 1; } else { pend_key = 0; pend_start = 0; }
    }
    if (!acct_linked && !skip_login) open_login();
    pack_save(&last_saved); last_seen = last_saved;
#ifdef DEMO_LIBRARY
    demo_library();
#endif
    boot_begin("Abrindo o controle"); open_pad(); boot_end(pad_ok);
    printf("TOGETHERPLAY video ok\n");
    printf("TOGETHERPLAY pad ok\n");
    if (boot_bad) for (int i = 0; i < 150; i++) boot_draw();     /* deixa ler o aviso por ~2,5 s */

    static const u32 rmask[5] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_SQUARE };
    int hold[5] = { 0, 0, 0, 0, 0 };
    int section = SEC_CHAT, ch = 2, frame = 0;
    u32 prev = 0;

    for (;;) {
        u32 now = read_pad(), press = now & ~prev, trig = press;
        prev = now;
        for (int i = 0; i < 5; i++) {
            if (now & rmask[i]) { hold[i]++; if (hold[i] > rep_delay[key_speed] && hold[i] % rep_rate[key_speed] == 0) trig |= rmask[i]; }
            else hold[i] = 0;
        }
        int cur = (section == SEC_DMS && dm_open) ? NCH + dm_sel : ch;

        if (sess_open) {
            if ((trig & PAD_LEFT) && sess_min > 5)        sess_min -= 5;
            if ((trig & PAD_RIGHT) && sess_min < 1435)    sess_min += 5;
            if (press & PAD_CROSS) { stats_add(pend_key, pend_title, sess_min, rtc_minutes(NULL)); pend_key = 0; pend_start = 0; sess_open = 0; sort_games(); }
            if (press & PAD_CIRCLE) { pend_key = 0; pend_start = 0; sess_open = 0; }
        } else if (pick_open) {
            if (trig & PAD_LEFT)  pick_move(-1, 0);
            if (trig & PAD_RIGHT) pick_move(1, 0);
            if (trig & PAD_UP)    pick_move(0, -1);
            if (trig & PAD_DOWN)  pick_move(0, 1);
            if (press & PAD_CROSS)  { my_av = pick_sel; pick_open = 0; }
            if (press & PAD_CIRCLE) pick_open = 0;
        } else if (login_open) {
            if (press & PAD_CROSS) new_pair_code();
            if (press & PAD_START) { skip_login = 1; login_open = 0; }
            if (press & PAD_CIRCLE) login_open = 0;
        } else if (about_open) {
            if (press & (PAD_CROSS | PAD_CIRCLE)) about_open = 0;
        } else if (game_modal) {
            if (game_modal == 1 && (press & PAD_CROSS)) { launch_game(&games[gorder[game_sel]]); game_modal = 2; }
            else if (game_modal == 2 && (press & PAD_CROSS)) game_modal = 0;
            if (press & PAD_CIRCLE) game_modal = 0;
        } else if (modal_open) {
            if ((trig & PAD_UP) && modal_sel > 0) modal_sel--;
            if ((trig & PAD_DOWN) && modal_sel < 4) modal_sel++;
            if (press & PAD_CROSS) {
                if (modal_sel < 4) { my_status = modal_sel; modal_open = 0; }
                else { modal_open = 0; open_kb(2); }
            }
            if (press & PAD_CIRCLE) modal_open = 0;
        } else if (kb_open) {
            if (trig & PAD_UP)    kb_move(-1, 0);
            if (trig & PAD_DOWN)  kb_move(1, 0);
            if (trig & PAD_LEFT)  kb_move(0, -1);
            if (trig & PAD_RIGHT) kb_move(0, 1);
            if (press & PAD_CROSS)  kb_press(cur);
            if (trig & PAD_SQUARE)  tb_delete();
            if (press & PAD_START)  kb_commit(cur);
            if (press & PAD_CIRCLE) kb_close();
        } else {
            if ((press & PAD_R1) && section < NSEC - 1) { section++; dm_open = 0; }
            if ((press & PAD_L1) && section > 0) { section--; dm_open = 0; }
            if (press & PAD_SELECT) { modal_open = 1; modal_sel = my_status; }
            if (section == SEC_SET) {
                if (trig & PAD_DOWN) set_move(1);
                if (trig & PAD_UP)   set_move(-1);
                int id = sitems[set_sel].id;
                if (trig & PAD_LEFT)  change_value(id, -1);
                if (trig & PAD_RIGHT) change_value(id, 1);
                if (press & PAD_CROSS) setting_action(id);
                if (press & PAD_CIRCLE) section = SEC_CHAT;
            } else if (section == SEC_GAMES) {
                if (lib_state == 1) { /* buscando: espera */ }
                else if (lib_state == 2 && ngames > 0) {
                    if ((trig & PAD_DOWN) && game_sel < ngames - 1) game_sel++;
                    if ((trig & PAD_UP)   && game_sel > 0)          game_sel--;
                    if (press & PAD_CROSS) { game_modal = 1; launch_err[0] = 0; }
                    if (press & PAD_TRIANGLE) scan_start();
                    if (press & PAD_SQUARE) { sort_mode = !sort_mode; sort_games(); }
                } else if (press & PAD_CROSS) scan_start();
                if (press & PAD_START) open_opl();
                if (trig & PAD_RIGHT) section++;
                if (trig & PAD_LEFT)  section--;
            } else if (section == SEC_DMS) {
                if (!dm_open) {
                    if ((trig & PAD_DOWN) && dm_sel < NFRIENDS - 1) dm_sel++;
                    if ((trig & PAD_UP)   && dm_sel > 0)            dm_sel--;
                    if (press & PAD_CROSS) { dm_open = 1; dm_unread[dm_sel] = 0; }
                    if (trig & PAD_RIGHT) section++;
                    if (trig & PAD_LEFT)  section--;
                } else {
                    if (press & PAD_CROSS) open_kb(0);
                    if (press & PAD_CIRCLE) dm_open = 0;
                }
            } else {
                if ((trig & PAD_RIGHT) && section < NSEC - 1) section++;
                if ((trig & PAD_LEFT)  && section > 0) section--;
                if (section == SEC_CHAT) {
                    if ((trig & PAD_DOWN) && ch < NCH - 1) ch++;
                    if ((trig & PAD_UP)   && ch > 0)       ch--;
                    if (press & PAD_CROSS) open_kb(0);
                }
            }
        }
        if (lib_state == 1) scan_step();

        frame++;
        autosave(frame);
        if (frame <= 3 || frame == 120) printf("TOGETHERPLAY frame %d\n", frame);
        frame_begin();
        if (login_open) draw_login(frame);
        else {
            draw_sidebar(section, ch);
            if (kb_open && kb_mode != 0) draw_kb_page(frame);
            else switch (section) {
                case SEC_HOME:    draw_home(); break;
                case SEC_FRIENDS: draw_friends(); break;
                case SEC_DMS:     if (dm_open) draw_chat(NCH + dm_sel, frame); else draw_dm_list(); break;
                case SEC_CHAT:    draw_chat(ch, frame); break;
                case SEC_GAMES:   draw_games(frame); break;
                default:          draw_settings(); break;
            }
        }
        if (pick_open) draw_avatar_picker();
        if (modal_open) draw_status_modal();
        if (game_modal) draw_game_modal();
        if (about_open) draw_about();
        if (sess_open) draw_session_modal();
        draw_hints(section);
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
    }
    return 0;
}
#endif
