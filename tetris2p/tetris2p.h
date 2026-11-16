#ifndef _TETRIS2P_H
#define _TETRIS2P_H
#include <stdint.h>

extern uint8_t sprite_patterns[160];
extern uint8_t title_map[768];
extern uint8_t game_map[768];

extern void delay(uint8_t f);

/* SRS Wall Kick Table: 7 pieces x 8 transitions x 4 tests x 2 coords (x, y)
 * Transitions order per piece: 0->1, 1->0, 1->2, 2->1, 2->3, 3->2, 3->0, 0->3
 *
 * The way this works, is we first try to place the shape in the new rotation.
 * If that works, we do nothing at all.  If it fails, then we try each one of
 * the new XY positions given by the 4 offsets in the row.  For example:
 *
 * If we are rotating the T piece from 0 -> 1. (90deg clockise) AND the T piece
 * doesn't fit with it's new rotation, we can try moving the T piece to it's
 * current position + the offset {-1,0} and attempt to plot it there.  If that
 * still fails, we can try moving it to the current position + the offset
 * {-1,-1} and attempt again.  If we get to the end of the 4 options for that
 * rotation direction for the T piece, we give up and it's an illegal move.
 */
extern signed char wall_kicks[7][8][4][2];/* These coordinates represent the local offsets from X,Y that's being tracked
 * by the game.  In each of these orientations, the virtual origin point is the
 * offset that would be given by 0,0 if it was there.  Some shapes don't have a
 * 0,0 position defined.  That implies that the shape is drawn AROUND the origin
 * and none of it's colours appear on that location.
 *
 * Each row within each shape represents one of the 4 rotations.  0, 90, 180,
 * 270 degrees
 */
extern signed char piece_shapes[7][4][4][2];

#include "tetris2p_data.c"

#endif //_TETRIS2P_H
