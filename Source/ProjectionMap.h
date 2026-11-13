#pragma once

#include <juce_graphics/juce_graphics.h>

// The shape the stage window's picture is mapped onto, for projecting onto surfaces.
//
// Four corners make a corner pin: the picture drawn in true perspective onto any four-sided
// shape. Points added along the edges bend the outline away from straight lines, so the
// picture can fill a round, arched, many-sided or irregular surface: the edges run through
// their points (as smooth curves, or straight from point to point), and the inside follows
// them smoothly (a Coons patch).
//
// Edge points are kept relative to the corner pin, so moving a corner carries them along.
// Positions are fractions of the stage window (0..1, y downward). With no edge points the
// result is exactly the plain corner pin.
struct ProjectionMap
{
    enum Corner { topLeft, topRight, bottomRight, bottomLeft };

    // Each edge runs along the picture: top and bottom from left to right, left and right
    // from bottom to top.
    enum Edge { top, bottom, left, right };

    struct EdgePoint
    {
        float t = 0.5f;            // where along the edge, on the picture (0..1)
        juce::Point<float> place;  // where it sits, on the corner-pinned picture (0..1, y up)
    };

    std::array<juce::Point<float>, 4> corners { { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } } };
    std::array<std::vector<EdgePoint>, 4> edges;
    bool curved = true;

    static constexpr int maxPointsPerEdge = 8;
    static constexpr int maxHandles = 4 + 4 * maxPointsPerEdge;

    // Handles: the corners first, then each edge's points in order (top, bottom, left, right).
    int numHandles() const;
    juce::Point<float> getHandle (int index) const;
    void moveHandle (int index, juce::Point<float> position);
    static bool isCorner (int index) noexcept { return index < 4; }
    bool removeHandle (int index);   // edge points only
    int numEdgePoints() const;

    // Adds a point where the outline passes nearest `position`, if within `reach` pixels on a
    // stage of this size. Returns the new handle's index, or -1.
    int addPointNear (juce::Point<float> position, float reach, float width, float height);
    void addPointToEachEdge();       // in each edge's longest stretch
    void clearEdgePoints();

    // A point on the outline, in stage fractions.
    juce::Point<float> outlinePoint (int edge, float t) const;

    // The whole outline, clockwise from the top left corner, in stage fractions.
    std::vector<juce::Point<float>> outline (int samplesPerEdge = 24) const;
    bool contains (juce::Point<float> position) const;   // inside the outline

    void translate (juce::Point<float> delta);   // the whole shape (edge points ride along)

    // The picture as a grid of cells x cells quads: each vertex's stage position in pixels
    // (y downward) and its place on the picture (u, v with v upward).
    struct Vertex { float x, y, u, v; };
    void buildMesh (float width, float height, int cells, std::vector<Vertex>&, std::vector<juce::uint32>& indices) const;

    // For saving with a project.
    juce::String edgesToString() const;
    void edgesFromString (const juce::String&);

    bool operator== (const ProjectionMap& other) const;

private:
    juce::Point<float> edgeCurve (int edge, float t) const;   // on the corner-pinned picture
};

//==============================================================================
// Several shapes on one stage: each a surface with its own corners and edge points, showing
// the whole picture or its own part of it (four boxes, the faces of a cube, a row of panels).
struct ProjectionLayout
{
    struct Surface
    {
        ProjectionMap shape;
        juce::Rectangle<float> source { 0.0f, 0.0f, 1.0f, 1.0f };   // the part of the picture shown: left, top, width, height (0..1, y down)
        bool visible = true;

        // A mask is drawn black over the picture surfaces, to hide what the projector
        // shouldn't light (a door, a speaker, a screen's frame).
        bool mask = false;

        // Soft edges: the picture fades to black over this much of the surface from each side
        // (left, right, top, bottom; 0..0.5 of its width or height), for blending two
        // projectors where they overlap. On a mask, a feathered border. The curve shapes the
        // fade (1 = even; projectors usually blend best a little above 1).
        std::array<float, 4> soft { 0.0f, 0.0f, 0.0f, 0.0f };
        float softCurve = 1.0f;
        enum Side { left, right, top, bottom };
        bool hasSoftEdges() const { return soft[0] + soft[1] + soft[2] + soft[3] > 0.0001f; }
    };

    std::vector<Surface> surfaces { Surface {} };
    static constexpr int maxSurfaces = 8;

    // A new square near the middle (square on a stage of this width / height), each one a
    // little further along so they don't stack up exactly. Returns its index, or -1 if there
    // are already as many as allowed.
    int addSurface (float stageAspect = 16.0f / 9.0f, bool mask = false);
    void removeSurface (int index);   // the last one can't go

    // Each picture surface shows its own slice of the picture, left to right in their order.
    void splitPicture();

    // The surface at a point, or -1: the one on top (masks are drawn over the picture
    // surfaces, and of each kind, the one added last).
    int surfaceAt (juce::Point<float> position) const;

    // Its name in the sidebar: "Surface 2" or "Mask 1", counting each kind on its own.
    juce::String nameOf (int index) const;

    int totalHandles() const;

    // For saving with a project.
    juce::String toString() const;
    static ProjectionLayout fromString (const juce::String&);
};
