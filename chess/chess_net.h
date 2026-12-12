#ifndef _CHESS_NET_H
#define _CHESS_NET_H
#include <stdint.h>
#include <stdbool.h>
#include "chess_rules.h"

/* Portable chess-over-network layer: the wire format and the game rules that sit on top of it.
 * It makes no mp_* calls and does no I/O, so it is tested natively (chess/test_net.c) and shares
 * its packet layout with the test bot (retronet-server/chessbot.py).
 *
 * All packets go on the reliable, ordered channel 0 to the other player, so there are no sequence
 * numbers or acknowledgements. Each packet is the type byte followed by its payload:
 *
 *   NET_MOVE          ply, from, to, promo, clock hi, clock lo        (7 bytes)
 *   NET_RESIGN                                                        (1 byte)
 *   NET_DRAW_OFFER / NET_DRAW_ACCEPT / NET_DRAW_DECLINE               (1 byte)
 *   NET_TIMEOUT       the sender's clock ran out; the receiver wins   (1 byte)
 *   NET_REMATCH       the sender wants another game                   (1 byte)
 *
 *   ply    0-based count of plies played before this move (wraps at 256). Lets the receiver
 *          notice a lost or duplicated move at once.
 *   from, to  squares 0-63, a1 = 0
 *   promo  0, or KNIGHT..QUEEN (the colourless piece type, as in Move.promo)
 *   clock  the MOVER's remaining time in deciseconds after the move (increment included),
 *          big endian; NET_CLOCK_NONE when the game is untimed
 */

#define NET_MOVE 1
#define NET_RESIGN 2
#define NET_DRAW_OFFER 3
#define NET_DRAW_ACCEPT 4
#define NET_DRAW_DECLINE 5
#define NET_TIMEOUT 6
#define NET_REMATCH 7

#define NET_MAX_LEN 7
#define NET_CLOCK_NONE 0xFFFF

typedef struct {
  uint8_t type;
  uint8_t ply;
  uint8_t from, to, promo;
  uint16_t clock;
} NetMsg;

/* Time controls: the index goes in byte 0 of the session data, so it is visible while browsing. */
#define TC_COUNT 4
extern const char *const tc_names[TC_COUNT];
uint16_t tc_initial_ds(uint8_t tc);   /* starting time, deciseconds, or NET_CLOCK_NONE */
uint16_t tc_increment_ds(uint8_t tc); /* time added per move, deciseconds */

/* How a game ended (NetGame.outcome / .reason) */
#define OUTCOME_NONE 0
#define OUTCOME_WHITE 1
#define OUTCOME_BLACK 2
#define OUTCOME_DRAW 3

#define REASON_NONE 0
#define REASON_CHECKMATE 1
#define REASON_STALEMATE 2
#define REASON_INSUFFICIENT 3
#define REASON_FIFTY 4
#define REASON_RESIGN 5
#define REASON_TIMEOUT 6
#define REASON_AGREED 7
#define REASON_ABANDONED 8   /* the opponent left */
#define REASON_DESYNC 9      /* the opponent sent something impossible */

/* What netgame_receive() found */
#define EV_NONE 0
#define EV_MOVE 1            /* a legal move was applied to the position; see *applied */
#define EV_RESIGN 2          /* the opponent resigned: outcome is set */
#define EV_DRAW_OFFER 3      /* the opponent offers a draw: answer with netgame_accept/decline */
#define EV_DRAW_ACCEPTED 4   /* our offer was accepted: outcome is set */
#define EV_DRAW_DECLINED 5
#define EV_TIMEOUT 6         /* the opponent's flag fell: outcome is set */
#define EV_REMATCH 7
#define EV_DESYNC 8          /* illegal move, wrong turn or wrong ply: outcome is set (we win) */

typedef struct {
  uint8_t my_side;           /* WHITE or BLACK */
  uint8_t ply;               /* plies played so far, wraps at 256 */
  uint8_t outcome;           /* OUTCOME_* */
  uint8_t reason;            /* REASON_* */
  bool draw_offered;         /* we have offered and are waiting for an answer */
  bool draw_pending;         /* the opponent has offered and we have not answered */
  uint8_t tc;
  uint16_t clock[2];         /* deciseconds remaining, indexed by colour; NET_CLOCK_NONE if untimed */
  uint16_t inc;              /* deciseconds added to a side's clock when it moves */
} NetGame;

/* Wire format */
uint8_t net_encode(const NetMsg *m, uint8_t *buf);                 /* returns the length */
bool net_decode(const uint8_t *buf, uint16_t len, NetMsg *m);      /* false for short, long or unknown packets */

/* Game state */
void netgame_init(NetGame *g, uint8_t my_side, uint8_t tc);

/* Colours from the shared session seed: the host is white when the seed is odd. */
uint8_t net_host_side(uint32_t seed);

/* We play a legal move. Applies it to pos, updates our clock and writes the packet to buf. Returns the
 * packet length, or 0 if the move is illegal or it is not our turn (nothing is changed). */
uint8_t netgame_local_move(NetGame *g, Pos *pos, const Move *m, uint8_t *buf);

/* A packet arrived. Returns an EV_* and, for EV_MOVE, the move that was applied in *applied. A move is
 * checked against the rules, so a buggy or cheating opponent ends the game with EV_DESYNC. */
uint8_t netgame_receive(NetGame *g, Pos *pos, const uint8_t *buf, uint16_t len, Move *applied);

/* Resign, offer or answer a draw, claim a timeout win. Each writes its packet to buf and returns its length. */
uint8_t netgame_resign(NetGame *g, uint8_t *buf);
uint8_t netgame_offer_draw(NetGame *g, uint8_t *buf);
uint8_t netgame_accept_draw(NetGame *g, uint8_t *buf);
uint8_t netgame_decline_draw(NetGame *g, uint8_t *buf);

/* Counts down the clock of the side to move by ds deciseconds. Returns true when it just ran out, and
 * then the game is over (outcome set, packet in buf if the flag that fell is ours: returns its length via
 * *out_len). */
bool netgame_tick(NetGame *g, const Pos *pos, uint16_t ds, uint8_t *buf, uint8_t *out_len);

/* The opponent left the session mid-game */
void netgame_abandoned(NetGame *g);

/* The rules engine says the game is over (mate, stalemate, ...): record it. */
void netgame_set_result(NetGame *g, const Pos *pos, uint8_t reason);

#endif
