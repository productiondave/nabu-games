#ifndef _CHESS_RULES_H
#define _CHESS_RULES_H
#include <stdint.h>

/* Pure chess rules engine: no I/O, no allocation, no platform dependencies.
 * Squares are 0..63, a1 = 0, b1 = 1 ... h1 = 7, a2 = 8 ... h8 = 63.
 * Pieces: 0 = empty, 1..6 = P N B R Q K, bit 3 (0x08) set = black. */

#define EMPTY   0
#define PAWN    1
#define KNIGHT  2
#define BISHOP  3
#define ROOK    4
#define QUEEN   5
#define KING    6
#define BLACK_BIT 0x08

#define WHITE   0
#define BLACK   1

#define NO_SQ   0xFF

#define CASTLE_WK 1
#define CASTLE_WQ 2
#define CASTLE_BK 4
#define CASTLE_BQ 8

#define MAX_MOVES 224   /* the most legal moves known in any position is 218 */

typedef struct {
  uint8_t board[64];
  uint8_t side;        /* WHITE or BLACK to move */
  uint8_t castle;      /* CASTLE_* bits */
  uint8_t ep;          /* en-passant target square, or NO_SQ */
  uint8_t halfmove;    /* plies since pawn move or capture (capped at 255) */
  uint16_t fullmove;
} Pos;

typedef struct {
  uint8_t from;
  uint8_t to;
  uint8_t promo;       /* 0, or KNIGHT..QUEEN (colourless piece type) */
} Move;

typedef struct {
  uint8_t moved;       /* piece that moved (before promotion) */
  uint8_t captured;
  uint8_t castle;
  uint8_t ep;
  uint8_t halfmove;
} Undo;

void    chess_init(Pos *p);
uint8_t chess_attacked(const Pos *p, uint8_t sq, uint8_t bySide);
uint8_t chess_in_check(const Pos *p, uint8_t side);
void    chess_make(Pos *p, const Move *m, Undo *u);
void    chess_unmake(Pos *p, const Move *m, const Undo *u);
/* Pseudo-legal moves for p->side (may leave the own king in check). out must hold MAX_MOVES. */
uint8_t chess_pseudo(const Pos *p, Move *out);
/* Pseudo-legal captures and promotions only. out must hold MAX_MOVES. */
uint8_t chess_captures(const Pos *p, Move *out);
/* Fills out[] with every LEGAL move for p->side; returns the count. out must hold MAX_MOVES. */
uint8_t chess_legal(Pos *p, Move *out);
/* True when m is a legal move in p (promo must be set when promoting). */
uint8_t chess_is_legal(Pos *p, const Move *m);
/* Insufficient material: K v K, K+minor v K. */
uint8_t chess_insufficient(const Pos *p);

#endif
