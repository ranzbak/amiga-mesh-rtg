/* The copy without FPU does not plot: each line, clipped to the screen, goes into a draw list. On RTG and on
   the PC dl_plot() draws it into the chunky buffer, without anti-aliasing; on AGA the blitter draws it
   into bitplanes, a layer each (src/layers.h). Shared by the soft copy (C++) and amiga.c (C). */
#ifndef DLIST_H
#define DLIST_H
#define DL_MAX 4096
enum { LY_MAP, LY_LINK, LY_NODE };
typedef struct { short x0, y0, x1, y1; unsigned char hue, lvl, layer, w; } DLine;   /* pixels; lvl 1..15; w 1..4 */
#ifdef __cplusplus
extern "C" {
#endif
extern DLine dl[2][DL_MAX];   /* two lists: one built, one being drawn */
extern int dl_n[2], dl_cur;
extern int dl_keep;           /* set: scene_draw() leaves the list for the blitter; else it plots it */
extern int layer;             /* set by the scene before each group; LY_NODE by default */
void dl_plot(const DLine *l, int n);   /* chunky, no AA, the brighter level wins, sets cell[] */
#ifdef __cplusplus
}
#endif
#endif
