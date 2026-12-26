"""The Ultra menu's D-pad, which the disc doesn't have. menus.py puts it in race2d.arc."""
import numpy as np


def d_pad(size, fine=8):
    """A D-pad as ia4 layers in the C-stick button's grays, drawn fine times larger and scaled down."""
    y, x = (np.mgrid[0:size * fine, 0:size * fine] + 0.5) / fine - size / 2

    def box(px, py, half_x, half_y, radius):
        qx, qy = np.abs(px) - half_x + radius, np.abs(py) - half_y + radius
        return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - radius

    def cross(px, py):
        """Distance outside the cross face, in pixels; inside is negative."""
        return np.minimum(box(px, py, 5.5, 15, 2), box(px, py, 15, 5.5, 2)) + 1.6

    face = cross(x, y) <= 0
    shade = np.where(cross(x, y + 1.8) > 0, 0.55, 0.92)
    for along, side in ((x, y), (-x, y), (y, x), (-y, x)):
        shade = np.where((along >= 9) & (along <= 13) & (np.abs(side) <= 3 * (13 - along) / 4), 0.5, shade)
    shade = np.where(np.hypot(x, y) <= 3.2, 0.75, shade)
    alpha = (cross(x, y) <= 1.6).astype(float)
    return np.stack([part.reshape(size, fine, size, fine).mean((1, 3)) for part in (alpha, alpha * face * shade)])
