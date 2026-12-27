/* The picture of a sight in front of the eye (gun.zoom_overlay). See scope.c. */
#ifndef CL_RENDER_SCOPE_H
#define CL_RENDER_SCOPE_H

/* The zoom of the view for a human that raises the gun in its right hand, as Player.zoom keeps it: 0 is no zoom, and 0.5 is 2x. */
float scope_zoom(int human);

/* The texture that covers the view of the player now, or -1. The gun is not drawn then. */
int scope_texture(int player);

/* Draw the texture as a square in the middle, with black at its sides. */
void scope_draw(int texture);

#endif /* CL_RENDER_SCOPE_H */
