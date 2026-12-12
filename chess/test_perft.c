/* Host-side test for the rules engine (not part of the z88dk build).
 *   gcc -O2 -Wall -o /tmp/perft chess/test_perft.c chess/chess_rules.c && /tmp/perft
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chess_rules.h"

static void fen(Pos *p, const char *s) {
  int r = 7, c = 0;
  memset(p, 0, sizeof(*p));
  for (; *s && *s != ' '; ++s) {
    if (*s == '/') { r--; c = 0; }
    else if (*s >= '1' && *s <= '8') c += *s - '0';
    else {
      const char *map = "pnbrqk"; const char *q = strchr(map, *s >= 'a' ? *s : *s + 32);
      p->board[r * 8 + c++] = (q - map + 1) | (*s >= 'a' ? BLACK_BIT : 0);
    }
  }
  s++; p->side = (*s == 'b'); s += 2;
  p->castle = 0;
  for (; *s && *s != ' '; ++s)
    p->castle |= *s == 'K' ? CASTLE_WK : *s == 'Q' ? CASTLE_WQ : *s == 'k' ? CASTLE_BK : *s == 'q' ? CASTLE_BQ : 0;
  s++;
  p->ep = (*s == '-') ? NO_SQ : (s[1] - '1') * 8 + (s[0] - 'a');
  p->fullmove = 1;
}

static uint32_t perft(Pos *p, int depth) {
  Move m[MAX_MOVES]; Undo u; uint32_t total = 0; uint8_t n = chess_legal(p, m), i;
  if (depth == 1) return n;
  for (i = 0; i < n; ++i) { chess_make(p, &m[i], &u); total += perft(p, depth - 1); chess_unmake(p, &m[i], &u); }
  return total;
}

static int fails = 0;
static void check(const char *name, const char *f, int depth, uint32_t want) {
  Pos p, copy; uint32_t got;
  if (f) fen(&p, f); else chess_init(&p);
  copy = p;
  got = perft(&p, depth);
  int same = memcmp(&p, &copy, sizeof(Pos)) == 0;
  printf("%-10s d%d: %8u %s%s\n", name, depth, got, got == want ? "ok" : "FAIL", same ? "" : " (position not restored!)");
  if (got != want || !same) fails++;
}

int main(void) {
  check("start", NULL, 1, 20);   check("start", NULL, 2, 400);
  check("start", NULL, 3, 8902); check("start", NULL, 4, 197281);
  const char *kiwi = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -";
  check("kiwipete", kiwi, 1, 48); check("kiwipete", kiwi, 2, 2039); check("kiwipete", kiwi, 3, 97862);
  const char *p3 = "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -";
  check("pos3", p3, 1, 14); check("pos3", p3, 2, 191); check("pos3", p3, 3, 2812); check("pos3", p3, 4, 43238);
  const char *p4 = "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -";
  check("pos4", p4, 1, 6); check("pos4", p4, 2, 264); check("pos4", p4, 3, 9467);
  const char *p5 = "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -";
  check("pos5", p5, 1, 44); check("pos5", p5, 2, 1486); check("pos5", p5, 3, 62379);
  printf(fails ? "\n%d FAILURES\n" : "\nall passed\n", fails);
  return fails != 0;
}
