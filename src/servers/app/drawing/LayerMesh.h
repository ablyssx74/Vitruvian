/*
 * A layer drawn bent: the corners of a grid over its pixels are put anywhere on the screen, and each half cell
 * (a triangle) is filled with the pixels that belong there. Used by the wobbly windows and magic lamp effects
 * (Effects.h).
 */
#ifndef LAYER_MESH_H
#define LAYER_MESH_H


#include <algorithm>
#include <cmath>
#include <vector>

#include <Point.h>
#include <Rect.h>


struct LayerMesh {
	int					columns, rows;		// cells
	std::vector<BPoint>	points;				// screen positions of their corners, row by row
	int					width, height;		// of the pixels
	int					left, top;			// screen position of pixel (0, 0) as the layer's origin counts it
	// which columns of each row belong to the window (its tab is narrower than its body): first, past the last
	std::vector<std::pair<int, int> > spans;

	BRect Bounds() const
	{
		BRect bounds(points[0], points[0]);
		for (size_t i = 1; i < points.size(); i++) {
			bounds.left = std::min(bounds.left, points[i].x);
			bounds.top = std::min(bounds.top, points[i].y);
			bounds.right = std::max(bounds.right, points[i].x);
			bounds.bottom = std::max(bounds.bottom, points[i].y);
		}
		bounds.left = floorf(bounds.left);
		bounds.top = floorf(bounds.top);
		bounds.right = ceilf(bounds.right);
		bounds.bottom = ceilf(bounds.bottom);
		return bounds;
	}

	// Calls put(x, y, u, v) for every screen pixel of the clip rectangle (inclusive) that the bent window covers:
	// (u, v) is the pixel of the window to show there. A pixel on an edge two triangles share is given once.
	template<typename Put>
	void ForEachPixel(int clipLeft, int clipTop, int clipRight, int clipBottom, Put put) const
	{
		for (int row = 0; row < rows; row++) {
			for (int column = 0; column < columns; column++) {
				const int at = row * (columns + 1) + column;
				const float u0 = (float)width * column / columns, u1 = (float)width * (column + 1) / columns;
				const float v0 = (float)height * row / rows, v1 = (float)height * (row + 1) / rows;
				const BPoint& a = points[at];
				const BPoint& b = points[at + 1];
				const BPoint& c = points[at + columns + 1];
				const BPoint& d = points[at + columns + 2];
				_Triangle(a, BPoint(u0, v0), b, BPoint(u1, v0), d, BPoint(u1, v1),
					clipLeft, clipTop, clipRight, clipBottom, put);
				_Triangle(a, BPoint(u0, v0), d, BPoint(u1, v1), c, BPoint(u0, v1),
					clipLeft, clipTop, clipRight, clipBottom, put);
			}
		}
	}

private:
	template<typename Put>
	void _Triangle(const BPoint& p0, const BPoint& t0, const BPoint& p1, const BPoint& t1, const BPoint& p2,
		const BPoint& t2, int clipLeft, int clipTop, int clipRight, int clipBottom, Put& put) const
	{
		const float area = (p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y);
		if (fabsf(area) < 0.01f)
			return;
		// how the window's pixel changes per screen pixel
		const float dudx = ((t1.x - t0.x) * (p2.y - p0.y) - (t2.x - t0.x) * (p1.y - p0.y)) / area;
		const float dudy = ((t2.x - t0.x) * (p1.x - p0.x) - (t1.x - t0.x) * (p2.x - p0.x)) / area;
		const float dvdx = ((t1.y - t0.y) * (p2.y - p0.y) - (t2.y - t0.y) * (p1.y - p0.y)) / area;
		const float dvdy = ((t2.y - t0.y) * (p1.x - p0.x) - (t1.y - t0.y) * (p2.x - p0.x)) / area;

		const float minY = std::min(p0.y, std::min(p1.y, p2.y));
		const float maxY = std::max(p0.y, std::max(p1.y, p2.y));
		const int first = std::max(clipTop, (int)ceilf(minY - 0.5f));
		const int last = std::min(clipBottom, (int)ceilf(maxY - 0.5f) - 1);
		const BPoint* edges[3][2] = { { &p0, &p1 }, { &p1, &p2 }, { &p2, &p0 } };
		for (int y = first; y <= last; y++) {
			const float centre = y + 0.5f;
			float from = 1e9f, to = -1e9f;
			for (int e = 0; e < 3; e++) {
				// (always from the upper end: both triangles of an edge get the very same x)
				const BPoint* upper = edges[e][0];
				const BPoint* lower = edges[e][1];
				if (upper->y > lower->y)
					std::swap(upper, lower);
				if (centre < upper->y || centre >= lower->y)
					continue;
				const float x = upper->x + (lower->x - upper->x) * (centre - upper->y) / (lower->y - upper->y);
				from = std::min(from, x);
				to = std::max(to, x);
			}
			const int x0 = std::max(clipLeft, (int)ceilf(from - 0.5f));
			const int x1 = std::min(clipRight, (int)ceilf(to - 0.5f) - 1);
			if (x0 > x1)
				continue;
			float u = t0.x + (x0 + 0.5f - p0.x) * dudx + (centre - p0.y) * dudy;
			float v = t0.y + (x0 + 0.5f - p0.x) * dvdx + (centre - p0.y) * dvdy;
			for (int x = x0; x <= x1; x++, u += dudx, v += dvdx) {
				const int column = std::max(0, std::min((int)u, width - 1));
				const int row = std::max(0, std::min((int)v, height - 1));
				if (row < (int)spans.size() && (column < spans[row].first || column >= spans[row].second))
					continue;
				put(x, y, column, row);
			}
		}
	}
};


#endif	// LAYER_MESH_H
