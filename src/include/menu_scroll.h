/// \file
/// \brief How far a menu taller than the screen is scrolled.
#ifndef menu_scroll_h
#define menu_scroll_h

namespace menuscroll
{
/// Rows kept in sight above and below the cursor, so that a heading over it shows.
const int MARGIN = 12;

/// The new scroll, in pixels: as \p scroll was, moved only as far as needed for the item at
/// \p top (from the start of the menu) of \p height to be seen in \p view pixels of \p total.
inline int Follow(int scroll, int top, int height, int total, int view)
{
    if (top - MARGIN < scroll)
        scroll = top - MARGIN;
    if (top + height + MARGIN > scroll + view)
        scroll = top + height + MARGIN - view;
    if (scroll > total - view)
        scroll = total - view;
    return scroll < 0 ? 0 : scroll;
}
} // namespace menuscroll

#endif
