// SPDX-License-Identifier: Apache-2.0
#pragma once

/* Molecule painters (private to app_molecules), ported from the confirmed
 * HTML design prototype (molecules-prototype.html):
 *  - 3D: perspective projection, painter's order of atoms and half-bonds,
 *    shaded spheres, depth fog, four styles;
 *  - 2D: skeletal formula from PubChem depiction coordinates.
 * A mol_scene_t owns the work buffers so nothing large goes on the stack. */

#include <stdbool.h>
#include <stdint.h>

#include "mg_gfx.h"
#include "mol_data.h"

#define MOL_MAX_ATOMS 80
#define MOL_MAX_BONDS 96
#define MOL_MAX_ITEMS (MOL_MAX_ATOMS + 2 * MOL_MAX_BONDS)

typedef enum {
    MOL_VIEW_BALLS = 0,     /**< Ball & stick */
    MOL_VIEW_SPACE,         /**< Space filling (van der Waals radii) */
    MOL_VIEW_STICKS,
    MOL_VIEW_SKELETON,      /**< Sticks without hydrogens */
    MOL_VIEW_2D,            /**< Skeletal formula */
    MOL_VIEW_COUNT
} mol_view_t;

typedef struct {
    int16_t x, y, w, h;
} mol_rect_t;

typedef struct {
    float x, y, z, s;       /**< Screen position, depth (Å, toward viewer +), px per Å. */
    float r;                /**< Drawn atom radius in px (0 when hidden). */
} mol_proj_t;

typedef struct {
    float z;
    uint8_t kind;           /**< 0 atom, 1 half bond */
    uint8_t a, b, order;    /**< atom / bond end atoms (half bond drawn from a to the midpoint) */
} mol_item_t;

typedef struct {
    const mol_t *mol;
    int view;
    float rad;              /**< Bounding radius used for fit, Å */
    float scale;            /**< px per Å at depth 0 */
    mol_proj_t p[MOL_MAX_ATOMS];
    mol_item_t items[MOL_MAX_ITEMS];
    uint16_t item_count;
    mol_rect_t bounds;      /**< Screen box of everything drawn (incl. AA margin). */
    /* 2D work buffers */
    uint8_t vis2[MOL_MAX_ATOMS];
    uint8_t hcount2[MOL_MAX_ATOMS];
    uint8_t label2[MOL_MAX_ATOMS];      /**< 0 none, 1 symbol then H, 2 H then symbol */
    int8_t prev2[MOL_MAX_ATOMS];
    uint8_t queue2[MOL_MAX_ATOMS];
} mol_scene_t;

/** Element colours (0xRRGGBB, pastel CPK) and names. */
uint32_t mol_element_color(int el);
const char *mol_element_name(int el);
const char *mol_element_symbol(int el);

/* ---- 3x3 rotation helpers (row-major) ---- */
void mol_mat_mul(const float a[9], const float b[9], float out[9]);
void mol_mat_rx(float t, float out[9]);
void mol_mat_ry(float t, float out[9]);
/** Re-orthonormalise (keeps numeric drift away after many small rotations). */
void mol_mat_ortho(float m[9]);
/** Pleasant starting view: principal axes (flat molecules face the viewer) plus a slight tilt. */
void mol_initial_orientation(const mol_t *m, float out[9]);

/** Project and depth-sort; fit = radius in px the molecule fills. */
void mol_scene_build(mol_scene_t *sc, const mol_t *m, const float R[9], float cx, float cy, float fit, int view);
/** Paint the sorted scene. sel = selected atom or -1; dim_el = element kept bright (others dimmed) or -1. */
void mol_scene_draw(const mol_scene_t *sc, mg_gfx_t *g, int sel, int dim_el);
/** Front-most atom under (x, y), or -1. */
int mol_scene_hit(const mol_scene_t *sc, int x, int y);

/** Skeletal formula fitted into a box centred on (cx, cy); max_bond caps the bond length in px.
 *  work provides the scratch buffers (its 3D state is not touched). */
void mol_draw_2d(mol_scene_t *work, mg_gfx_t *g, const mol_t *m, float cx, float cy, float box_w, float box_h,
                 float max_bond, uint32_t line);
