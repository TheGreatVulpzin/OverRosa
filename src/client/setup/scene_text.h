/* Styled text for the scene packets of OverRosa (slice S2b): the one drawing code of the tags in the world and of the
 * text messages on the screen. The state is only for the draw. */
#ifndef CL_SETUP_SCENE_TEXT_H
#define CL_SETUP_SCENE_TEXT_H

#include "../../common/wire.h"

typedef struct SceneTextStats {
    uint32_t messages;
    int title_active;
    int subtitle_active;
    int actionbar_active;
    int toasts_active;
    int feed_active;
} SceneTextStats;

/* Draw one line at the place of the screen "x" and "y" (the top of the line), "size" in pixels before the size of the
 * style. "align" is 0 (left), 1 (center) or 2 (right). "alpha" in 0 to 1 is for a fade of the caller. */
void scene_text_line(const char *text, float x, float y, float size, const WireStyle *style, const uint8_t color[3],
                     float alpha, int align);

/* Draw one line in the world at the origin of the current matrix, so the caller sets the matrix first.
 * "size" is in units of the world. */
void scene_text_world(const char *text, float size, const WireStyle *style, const uint8_t color[3], float alpha);

void scene_text(const WireText *message);
void scene_text_clear(void);
/* Draw the messages on the 2D layer. */
void scene_text_draw(void);
const SceneTextStats *scene_text_stats(void);

#endif /* CL_SETUP_SCENE_TEXT_H */
