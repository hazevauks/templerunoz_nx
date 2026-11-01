/* tro_view.h -- the game's picture inside the screen (tro_view.c). MIT. */
#ifndef TRO_VIEW_H
#define TRO_VIEW_H

/* The size the game is told its window is (portrait, the screen's height). */
void tro_view_size(int *w, int *h);
/* Where that picture starts on the screen, from the left, in pixels. */
int tro_view_x(void);
/* The real window (the swap chain's size). */
void tro_screen_size(int *w, int *h);

#endif
