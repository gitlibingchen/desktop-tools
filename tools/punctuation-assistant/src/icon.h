#pragma once
#include <math.h>

static double roundedBox(double x, double y, double w, double h, double radius)
{
    double dx = fabs(x) - w + radius;
    double dy = fabs(y) - h + radius;
    return hypot(fmax(dx, 0.), fmax(dy, 0.))
         + fmin(fmax(dx, dy), 0.) - radius;
}

static unsigned pixel(int x, int y, int size, unsigned ink)
{
    // 外缘对齐像素网格，按 8 × 8 子像素采样透明度。小尺寸保留直角。
    int alpha = 0;
    const double edge = round(size * .075) / size;
    const double length = round(size * .4375) / size;
    const double half = round(size * .0625) / (2 * size);
    const double radius = size <= 20 ? 0.0 : .012;
    for (int sy = 0; sy < 8; ++sy)
    {
        for (int sx = 0; sx < 8; ++sx)
        {
            double u = (x + (sx + .5) / 8) / size;
            double v = (y + (sy + .5) / 8) / size;
            if (u + v > 1)
            {
                u = 1 - u;
                v = 1 - v;
            }
            u -= edge;
            v -= edge;
            if (roundedBox(u - half, v - length / 2, half, length / 2, radius) <= 0 ||
                roundedBox(u - length / 2, v - half, length / 2, half, radius) <= 0)
                ++alpha;
        }
    }
    return alpha ? (unsigned((alpha * 255 + 32) / 64) << 24) | ink : 0;
}
