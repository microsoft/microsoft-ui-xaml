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

void HitTestPolygon::FlattenTo2D()
{
    if (!m_is3D)
    {
        return;
    }

    if (m_3DPoints.empty())
    {
        SetEmpty();
        m_is3D = false;
        return;
    }

    // Clip homogeneous vertices to w >= minW before dividing by w so vertices behind
    // the camera do not invert projected coordinates.
    constexpr float minW = 1e-6f;
    std::vector<XPOINTF4> clipped;
    clipped.reserve(m_3DPoints.size() + 2);

    const size_t count = m_3DPoints.size();
    XPOINTF4 prev = m_3DPoints[count - 1];
    float prevDist = prev.w - minW;
    bool prevIn = prevDist >= 0.0f;

    for (size_t i = 0; i < count; ++i)
    {
        const XPOINTF4& curr = m_3DPoints[i];
        const float currDist = curr.w - minW;
        const bool currIn = currDist >= 0.0f;

        if (currIn != prevIn)
        {
            const float denom = prevDist - currDist;
            const float t = (denom != 0.0f) ? (prevDist / denom) : 0.0f;
            const float interpW = prev.w + t * (curr.w - prev.w);
            clipped.push_back({
                prev.x + t * (curr.x - prev.x),
                prev.y + t * (curr.y - prev.y),
                prev.z + t * (curr.z - prev.z),
                (interpW > minW) ? interpW : minW
            });
        }
        if (currIn)
        {
            clipped.push_back(curr);
        }

        prev = curr;
        prevDist = currDist;
        prevIn = currIn;
    }

    if (clipped.size() < 3)
    {
        SetEmpty();
        m_is3D = false;
        return;
    }

    std::vector<XPOINTF> projected;
    projected.reserve(clipped.size());
    for (const auto& pt : clipped)
    {
        const float px = pt.x / pt.w;
        const float py = pt.y / pt.w;
        if (!std::isfinite(px) || !std::isfinite(py))
        {
            SetEmpty();
            m_is3D = false;
            return;
        }
        if (!projected.empty())
        {
            const XPOINTF& back = projected.back();
            if (fabsf(back.x - px) < 1e-5f && fabsf(back.y - py) < 1e-5f)
            {
                continue;
            }
        }
        projected.push_back({ px, py });
    }

    if (projected.size() > 1)
    {
        const XPOINTF& first = projected.front();
        const XPOINTF& back = projected.back();
        if (fabsf(back.x - first.x) < 1e-5f && fabsf(back.y - first.y) < 1e-5f)
        {
            projected.pop_back();
        }
    }

    if (projected.size() < 3)
    {
        SetEmpty();
        m_is3D = false;
        return;
    }

    // Collinear/edge-on projected polygons have zero area and must not be inflated to an axis-aligned rect.
    double doubleSignedArea = 0.0;
    for (size_t i = 0; i < projected.size(); ++i)
    {
        const XPOINTF& a = projected[i];
        const XPOINTF& b = projected[(i + 1) % projected.size()];
        doubleSignedArea += static_cast<double>(a.x) * static_cast<double>(b.y) - static_cast<double>(b.x) * static_cast<double>(a.y);
    }
    if (fabs(doubleSignedArea) <= 1e-5)
    {
        SetEmpty();
        m_is3D = false;
        return;
    }

    EnsureCounterClockwiseWindingOrder(projected);
    if (IsPolygonConcave(projected))
    {
        const XRECTF_RB bounds = BoundPoints_RB(projected);
        m_3DPoints.clear();
        SetRect(ToXRectF(bounds));
        return;
    }

    m_3DPoints.clear();
    m_is3D = false;
    SetPoints(static_cast<XUINT32>(projected.size()), projected.data());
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
            // 3D clips are deferred and applied in world space by CUIElement::TransformToWorldSpace.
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
