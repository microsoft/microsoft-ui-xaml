// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "HitTestPolygon.h"

//------------------------------------------------------------------------
//
//  Synopsis:
//      Sets a rect.
//
//------------------------------------------------------------------------
void HitTestPolygon::SetRect(_In_ const XRECTF& rect)
{
    m_rect = rect;
    UpdateStateFromRect();
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Sets an arbitrary polygon.
//
//------------------------------------------------------------------------
void HitTestPolygon::SetPoints(
    XUINT32 numPoints,
    _In_reads_(numPoints) const XPOINTF *pPoints)
{
    m_points.resize(numPoints);

    if (numPoints > 0)
    {
        memcpy(&m_points[0], pPoints, sizeof(XPOINTF) * numPoints);
    }

    const bool wasTransformed = UpdateStateFromPoints();
    ASSERT(wasTransformed); // We shouldn't be getting passed concave points
}

void HitTestPolygon::SetEmpty()
{
    m_points.clear();
    m_3DPoints.clear();
    m_isRect = false;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Copies this polygon to another polygon.
//
//------------------------------------------------------------------------
void HitTestPolygon::CopyTo(_In_ HitTestPolygon *pDest) const
{
    ASSERT(!m_is3D);

    if (IsEmpty())
    {
        pDest->SetEmpty();
    }
    else
    {
        pDest->SetPoints(static_cast<XUINT32>(m_points.size()), &m_points[0]);
    }
}

void HitTestPolygon::Ensure3DMode()
{
    if (!m_is3D)
    {
        m_3DPoints.reserve(m_points.size());
        for (const auto& point : m_points)
        {
            m_3DPoints.push_back({ point.x, point.y, 0, 1 });
        }

        m_is3D = true;
    }
}

bool HitTestPolygon::UpdateStateFromPoints()
{
    bool transformedTarget = true;

    if (m_is3D)
    {
        if (m_3DPoints.size() > 0)
        {
            EnsureCounterClockwiseWindingOrder(m_3DPoints);
            transformedTarget = !IsPolygonConcave(m_3DPoints);
        }

        m_isRect = false;
    }
    else
    {
        if (m_points.size() > 0)
        {
            EnsureCounterClockwiseWindingOrder(m_points);
            transformedTarget = !IsPolygonConcave(m_points);
        }

        m_isRect = FillRectFromPointsCCW(m_points, m_rect);
    }

    return transformedTarget;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Updates state after rect change.
//
//------------------------------------------------------------------------
void HitTestPolygon::UpdateStateFromRect()
{
    m_points.resize(4);

    FillPointsFromRectCCW(&m_points[0], m_rect);
    m_isRect = true;
    m_is3D = false;
}

void HitTestPolygon::Transform(const CMILMatrix& transform)
{
    if (!IsEmpty())
    {
        if (m_is3D)
        {
            transform.Transform3DPoints_PreserveW(m_3DPoints);
        }
        else
        {
            transform.Transform(m_points);
        }

        UpdateStateFromPoints();
    }
}

void HitTestPolygon::Transform(const CMILMatrix4x4& transform)
{
    if (!IsEmpty())
    {
        if (transform.Is2D())
        {
            Transform(transform.Get2DRepresentation());
        }
        else
        {
            Ensure3DMode();
            transform.Transform_PreserveW(m_3DPoints, m_3DPoints);
            UpdateStateFromPoints();
        }
    }
}

bool HitTestPolygon::TransformWorldToLocalWithInverse(const CMILMatrix4x4& worldTransform)
{
    // This method goes from a 2D polygon, through a 3D transform, and results in a 2D polygon.
    ASSERT(!m_is3D);

    bool wasTransformed = worldTransform.TransformWorldToLocalWithInverse(m_points, m_points);
    if (wasTransformed)
    {
        wasTransformed = UpdateStateFromPoints();
    }

    return wasTransformed;
}

// TODO: HitTest: pick one between WithInverse and WithInterpolation. We shouldn't need to call both.
// This doesn't rely on an invertible matrix.
bool HitTestPolygon::TransformWorldToLocalWithInterpolation(const CMILMatrix4x4& worldTransform)
{
    // This method goes from a 2D polygon, through a 3D transform, and results in a 2D polygon.
    ASSERT(!m_is3D);

    bool wasTransformed = worldTransform.TransformWorldToLocalWithInterpolation(m_points, m_points);
    if (wasTransformed)
    {
        wasTransformed = UpdateStateFromPoints();
    }

    return wasTransformed;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Returns whether or not this polygon intersects the given polygon.
//
//  Notes:
//      Assumes the input has CCW winding order.
//
//------------------------------------------------------------------------
_Check_return_ HRESULT HitTestPolygon::IntersectsPolygon(
    XUINT32 numPoints,
    _In_reads_(numPoints) const XPOINTF *pPoints,
    _Out_ bool *pIntersects) const
{
    ASSERT(!m_is3D);

    const gsl::span<const XPOINTF> pointsSpan(pPoints, numPoints);
    if (IsPolygonConcave(pointsSpan))
    {
        ASSERT(FALSE);
        IFC_RETURN(E_INVALIDARG);
    }

    *pIntersects = !IsEmpty() ? DoPolygonsIntersect(static_cast<XUINT32>(m_points.size()), &m_points[0], numPoints, pPoints) : FALSE;

    return S_OK;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Returns whether or not polygon intersects the given rect.
//
//------------------------------------------------------------------------
bool HitTestPolygon::IntersectsRect(_In_ const XRECTF& rect) const
{
    ASSERT(!m_is3D);

    bool intersects = false;

    if (m_isRect)
    {
        intersects = DoRectsIntersectInclusive(m_rect, rect);
    }
    else
    {
        XPOINTF rectPoints[4];
        FillPointsFromRectCCW(rectPoints, rect);

        IGNOREHR(IntersectsPolygon(4, rectPoints, &intersects));
    }

    return intersects;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Returns whether or not this polygon intersects the given rect.
//
//------------------------------------------------------------------------
bool HitTestPolygon::IntersectsRect(_In_ const XRECTF_RB& rectRB) const
{
    ASSERT(!m_is3D);

    return IntersectsRect(ToXRectF(rectRB));
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Clips to the given polygon.
//
//  Notes:
//      Assumes the input has CCW winding order.
//
//------------------------------------------------------------------------
_Check_return_ HRESULT HitTestPolygon::ClipToPolygon(
    XUINT32 numPoints,
    _In_reads_(numPoints) const XPOINTF *pPoints)
{
    ASSERT(!m_is3D);

    xvector<XPOINTF> resultPoints;
    XUINT32 numResultPoints;

    const gsl::span<const XPOINTF> pointsSpan(pPoints, numPoints);
    if (IsPolygonConcave(pointsSpan))
    {
        ASSERT(FALSE);
        IFC_RETURN(E_INVALIDARG);
    }

    numResultPoints = static_cast<XUINT32>(m_points.size() + numPoints);
    IFC_RETURN(resultPoints.resize(numResultPoints));

    IFC_RETURN(::ClipToPolygon(
        static_cast<XUINT32>(m_points.size()),
        &m_points[0],
        numPoints,
        pPoints,
        &numResultPoints,
        &resultPoints[0]));

    SetPoints(numResultPoints, &resultPoints[0]);

    return S_OK;
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Clips to the given rect.
//
//------------------------------------------------------------------------
_Check_return_ HRESULT HitTestPolygon::ClipToRect(const XRECTF& rect)
{
    XPOINTF rectPoints[4];

    if (m_isRect)
    {
        ASSERT(!m_is3D);

        if (IntersectRect(&m_rect, &rect))
        {
            UpdateStateFromRect();
        }
        else
        {
            SetEmpty();
        }
    }
    else
    {
        if (m_is3D)
        {
            // Clip the homogeneous 3D polygon against the 2D rect in the current element's local space
            // (where x/w in [rect.X, rect.X + rect.Width], y/w in [rect.Y, rect.Y + rect.Height], w > 0).
            if (m_3DPoints.empty())
            {
                return S_OK;
            }
            if (!(rect.Width > 0.0f) || !(rect.Height > 0.0f))
            {
                SetEmpty();
                return S_OK;
            }

            std::vector<XPOINTF4> current = m_3DPoints;
            std::vector<XPOINTF4> next;
            next.reserve(current.size() + 4);

            auto clipPlane = [&](auto&& eval)
            {
                next.clear();
                const size_t count = current.size();
                if (count < 3)
                {
                    current.clear();
                    return;
                }

                auto appendUnique = [&](const XPOINTF4& p)
                {
                    if (!next.empty())
                    {
                        const XPOINTF4& back = next.back();
                        if (fabsf(back.x - p.x) < 1e-5f && fabsf(back.y - p.y) < 1e-5f &&
                            fabsf(back.z - p.z) < 1e-5f && fabsf(back.w - p.w) < 1e-5f)
                        {
                            return;
                        }
                    }
                    next.push_back(p);
                };

                XPOINTF4 prev = current[count - 1];
                float prevDist = eval(prev);
                bool prevIn = prevDist >= 0.0f;

                for (size_t i = 0; i < count; ++i)
                {
                    const XPOINTF4& curr = current[i];
                    const float currDist = eval(curr);
                    const bool currIn = currDist >= 0.0f;

                    if (currIn != prevIn)
                    {
                        const float denom = prevDist - currDist;
                        const float t = (denom != 0.0f) ? (prevDist / denom) : 0.0f;
                        appendUnique({
                            prev.x + t * (curr.x - prev.x),
                            prev.y + t * (curr.y - prev.y),
                            prev.z + t * (curr.z - prev.z),
                            prev.w + t * (curr.w - prev.w)
                        });
                    }
                    if (currIn)
                    {
                        appendUnique(curr);
                    }

                    prev = curr;
                    prevDist = currDist;
                    prevIn = currIn;
                }

                if (next.size() > 1)
                {
                    const XPOINTF4& first = next.front();
                    const XPOINTF4& back = next.back();
                    if (fabsf(back.x - first.x) < 1e-5f && fabsf(back.y - first.y) < 1e-5f &&
                        fabsf(back.z - first.z) < 1e-5f && fabsf(back.w - first.w) < 1e-5f)
                    {
                        next.pop_back();
                    }
                }

                current.swap(next);
            };

            // Clip behind-camera vertices first so w > 0 holds for all 4 rect half-spaces.
            clipPlane([](const XPOINTF4& p) { return p.w - 1e-6f; });

            const float rectLeft = rect.X;
            const float rectRight = rect.X + rect.Width;
            const float rectTop = rect.Y;
            const float rectBottom = rect.Y + rect.Height;

            if (std::isfinite(rectLeft))
            {
                clipPlane([rectLeft](const XPOINTF4& p) { return p.x - rectLeft * p.w; });
            }
            if (std::isfinite(rectRight))
            {
                clipPlane([rectRight](const XPOINTF4& p) { return rectRight * p.w - p.x; });
            }
            if (std::isfinite(rectTop))
            {
                clipPlane([rectTop](const XPOINTF4& p) { return p.y - rectTop * p.w; });
            }
            if (std::isfinite(rectBottom))
            {
                clipPlane([rectBottom](const XPOINTF4& p) { return rectBottom * p.w - p.y; });
            }

            if (current.size() < 3)
            {
                SetEmpty();
            }
            else
            {
                const XRECTF_RB clippedBounds = BoundPoints_RB(current);
                if (!(clippedBounds.right > clippedBounds.left) || !(clippedBounds.bottom > clippedBounds.top))
                {
                    SetEmpty();
                }
                else
                {
                    m_3DPoints = std::move(current);
                    UpdateStateFromPoints();
                }
            }
        }
        else
        {
            FillPointsFromRectCCW(rectPoints, rect);
            IFC_RETURN(ClipToPolygon(4, rectPoints));
        }
    }

    return S_OK;
}

XRECTF_RB HitTestPolygon::GetPolygonBounds() const
{
    if (m_is3D)
    {
        return BoundPoints_RB(m_3DPoints);
    }
    else
    {
        return BoundPoints_RB(m_points);
    }
}
