#pragma once
// A lane shape: a list of breakpoints over one lane cycle (x = 0..1).
// Fixed capacity so the audio thread never allocates.
#include "Types.h"
#include <algorithm>

namespace pm {

struct Point
{
    float x = 0.0f;      // 0 .. 1 (position in the lane)
    float y = 0.0f;      // 0 .. 1 (value)
    float curve = 0.0f;  // -1 .. 1 bend of the segment that starts here (0 = straight)
    bool step = false;   // true = hold y until the next point (square step)
};

// Bend t (0..1) by c (-1..1). c > 0 starts slow, c < 0 starts fast.
inline float bend (float t, float c)
{
    if (std::fabs (c) < 1.0e-4f) return t;
    const float p = std::pow (4.0f, c);
    return std::pow (clamp01 (t), p);
}

class Shape
{
public:
    Shape() { setFlat (1.0f); }

    int size() const noexcept { return count; }
    const Point& operator[] (int i) const noexcept { return pts[(size_t) i]; }
    Point& operator[] (int i) noexcept { return pts[(size_t) i]; }

    void clear() noexcept { count = 0; }

    void setFlat (float y) noexcept
    {
        count = 1;
        pts[0] = { 0.0f, clamp01 (y), 0.0f, true };
    }

    bool add (Point p) noexcept
    {
        if (count >= kMaxPoints) return false;
        p.x = clampf (p.x, 0.0f, 0.999999f);
        p.y = clamp01 (p.y);
        p.curve = clampf (p.curve, -1.0f, 1.0f);
        pts[(size_t) count++] = p;
        return true;
    }

    // Sort by x and make sure there is a point at x = 0 (wraps from the last point otherwise).
    void normalise() noexcept
    {
        std::stable_sort (pts.begin(), pts.begin() + count, [] (const Point& a, const Point& b) { return a.x < b.x; });
        if (count == 0) setFlat (0.0f);
    }

    void removeAt (int i) noexcept
    {
        if (i < 0 || i >= count || count <= 1) return;
        for (int k = i; k < count - 1; ++k) pts[(size_t) k] = pts[(size_t) k + 1];
        --count;
    }

    // Insert keeping order. Returns the index or -1.
    int insertSorted (Point p) noexcept
    {
        if (! add (p)) return -1;
        normalise();
        for (int i = 0; i < count; ++i)
            if (pts[(size_t) i].x == clampf (p.x, 0.0f, 0.999999f) && pts[(size_t) i].y == clamp01 (p.y)) return i;
        return -1;
    }

    // Value at position x (0..1). Points must be sorted (normalise()).
    float eval (float x) const noexcept
    {
        if (count <= 0) return 0.0f;
        if (count == 1) return pts[0].y;
        x = x - std::floor (x);

        // binary search for the last point with px <= x
        int lo = 0, hi = count - 1, idx = -1;
        while (lo <= hi)
        {
            const int mid = (lo + hi) >> 1;
            if (pts[(size_t) mid].x <= x) { idx = mid; lo = mid + 1; }
            else hi = mid - 1;
        }

        const Point* a;
        const Point* b;
        float ax, bx;
        if (idx < 0)
        {   // before the first point: segment from last point (wrapped) to first point
            a = &pts[(size_t) count - 1]; b = &pts[0];
            ax = a->x - 1.0f; bx = b->x;
        }
        else if (idx == count - 1)
        {   // after the last point: segment to the first point of the next cycle
            a = &pts[(size_t) idx]; b = &pts[0];
            ax = a->x; bx = b->x + 1.0f;
        }
        else
        {
            a = &pts[(size_t) idx]; b = &pts[(size_t) idx + 1];
            ax = a->x; bx = b->x;
        }

        if (a->step) return a->y;
        const float span = bx - ax;
        if (span <= 1.0e-9f) return b->y;
        const float t = bend ((x - ax) / span, a->curve);
        return a->y + (b->y - a->y) * t;
    }

private:
    std::array<Point, kMaxPoints> pts {};
    int count = 0;
};

} // namespace pm
