/*
 * Othello engine, written with the 6502 (cc65) in mind.
 *
 * The board is a 10x10 array of bytes with a one-square border, so every
 * square is a single byte index and no edge tests are needed:
 *
 *     square = (row + 1) * 10 + (col + 1)      row, col = 0..7
 *
 * The engine holds one game in static storage. It is not re-entrant.
 *
 * This is a rules + AI library only: no drawing, input or audio. The front
 * end owns all of that and calls in here for:
 *   - checking a move:      oth_is_legal()
 *   - the computer's move:  oth_best_move()
 *   - the discs a move flips, for animation: oth_flipped[] after oth_play()
 *
 * Typical use:
 *   human:     if (oth_is_legal(OTH_SQ(x, y))) { oth_play(OTH_SQ(x, y)); ... }
 *   computer:  sq = oth_best_move(depth); if (sq) oth_play(sq); ...
 *   then animate oth_flipped[0 .. oth_flip_count-1]; each disc becomes
 *   colour OTH_OPPONENT(oth_to_move) (the side that just moved). The placed
 *   disc is the square passed to oth_play().
 *   Between turns: oth_has_move() / oth_pass() / oth_game_over(), and
 *   oth_count() for the score.
 *
 * Coordinates: OTH_COL(sq) is x and OTH_ROW(sq) is y, both 0..7.
 * Colours: OTH_BLACK is 1 and OTH_WHITE is 2, so a front end that numbers
 * black 0 and white 1 uses (colour - 1).
 */
#ifndef OTHELLO_H
#define OTHELLO_H

#define OTH_EMPTY      0
#define OTH_BLACK      1
#define OTH_WHITE      2
#define OTH_BORDER     3

#define OTH_OPPONENT(c)   ((unsigned char)((c) ^ 3))

#define OTH_BOARD_SIZE  100
#define OTH_SQ(col, row)  ((unsigned char)(((row) + 1) * 10 + (col) + 1))
#define OTH_COL(sq)       ((unsigned char)((sq) % 10 - 1))
#define OTH_ROW(sq)       ((unsigned char)((sq) / 10 - 1))

#define OTH_NO_MOVE     0
#define OTH_MAX_DEPTH   4
#define OTH_MAX_FLIPS   20

/* Read-only for the caller. */
extern unsigned char oth_board[OTH_BOARD_SIZE];
extern unsigned char oth_to_move;                  /* OTH_BLACK or OTH_WHITE */
/* Disc counts, kept current by oth_new_game(), oth_set_position(), oth_play(). */
extern unsigned char oth_black;
extern unsigned char oth_white;

/*
 * Squares turned over by the last successful oth_play(), for animation.
 * Order is fixed: the 8 directions are taken as -11, -10, -9, -1, +1, +9,
 * +10, +11 (up-left, up, up-right, left, right, down-left, down, down-right),
 * and within each line the disc farthest from the played square comes
 * first, ending with the one next to it. Valid until the next oth_play()
 * or oth_new_game().
 */
extern unsigned char oth_flipped[OTH_MAX_FLIPS];
extern unsigned char oth_flip_count;

/* Standard opening position, black to move. */
void oth_new_game(void);

/*
 * Load a position. cells holds 64 values (OTH_EMPTY, OTH_BLACK, OTH_WHITE),
 * row by row from the top left.
 */
void oth_set_position(const unsigned char *cells, unsigned char to_move);

/* Non-zero if the side to move may play on sq. */
unsigned char oth_is_legal(unsigned char sq);

/* Non-zero if the side to move has at least one legal move. */
unsigned char oth_has_move(void);

/*
 * Play sq for the side to move. Returns the number of discs flipped and
 * passes the turn to the opponent. Returns 0, changing nothing, if illegal.
 */
unsigned char oth_play(unsigned char sq);

/*
 * Give up the turn. Call this when oth_has_move() is 0 and the game is not
 * over. The engine never passes by itself, so the GUI can tell the player.
 */
void oth_pass(void);

/* Non-zero when neither side can move. */
unsigned char oth_game_over(void);

/* Number of discs of the given colour (or of empty squares). */
unsigned char oth_count(unsigned char colour);

/*
 * Pick a move for the side to move, looking depth plies ahead
 * (clamped to 1..OTH_MAX_DEPTH). Returns OTH_NO_MOVE if there is none.
 * The position is left unchanged; oth_flipped is preserved.
 */
unsigned char oth_best_move(unsigned char depth);

/*
 * Greedy move: the legal move that flips the most discs (first found in
 * order of preference on ties). OTH_NO_MOVE if none. Position unchanged.
 */
unsigned char oth_greedy_move(void);

/*
 * A legal move chosen by r: the (r % number of legal moves)th one.
 * OTH_NO_MOVE if none. Position unchanged.
 */
unsigned char oth_random_move(unsigned char r);

/*
 * Score of the move found by the last oth_best_move(), from the point of
 * view of the side that was to move. Not meaningful after OTH_NO_MOVE.
 * Above OTH_WIN_SCORE - 100 is a forced win, below its negation a forced loss.
 */
#define OTH_WIN_SCORE 20000
extern int oth_score;

#endif
