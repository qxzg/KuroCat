#pragma once
// Drag-to-edge peek: park the cat on an outer work-area edge with only its head, chest and two
// front paws hooked over the ledge, hang it upside down on the top edge and turn it a quarter
// turn on the sides, and prop it up while the cursor is close. Windows and Linux call this
// header. The macOS copy is Sources/EdgePeek.swift and must use the same numbers; tests/edge-peek
// locks them.
#include <algorithm>
#include <cmath>

namespace edgepeek {

constexpr int kEdgeLeft = 1;
constexpr int kEdgeRight = 2;
constexpr int kEdgeTop = 4;
constexpr int kEdgeBottom = 8;

constexpr float kNeighborProbe = 4.f;
// The head silhouette starts a peek when it comes this close to an outer work-area edge, and a
// parked cat releases once the head is dragged this far back inside from the parked pose. Both
// are canvas pixels.
constexpr float kEnterPx = 10.f;
constexpr float kExitPx = 46.f;
// Distance from the head centre to the screen edge while parked. The head only pokes in by the
// eye band: 8px inside puts the eye line just above the ledge, so the ears, chin and the whole
// body stay behind the screen edge. The paws are drawn onto the ledge itself (kPawOffset), so the
// parking distance no longer has to reach the cat's resting paws.
constexpr float kLedgeReach = 8.f;
constexpr float kSnapInside = kLedgeReach;
// How far above the head centre the visible band reaches while parked: just over the eyes, so the
// cat reads as "eyes and paws hooked over the edge" instead of a floating head. Scales with the
// chin so bigger heads and headphone builds keep their eyes inside the band.
constexpr float kEyeBandChinRatio = 0.6f;
// How far the cat props itself up out of the hole when the mouse comes close. It is a content
// lift only: the desk props stay behind the edge, so the paws stay hooked and the body can never
// slide all the way out. At full reveal the visible band reaches the whole head plus a slice of
// chest, never the body.
constexpr float kRevealTravel = 46.f;
// The head ellipse only opens this much on reveal, so the chest peeks out but the rest of the
// body stays behind the edge.
constexpr float kRevealOpen = 0.62f;
// Where the front legs leave the body, relative to the head centre. Matches the shoulder line
// drawFrontPaws uses, so the ledge arms visibly belong to the cat.
constexpr float kShoulderHalf = 30.f;
constexpr float kShoulderDrop = 32.f;
// Cursor distance (canvas px from the eye point) over which the cat comes all the way out.
constexpr float kRevealNear = 26.f;
constexpr float kRevealFar = 120.f;
// Two front paws grip the edge, either side of the face. They have to clear the chest silhouette
// (about 44px at the ledge) or they vanish into it: the paw is body-coloured, so it only reads
// against the background, hooked over the edge beside the cat.
constexpr float kPawOffset = 46.f;
constexpr float kPawRadius = 8.f;
// Body-first masking: the body is gone by kMaskEnd while the head keeps settling.
constexpr float kMaskStart = 0.0f;
constexpr float kMaskEnd = 0.30f;

constexpr float kDegToRad = 0.017453292519943295f;

struct ScreenRect {
    float x = 0, y = 0, w = 0, h = 0; // top-left, y grows downward
};

struct Monitor {
    ScreenRect full;
    ScreenRect work;
};

struct PeekQuery {
    /// Head centre of the settled (idle) pose in screen pixels, y down.
    float headX = 0, headY = 0;
    /// Head half extents in screen pixels: cheeks sideways, ear tips up, chin down.
    float radiusX = 0, radiusY = 0;
    ScreenRect work;
    ScreenRect full;
    const ScreenRect* others = nullptr;
    int otherCount = 0;
    /// Edge the window is currently parked on, 0 when it is not peeking.
    int latchedEdge = 0;
};

struct PeekResult {
    /// Where the head centre has to move for the parked pose.
    float headX = 0, headY = 0;
    int edge = 0;         // one edge or 0; never two, so the head never tilts
    float hangDeg = 0;    // 180 only on the top edge
    float peekTarget = 0; // 1 while parked on the edge
    /// Signed screen distance from the final head centre to the visible boundary (the work-area
    /// edge). Positive means the boundary is further along +x or +y than the head centre.
    float boundaryOffset = 0;
};

struct HeadSample {
    bool douniLike = false;
    float scruff = 0, loaf = 0;
    float headScale = 1, cheek = 1, earSize = 1;
    bool headphones = false;
    float seatX = 184;
    float bodyShiftX = 0, headOffsetY = 0, headLift = 0;
};

struct CanvasPose {
    float anchorX = 184, anchorY = 126;
    float clipRx = 44;     // cheek / ear / headphone half width
    float clipTop = 56;    // ear tips or headphone band above the head centre
    float clipBottom = 34; // chin below the head centre; keeps paws and chest out of the mask
};

inline float clamp01(float v) {
    return std::max(0.f, std::min(1.f, v));
}

inline float smooth01(float v) {
    float s = clamp01(v);
    return s * s * (3.f - 2.f * s);
}

// resolve() answers in screen space, but the renderers draw the hang and the mask in the cat's own
// frame: inside the user's rotation (scaled by the same fit factor canvasToScreen uses) and inside
// the horizontal mirror. These helpers carry a result across, so a mirrored or rotated cat still
// hangs off the edge it was dragged to, with its ears pointing into the screen.
inline float rotationFit(float rotationDeg) {
    if (std::fabs(rotationDeg) <= 0.05f) return 1.f;
    return 1.f - std::fabs(std::sin(rotationDeg * kDegToRad)) * 0.14f;
}

inline float wrapDeg(float deg) {
    while (deg > 180.f) deg -= 360.f;
    while (deg <= -180.f) deg += 360.f;
    return deg;
}

/// The hang the physics stores: the turn on top of the user's rotation that leaves the cat hanging
/// off the edge the same way whatever that rotation is. mapLook adds it back to the rotation.
inline float hangOnTopOfRotation(float screenHangDeg, int edge, float rotationDeg) {
    return edge == 0 ? 0.f : wrapDeg(screenHangDeg - rotationDeg);
}

/// The screen distance to the boundary in the cat's own canvas units.
inline float boundaryInCanvas(float screenOffset, float scale, float rotationDeg) {
    return screenOffset / (std::max(0.05f, scale) * rotationFit(rotationDeg));
}

/// The stored hang as the renderers apply it, inside the mirror: a mirrored turn runs the other way.
inline float catHangDeg(float hangDeg, bool flip) {
    return flip ? -hangDeg : hangDeg;
}

/// A screen-space direction expressed in the cat's own frame (undo the rotation, then the mirror).
inline void screenDirToCat(float x, float y, bool flip, float rotationDeg, float& outX, float& outY) {
    const float rad = -rotationDeg * kDegToRad;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    outX = x * c - y * s;
    outY = x * s + y * c;
    if (flip) outX = -outX;
}

inline bool containsPoint(const ScreenRect& r, float x, float y) {
    return r.w > 0.f && r.h > 0.f && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

inline bool pointInAny(const ScreenRect* rects, int count, float x, float y) {
    for (int i = 0; i < count; ++i) {
        if (containsPoint(rects[i], x, y)) return true;
    }
    return false;
}

// Probe just outside the full monitor (not the work area) at the head's crossing
// point, so a taskbar inset is not treated as a gap and a misaligned neighbour
// only blocks the span it actually covers.
inline bool edgeIsOuter(const PeekQuery& q, int edge) {
    float x = q.headX, y = q.headY;
    if (edge == kEdgeLeft) x = q.full.x - kNeighborProbe;
    else if (edge == kEdgeRight) x = q.full.x + q.full.w + kNeighborProbe;
    else if (edge == kEdgeTop) y = q.full.y - kNeighborProbe;
    else y = q.full.y + q.full.h + kNeighborProbe;
    return !pointInAny(q.others, q.otherCount, x, y);
}

inline PeekResult resolve(const PeekQuery& q) {
    PeekResult out;
    out.headX = q.headX;
    out.headY = q.headY;
    if (q.work.w <= 1.f || q.work.h <= 1.f) return out;

    if (q.radiusX * 2.f >= q.work.w || q.radiusY * 2.f >= q.work.h) {
        out.headX = q.work.x + q.work.w * 0.5f;
        out.headY = q.work.y + q.work.h * 0.5f;
        return out;
    }

    // How far the head silhouette has pushed past each work-area edge; positive is outside.
    const float pL = (q.work.x + q.radiusX) - q.headX;
    const float pR = q.headX - (q.work.x + q.work.w - q.radiusX);
    const float pT = (q.work.y + q.radiusY) - q.headY;
    const float pB = q.headY - (q.work.y + q.work.h - q.radiusY);
    auto penOf = [&](int edge) {
        return edge == kEdgeLeft ? pL : edge == kEdgeRight ? pR : edge == kEdgeTop ? pT : pB;
    };

    // A parked cat stays put until the head is clearly dragged back inside, and it never
    // switches edges without being released first, so the pose cannot flicker at a corner.
    // The release distance is measured from the parked pose, not from the edge: the parked head
    // already sits kLedgeReach inside, so a test against the edge itself releases the peek on the
    // frame after it snaps (the paws would drop off the ledge immediately).
    auto parkedPen = [&](int e) {
        const float radius = (e == kEdgeLeft || e == kEdgeRight) ? q.radiusX : q.radiusY;
        return radius - kLedgeReach;
    };
    int edge = 0;
    if (q.latchedEdge != 0
        && penOf(q.latchedEdge) > parkedPen(q.latchedEdge) - kExitPx
        && edgeIsOuter(q, q.latchedEdge)) {
        edge = q.latchedEdge;
    } else {
        float best = -kEnterPx;
        for (int candidate : { kEdgeLeft, kEdgeRight, kEdgeTop, kEdgeBottom }) {
            const float pen = penOf(candidate);
            if (pen <= best || !edgeIsOuter(q, candidate)) continue;
            best = pen;
            edge = candidate;
        }
    }
    if (edge == 0) return out;

    // Every edge parks the head centre kLedgeReach inside it, which is exactly where the cat's own
    // paws rest: the mask boundary then trims them into fingers hooked over the ledge. Side edges
    // rotate the whole cat by a quarter turn so it hangs off the side the way it hangs off the top
    // instead of being sliced down the middle of the face.
    float headX = q.headX;
    float headY = q.headY;
    if (edge == kEdgeLeft) headX = q.work.x + kSnapInside;
    else if (edge == kEdgeRight) headX = q.work.x + q.work.w - kSnapInside;
    else if (edge == kEdgeTop) headY = q.work.y + kSnapInside;
    else headY = q.work.y + q.work.h - kSnapInside;

    out.headX = headX;
    out.headY = headY;
    out.edge = edge;
    // Ears point into the screen on every edge, so the cat always hangs off the ledge with its
    // eyes and paws hooked over it: upright on the bottom, upside down on the top, a quarter turn
    // on the sides.
    if (edge == kEdgeTop) out.hangDeg = 180.f;
    else if (edge == kEdgeLeft) out.hangDeg = 90.f;
    else if (edge == kEdgeRight) out.hangDeg = -90.f;
    else out.hangDeg = 0.f;
    out.peekTarget = 1.f;
    if (edge == kEdgeLeft) out.boundaryOffset = q.work.x - headX;
    else if (edge == kEdgeRight) out.boundaryOffset = (q.work.x + q.work.w) - headX;
    else if (edge == kEdgeTop) out.boundaryOffset = q.work.y - headY;
    else out.boundaryOffset = (q.work.y + q.work.h) - headY;
    return out;
}

// How far the cat props itself up out of the hole while peeking. Only the drawn cat rises: the
// window, the boundary and the desk props behind the edge stay put, so the paws can stay hooked
// on the ledge, the body never slides all the way out, and the desk never comes into view.
inline float revealLift(float reveal) {
    return clamp01(reveal) * kRevealTravel;
}

inline int pickMonitor(float x, float y, const Monitor* monitors, int count) {
    if (count <= 0) return -1;
    for (int i = 0; i < count; ++i) {
        if (containsPoint(monitors[i].full, x, y)) return i;
    }
    int best = 0;
    float bestD = 1.0e30f;
    for (int i = 0; i < count; ++i) {
        const ScreenRect& r = monitors[i].full;
        float cx = std::max(r.x, std::min(x, r.x + r.w));
        float cy = std::max(r.y, std::min(y, r.y + r.h));
        float d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

// Rotate the cursor offset into cat-local space, then apply horizontal flip.
// hangDeg 180 negates both axes; a horizontal-only flip would send pitch the wrong way.
inline void mapLook(float rawDx, float rawDy, float rotationDeg, float hangDeg, float flipSign,
                    float& outX, float& outY) {
    const float rad = -(rotationDeg + hangDeg) * 0.017453292519943295f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    outX = (rawDx * c - rawDy * s) * flipSign;
    outY = rawDx * s + rawDy * c;
}

// yDown: origin is the canvas top-left and screen Y grows downward (Windows, Linux).
// Otherwise originY is the canvas bottom and screen Y grows upward (macOS physics frame).
inline void canvasToScreen(float anchorX, float anchorY, bool flip, float rotationDeg,
                           float originX, float originY, float scale, bool yDown,
                           float& screenX, float& screenY) {
    float x = flip ? (360.f - anchorX) : anchorX;
    float y = anchorY;
    if (std::fabs(rotationDeg) > 0.05f) {
        const float rad = rotationDeg * 0.017453292519943295f;
        const float fit = 1.f - std::fabs(std::sin(rad)) * 0.14f;
        const float dx = x - 180.f;
        const float dy = y - 160.f;
        const float c = std::cos(rad);
        const float s = std::sin(rad);
        x = 180.f + (dx * c - dy * s) * fit;
        y = 160.f + (dx * s + dy * c) * fit;
    }
    const float safeScale = scale > 0.05f ? scale : 1.f;
    screenX = originX + x * safeScale;
    screenY = yDown ? (originY + y * safeScale) : (originY + (320.f - y) * safeScale);
}

// Head movement is in the same Y direction as the space passed to resolve (y-down).
// A y-up window origin moves the opposite way.
inline void originDelta(bool yDown, float headDx, float headDy, float& originDx, float& originDy) {
    originDx = headDx;
    originDy = yDown ? headDy : -headDy;
}

// Canvas pose shared by the window clamp and the draw clip.
// Classic ear tip: CatRenderer drawEar3D, standard build earTipY -20 and earLen 32,
// fold 0.06, so the tip is about -52 and the curve control another -2. Headphones
// (drawMusicHeadphones) reach x = 43*cheek+18 and y = -64 including the floating notes.
// Douni/Beagle desk hit ellipse is (248, 124, rx 76, ry 56). The lifted pose is
// drawVideo1DragCatInCanvas scale 0.330 with the startle-0 head at (400, 236)
// and ear tip 312px above that head in the 1000px drawing.
inline CanvasPose poseOf(const HeadSample& s) {
    CanvasPose p;
    const float lift = smooth01(s.scruff);
    if (s.douniLike) {
        const float loaf = smooth01(s.loaf);
        const float deskX = 248.f + (162.f - 248.f) * loaf;
        const float deskY = 124.f + (188.f - 124.f) * loaf;
        constexpr float kScale = 0.330f;
        const float dragX = 24.f + 400.f * kScale;
        const float dragY = (68.f - lift * 22.f) + 236.f * kScale;
        p.anchorX = deskX + (dragX - deskX) * lift;
        p.anchorY = deskY + (dragY - deskY) * lift;
        const float deskRx = 76.f + (92.f - 76.f) * loaf;
        const float dragRx = 292.f * kScale;
        p.clipRx = deskRx + (dragRx - deskRx) * lift;
        p.clipTop = 56.f;
        p.clipBottom = 56.f;
    } else {
        p.anchorX = s.seatX + s.bodyShiftX;
        p.anchorY = 126.f + s.headLift + s.headOffsetY - clamp01(s.scruff) * 22.f;
        const float hs = s.headScale > 0.2f ? s.headScale : 1.f;
        const float es = s.earSize > 0.2f ? s.earSize : 1.f;
        const float cf = s.cheek > 0.2f ? s.cheek : 1.f;
        const float earTop = 56.f * hs * es;
        const float phoneTop = s.headphones ? 64.f * hs : 0.f;
        p.clipTop = std::max(38.f * hs, std::max(earTop, phoneTop));
        p.clipBottom = (s.headphones ? 40.f : 34.f) * hs;
        const float hitRx = 44.f * hs * cf;
        const float earRx = 40.f * hs * es;
        const float phoneRx = s.headphones ? (43.f * cf + 18.f) * hs : 0.f;
        p.clipRx = std::max(hitRx, std::max(earRx, phoneRx));
    }
    return p;
}

// Everything the renderers need to show "paws on the edge, eyes peeking over it".
struct PeekMask {
    bool active = false;
    int edge = 0;
    /// Visible side of the boundary in canvas space: keep p where
    /// (p - line) . normal >= 0. It is the real work-area edge, so nothing outside the screen
    /// can ever be drawn.
    float lineX = 0, lineY = 0, nx = 0, ny = 0;
    bool useLine = false;
    /// Head ellipse in the content frame, rotated by rotationDeg around the anchor.
    float anchorX = 184, anchorY = 126;
    float offY = 0;
    float rx = 420, ry = 420;
    float rotationDeg = 0;
    bool useEllipse = false;
    /// Two front paws gripping the boundary. They sit outside the cheek ellipse, so the
    /// renderers add them as their own visible region (still clipped by the boundary line).
    float pawAlpha = 0;
    float pawX[2] = {0, 0}, pawY[2] = {0, 0};
    /// Where each arm leaves the hidden side of the ledge. Renderers draw one arm from here to
    /// the paw, so the hands on the edge are the cat's own arms rather than spare blobs.
    float armX[2] = {0, 0}, armY[2] = {0, 0};
    float pawR = kPawRadius;
};

// The body is gone before the head finishes sliding out, so pushing into the edge reads as
// "body in first, head last" and pulling away as "head out first, body last".
inline float maskPeekAmount(float peek) {
    return clamp01((peek - kMaskStart) / (kMaskEnd - kMaskStart));
}

// The head ellipse has to open back up as the cat slides out, or the body would stay clipped and
// the cat would look like a floating head with empty space behind it.
inline float maskEllipseMix(float peek, float reveal) {
    return maskPeekAmount(peek) * (1.f - clamp01(reveal) * kRevealOpen);
}

// boundaryCanvasOffset: signed distance from the head centre to the screen edge along the screen
// axis that crosses it (positive further along screen +x/+y), in the cat's canvas units
// (boundaryInCanvas). hangDeg is the stored hang (hangOnTopOfRotation). flip and rotationDeg are
// the user's mirror and rotation: the mask is built in the cat's own frame, the one the renderers
// and hit tests use, so on a mirrored or rotated cat the boundary still lands on the real edge.
// ellipseMix: 0 keeps the whole cat (no head ellipse), 1 clips to the head.
inline PeekMask peekMask(const CanvasPose& pose, int edge, float boundaryCanvasOffset,
                         float ellipseMix, float pawMix, float hangDeg, bool flip, float rotationDeg) {
    PeekMask m;
    if (edge == 0) return m;
    m.active = true;
    m.edge = edge;
    const float t = clamp01(ellipseMix);
    // Parked, the ellipse only covers the eye band: from just above the eyes down to the chin, with
    // the boundary then cutting everything below the ledge. Opening it (reveal) uncovers the whole
    // head so the cat can prop itself up.
    const float bandTop = pose.clipBottom * kEyeBandChinRatio;
    const float top = 420.f + (bandTop - 420.f) * t;
    const float bottom = 420.f + (pose.clipBottom - 420.f) * t;
    m.anchorX = pose.anchorX;
    m.anchorY = pose.anchorY;
    m.offY = (bottom - top) * 0.5f;
    // The parked band is only as wide as the eyes need, narrower than the head, so headphone cups
    // and big cheeks stay behind the edge with the rest of the head. The reveal opens it to the
    // full head width.
    const float bandRx = std::min(pose.clipRx, pose.clipBottom * 1.1f);
    m.rx = 420.f + (bandRx - 420.f) * t;
    // Never let the ellipse cut the visible band: it reaches from just above the eyes down past the
    // chin, and the boundary decides what is hidden.
    m.ry = std::max((top + bottom) * 0.5f, top);
    m.rotationDeg = catHangDeg(hangDeg, flip);
    m.useEllipse = m.rx < 419.f || m.ry < 419.f;

    // The screen axis that crosses the edge and the inward normal, carried into the cat's frame.
    const bool side = edge == kEdgeLeft || edge == kEdgeRight;
    const float axisSX = side ? 1.f : 0.f;
    const float axisSY = side ? 0.f : 1.f;
    const float inSign = (edge == kEdgeLeft || edge == kEdgeTop) ? 1.f : -1.f;
    float axisX = 0.f, axisY = 0.f;
    screenDirToCat(axisSX, axisSY, flip, rotationDeg, axisX, axisY);
    screenDirToCat(axisSX * inSign, axisSY * inSign, flip, rotationDeg, m.nx, m.ny);
    m.useLine = true;
    m.lineX = pose.anchorX + axisX * boundaryCanvasOffset;
    m.lineY = pose.anchorY + axisY * boundaryCanvasOffset;

    // Paws rest on the ledge: most of each paw is on the visible side and the boundary cuts
    // the last quarter, so they read as fingers hooked over the edge instead of floating blobs.
    // Two pixels onto the visible side, so the paw is cut by the edge and still hittable. They sit
    // either side of the face along the edge, paw 0 towards smaller x (or y on the sides).
    const float inward = 2.f;
    float tx = -m.ny;
    float ty = m.nx;
    if (tx + ty < 0.f) { tx = -tx; ty = -ty; }
    const float footX = m.lineX + m.nx * inward;
    const float footY = m.lineY + m.ny * inward;
    m.pawX[0] = footX - tx * kPawOffset;
    m.pawY[0] = footY - ty * kPawOffset;
    m.pawX[1] = footX + tx * kPawOffset;
    m.pawY[1] = footY + ty * kPawOffset;
    // The arms start where the shoulders actually are, next to the body below the head, so the
    // paws on the ledge read as this cat's own arms pushing itself up.
    m.armX[0] = pose.anchorX - kShoulderHalf;
    m.armX[1] = pose.anchorX + kShoulderHalf;
    m.armY[0] = m.armY[1] = pose.anchorY + kShoulderDrop;
    m.pawAlpha = clamp01(pawMix);
    return m;
}

// Maps a canvas point into the ellipse frame (the renderer rotates the content by
// `rotationDeg` around the anchor, so the ellipse turns with it).
inline void maskLocal(const PeekMask& m, float x, float y, float& u, float& v) {
    const float rad = -m.rotationDeg * kDegToRad;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    const float dx = x - m.anchorX;
    const float dy = y - m.anchorY;
    u = dx * c - dy * s;
    v = dx * s + dy * c;
}

// Paws are deliberately not merged into the ellipse: the boundary must cut them so they look
// like fingers hooked over the edge. They are still their own visible region, sitting outside the
// cheek silhouette, so what the renderer draws is exactly what can be clicked.
inline bool maskContains(const PeekMask& m, float x, float y) {
    if (!m.active) return true;
    if (m.useLine && ((x - m.lineX) * m.nx + (y - m.lineY) * m.ny) < 0.f) return false;
    if (!m.useEllipse) return true;
    float u = 0, v = 0;
    maskLocal(m, x, y, u, v);
    const float nx = (u) / m.rx;
    const float ny = (v - m.offY) / m.ry;
    if (nx * nx + ny * ny <= 1.f) return true;
    if (m.pawAlpha > 0.01f) {
        for (int i = 0; i < 2; ++i) {
            const float dx = x - m.pawX[i];
            const float dy = y - m.pawY[i];
            if (dx * dx + dy * dy <= m.pawR * m.pawR) return true;
        }
    }
    return false;
}

} // namespace edgepeek
