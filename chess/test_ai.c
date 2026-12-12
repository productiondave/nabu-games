/* Host-side test for the computer opponent.
 *   gcc -O2 -Wall -DAI_STATS -o /tmp/ai chess/test_ai.c && /tmp/ai
 */
#include <stdio.h>
#include <string.h>
#include "chess_rules.c"
#include "chess_ai.c"

static void fen(Pos *p, const char *s) {
  int r = 7, c = 0;
  memset(p, 0, sizeof(*p));
  for (; *s && *s != ' '; ++s) {
    if (*s == '/') { r--; c = 0; }
    else if (*s >= '1' && *s <= '8') c += *s - '0';
    else { const char *map = "pnbrqk"; const char *q = strchr(map, *s >= 'a' ? *s : *s + 32);
      p->board[r * 8 + c++] = (q - map + 1) | (*s >= 'a' ? BLACK_BIT : 0); }
  }
  s++; p->side = (*s == 'b'); s += 2;
  for (; *s && *s != ' '; ++s)
    p->castle |= *s == 'K' ? CASTLE_WK : *s == 'Q' ? CASTLE_WQ : *s == 'k' ? CASTLE_BK : *s == 'q' ? CASTLE_BQ : 0;
  s++; p->ep = (*s == '-') ? NO_SQ : (s[1] - '1') * 8 + (s[0] - 'a'); p->fullmove = 1;
}

static void think(Pos *p, int depth) { ai_start(p, depth); while (!ai_step()) {} }
static const char *sq(uint8_t s, char *b) { b[0] = 'a' + (s & 7); b[1] = '1' + (s >> 3); b[2] = 0; return b; }
static int fails = 0;
void ai_eval_mismatch(void) { fails++; printf("EVAL MISMATCH\n"); }

static void expect(const char *name, const char *f, int depth, const char *from, const char *to) {
  Pos p; char a[3], b[3];
  fen(&p, f); think(&p, depth);
  sq(ai_best.from, a); sq(ai_best.to, b);
  int ok = !strcmp(a, from) && !strcmp(b, to);
  printf("%-28s d%d -> %s%s (%u nodes) %s\n", name, depth, a, b, (unsigned)ai_nodes, ok ? "ok" : "FAIL");
  fails += !ok;
}

int main(void) {
  Pos p, c; Undo u; int ply, d;
  /* mate in one for white: Qh5# style back-rank, and for black */
  expect("mate in 1 (back rank, white)", "6k1/5ppp/8/8/8/8/8/R3K3 w - -", 2, "a1", "a8");
  expect("mate in 1 (black)", "r3k3/8/8/8/8/8/5PPP/6K1 b - -", 2, "a8", "a1");
  /* free queen */
  expect("takes hanging queen", "4k3/8/8/3q4/8/8/8/3RK3 w - -", 1, "d1", "d5");
  /* avoid losing the queen to a pawn: queen on d4 attacked by pawn e5; must move it or take */
  expect("wins a pawn-defended pawn?", "4k3/8/3p4/4P3/3Q4/8/8/4K3 w - -", 2, "e5", "d6");

  { const char *tricky[] = {
      "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -",
      "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -",
      "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -",
      "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", "rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6" };
    for (int i = 0; i < 5; i++) { Pos q; fen(&q, tricky[i]); think(&q, 3); } }
  /* self-play: every move the AI picks must be legal, and the game must not crash */
  for (d = 1; d <= 3; d++) {
    chess_init(&p); unsigned long nodes = 0; int moves = 0;
    for (ply = 0; ply < (d == 3 ? 16 : 60); ply++) {
      Move l[MAX_MOVES];
      if (chess_legal(&p, l) == 0) break;
      think(&p, d); nodes += ai_nodes; moves++;
      if (!chess_is_legal(&p, &ai_best)) { printf("ILLEGAL AI MOVE d%d ply %d\n", d, ply); fails++; break; }
      chess_make(&p, &ai_best, &u);
    }
    if (ply < (d == 3 ? 16 : 60)) {
      int r, f; printf("game ended at ply %d (%s to move, %s):\n", ply, p.side ? "black" : "white", chess_in_check(&p, p.side) ? "checkmate" : "stalemate");
      for (r = 7; r >= 0; r--) { for (f = 0; f < 8; f++) { uint8_t x = p.board[r*8+f]; putchar(x ? ".PNBRQK"[x&7] + ((x&8) ? 32 : 0) * (x&7 ? 1:0) : '.'); } putchar('\n'); }
    }
    printf("self-play depth %d: %d plies, avg %lu nodes/move\n", d, moves, moves ? nodes / moves : 0);
  }
  (void)c;
  printf(fails ? "\n%d FAILURES\n" : "\nall passed\n", fails);
  return fails != 0;
}
