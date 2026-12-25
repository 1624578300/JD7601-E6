/* Example: pick ONE packed image, shared panel lifecycle in main.c. */
#include "album.h"
#include "screen_bw.h"
#include "e6_color.h"
static const uint8_t image[] = {
#include "image.inc"
};
#ifdef ALBUM_GRAY
_Static_assert(sizeof image == BW_BYTES,"need 1bpp asset");
screen_status_t album_show(void){return bw_bitmap(image,sizeof image,0);}
#else
_Static_assert(sizeof image == E6_COLOR_BYTES,"need six-color asset");
screen_status_t album_show(void){return e6_color_show(image,sizeof image);}
#endif
