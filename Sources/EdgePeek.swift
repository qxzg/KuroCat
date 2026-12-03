import CoreGraphics
import Foundation

/// Same formulas as `shared/EdgePeek.hpp`. The C++ test locks the numbers; keep the two copies together.
enum EdgePeek {
    static let edgeLeft = 1
    static let edgeRight = 2
    static let edgeTop = 4
    static let edgeBottom = 8
    static let neighborProbe: CGFloat = 4
    /// Body-first masking: the body is gone by maskEnd while the head keeps settling.
    static let maskStart: CGFloat = 0
    static let maskEnd: CGFloat = 0.30
    /// The head silhouette starts a peek this close to an outer edge; a parked cat releases once
    /// dragged this far back inside from the parked pose.
    static let enterPx: CGFloat = 10
    static let exitPx: CGFloat = 46
    /// Distance from the head centre to the screen edge while parked. The head only pokes in by
    /// the eye band: 8px inside puts the eye line just above the ledge, so the ears, chin and the
    /// whole body stay behind the screen edge. The paws are drawn onto the ledge itself
    /// (pawOffset), so the parking distance no longer has to reach the cat's resting paws.
    static let ledgeReach: CGFloat = 8
    static let snapInside: CGFloat = ledgeReach
    /// How far above the head centre the visible band reaches while parked: just over the eyes, so
    /// the cat reads as "eyes and paws hooked over the edge" instead of a floating head. Scales
    /// with the chin so bigger heads and headphone builds keep their eyes inside the band.
    static let eyeBandChinRatio: CGFloat = 0.6
    /// How far the cat props itself up out of the hole when the mouse comes close. Content lift
    /// only: the desk props stay behind the edge, the paws stay hooked and the body can never
    /// slide all the way out. At full reveal the band reaches the whole head plus a slice of chest.
    static let revealTravel: CGFloat = 46
    /// The head ellipse only opens this much on reveal, so the chest peeks out but the rest of the
    /// body stays behind the edge.
    static let revealOpen: CGFloat = 0.62
    /// Where the front legs leave the body, relative to the head centre. Matches the shoulder line
    /// the renderer uses, so the ledge arms visibly belong to the cat.
    static let shoulderHalf: CGFloat = 30
    static let shoulderDrop: CGFloat = 32
    static let revealNear: CGFloat = 26
    static let revealFar: CGFloat = 120
    /// Two front paws grip the edge either side of the face. They have to clear the chest
    /// silhouette (about 44px at the ledge) or they vanish into it.
    static let pawOffset: CGFloat = 46
    static let pawRadius: CGFloat = 8

    struct ScreenRect {
        var x: CGFloat = 0
        var y: CGFloat = 0
        var w: CGFloat = 0
        var h: CGFloat = 0
    }

    struct Monitor {
        var full = ScreenRect()
        var work = ScreenRect()
    }

    struct PeekQuery {
        var headX: CGFloat = 0
        var headY: CGFloat = 0
        /// Axis-specific head half extents: horizontal edges clamp by radiusX, vertical by radiusY,
        /// so the visible head actually touches the work-area edge instead of floating inside.
        var radiusX: CGFloat = 0
        var radiusY: CGFloat = 0
        var work = ScreenRect()
        var full = ScreenRect()
        var others: [ScreenRect] = []
        /// Edge the window is parked on, 0 when it is not peeking.
        var latchedEdge = 0
    }

    struct PeekResult {
        var headX: CGFloat = 0
        var headY: CGFloat = 0
        var edge = 0
        var hangDeg: CGFloat = 0
        var peekTarget: CGFloat = 0
        /// Signed screen distance from the final head centre to the work-area edge.
        var boundaryOffset: CGFloat = 0
    }

    struct HeadSample {
        var douniLike = false
        var scruff: CGFloat = 0
        var loaf: CGFloat = 0
        var headScale: CGFloat = 1
        var cheek: CGFloat = 1
        var earSize: CGFloat = 1
        var headphones = false
        var seatX: CGFloat = 184
        var bodyShiftX: CGFloat = 0
        var headOffsetY: CGFloat = 0
        var headLift: CGFloat = 0
    }

    struct CanvasPose {
        var anchorX: CGFloat = 184
        var anchorY: CGFloat = 126
        var clipRx: CGFloat = 44      // cheek / ear / headphone half width
        var clipTop: CGFloat = 56     // ear tips or headphone band above the head centre
        var clipBottom: CGFloat = 34  // chin below the head centre; keeps paws and chest out
    }

    private static func clamp01(_ v: CGFloat) -> CGFloat { max(0, min(1, v)) }

    private static func smooth01(_ v: CGFloat) -> CGFloat {
        let s = clamp01(v)
        return s * s * (3 - 2 * s)
    }

    private static func containsPoint(_ r: ScreenRect, _ x: CGFloat, _ y: CGFloat) -> Bool {
        r.w > 0 && r.h > 0 && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h
    }

    private static func pointInAny(_ rects: [ScreenRect], _ x: CGFloat, _ y: CGFloat) -> Bool {
        rects.contains { containsPoint($0, x, y) }
    }

    private static func edgeIsOuter(_ q: PeekQuery, _ edge: Int) -> Bool {
        var x = q.headX
        var y = q.headY
        if edge == edgeLeft { x = q.full.x - neighborProbe }
        else if edge == edgeRight { x = q.full.x + q.full.w + neighborProbe }
        else if edge == edgeTop { y = q.full.y - neighborProbe }
        else { y = q.full.y + q.full.h + neighborProbe }
        return !pointInAny(q.others, x, y)
    }

    static func resolve(_ q: PeekQuery) -> PeekResult {
        var out = PeekResult(headX: q.headX, headY: q.headY, edge: 0, hangDeg: 0, peekTarget: 0)
        if q.work.w <= 1 || q.work.h <= 1 { return out }
        if q.radiusX * 2 >= q.work.w || q.radiusY * 2 >= q.work.h {
            out.headX = q.work.x + q.work.w * 0.5
            out.headY = q.work.y + q.work.h * 0.5
            return out
        }
        // How far the head silhouette has pushed past each work-area edge; positive is outside.
        let pL = (q.work.x + q.radiusX) - q.headX
        let pR = q.headX - (q.work.x + q.work.w - q.radiusX)
        let pT = (q.work.y + q.radiusY) - q.headY
        let pB = q.headY - (q.work.y + q.work.h - q.radiusY)
        func penOf(_ edge: Int) -> CGFloat {
            edge == edgeLeft ? pL : edge == edgeRight ? pR : edge == edgeTop ? pT : pB
        }
        // A parked cat stays put until the head is clearly dragged back inside, and it never
        // switches edges without being released first, so the pose cannot flicker at a corner.
        // The release distance is measured from the parked pose, not from the edge: the parked
        // head already sits ledgeReach inside, so a test against the edge itself would release the
        // peek on the frame after it snaps.
        func parkedPen(_ edge: Int) -> CGFloat {
            let radius = (edge == edgeLeft || edge == edgeRight) ? q.radiusX : q.radiusY
            return radius - ledgeReach
        }
        var edge = 0
        if q.latchedEdge != 0, penOf(q.latchedEdge) > parkedPen(q.latchedEdge) - exitPx,
           edgeIsOuter(q, q.latchedEdge) {
            edge = q.latchedEdge
        } else {
            var best = -enterPx
            for candidate in [edgeLeft, edgeRight, edgeTop, edgeBottom] {
                let p = penOf(candidate)
                if p <= best || !edgeIsOuter(q, candidate) { continue }
                best = p
                edge = candidate
            }
        }
        if edge == 0 { return out }
        var headX = q.headX
        var headY = q.headY
        // Every edge parks the head centre kLedgeReach inside, so the cat's own paws land exactly on
        // the ledge. Side edges rotate the whole cat a quarter turn so it hangs off the side the way
        // it hangs off the top, instead of being sliced down the middle of the face.
        if edge == edgeLeft { headX = q.work.x + snapInside }
        else if edge == edgeRight { headX = q.work.x + q.work.w - snapInside }
        else if edge == edgeTop { headY = q.work.y + snapInside }
        else { headY = q.work.y + q.work.h - snapInside }
        out.headX = headX
        out.headY = headY
        out.edge = edge
        // Ears point into the screen on every edge, so the cat always hangs off the ledge with its
        // eyes and paws hooked over it.
        if edge == edgeTop { out.hangDeg = 180 }
        else if edge == edgeLeft { out.hangDeg = 90 }
        else if edge == edgeRight { out.hangDeg = -90 }
        else { out.hangDeg = 0 }
        out.peekTarget = 1
        if edge == edgeLeft { out.boundaryOffset = q.work.x - headX }
        else if edge == edgeRight { out.boundaryOffset = (q.work.x + q.work.w) - headX }
        else if edge == edgeTop { out.boundaryOffset = q.work.y - headY }
        else { out.boundaryOffset = (q.work.y + q.work.h) - headY }
        return out
    }

    /// How far the cat props itself up out of the hole while peeking. Only the drawn cat rises: the
    /// window, the boundary and the desk props behind the edge stay put, so the paws can stay hooked
    /// on the ledge, the body never slides all the way out, and the desk never comes into view.
    static func revealLift(_ reveal: CGFloat) -> CGFloat {
        clamp01(reveal) * revealTravel
    }

    static func pickMonitor(_ x: CGFloat, _ y: CGFloat, _ monitors: [Monitor]) -> Int {
        if monitors.isEmpty { return -1 }
        for (i, mon) in monitors.enumerated() where containsPoint(mon.full, x, y) { return i }
        var best = 0
        var bestD = CGFloat.greatestFiniteMagnitude
        for (i, mon) in monitors.enumerated() {
            let r = mon.full
            let cx = max(r.x, min(x, r.x + r.w))
            let cy = max(r.y, min(y, r.y + r.h))
            let d = (cx - x) * (cx - x) + (cy - y) * (cy - y)
            if d < bestD { bestD = d; best = i }
        }
        return best
    }

    /// hangDeg 180 negates both axes. Callers must not flip X again.
    static func mapLook(rawDx: CGFloat, rawDy: CGFloat, rotationDeg: CGFloat, hangDeg: CGFloat, flipSign: CGFloat) -> (CGFloat, CGFloat) {
        let rad = -(rotationDeg + hangDeg) * 0.017453292519943295
        let c = cos(rad)
        let s = sin(rad)
        return ((rawDx * c - rawDy * s) * flipSign, rawDx * s + rawDy * c)
    }

    static func canvasToScreen(anchorX: CGFloat, anchorY: CGFloat, flip: Bool, rotationDeg: CGFloat,
                               originX: CGFloat, originY: CGFloat, scale: CGFloat, yDown: Bool) -> CGPoint {
        var x = flip ? (360 - anchorX) : anchorX
        var y = anchorY
        if abs(rotationDeg) > 0.05 {
            let rad = rotationDeg * 0.017453292519943295
            let fit = 1 - abs(sin(rad)) * 0.14
            let dx = x - 180
            let dy = y - 160
            let c = cos(rad)
            let s = sin(rad)
            x = 180 + (dx * c - dy * s) * fit
            y = 160 + (dx * s + dy * c) * fit
        }
        let safeScale = scale > 0.05 ? scale : 1
        let screenX = originX + x * safeScale
        let screenY = yDown ? (originY + y * safeScale) : (originY + (320 - y) * safeScale)
        return CGPoint(x: screenX, y: screenY)
    }

    // resolve() answers in screen space, but the renderer draws the hang and the mask in the cat's
    // own frame: inside the user's rotation (scaled by the same fit factor canvasToScreen uses) and
    // inside the horizontal mirror. These carry a result across, so a mirrored or rotated cat still
    // hangs off the edge it was dragged to, with its ears pointing into the screen.
    static func rotationFit(_ rotationDeg: CGFloat) -> CGFloat {
        if abs(rotationDeg) <= 0.05 { return 1 }
        return 1 - abs(sin(rotationDeg * 0.017453292519943295)) * 0.14
    }

    static func wrapDeg(_ deg: CGFloat) -> CGFloat {
        var d = deg
        while d > 180 { d -= 360 }
        while d <= -180 { d += 360 }
        return d
    }

    /// The hang the physics stores: the turn on top of the user's rotation that leaves the cat
    /// hanging off the edge the same way whatever that rotation is. mapLook adds it back.
    static func hangOnTopOfRotation(_ screenHangDeg: CGFloat, edge: Int, rotationDeg: CGFloat) -> CGFloat {
        edge == 0 ? 0 : wrapDeg(screenHangDeg - rotationDeg)
    }

    /// The screen distance to the boundary in the cat's own canvas units.
    static func boundaryInCanvas(_ screenOffset: CGFloat, scale: CGFloat, rotationDeg: CGFloat) -> CGFloat {
        screenOffset / (max(0.05, scale) * rotationFit(rotationDeg))
    }

    /// The stored hang as the renderer applies it, inside the mirror: a mirrored turn runs the
    /// other way.
    static func catHangDeg(_ hangDeg: CGFloat, flip: Bool) -> CGFloat {
        flip ? -hangDeg : hangDeg
    }

    /// A screen-space direction expressed in the cat's own frame (undo the rotation, then the mirror).
    static func screenDirToCat(_ x: CGFloat, _ y: CGFloat, flip: Bool, rotationDeg: CGFloat) -> (CGFloat, CGFloat) {
        let rad = -rotationDeg * 0.017453292519943295
        let c = cos(rad)
        let s = sin(rad)
        let outX = x * c - y * s
        let outY = x * s + y * c
        return (flip ? -outX : outX, outY)
    }

    static func originDelta(yDown: Bool, headDx: CGFloat, headDy: CGFloat) -> CGPoint {
        CGPoint(x: headDx, y: yDown ? headDy : -headDy)
    }

    static func poseOf(_ s: HeadSample) -> CanvasPose {
        var p = CanvasPose()
        let lift = smooth01(s.scruff)
        if s.douniLike {
            let loaf = smooth01(s.loaf)
            let deskX = 248 + (162 - 248) * loaf
            let deskY = 124 + (188 - 124) * loaf
            let kScale: CGFloat = 0.330
            let dragX = 24 + 400 * kScale
            let dragY = (68 - lift * 22) + 236 * kScale
            p.anchorX = deskX + (dragX - deskX) * lift
            p.anchorY = deskY + (dragY - deskY) * lift
            let deskRx = 76 + (92 - 76) * loaf
            let dragRx = 292 * kScale
            p.clipRx = deskRx + (dragRx - deskRx) * lift
            p.clipTop = 56
            p.clipBottom = 56
        } else {
            p.anchorX = s.seatX + s.bodyShiftX
            p.anchorY = 126 + s.headLift + s.headOffsetY - clamp01(s.scruff) * 22
            let hs = s.headScale > 0.2 ? s.headScale : 1
            let es = s.earSize > 0.2 ? s.earSize : 1
            let cf = s.cheek > 0.2 ? s.cheek : 1
            let earTop = 56 * hs * es
            let phoneTop = s.headphones ? 64 * hs : 0
            p.clipTop = max(38 * hs, max(earTop, phoneTop))
            p.clipBottom = (s.headphones ? 40 : 34) * hs
            let hitRx = 44 * hs * cf
            let earRx = 40 * hs * es
            let phoneRx = s.headphones ? (43 * cf + 18) * hs : 0
            p.clipRx = max(hitRx, max(earRx, phoneRx))
        }
        return p
    }

    /// Head-shaped mask: eases from the whole canvas (peek 0) to an ellipse that reaches the ear
    /// tips above, the chin below and the cheeks sideways. Defined in cat-local space, so it turns
    /// with the upside-down pose on the top edge.
    static func maskPeekAmount(_ peek: CGFloat) -> CGFloat {
        clamp01((peek - maskStart) / (maskEnd - maskStart))
    }

    /// The head ellipse opens back up as the cat slides out, so the body reappears with it.
    static func maskEllipseMix(_ peek: CGFloat, _ reveal: CGFloat) -> CGFloat {
        maskPeekAmount(peek) * (1 - clamp01(reveal) * revealOpen)
    }

    /// Everything the renderer needs to show "paws on the edge, eyes peeking over it".
    struct PeekMask {
        var active = false
        var edge = 0
        /// Visible side of the boundary in canvas space: keep p where (p - line) . normal >= 0.
        var lineX: CGFloat = 0
        var lineY: CGFloat = 0
        var nx: CGFloat = 0
        var ny: CGFloat = 0
        var useLine = false
        var anchorX: CGFloat = 184
        var anchorY: CGFloat = 126
        var offY: CGFloat = 0
        var rx: CGFloat = 420
        var ry: CGFloat = 420
        var rotationDeg: CGFloat = 0
        var useEllipse = false
        var pawAlpha: CGFloat = 0
        var pawX: (CGFloat, CGFloat) = (0, 0)
        var pawY: (CGFloat, CGFloat) = (0, 0)
        /// Where each arm leaves the hidden side of the ledge. Renderers draw one arm from here to
        /// the paw, so the hands on the edge are the cat's own arms rather than spare blobs.
        var armX: (CGFloat, CGFloat) = (0, 0)
        var armY: (CGFloat, CGFloat) = (0, 0)
        var pawR: CGFloat = pawRadius
    }

    /// boundaryOffset: signed distance from the head centre to the screen edge along the screen
    /// axis that crosses it, in the cat's canvas units (boundaryInCanvas). hangDeg is the stored hang
    /// (hangOnTopOfRotation). flip and rotationDeg are the user's mirror and rotation: the mask is
    /// built in the cat's own frame, the one the renderer and hit tests use.
    /// ellipseMix 0 keeps the whole cat, 1 clips to the head. Paws are their own visible region
    /// in the renderers but are always clipped by the boundary, so they read as hooked over it.
    static func peekMask(_ pose: CanvasPose, _ edge: Int, _ boundaryOffset: CGFloat,
                         _ ellipseMix: CGFloat, _ pawMix: CGFloat, _ hangDeg: CGFloat,
                         flip: Bool, rotationDeg: CGFloat) -> PeekMask {
        var m = PeekMask()
        if edge == 0 { return m }
        m.active = true
        m.edge = edge
        let t = clamp01(ellipseMix)
        // Parked, the ellipse only covers the eye band: from just above the eyes down to the chin,
        // with the boundary then cutting everything below the ledge. Opening it (reveal) uncovers
        // the whole head so the cat can prop itself up.
        let bandTop = pose.clipBottom * eyeBandChinRatio
        let top = 420 + (bandTop - 420) * t
        let bottom = 420 + (pose.clipBottom - 420) * t
        m.anchorX = pose.anchorX
        m.anchorY = pose.anchorY
        m.offY = (bottom - top) * 0.5
        // The parked band is only as wide as the eyes need, narrower than the head, so headphone
        // cups and big cheeks stay behind the edge with the rest of the head. The reveal opens it
        // to the full head width.
        let bandRx = min(pose.clipRx, pose.clipBottom * 1.1)
        m.rx = 420 + (bandRx - 420) * t
        m.ry = max((top + bottom) * 0.5, top)
        m.rotationDeg = catHangDeg(hangDeg, flip: flip)
        m.useEllipse = m.rx < 419 || m.ry < 419
        // The screen axis that crosses the edge and the inward normal, carried into the cat's frame.
        let sideEdge = edge == edgeLeft || edge == edgeRight
        let axisSX: CGFloat = sideEdge ? 1 : 0
        let axisSY: CGFloat = sideEdge ? 0 : 1
        let inSign: CGFloat = (edge == edgeLeft || edge == edgeTop) ? 1 : -1
        let axis = screenDirToCat(axisSX, axisSY, flip: flip, rotationDeg: rotationDeg)
        let normal = screenDirToCat(axisSX * inSign, axisSY * inSign, flip: flip, rotationDeg: rotationDeg)
        m.nx = normal.0
        m.ny = normal.1
        m.useLine = true
        m.lineX = pose.anchorX + axis.0 * boundaryOffset
        m.lineY = pose.anchorY + axis.1 * boundaryOffset
        // Paws rest on the ledge: most of each paw is on the visible side and the boundary cuts the
        // last quarter, so they read as fingers hooked over the edge instead of floating blobs.
        // They sit either side of the face along the edge, paw 0 towards smaller x (or y on the sides).
        let inward: CGFloat = 2
        var tx = -m.ny
        var ty = m.nx
        if tx + ty < 0 {
            tx = -tx
            ty = -ty
        }
        let footX = m.lineX + m.nx * inward
        let footY = m.lineY + m.ny * inward
        m.pawX = (footX - tx * pawOffset, footX + tx * pawOffset)
        m.pawY = (footY - ty * pawOffset, footY + ty * pawOffset)
        // The arms start where the shoulders actually are, next to the body below the head, so the
        // paws on the ledge read as this cat's own arms pushing itself up.
        m.armX = (pose.anchorX - shoulderHalf, pose.anchorX + shoulderHalf)
        m.armY = (pose.anchorY + shoulderDrop, pose.anchorY + shoulderDrop)
        m.pawAlpha = clamp01(pawMix)
        return m
    }

    static func maskContains(_ m: PeekMask, _ x: CGFloat, _ y: CGFloat) -> Bool {
        if !m.active { return true }
        if m.useLine, (x - m.lineX) * m.nx + (y - m.lineY) * m.ny < 0 { return false }
        if m.useEllipse {
            let rad = -m.rotationDeg * .pi / 180
            let dx = x - m.anchorX
            let dy = y - m.anchorY
            let u = dx * cos(rad) - dy * sin(rad)
            let v = dx * sin(rad) + dy * cos(rad)
            let nx = u / m.rx
            let ny = (v - m.offY) / m.ry
            if nx * nx + ny * ny <= 1 { return true }
            // Paws are their own visible region outside the cheek ellipse, so what the renderer
            // draws is exactly what can be clicked.
            if m.pawAlpha > 0.01 {
                for i in 0..<2 {
                    let px = i == 0 ? m.pawX.0 : m.pawX.1
                    let py = i == 0 ? m.pawY.0 : m.pawY.1
                    if hypot(x - px, y - py) <= m.pawR { return true }
                }
            }
            return false
        }
        return true
    }

}
