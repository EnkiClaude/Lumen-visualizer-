#include "ProjectionMap.h"

namespace
{
    // The perspective transform taking the unit square to four corners (after Heckbert,
    // "Fundamentals of Texture Mapping"): (0,0), (1,0), (1,1), (0,1) go to p[0..3].
    struct Homography
    {
        double m[9] { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

        static Homography fromSquareTo (const juce::Point<float> p[4])
        {
            const double x0 = p[0].x, y0 = p[0].y, x1 = p[1].x, y1 = p[1].y, x2 = p[2].x, y2 = p[2].y, x3 = p[3].x, y3 = p[3].y;
            const auto dx1 = x1 - x2, dx2 = x3 - x2, dx3 = x0 - x1 + x2 - x3;
            const auto dy1 = y1 - y2, dy2 = y3 - y2, dy3 = y0 - y1 + y2 - y3;

            double g = 0.0, h = 0.0;
            if (std::abs (dx3) > 1.0e-12 || std::abs (dy3) > 1.0e-12)
            {
                const auto det = dx1 * dy2 - dx2 * dy1;
                if (std::abs (det) > 1.0e-15)
                {
                    g = (dx3 * dy2 - dx2 * dy3) / det;
                    h = (dx1 * dy3 - dx3 * dy1) / det;
                }
            }

            return { { x1 - x0 + g * x1, x3 - x0 + h * x3, x0,
                       y1 - y0 + g * y1, y3 - y0 + h * y3, y0,
                       g,                h,                1.0 } };
        }

        Homography inverted() const
        {
            const double inv[9] { m[4] * m[8] - m[5] * m[7], m[2] * m[7] - m[1] * m[8], m[1] * m[5] - m[2] * m[4],
                                  m[5] * m[6] - m[3] * m[8], m[0] * m[8] - m[2] * m[6], m[2] * m[3] - m[0] * m[5],
                                  m[3] * m[7] - m[4] * m[6], m[1] * m[6] - m[0] * m[7], m[0] * m[4] - m[1] * m[3] };
            const auto det = m[0] * inv[0] + m[1] * inv[3] + m[2] * inv[6];
            const auto scale = std::abs (det) > 1.0e-15 ? 1.0 / det : 0.0;

            Homography result;
            for (int i = 0; i < 9; ++i)
                result.m[i] = inv[i] * scale;
            return result;
        }

        juce::Point<float> apply (juce::Point<float> p) const
        {
            const auto w = m[6] * p.x + m[7] * p.y + m[8];
            const auto s = std::abs (w) > 1.0e-12 ? 1.0 / w : 0.0;
            return { (float) ((m[0] * p.x + m[1] * p.y + m[2]) * s), (float) ((m[3] * p.x + m[4] * p.y + m[5]) * s) };
        }
    };

    // The picture's corners in the transform's order: bottom left, bottom right, top right, top left.
    Homography pinOf (const ProjectionMap& map)
    {
        const juce::Point<float> quad[4] { map.corners[ProjectionMap::bottomLeft], map.corners[ProjectionMap::bottomRight],
                                           map.corners[ProjectionMap::topRight], map.corners[ProjectionMap::topLeft] };
        return Homography::fromSquareTo (quad);
    }

    // Where each edge starts and ends on the picture.
    juce::Point<float> edgeStart (int edge)
    {
        return edge == ProjectionMap::top ? juce::Point<float> (0.0f, 1.0f)
             : edge == ProjectionMap::right ? juce::Point<float> (1.0f, 0.0f) : juce::Point<float> (0.0f, 0.0f);
    }

    juce::Point<float> edgeEnd (int edge)
    {
        return edge == ProjectionMap::bottom ? juce::Point<float> (1.0f, 0.0f)
             : edge == ProjectionMap::left ? juce::Point<float> (0.0f, 1.0f) : juce::Point<float> (1.0f, 1.0f);
    }
}

//==============================================================================
int ProjectionMap::numEdgePoints() const
{
    int count = 0;
    for (const auto& edge : edges)
        count += (int) edge.size();
    return count;
}

int ProjectionMap::numHandles() const
{
    return 4 + numEdgePoints();
}

juce::Point<float> ProjectionMap::getHandle (int index) const
{
    if (isCorner (index))
        return corners[(size_t) juce::jmax (0, index)];

    index -= 4;
    for (const auto& edge : edges)
    {
        if (index < (int) edge.size())
            return pinOf (*this).apply (edge[(size_t) index].place);
        index -= (int) edge.size();
    }
    return {};
}

void ProjectionMap::moveHandle (int index, juce::Point<float> position)
{
    // A little past the window's edges is allowed, for a picture that overhangs a surface.
    position = { juce::jlimit (-0.5f, 1.5f, position.x), juce::jlimit (-0.5f, 1.5f, position.y) };

    if (isCorner (index))
    {
        corners[(size_t) juce::jmax (0, index)] = position;   // edge points ride along with the pin
        return;
    }

    index -= 4;
    for (auto& edge : edges)
    {
        if (index < (int) edge.size())
        {
            edge[(size_t) index].place = pinOf (*this).inverted().apply (position);
            return;
        }
        index -= (int) edge.size();
    }
}

bool ProjectionMap::removeHandle (int index)
{
    if (isCorner (index))
        return false;

    index -= 4;
    for (auto& edge : edges)
    {
        if (index < (int) edge.size())
        {
            edge.erase (edge.begin() + index);
            return true;
        }
        index -= (int) edge.size();
    }
    return false;
}

void ProjectionMap::clearEdgePoints()
{
    for (auto& edge : edges)
        edge.clear();
}

//==============================================================================
// An edge on the picture: through its start, its points in order and its end. Curved edges
// pass smoothly through the points (a Catmull-Rom style spline); straight ones go point to point.
juce::Point<float> ProjectionMap::edgeCurve (int edge, float t) const
{
    const auto& points = edges[(size_t) edge];
    std::vector<float> s { 0.0f };
    std::vector<juce::Point<float>> p { edgeStart (edge) };
    for (const auto& point : points)
    {
        s.push_back (point.t);
        p.push_back (point.place);
    }
    s.push_back (1.0f);
    p.push_back (edgeEnd (edge));

    t = juce::jlimit (0.0f, 1.0f, t);
    size_t i = 0;
    while (i + 2 < s.size() && t > s[i + 1])
        ++i;

    const auto h = juce::jmax (1.0e-6f, s[i + 1] - s[i]);
    const auto f = (t - s[i]) / h;

    if (! curved || p.size() == 2)
        return p[i] + (p[i + 1] - p[i]) * f;

    auto tangent = [&] (size_t k)
    {
        const auto a = k == 0 ? k : k - 1, b = k + 1 == p.size() ? k : k + 1;
        return (p[b] - p[a]) / juce::jmax (1.0e-6f, s[b] - s[a]);
    };

    const auto f2 = f * f, f3 = f2 * f;
    return p[i] * (2 * f3 - 3 * f2 + 1) + tangent (i) * (h * (f3 - 2 * f2 + f))
         + p[i + 1] * (-2 * f3 + 3 * f2) + tangent (i + 1) * (h * (f3 - f2));
}

juce::Point<float> ProjectionMap::outlinePoint (int edge, float t) const
{
    return pinOf (*this).apply (edgeCurve (edge, t));
}

int ProjectionMap::addPointNear (juce::Point<float> position, float reach, float width, float height)
{
    auto bestEdge = -1;
    auto bestT = 0.0f, bestDistance = reach;
    const juce::Point<float> scale (width, height);

    for (int edge = 0; edge < 4; ++edge)
    {
        if ((int) edges[(size_t) edge].size() >= maxPointsPerEdge)
            continue;

        for (int k = 1; k < 200; ++k)   // not right at the corners
        {
            const auto t = (float) k / 200.0f;
            const auto on = outlinePoint (edge, t);
            const auto distance = juce::Point<float> ((on.x - position.x) * scale.x, (on.y - position.y) * scale.y).getDistanceFromOrigin();
            if (distance < bestDistance)
            {
                bestDistance = distance;
                bestEdge = edge;
                bestT = t;
            }
        }
    }

    if (bestEdge < 0)
        return -1;

    auto& points = edges[(size_t) bestEdge];
    const auto place = edgeCurve (bestEdge, bestT);   // on the outline as it is: nothing moves yet
    auto at = points.begin();
    while (at != points.end() && at->t < bestT)
        ++at;
    const auto inserted = (int) (at - points.begin());
    points.insert (at, { bestT, place });

    auto index = 4 + inserted;
    for (int edge = 0; edge < bestEdge; ++edge)
        index += (int) edges[(size_t) edge].size();
    return index;
}

void ProjectionMap::addPointToEachEdge()
{
    for (int edge = 0; edge < 4; ++edge)
    {
        auto& points = edges[(size_t) edge];
        if ((int) points.size() >= maxPointsPerEdge)
            continue;

        // The middle of the longest stretch between points.
        auto from = 0.0f, gap = 0.0f;
        auto previous = 0.0f;
        for (size_t k = 0; k <= points.size(); ++k)
        {
            const auto next = k < points.size() ? points[k].t : 1.0f;
            if (next - previous > gap) { gap = next - previous; from = previous; }
            previous = next;
        }

        const auto t = from + gap * 0.5f;
        const auto place = edgeCurve (edge, t);
        auto at = points.begin();
        while (at != points.end() && at->t < t)
            ++at;
        points.insert (at, { t, place });
    }
}

//==============================================================================
// The inside follows the edges as a Coons patch, worked out on the corner-pinned picture and
// then put through the pin, so straight edges give exactly the plain corner pin.
void ProjectionMap::buildMesh (float width, float height, int cells, std::vector<Vertex>& vertices,
                               std::vector<juce::uint32>& indices) const
{
    cells = juce::jmax (1, cells);
    const auto pin = pinOf (*this);
    const auto n = cells + 1;

    std::vector<juce::Point<float>> bottomCurve ((size_t) n), topCurve ((size_t) n), leftCurve ((size_t) n), rightCurve ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const auto t = (float) i / (float) cells;
        bottomCurve[(size_t) i] = edgeCurve (bottom, t);
        topCurve[(size_t) i]    = edgeCurve (top, t);
        leftCurve[(size_t) i]   = edgeCurve (left, t);
        rightCurve[(size_t) i]  = edgeCurve (right, t);
    }

    const juce::Point<float> p00 (0.0f, 0.0f), p10 (1.0f, 0.0f), p01 (0.0f, 1.0f), p11 (1.0f, 1.0f);

    vertices.clear();
    vertices.reserve ((size_t) (n * n));
    for (int j = 0; j < n; ++j)
    {
        const auto v = (float) j / (float) cells;
        for (int i = 0; i < n; ++i)
        {
            const auto u = (float) i / (float) cells;
            const auto place = bottomCurve[(size_t) i] * (1.0f - v) + topCurve[(size_t) i] * v
                             + leftCurve[(size_t) j] * (1.0f - u) + rightCurve[(size_t) j] * u
                             - (p00 * ((1.0f - u) * (1.0f - v)) + p10 * (u * (1.0f - v)) + p01 * ((1.0f - u) * v) + p11 * (u * v));
            const auto stage = pin.apply (place);
            vertices.push_back ({ stage.x * width, stage.y * height, u, v });
        }
    }

    indices.clear();
    indices.reserve ((size_t) (cells * cells * 6));
    for (int j = 0; j < cells; ++j)
    {
        for (int i = 0; i < cells; ++i)
        {
            const auto a = (juce::uint32) (j * n + i), b = a + 1, c = a + (juce::uint32) n, d = c + 1;
            indices.insert (indices.end(), { a, b, d, a, d, c });
        }
    }
}

//==============================================================================
// "t u v,t u v/.../..." per edge (top, bottom, left, right).
juce::String ProjectionMap::edgesToString() const
{
    juce::StringArray groups;
    for (const auto& edge : edges)
    {
        juce::StringArray points;
        for (const auto& point : edge)
            points.add (juce::String (point.t, 5) + " " + juce::String (point.place.x, 5) + " " + juce::String (point.place.y, 5));
        groups.add (points.joinIntoString (","));
    }
    return groups.joinIntoString ("/");
}

void ProjectionMap::edgesFromString (const juce::String& text)
{
    clearEdgePoints();
    const auto groups = juce::StringArray::fromTokens (text, "/", "");

    for (int edge = 0; edge < juce::jmin (4, groups.size()); ++edge)
    {
        for (const auto& point : juce::StringArray::fromTokens (groups[edge], ",", ""))
        {
            const auto values = juce::StringArray::fromTokens (point, " ", "");
            if (values.size() == 3 && (int) edges[(size_t) edge].size() < maxPointsPerEdge)
                edges[(size_t) edge].push_back ({ juce::jlimit (0.0f, 1.0f, values[0].getFloatValue()),
                                                   { values[1].getFloatValue(), values[2].getFloatValue() } });
        }

        std::sort (edges[(size_t) edge].begin(), edges[(size_t) edge].end(),
                   [] (const EdgePoint& a, const EdgePoint& b) { return a.t < b.t; });
    }
}

bool ProjectionMap::operator== (const ProjectionMap& other) const
{
    if (corners != other.corners || curved != other.curved)
        return false;

    for (size_t e = 0; e < edges.size(); ++e)
    {
        if (edges[e].size() != other.edges[e].size())
            return false;
        for (size_t k = 0; k < edges[e].size(); ++k)
            if (! juce::exactlyEqual (edges[e][k].t, other.edges[e][k].t)
                || ! juce::exactlyEqual (edges[e][k].place.x, other.edges[e][k].place.x)
                || ! juce::exactlyEqual (edges[e][k].place.y, other.edges[e][k].place.y))
                return false;
    }
    return true;
}

//==============================================================================
std::vector<juce::Point<float>> ProjectionMap::outline (int samplesPerEdge) const
{
    // Clockwise on the stage: along the top, down the right, back along the bottom, up the left.
    std::vector<juce::Point<float>> points;
    const auto n = juce::jmax (1, samplesPerEdge);
    for (int k = 0; k < n; ++k) points.push_back (outlinePoint (top, (float) k / (float) n));
    for (int k = 0; k < n; ++k) points.push_back (outlinePoint (right, 1.0f - (float) k / (float) n));
    for (int k = 0; k < n; ++k) points.push_back (outlinePoint (bottom, 1.0f - (float) k / (float) n));
    for (int k = 0; k < n; ++k) points.push_back (outlinePoint (left, (float) k / (float) n));
    return points;
}

bool ProjectionMap::contains (juce::Point<float> position) const
{
    juce::Path path;
    const auto points = outline();
    path.startNewSubPath (points.front());
    for (size_t k = 1; k < points.size(); ++k)
        path.lineTo (points[k]);
    path.closeSubPath();
    return path.contains (position);
}

void ProjectionMap::translate (juce::Point<float> delta)
{
    for (auto& corner : corners)
        corner += delta;
}

//==============================================================================
int ProjectionLayout::addSurface (float stageAspect, bool mask)
{
    if ((int) surfaces.size() >= maxSurfaces)
        return -1;

    Surface surface;
    surface.mask = mask;
    const auto step = 0.05f * (float) (surfaces.size() % 6);
    const auto height = 0.4f, width = height / juce::jmax (0.1f, stageAspect);   // square on the stage
    const auto x = 0.5f - width * 0.5f + step - 0.1f, y = 0.3f + step - 0.1f;
    surface.shape.corners = { { { x, y }, { x + width, y }, { x + width, y + height }, { x, y + height } } };
    surfaces.push_back (surface);
    return (int) surfaces.size() - 1;
}

void ProjectionLayout::removeSurface (int index)
{
    if (surfaces.size() > 1 && juce::isPositiveAndBelow (index, (int) surfaces.size()))
        surfaces.erase (surfaces.begin() + index);
}

void ProjectionLayout::splitPicture()
{
    const auto n = (float) std::count_if (surfaces.begin(), surfaces.end(), [] (const Surface& s) { return ! s.mask; });
    auto i = 0.0f;
    for (auto& surface : surfaces)
    {
        if (! surface.mask)
        {
            surface.source = { i / n, 0.0f, 1.0f / n, 1.0f };
            i += 1.0f;
        }
    }
}

int ProjectionLayout::surfaceAt (juce::Point<float> position) const
{
    for (const auto masks : { true, false })
        for (int i = (int) surfaces.size() - 1; i >= 0; --i)
            if (surfaces[(size_t) i].mask == masks && surfaces[(size_t) i].shape.contains (position))
                return i;
    return -1;
}

juce::String ProjectionLayout::nameOf (int index) const
{
    if (! juce::isPositiveAndBelow (index, (int) surfaces.size()))
        return {};

    const auto mask = surfaces[(size_t) index].mask;
    auto number = 0;
    for (int i = 0; i <= index; ++i)
        number += surfaces[(size_t) i].mask == mask ? 1 : 0;
    return (mask ? "Mask " : "Surface ") + juce::String (number);
}

int ProjectionLayout::totalHandles() const
{
    int count = 0;
    for (const auto& surface : surfaces)
        count += surface.shape.numHandles();
    return count;
}

// Surfaces separated by "~"; within one: "corners;edges;curved;source;visible;mask;soft".
// (Older saves stop after "visible".)
juce::String ProjectionLayout::toString() const
{
    juce::StringArray all;
    for (const auto& s : surfaces)
    {
        juce::StringArray corners;
        for (const auto& c : s.shape.corners)
            corners.add (juce::String (c.x, 5) + " " + juce::String (c.y, 5));

        const auto& r = s.source;
        all.add (corners.joinIntoString (" ") + ";" + s.shape.edgesToString() + ";" + (s.shape.curved ? "1" : "0") + ";"
                 + juce::String (r.getX(), 5) + " " + juce::String (r.getY(), 5) + " " + juce::String (r.getWidth(), 5) + " "
                 + juce::String (r.getHeight(), 5) + ";" + (s.visible ? "1" : "0") + ";" + (s.mask ? "1" : "0") + ";"
                 + juce::String (s.soft[0], 4) + " " + juce::String (s.soft[1], 4) + " " + juce::String (s.soft[2], 4) + " "
                 + juce::String (s.soft[3], 4) + " " + juce::String (s.softCurve, 3));
    }
    return all.joinIntoString ("~");
}

ProjectionLayout ProjectionLayout::fromString (const juce::String& text)
{
    ProjectionLayout layout;
    layout.surfaces.clear();

    for (const auto& entry : juce::StringArray::fromTokens (text, "~", ""))
    {
        const auto fields = juce::StringArray::fromTokens (entry, ";", "");
        if (fields.size() < 5 || (int) layout.surfaces.size() >= maxSurfaces)
            continue;

        Surface s;
        const auto corners = juce::StringArray::fromTokens (fields[0], " ", "");
        if (corners.size() == 8)
            for (int i = 0; i < 4; ++i)
                s.shape.corners[(size_t) i] = { corners[i * 2].getFloatValue(), corners[i * 2 + 1].getFloatValue() };
        s.shape.edgesFromString (fields[1]);
        s.shape.curved = fields[2] != "0";

        const auto source = juce::StringArray::fromTokens (fields[3], " ", "");
        if (source.size() == 4)
            s.source = juce::Rectangle<float> (source[0].getFloatValue(), source[1].getFloatValue(),
                                               source[2].getFloatValue(), source[3].getFloatValue())
                           .getIntersection ({ 0.0f, 0.0f, 1.0f, 1.0f });
        if (s.source.isEmpty())
            s.source = { 0.0f, 0.0f, 1.0f, 1.0f };

        s.visible = fields[4] != "0";
        s.mask = fields.size() > 5 && fields[5] == "1";

        if (const auto soft = juce::StringArray::fromTokens (fields[6], " ", ""); soft.size() == 5)
        {
            for (int k = 0; k < 4; ++k)
                s.soft[(size_t) k] = juce::jlimit (0.0f, 0.5f, soft[k].getFloatValue());
            s.softCurve = juce::jlimit (0.3f, 4.0f, soft[4].getFloatValue());
        }

        layout.surfaces.push_back (s);
    }

    if (layout.surfaces.empty())
        layout.surfaces.push_back ({});
    return layout;
}
