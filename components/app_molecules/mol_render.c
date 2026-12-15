// SPDX-License-Identifier: Apache-2.0
#include "mol_render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "mol_style.h"

/* ---------- elements ---------- */

static const uint32_t EL_COLOR[MOL_EL_COUNT] = {0xEEECE6, 0x8E9096, 0x93A9E6, 0xE5958E, 0xE5D08E, 0xE8B48A};
static const float EL_VDW[MOL_EL_COUNT] = {1.10f, 1.70f, 1.55f, 1.52f, 1.80f, 1.80f};
static const char *const EL_NAME[MOL_EL_COUNT] = {"Hydrogen", "Carbon", "Nitrogen", "Oxygen", "Sulfur", "Phosphorus"};
static const char *const EL_SYMBOL[MOL_EL_COUNT] = {"H", "C", "N", "O", "S", "P"};

#define BALL_K 0.27f            /* ball radius = van der Waals radius x BALL_K */
#define H_BALL_K 0.85f
#define BOND_W_BALLS 0.17f      /* bond width, Å */
#define BOND_W_STICKS 0.26f
#define FOG_MAX 0.36f
#define DIM_MIX 0.6f

uint32_t mol_element_color(int el)
{
    return el >= 0 && el < MOL_EL_COUNT ? EL_COLOR[el] : EL_COLOR[MOL_EL_C];
}

const char *mol_element_name(int el)
{
    return el >= 0 && el < MOL_EL_COUNT ? EL_NAME[el] : "";
}

const char *mol_element_symbol(int el)
{
    return el >= 0 && el < MOL_EL_COUNT ? EL_SYMBOL[el] : "";
}

/* ---------- matrices ---------- */

void mol_mat_mul(const float a[9], const float b[9], float out[9])
{
    float r[9];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
        }
    }
    memcpy(out, r, sizeof(r));
}

void mol_mat_rx(float t, float out[9])
{
    const float c = cosf(t), s = sinf(t);
    const float m[9] = {1, 0, 0, 0, c, -s, 0, s, c};
    memcpy(out, m, sizeof(m));
}

void mol_mat_ry(float t, float out[9])
{
    const float c = cosf(t), s = sinf(t);
    const float m[9] = {c, 0, s, 0, 1, 0, -s, 0, c};
    memcpy(out, m, sizeof(m));
}

static void normalize3(float v[3])
{
    const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-9f) {
        v[0] /= l;
        v[1] /= l;
        v[2] /= l;
    }
}

void mol_mat_ortho(float m[9])
{
    float a[3] = {m[0], m[1], m[2]}, b[3] = {m[3], m[4], m[5]};
    normalize3(a);
    const float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    for (int i = 0; i < 3; ++i) b[i] -= d * a[i];
    normalize3(b);
    m[0] = a[0]; m[1] = a[1]; m[2] = a[2];
    m[3] = b[0]; m[4] = b[1]; m[5] = b[2];
    m[6] = a[1] * b[2] - a[2] * b[1];
    m[7] = a[2] * b[0] - a[0] * b[2];
    m[8] = a[0] * b[1] - a[1] * b[0];
}

void mol_initial_orientation(const mol_t *m, float out[9])
{
    float rx[9], ry[9], tilt[9];
    if (m->atom_count <= 2) {
        mol_mat_rx(0.25f, rx);
        mol_mat_ry(-0.5f, ry);
        mol_mat_mul(rx, ry, out);
        mol_mat_ortho(out);
        return;
    }
    /* Principal axes by power iteration on the covariance (largest spread first). */
    float C[9] = {0};
    for (int k = 0; k < m->atom_count; ++k) {
        const float p[3] = {m->atoms[k].x / MOL_COORD_SCALE, m->atoms[k].y / MOL_COORD_SCALE, m->atoms[k].z / MOL_COORD_SCALE};
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) C[i * 3 + j] += p[i] * p[j];
        }
    }
    float vecs[2][3];
    for (int k = 0; k < 2; ++k) {
        float v[3] = {k ? 0.3f : 1.0f, k ? 1.0f : 0.4f, 0.2f};
        for (int it = 0; it < 60; ++it) {
            float w[3] = {C[0] * v[0] + C[1] * v[1] + C[2] * v[2], C[3] * v[0] + C[4] * v[1] + C[5] * v[2],
                          C[6] * v[0] + C[7] * v[1] + C[8] * v[2]};
            for (int u = 0; u < k; ++u) {
                const float d = w[0] * vecs[u][0] + w[1] * vecs[u][1] + w[2] * vecs[u][2];
                for (int i = 0; i < 3; ++i) w[i] -= d * vecs[u][i];
            }
            const float l = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
            if (l < 1e-9f) {
                v[0] = k ? 0.0f : 1.0f;
                v[1] = k ? 1.0f : 0.0f;
                v[2] = 0.0f;
            } else {
                for (int i = 0; i < 3; ++i) v[i] = w[i] / l;
            }
        }
        memcpy(vecs[k], v, sizeof(v));
    }
    float axes[9] = {vecs[0][0], vecs[0][1], vecs[0][2], vecs[1][0], vecs[1][1], vecs[1][2], 0, 0, 0};
    mol_mat_ortho(axes);
    mol_mat_rx(0.32f, rx);
    mol_mat_ry(-0.45f, ry);
    mol_mat_mul(rx, ry, tilt);
    mol_mat_mul(tilt, axes, out);
    mol_mat_ortho(out);
}

/* ---------- 3D scene ---------- */

static int cmp_items(const void *a, const void *b)
{
    const float za = ((const mol_item_t *)a)->z, zb = ((const mol_item_t *)b)->z;
    return za < zb ? -1 : za > zb ? 1 : 0;
}

static bool hidden(const mol_scene_t *sc, int i)
{
    return sc->view == MOL_VIEW_SKELETON && sc->mol->atoms[i].el == MOL_EL_H;
}

static void grow(mol_rect_t *r, float x0, float y0, float x1, float y1)
{
    const int ix0 = (int)floorf(x0) - 2, iy0 = (int)floorf(y0) - 2, ix1 = (int)ceilf(x1) + 2, iy1 = (int)ceilf(y1) + 2;
    if (r->w <= 0) {
        *r = (mol_rect_t) {(int16_t)ix0, (int16_t)iy0, (int16_t)(ix1 - ix0), (int16_t)(iy1 - iy0)};
        return;
    }
    const int ax1 = r->x + r->w > ix1 ? r->x + r->w : ix1, ay1 = r->y + r->h > iy1 ? r->y + r->h : iy1;
    r->x = (int16_t)(r->x < ix0 ? r->x : ix0);
    r->y = (int16_t)(r->y < iy0 ? r->y : iy0);
    r->w = (int16_t)(ax1 - r->x);
    r->h = (int16_t)(ay1 - r->y);
}

void mol_scene_build(mol_scene_t *sc, const mol_t *m, const float R[9], float cx, float cy, float fit, int view)
{
    sc->mol = m;
    sc->view = view;
    sc->item_count = 0;
    sc->bounds = (mol_rect_t) {0, 0, 0, 0};
    const int n = m->atom_count < MOL_MAX_ATOMS ? m->atom_count : MOL_MAX_ATOMS;
    const bool space = view == MOL_VIEW_SPACE, sticks = view == MOL_VIEW_STICKS || view == MOL_VIEW_SKELETON;
    float rad = 0.6f;
    for (int i = 0; i < n; ++i) {
        if (hidden(sc, i)) continue;
        const float x = m->atoms[i].x / MOL_COORD_SCALE, y = m->atoms[i].y / MOL_COORD_SCALE, z = m->atoms[i].z / MOL_COORD_SCALE;
        const float d = sqrtf(x * x + y * y + z * z);
        if (d > rad) rad = d;
    }
    rad += space ? 1.5f : sticks ? 0.3f : 0.55f;
    sc->rad = rad;
    sc->scale = fit / rad;
    const float D = rad * 4.5f, bond_w = sticks ? BOND_W_STICKS : BOND_W_BALLS;
    for (int i = 0; i < n; ++i) {
        const float x = m->atoms[i].x / MOL_COORD_SCALE, y = m->atoms[i].y / MOL_COORD_SCALE, z = m->atoms[i].z / MOL_COORD_SCALE;
        const float px = R[0] * x + R[1] * y + R[2] * z, py = R[3] * x + R[4] * y + R[5] * z, pz = R[6] * x + R[7] * y + R[8] * z;
        mol_proj_t *p = &sc->p[i];
        p->s = sc->scale * D / (D - pz);
        p->x = cx + px * p->s;
        p->y = cy - py * p->s;
        p->z = pz;
        const int el = m->atoms[i].el;
        float r = space ? EL_VDW[el] : sticks ? bond_w * 0.5f * 1.02f : EL_VDW[el] * BALL_K * (el == MOL_EL_H ? H_BALL_K : 1.0f);
        r *= p->s;
        p->r = hidden(sc, i) ? 0.0f : (r < 0.6f ? 0.6f : r);
        if (p->r > 0) {
            sc->items[sc->item_count++] = (mol_item_t) {.z = pz, .kind = 0, .a = (uint8_t)i};
            grow(&sc->bounds, p->x - p->r, p->y - p->r, p->x + p->r, p->y + p->r);
        }
    }
    if (!space) {
        for (int k = 0; k < m->bond_count && sc->item_count + 2 <= MOL_MAX_ITEMS; ++k) {
            const mol_bond_t *b = &m->bonds[k];
            if (b->a >= n || b->b >= n || hidden(sc, b->a) || hidden(sc, b->b)) continue;
            const float mz = (sc->p[b->a].z + sc->p[b->b].z) * 0.5f;
            sc->items[sc->item_count++] = (mol_item_t) {.z = (sc->p[b->a].z + mz) * 0.5f - 0.01f, .kind = 1, .a = b->a, .b = b->b, .order = b->order};
            sc->items[sc->item_count++] = (mol_item_t) {.z = (sc->p[b->b].z + mz) * 0.5f - 0.01f, .kind = 1, .a = b->b, .b = b->a, .order = b->order};
            const float w = bond_w * sc->p[b->a].s * 1.6f;
            grow(&sc->bounds, fminf(sc->p[b->a].x, sc->p[b->b].x) - w, fminf(sc->p[b->a].y, sc->p[b->b].y) - w,
                 fmaxf(sc->p[b->a].x, sc->p[b->b].x) + w, fmaxf(sc->p[b->a].y, sc->p[b->b].y) + w);
        }
    }
    qsort(sc->items, sc->item_count, sizeof(sc->items[0]), cmp_items);
}



static uint32_t shade_base(const mol_scene_t *sc, int el, float z, int dim_el)
{
    float fog = (sc->rad * 0.55f - z) / (sc->rad * 1.1f);
    fog = fog < 0 ? 0 : fog > 1 ? 1 : fog;
    uint32_t c = mg_mix(mol_element_color(el), MOL_BG, fog * FOG_MAX);
    if (dim_el >= 0 && dim_el != el) {
        c = mg_mix(c, MOL_BG, DIM_MIX);
    }
    return c;
}

void mol_scene_draw(const mol_scene_t *sc, mg_gfx_t *g, int sel, int dim_el)
{
    const mol_t *m = sc->mol;
    const bool sticks = sc->view == MOL_VIEW_STICKS || sc->view == MOL_VIEW_SKELETON;
    const float bond_w = sticks ? BOND_W_STICKS : BOND_W_BALLS;
    for (int k = 0; k < sc->item_count; ++k) {
        const mol_item_t *it = &sc->items[k];
        if (it->kind == 0) {
            const mol_proj_t *p = &sc->p[it->a];
            mg_sphere(g, p->x, p->y, p->r, shade_base(sc, m->atoms[it->a].el, p->z, dim_el));
            if (it->a == sel) {
                mg_ring(g, p->x, p->y, p->r + 4.0f, 2.0f, MOL_TEXT, 255);
            }
            continue;
        }
        const mol_proj_t *A = &sc->p[it->a], *B = &sc->p[it->b];
        const float mx = (A->x + B->x) * 0.5f, my = (A->y + B->y) * 0.5f;
        const uint32_t base = shade_base(sc, m->atoms[it->a].el, it->z, dim_el);
        const uint32_t dark = mg_mix(base, 0x000000, 0.4f), light = mg_mix(base, 0xFFFFFF, 0.15f);
        const float w = bond_w * A->s, dx = mx - A->x, dy = my - A->y;
        float L = sqrtf(dx * dx + dy * dy);
        if (L < 1e-3f) L = 1e-3f;
        const float nx = -dy / L, ny = dx / L;
        static const float OFF2[2] = {-0.8f, 0.8f}, OFF3[3] = {-1.05f, 0.0f, 1.05f}, OFF1[1] = {0.0f};
        const float *offs = it->order == 2 ? OFF2 : it->order == 3 ? OFF3 : OFF1;
        const int count = it->order == 2 ? 2 : it->order == 3 ? 3 : 1;
        const float ww = it->order == 1 ? w : it->order == 2 ? w * 0.55f : w * 0.45f;
        for (int j = 0; j < count; ++j) {
            const float ox = nx * offs[j] * w, oy = ny * offs[j] * w;
            mg_capsule(g, A->x + ox, A->y + oy, mx + ox, my + oy, ww, dark, 255);
            const float hx = ox - ww * 0.16f, hy = oy - ww * 0.16f;
            mg_capsule(g, A->x + hx, A->y + hy, mx + hx, my + hy, ww * 0.42f, light, 255);
        }
    }
}

int mol_scene_hit(const mol_scene_t *sc, int x, int y)
{
    for (int k = sc->item_count - 1; k >= 0; --k) {
        const mol_item_t *it = &sc->items[k];
        if (it->kind != 0) continue;
        const mol_proj_t *p = &sc->p[it->a];
        const float r = p->r > 12.0f ? p->r : 12.0f, dx = (float)x - p->x, dy = (float)y - p->y;
        if (dx * dx + dy * dy <= r * r) {
            return it->a;
        }
    }
    return -1;
}

/* ---------- 2D skeletal formula ---------- */

#define LABEL_NONE 0
#define LABEL_SYM_H 1
#define LABEL_H_SYM 2

static float ax2(const mol_t *m, int i)
{
    return m->atoms2[i].x / MOL_COORD_SCALE;
}

static float ay2(const mol_t *m, int i)
{
    return m->atoms2[i].y / MOL_COORD_SCALE;
}

/* Shortest visible path from a to b that does not use the direct a-b bond; length or 0. */
static int ring_path(mol_scene_t *w, const mol_t *m, int a, int b)
{
    const int n = m->atom2_count;
    memset(w->prev2, -2, (size_t)n);
    int head = 0, tail = 0;
    w->queue2[tail++] = (uint8_t)a;
    w->prev2[a] = -1;
    while (head < tail && w->prev2[b] == -2) {
        const int u = w->queue2[head++];
        for (int k = 0; k < m->bond2_count; ++k) {
            const mol_bond_t *bd = &m->bonds2[k];
            int v = -1;
            if (bd->a == u) v = bd->b;
            else if (bd->b == u) v = bd->a;
            if (v < 0 || !w->vis2[v] || w->prev2[v] != -2 || (u == a && v == b)) continue;
            w->prev2[v] = (int8_t)u;
            w->queue2[tail++] = (uint8_t)v;
        }
    }
    if (w->prev2[b] == -2) return 0;
    int len = 0;
    for (int u = b; u != -1; u = w->prev2[u]) ++len;
    return len;
}

static void draw_label(mg_gfx_t *g, const mol_t *m, mol_scene_t *w, int i, float x, float y, float fs)
{
    const int el = m->atoms2[i].el;
    const uint32_t col = el == MOL_EL_C || el == MOL_EL_H ? MOL_TEXT : mol_element_color(el);
    const mg_font_t *f = mg_font(600, (int)lroundf(fs)), *fsub = mg_font(600, (int)lroundf(fs * 0.72f));
    const char *sym = mol_element_symbol(el);
    char num[4] = "";
    if (w->hcount2[i] > 1) {
        num[0] = (char)('0' + w->hcount2[i]);
        num[1] = 0;
    }
    const float ew = (float)mg_text_width(f, sym), hw = w->hcount2[i] ? (float)mg_text_width(f, "H") : 0.0f;
    const float nw = num[0] ? (float)mg_text_width(fsub, num) : 0.0f;
    const float sub_dy = fs * 0.28f;
    float pen = x - ew * 0.5f;
    if (w->label2[i] == LABEL_H_SYM) {
        float hx = pen - hw - nw;
        mg_text(g, f, hx, y, "H", col, MG_ALIGN_LEFT);
        if (num[0]) mg_text(g, fsub, hx + hw, y + sub_dy, num, col, MG_ALIGN_LEFT);
        mg_text(g, f, pen, y, sym, col, MG_ALIGN_LEFT);
    } else {
        mg_text(g, f, pen, y, sym, col, MG_ALIGN_LEFT);
        if (w->hcount2[i]) {
            mg_text(g, f, pen + ew, y, "H", col, MG_ALIGN_LEFT);
            if (num[0]) mg_text(g, fsub, pen + ew + hw, y + sub_dy, num, col, MG_ALIGN_LEFT);
        }
    }
}

void mol_draw_2d(mol_scene_t *w, mg_gfx_t *g, const mol_t *m, float cx, float cy, float box_w, float box_h,
                 float max_bond, uint32_t line)
{
    const int n = m->atom2_count < MOL_MAX_ATOMS ? m->atom2_count : MOL_MAX_ATOMS;
    int carbons = 0;
    for (int i = 0; i < n; ++i) carbons += m->atoms2[i].el == MOL_EL_C;
    const bool explicit_h = carbons <= 1;
    /* visibility and labels */
    for (int i = 0; i < n; ++i) {
        const int el = m->atoms2[i].el;
        w->vis2[i] = explicit_h || el != MOL_EL_H;
        w->hcount2[i] = 0;
        w->label2[i] = LABEL_NONE;
    }
    for (int i = 0; i < n; ++i) {
        const int el = m->atoms2[i].el;
        if (!w->vis2[i]) continue;
        if (explicit_h) {
            w->label2[i] = LABEL_SYM_H;
            continue;
        }
        if (el == MOL_EL_C) continue;
        int hs = 0, heavy = 0;
        float mx = 0.0f;
        for (int k = 0; k < m->bond2_count; ++k) {
            const mol_bond_t *bd = &m->bonds2[k];
            const int o = bd->a == i ? bd->b : bd->b == i ? bd->a : -1;
            if (o < 0) continue;
            if (m->atoms2[o].el == MOL_EL_H) {
                ++hs;
            } else {
                ++heavy;
                mx += ax2(m, o);
            }
        }
        w->hcount2[i] = (uint8_t)hs;
        w->label2[i] = hs && heavy && mx / (float)heavy > ax2(m, i) + 0.1f ? LABEL_H_SYM : LABEL_SYM_H;
    }
    /* fit */
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < n; ++i) {
        if (!w->vis2[i]) continue;
        x0 = fminf(x0, ax2(m, i));
        x1 = fmaxf(x1, ax2(m, i));
        y0 = fminf(y0, ay2(m, i));
        y1 = fmaxf(y1, ay2(m, i));
    }
    const float mcx = (x0 + x1) * 0.5f, mcy = (y0 + y1) * 0.5f;
    float s = fminf(box_w / (x1 - x0 + 1.4f), box_h / (y1 - y0 + 1.2f));
    s = fminf(s, explicit_h ? max_bond * 2.2f : max_bond);
#define SX(i) (cx + (ax2(m, (i)) - mcx) * s)
#define SY(i) (cy - (ay2(m, (i)) - mcy) * s)
    const float lw = fmaxf(1.6f, s * 0.06f), gap = fmaxf(7.0f, s * 0.3f), off = fmaxf(3.2f, s * 0.16f);
    for (int k = 0; k < m->bond2_count; ++k) {
        const mol_bond_t *bd = &m->bonds2[k];
        const int a = bd->a, b = bd->b;
        if (a >= n || b >= n || !w->vis2[a] || !w->vis2[b]) continue;
        float xa = SX(a), ya = SY(a), xb = SX(b), yb = SY(b);
        const float L = sqrtf((xb - xa) * (xb - xa) + (yb - ya) * (yb - ya));
        if (L < 1.0f) continue;
        const float ux = (xb - xa) / L, uy = (yb - ya) / L, nx = -uy, ny = ux, gr = fminf(gap, L * 0.3f);
        if (w->label2[a]) { xa += ux * gr; ya += uy * gr; }
        if (w->label2[b]) { xb -= ux * gr; yb -= uy * gr; }
        if (bd->order == 1) {
            mg_capsule(g, xa, ya, xb, yb, lw, line, 255);
        } else if (bd->order >= 3) {
            mg_capsule(g, xa, ya, xb, yb, lw, line, 255);
            mg_capsule(g, xa + nx * off, ya + ny * off, xb + nx * off, yb + ny * off, lw, line, 255);
            mg_capsule(g, xa - nx * off, ya - ny * off, xb - nx * off, yb - ny * off, lw, line, 255);
        } else {
            /* Double bond: inner line toward the ring centre, else toward the substituents, else centred. */
            bool centred = true;
            float sx = 0, sy = 0;
            const int len = ring_path(w, m, a, b);
            if (len > 0 && len <= 7) {
                int cnt = 0;
                for (int u = b; u != -1; u = w->prev2[u]) { sx += SX(u); sy += SY(u); ++cnt; }
                sx /= (float)cnt;
                sy /= (float)cnt;
                centred = false;
            } else if (len == 0 && !w->label2[a] && !w->label2[b]) {
                int cnt = 0;
                for (int q = 0; q < m->bond2_count; ++q) {
                    const mol_bond_t *e = &m->bonds2[q];
                    int o = -1;
                    if ((e->a == a && e->b != b) || (e->a == b && e->b != a)) o = e->b;
                    else if ((e->b == a && e->a != b) || (e->b == b && e->a != a)) o = e->a;
                    if (o < 0 || !w->vis2[o]) continue;
                    sx += SX(o);
                    sy += SY(o);
                    ++cnt;
                }
                if (cnt) {
                    sx /= (float)cnt;
                    sy /= (float)cnt;
                    centred = false;
                }
            }
            if (centred) {
                const float h = off * 0.5f;
                mg_capsule(g, xa + nx * h, ya + ny * h, xb + nx * h, yb + ny * h, lw, line, 255);
                mg_capsule(g, xa - nx * h, ya - ny * h, xb - nx * h, yb - ny * h, lw, line, 255);
            } else {
                mg_capsule(g, xa, ya, xb, yb, lw, line, 255);
                const float mxp = (xa + xb) * 0.5f, myp = (ya + yb) * 0.5f;
                const float dir = (sx - mxp) * nx + (sy - myp) * ny > 0 ? 1.0f : -1.0f, sh = L * 0.14f;
                mg_capsule(g, xa + nx * off * dir + ux * sh, ya + ny * off * dir + uy * sh,
                           xb + nx * off * dir - ux * sh, yb + ny * off * dir - uy * sh, lw, line, 255);
            }
        }
    }
    const float fs = fminf(20.0f, fmaxf(12.0f, s * 0.5f));
    for (int i = 0; i < n; ++i) {
        if (w->vis2[i] && w->label2[i]) {
            draw_label(g, m, w, i, SX(i), SY(i), fs);
        }
    }
#undef SX
#undef SY
}
