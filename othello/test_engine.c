// Host test: computer vs computer game using the shared engine.
// gcc -o /tmp/t othello/test_engine.c && /tmp/t
#include <stdio.h>
#include "othello_engine.c"
int main(void) {
  int moves = 0;
  oth_new_game();
  while (!oth_game_over()) {
    if (!oth_has_move()) { oth_pass(); continue; }
    unsigned char m = oth_best_move(moves & 1 ? 1 : 2);
    if (!oth_is_legal(m) || !oth_play(m)) { printf("illegal move %d\n", m); return 1; }
    moves++;
  }
  printf("moves=%d black=%d white=%d empty=%d\n", moves, oth_black, oth_white, oth_count(OTH_EMPTY));
  return oth_black + oth_white + oth_count(OTH_EMPTY) == 64 ? 0 : 1;
}
