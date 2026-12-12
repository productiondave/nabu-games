/* Host-side test for the network layer (chess_net.c): wire format, game rules over the wire, and
 * two independent players exchanging packets.
 *   gcc -O2 -Wall -o /tmp/net chess/test_net.c && /tmp/net
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chess_rules.c"
#include "chess_net.c"

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* One end of a connection: its own position and network state. */
typedef struct { Pos pos; NetGame g; } Player;

static void start(Player *w, Player *b, uint8_t tc) {
  chess_init(&w->pos); chess_init(&b->pos);
  netgame_init(&w->g, WHITE, tc); netgame_init(&b->g, BLACK, tc);
}

static int same_position(const Player *a, const Player *b) {
  return memcmp(a->pos.board, b->pos.board, 64) == 0 && a->pos.side == b->pos.side && a->pos.castle == b->pos.castle
         && a->pos.ep == b->pos.ep && a->pos.halfmove == b->pos.halfmove;
}

/* tx plays move (from, to, promo) and rx receives it */
static uint8_t play(Player *tx, Player *rx, uint8_t from, uint8_t to, uint8_t promo) {
  Move m = { from, to, promo }, got;
  uint8_t buf[NET_MAX_LEN], n = netgame_local_move(&tx->g, &tx->pos, &m, buf);
  if (n == 0) return 0xFF;
  return netgame_receive(&rx->g, &rx->pos, buf, n, &got);
}

static uint8_t sq(const char *s) { return (s[1] - '1') * 8 + (s[0] - 'a'); }
static uint8_t mv(Player *tx, Player *rx, const char *a, const char *b, uint8_t promo) { return play(tx, rx, sq(a), sq(b), promo); }

static void test_wire(void) {
  NetMsg m, d;
  uint8_t buf[NET_MAX_LEN], n;
  uint8_t t;

  m.type = NET_MOVE; m.ply = 200; m.from = 12; m.to = 28; m.promo = QUEEN; m.clock = 0x1234;
  n = net_encode(&m, buf);
  CHECK(n == 7, "move length %u", n);
  CHECK(buf[0] == NET_MOVE && buf[1] == 200 && buf[2] == 12 && buf[3] == 28 && buf[4] == QUEEN && buf[5] == 0x12 && buf[6] == 0x34, "move bytes");
  CHECK(net_decode(buf, n, &d) && d.type == NET_MOVE && d.ply == 200 && d.from == 12 && d.to == 28 && d.promo == QUEEN && d.clock == 0x1234, "move decode");

  for (t = NET_RESIGN; t <= NET_REMATCH; t++) {
    m.type = t; m.clock = 0;
    n = net_encode(&m, buf);
    CHECK(n == 1 && buf[0] == t && net_decode(buf, 1, &d) && d.type == t, "simple packet %u", t);
  }

  /* garbage is rejected, never crashes */
  CHECK(!net_decode(buf, 0, &d), "empty");
  buf[0] = 0; CHECK(!net_decode(buf, 1, &d), "type 0");
  buf[0] = 99; CHECK(!net_decode(buf, 1, &d), "unknown type");
  buf[0] = NET_MOVE; CHECK(!net_decode(buf, 3, &d), "short move");
  CHECK(!net_decode(buf, 8, &d), "long move");
  buf[0] = NET_RESIGN; CHECK(!net_decode(buf, 2, &d), "long resign");
}

static void test_basic(void) {
  Player w, b;
  start(&w, &b, 0);
  CHECK(mv(&w, &b, "e2", "e4", 0) == EV_MOVE, "e4 delivered");
  CHECK(same_position(&w, &b), "positions agree after e4");
  CHECK(mv(&b, &w, "e7", "e5", 0) == EV_MOVE, "e5 delivered");
  CHECK(same_position(&w, &b), "positions agree after e5");
  CHECK(w.g.ply == 2 && b.g.ply == 2, "ply counters %u %u", w.g.ply, b.g.ply);

  /* not your turn / illegal moves are refused locally and change nothing */
  CHECK(mv(&b, &w, "a7", "a6", 0) == 0xFF, "black moving on white's turn refused");
  CHECK(mv(&w, &b, "e4", "e6", 0) == 0xFF, "illegal pawn jump refused");
  CHECK(w.g.ply == 2, "ply unchanged after a refused move");

  /* fool's mate */
  start(&w, &b, 0);
  mv(&w, &b, "f2", "f3", 0); mv(&b, &w, "e7", "e5", 0); mv(&w, &b, "g2", "g4", 0); mv(&b, &w, "d8", "h4", 0);
  CHECK(same_position(&w, &b), "fool's mate positions agree");
  CHECK(chess_in_check(&w.pos, WHITE), "white is in check");
  {
    Move l[MAX_MOVES];
    CHECK(chess_legal(&w.pos, l) == 0, "white is mated");
  }
  netgame_set_result(&w.g, &w.pos, REASON_CHECKMATE);
  CHECK(w.g.outcome == OUTCOME_BLACK && w.g.reason == REASON_CHECKMATE, "black wins by mate");
  netgame_set_result(&b.g, &b.pos, REASON_CHECKMATE);
  CHECK(b.g.outcome == OUTCOME_BLACK, "both sides agree on the winner");
}

static void test_special_moves(void) {
  Player w, b;

  /* en passant, castling, promotion all travel as plain from/to/promo */
  start(&w, &b, 0);
  mv(&w, &b, "e2", "e4", 0); mv(&b, &w, "a7", "a6", 0); mv(&w, &b, "e4", "e5", 0); mv(&b, &w, "d7", "d5", 0);
  CHECK(mv(&w, &b, "e5", "d6", 0) == EV_MOVE, "en passant");
  CHECK(same_position(&w, &b) && w.pos.board[sq("d5")] == EMPTY, "en passant removed the pawn on both sides");

  start(&w, &b, 0);
  mv(&w, &b, "e2", "e4", 0); mv(&b, &w, "e7", "e5", 0); mv(&w, &b, "g1", "f3", 0); mv(&b, &w, "g8", "f6", 0);
  mv(&w, &b, "f1", "c4", 0); mv(&b, &w, "f8", "c5", 0);
  CHECK(mv(&w, &b, "e1", "g1", 0) == EV_MOVE, "castling");
  CHECK(same_position(&w, &b) && b.pos.board[sq("f1")] == (ROOK) , "rook moved with the king");

  {
    Pos p; Move m = { sq("a7"), sq("a8"), 0 };
    uint8_t buf[NET_MAX_LEN], n;
    Player pw, pb;
    /* promotion: white pawn on a7, black king on h8 */
    memset(&p, 0, sizeof p);
    p.board[sq("a7")] = PAWN; p.board[sq("e1")] = KING; p.board[sq("h8")] = KING | BLACK_BIT;
    p.side = WHITE; p.ep = NO_SQ;
    pw.pos = p; pb.pos = p;
    netgame_init(&pw.g, WHITE, 0); netgame_init(&pb.g, BLACK, 0);
    CHECK(netgame_local_move(&pw.g, &pw.pos, &m, buf) == 0, "promotion without a piece choice is illegal");
    m.promo = KNIGHT;
    n = netgame_local_move(&pw.g, &pw.pos, &m, buf);
    CHECK(n == 7 && buf[4] == KNIGHT, "promotion to a knight");
    CHECK(netgame_receive(&pb.g, &pb.pos, buf, n, NULL) == EV_MOVE, "promotion delivered");
    CHECK(same_position(&pw, &pb) && pb.pos.board[sq("a8")] == KNIGHT, "underpromotion agrees");
  }
}

static void test_cheating(void) {
  Player w, b;
  uint8_t buf[NET_MAX_LEN];
  NetMsg m;
  uint8_t n;

  /* an illegal move arriving on the wire ends the game in our favour */
  start(&w, &b, 0);
  m.type = NET_MOVE; m.ply = 0; m.from = sq("e2"); m.to = sq("e5"); m.promo = 0; m.clock = NET_CLOCK_NONE;
  n = net_encode(&m, buf);
  CHECK(netgame_receive(&b.g, &b.pos, buf, n, NULL) == EV_DESYNC, "illegal move -> desync");
  CHECK(b.g.outcome == OUTCOME_BLACK && b.g.reason == REASON_DESYNC, "the receiver wins on desync");
  CHECK(b.pos.board[sq("e2")] == PAWN, "the illegal move was not applied");

  /* wrong turn: white moves twice */
  start(&w, &b, 0);
  mv(&w, &b, "e2", "e4", 0);
  m.ply = 1; m.from = sq("d2"); m.to = sq("d4");
  n = net_encode(&m, buf);
  CHECK(netgame_receive(&b.g, &b.pos, buf, n, NULL) == EV_DESYNC, "white moving twice -> desync");

  /* wrong ply: a replayed (duplicate) move */
  start(&w, &b, 0);
  mv(&w, &b, "e2", "e4", 0); mv(&b, &w, "e7", "e5", 0);
  m.ply = 0; m.from = sq("g1"); m.to = sq("f3");
  n = net_encode(&m, buf);
  CHECK(netgame_receive(&w.g, &w.pos, buf, n, NULL) == EV_DESYNC || w.pos.side != BLACK, "stale ply rejected");

  /* out-of-range squares and a bad promotion piece must not crash or be accepted */
  start(&w, &b, 0);
  m.ply = 0; m.from = 200; m.to = 255; m.promo = 99;
  n = net_encode(&m, buf);
  CHECK(netgame_receive(&b.g, &b.pos, buf, n, NULL) == EV_DESYNC, "out-of-range squares -> desync");

  /* packets after the game is over are ignored */
  CHECK(netgame_receive(&b.g, &b.pos, buf, n, NULL) == EV_NONE, "late packets ignored");
}

static void test_resign_draw(void) {
  Player w, b;
  uint8_t buf[NET_MAX_LEN], n;

  start(&w, &b, 0);
  n = netgame_resign(&w.g, buf);
  CHECK(n == 1 && w.g.outcome == OUTCOME_BLACK && w.g.reason == REASON_RESIGN, "resigning loses");
  CHECK(netgame_receive(&b.g, &b.pos, buf, n, NULL) == EV_RESIGN && b.g.outcome == OUTCOME_BLACK, "opponent sees the resignation");
  CHECK(netgame_resign(&w.g, buf) == 0, "cannot resign twice");

  /* draw offered and accepted */
  start(&w, &b, 0);
  n = netgame_offer_draw(&w.g, buf);
  CHECK(n == 1 && w.g.draw_offered, "offer sent");
  CHECK(netgame_offer_draw(&w.g, buf) == 0, "no second offer while one is open");
  CHECK(netgame_receive(&b.g, &b.pos, buf, n, NULL) == EV_DRAW_OFFER && b.g.draw_pending, "offer received");
  n = netgame_accept_draw(&b.g, buf);
  CHECK(n == 1 && b.g.outcome == OUTCOME_DRAW && b.g.reason == REASON_AGREED, "accepting draws");
  CHECK(netgame_receive(&w.g, &w.pos, buf, n, NULL) == EV_DRAW_ACCEPTED && w.g.outcome == OUTCOME_DRAW, "offerer sees the draw");

  /* declined */
  start(&w, &b, 0);
  n = netgame_offer_draw(&w.g, buf);
  netgame_receive(&b.g, &b.pos, buf, n, NULL);
  n = netgame_decline_draw(&b.g, buf);
  CHECK(netgame_receive(&w.g, &w.pos, buf, n, NULL) == EV_DRAW_DECLINED && !w.g.draw_offered && w.g.outcome == OUTCOME_NONE, "decline keeps playing");
  CHECK(mv(&w, &b, "e2", "e4", 0) == EV_MOVE, "game continues after a decline");

  /* an offer lapses when the opponent moves; an unsolicited accept is ignored */
  start(&w, &b, 0);
  n = netgame_offer_draw(&w.g, buf);
  netgame_receive(&b.g, &b.pos, buf, n, NULL);
  mv(&w, &b, "e2", "e4", 0);
  mv(&b, &w, "e7", "e5", 0);
  CHECK(!w.g.draw_offered, "our offer lapsed when black moved");
  buf[0] = NET_DRAW_ACCEPT;
  CHECK(netgame_receive(&w.g, &w.pos, buf, 1, NULL) == EV_NONE && w.g.outcome == OUTCOME_NONE, "unsolicited accept ignored");
  CHECK(netgame_accept_draw(&w.g, buf) == 0, "nothing to accept");

  /* moving on declines a pending offer */
  start(&w, &b, 0);
  n = netgame_offer_draw(&b.g, buf);
  netgame_receive(&w.g, &w.pos, buf, n, NULL);
  CHECK(w.g.draw_pending, "white has a pending offer");
  mv(&w, &b, "e2", "e4", 0);
  CHECK(!w.g.draw_pending, "white's move declined it");
}

static void test_clock(void) {
  Player w, b;
  uint8_t buf[NET_MAX_LEN], n, len;

  /* 5 minute game: the side to move runs down, the other does not */
  start(&w, &b, 1);
  CHECK(w.g.clock[WHITE] == 3000 && w.g.clock[BLACK] == 3000, "5 minutes each");
  CHECK(!netgame_tick(&w.g, &w.pos, 100, buf, &len) && w.g.clock[WHITE] == 2900 && w.g.clock[BLACK] == 3000, "only white's clock ran");
  mv(&w, &b, "e2", "e4", 0);
  CHECK(b.g.clock[WHITE] == 2900, "the packet carried white's remaining time (%u)", b.g.clock[WHITE]);
  CHECK(!netgame_tick(&b.g, &b.pos, 250, buf, &len) && b.g.clock[BLACK] == 2750, "black's clock runs now");

  /* increment is added after the move and travels with it */
  start(&w, &b, 3);
  netgame_tick(&w.g, &w.pos, 50, buf, &len);
  mv(&w, &b, "e2", "e4", 0);
  CHECK(w.g.clock[WHITE] == 9000 - 50 + 100, "increment added (%u)", w.g.clock[WHITE]);
  CHECK(b.g.clock[WHITE] == w.g.clock[WHITE], "receiver tracks the mover's clock");

  /* our flag falls: we lose and tell the opponent */
  start(&w, &b, 1);
  CHECK(netgame_tick(&w.g, &w.pos, 3000, buf, &len), "flag fell");
  CHECK(w.g.outcome == OUTCOME_BLACK && w.g.reason == REASON_TIMEOUT && len == 1, "we lost on time and sent a packet");
  CHECK(netgame_receive(&b.g, &b.pos, buf, len, NULL) == EV_TIMEOUT && b.g.outcome == OUTCOME_BLACK, "opponent wins on time");

  /* their flag falls on our copy of the clock: we win, nothing to send */
  start(&w, &b, 1);
  mv(&w, &b, "e2", "e4", 0);
  CHECK(netgame_tick(&w.g, &w.pos, 4000, buf, &len) && len == 0 && w.g.outcome == OUTCOME_WHITE, "we win when their clock runs out");

  /* untimed games have no flags, and a TIMEOUT packet in one is ignored */
  start(&w, &b, 0);
  CHECK(!netgame_tick(&w.g, &w.pos, 60000, buf, &len) && w.g.outcome == OUTCOME_NONE, "untimed never flags");
  buf[0] = NET_TIMEOUT;
  CHECK(netgame_receive(&b.g, &b.pos, buf, 1, NULL) == EV_NONE && b.g.outcome == OUTCOME_NONE, "timeout ignored in an untimed game");

  /* increment cannot overflow the clock */
  netgame_init(&w.g, WHITE, 3); w.g.clock[WHITE] = 0xFFF0;
  chess_init(&w.pos); { Move m = { sq("e2"), sq("e4"), 0 }; n = netgame_local_move(&w.g, &w.pos, &m, buf); }
  CHECK(n == 7 && w.g.clock[WHITE] == NET_CLOCK_NONE - 1, "clock saturates below the untimed marker");
}

static void test_abandon_and_seed(void) {
  Player w, b;
  start(&w, &b, 0);
  netgame_abandoned(&w.g);
  CHECK(w.g.outcome == OUTCOME_WHITE && w.g.reason == REASON_ABANDONED, "opponent left: we win");
  netgame_abandoned(&w.g);
  CHECK(w.g.reason == REASON_ABANDONED, "idempotent");
  start(&w, &b, 0);
  netgame_resign(&b.g, (uint8_t[8]){0});
  netgame_abandoned(&b.g);
  CHECK(b.g.reason == REASON_RESIGN, "leaving after the game ended changes nothing");

  CHECK(net_host_side(1) == WHITE && net_host_side(0) == BLACK && net_host_side(0xFFFFFFFE) == BLACK && net_host_side(0x12345679) == WHITE,
        "host colour follows the seed's low bit");
}

/* Two players pick random legal moves and exchange packets until the game ends. After every move both
 * positions must be identical. */
static void test_fuzz(void) {
  int game, ply;
  Move list[MAX_MOVES];
  unsigned ended[10] = {0};
  int aborted = 0;

  srand(1234);
  for (game = 0; game < 300; game++) {
    Player p[2];   /* p[0] white, p[1] black */
    start(&p[0], &p[1], game % TC_COUNT);
    for (ply = 0; ply < 400; ply++) {
      Player *tx = &p[ply & 1], *rx = &p[(ply & 1) ^ 1];
      uint8_t n = chess_legal(&tx->pos, list), buf[NET_MAX_LEN], len, ev;
      Move got;
      if (n == 0) {
        netgame_set_result(&tx->g, &tx->pos, chess_in_check(&tx->pos, tx->pos.side) ? REASON_CHECKMATE : REASON_STALEMATE);
        netgame_set_result(&rx->g, &rx->pos, chess_in_check(&rx->pos, rx->pos.side) ? REASON_CHECKMATE : REASON_STALEMATE);
        break;
      }
      if (chess_insufficient(&tx->pos)) { netgame_set_result(&tx->g, &tx->pos, REASON_INSUFFICIENT); netgame_set_result(&rx->g, &rx->pos, REASON_INSUFFICIENT); break; }
      /* both clocks tick a little every move; neither flags in 400 plies of 1 ds */
      netgame_tick(&tx->g, &tx->pos, 1, buf, &len);
      len = netgame_local_move(&tx->g, &tx->pos, &list[rand() % n], buf);
      CHECK(len == 7, "game %d ply %d: local move refused", game, ply);
      if (len != 7) break;
      ev = netgame_receive(&rx->g, &rx->pos, buf, len, &got);
      CHECK(ev == EV_MOVE, "game %d ply %d: receiver said %u", game, ply, ev);
      CHECK(same_position(&p[0], &p[1]), "game %d ply %d: positions diverged", game, ply);
      CHECK(p[0].g.ply == p[1].g.ply, "game %d ply %d: ply counters diverged", game, ply);
      if (ev != EV_MOVE || !same_position(&p[0], &p[1])) { aborted = 1; break; }
    }
    if (aborted) break;
    {
      CHECK(p[0].g.outcome == p[1].g.outcome, "game %d: players disagree on the outcome", game);
      ended[p[0].g.reason]++;
    }
  }
  printf("fuzz: 300 games, mate %u, stalemate %u, insufficient %u, unfinished %u\n", ended[REASON_CHECKMATE], ended[REASON_STALEMATE], ended[REASON_INSUFFICIENT], ended[REASON_NONE]);
}

int main(void) {
  test_wire();
  test_basic();
  test_special_moves();
  test_cheating();
  test_resign_draw();
  test_clock();
  test_abandon_and_seed();
  test_fuzz();
  printf("%d checks, %s\n", checks, fails ? "FAILURES" : "all passed");
  if (fails) printf("%d FAILURES\n", fails);
  return fails != 0;
}
