// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "GridSharedSize.h"
#include "LayoutManager.h"
#include "VisualTree.h"

namespace
{
    constexpr float c_sharedSizeEpsilon = 1.0e-5f;

    bool AreSizesClose(float a, float b)
    {
        return a == b || std::abs(a - b) <= c_sharedSizeEpsilon;
    }

    // Returns true when a shared definition's owning Grid cannot be measured in the current
    // layout pass (detached, inactive, collapsed, or inside a collapsed ancestor), so it
    // must not block convergence of visible members.
    bool IsMemberLayoutSuspended(_In_ const CDefinitionBase* member)
    {
        CDependencyObject* parent = member->GetParentInternal(false);
        if (!parent || !parent->OfTypeByIndex<KnownTypeIndex::Grid>())
        {
            return true;
        }

        auto* grid = static_cast<CGrid*>(parent);
        if (!grid->IsActive() || grid->GetIsLayoutSuspended())
        {
            return true;
        }

        for (CDependencyObject* ancestor = grid->GetParentInternal(false);
             ancestor != nullptr;
             ancestor = ancestor->GetParentInternal(false))
        {
            if (auto* uiAncestor = do_pointer_cast<CUIElement>(ancestor))
            {
                if (uiAncestor->GetIsLayoutSuspended())
                {
                    return true;
                }
            }
        }

        return false;
    }
}

bool IsValidSharedSizeGroupName(_In_ const xstring_ptr_view& name)
{
    // In WinRT, null and empty strings are identical (empty HSTRING), so empty clears the group.
    if (name.IsNullOrEmpty())
    {
        return true;
    }

    const WCHAR* buffer = name.GetBuffer();
    const XUINT32 length = name.GetCount();
    for (XUINT32 i = 0; i < length; ++i)
    {
        const WCHAR ch = buffer[i];
        const bool isDigit = (iswdigit(ch) != 0);
        if ((i == 0 && isDigit) || !(isDigit || iswalpha(ch) != 0 || ch == L'_'))
        {
            return false;
        }
    }

    return true;
}

std::shared_ptr<GridSharedSizeScope> CCoreServices::EnsureSharedSizeScope(_In_ CUIElement* scopeElement)
{
    auto& scope = m_sharedSizeScopes[scopeElement];
    if (!scope)
    {
        scope = std::make_shared<GridSharedSizeScope>();
    }
    return scope;
}

std::shared_ptr<GridSharedSizeScope> CCoreServices::GetSharedSizeScope(_In_ CUIElement* scopeElement) const
{
    auto it = m_sharedSizeScopes.find(scopeElement);
    return it != m_sharedSizeScopes.end() ? it->second : nullptr;
}

void CCoreServices::RemoveSharedSizeScope(_In_ CUIElement* scopeElement)
{
    if (!m_sharedSizeScopes.empty())
    {
        m_sharedSizeScopes.erase(scopeElement);
    }
}

std::shared_ptr<GridSharedSizeState> GridSharedSizeScope::EnsureSharedState(_In_ const std::wstring& groupId)
{
    auto& state = m_registry[groupId];
    if (!state)
    {
        state = std::make_shared<GridSharedSizeState>(shared_from_this(), groupId);
    }
    return state;
}

void GridSharedSizeScope::Remove(_In_ const std::wstring& groupId)
{
    m_registry.erase(groupId);
}

GridSharedSizeState::GridSharedSizeState(
    _In_ const std::shared_ptr<GridSharedSizeScope>& scope,
    _In_ std::wstring groupId)
    : m_scope(scope)
    , m_groupId(std::move(groupId))
{
}

void GridSharedSizeState::AddMember(_In_ CDefinitionBase* member)
{
    if (std::find(m_registry.begin(), m_registry.end(), member) == m_registry.end())
    {
        m_registry.push_back(member);
        Invalidate();
    }
}

void GridSharedSizeState::RemoveMember(_In_ CDefinitionBase* member)
{
    Invalidate();
    auto it = std::find(m_registry.begin(), m_registry.end(), member);
    if (it != m_registry.end())
    {
        m_registry.erase(it);
    }

    if (m_registry.empty())
    {
        if (auto scope = m_scope.lock())
        {
            scope->Remove(m_groupId);
        }
    }
}

void GridSharedSizeState::Invalidate()
{
    m_userSizeValid = false;

    if (m_broadcastInvalidation)
    {
        for (CDefinitionBase* member : m_registry)
        {
            CDependencyObject* parent = member->GetParentInternal(false);
            if (parent && parent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                auto grid = static_cast<CGrid*>(parent);
                grid->InvalidateDefinitions();
                grid->InvalidateMeasure();
            }
        }
        m_broadcastInvalidation = false;
    }
}

void GridSharedSizeState::EnsureDeferredValidation(_In_opt_ CLayoutManager* layoutManager)
{
    if (!m_deferredValidationRegistered && layoutManager != nullptr)
    {
        m_deferredValidationRegistered = true;
        layoutManager->RegisterSharedSizeStateForValidation(shared_from_this());
    }
}

float GridSharedSizeState::GetMinSize()
{
    if (!m_userSizeValid)
    {
        EnsureUserSizeValid();
    }
    return m_minSize;
}

const XGRIDLENGTH& GridSharedSizeState::GetUserSize()
{
    if (!m_userSizeValid)
    {
        EnsureUserSizeValid();
    }
    return m_userSize;
}

uint64_t GridSharedSizeState::GetUserSizeVersion()
{
    if (!m_userSizeValid)
    {
        EnsureUserSizeValid();
    }
    return m_userSizeVersion;
}

void GridSharedSizeState::EnsureUserSizeValid()
{
    XGRIDLENGTH newUserSize = { DirectUI::GridUnitType::Auto, {}, 1.0f };

    for (CDefinitionBase* member : m_registry)
    {
        const XGRIDLENGTH& current = member->GetUserSize();
        if (static_cast<DirectUI::GridUnitType>(current.type) == DirectUI::GridUnitType::Pixel)
        {
            if (static_cast<DirectUI::GridUnitType>(newUserSize.type) == DirectUI::GridUnitType::Auto)
            {
                newUserSize = current;
            }
            else if (newUserSize.value < current.value)
            {
                newUserSize = current;
            }
        }
    }

    if (m_userSizeVersion == 0
        || newUserSize.type != m_userSize.type
        || !AreSizesClose(newUserSize.value, m_userSize.value))
    {
        ++m_userSizeVersion;
    }

    m_userSize = newUserSize;
    m_minSize = (static_cast<DirectUI::GridUnitType>(m_userSize.type) == DirectUI::GridUnitType::Pixel)
        ? m_userSize.value
        : 0.0f;
    m_userSizeValid = true;
}

void GridSharedSizeState::OnLayoutUpdated()
{
    m_deferredValidationRegistered = false;

    const uint64_t currentUserSizeVersion = GetUserSizeVersion();

    // If any layout-active member was measured under an older group UserSize (for example, an Auto grid
    // measured before a Pixel member joined the same group during the same layout pass),
    // remeasure the stale members before converging on sharedMinSize so stale unconstrained
    // measurements cannot leak into m_minSize. Skip layout-suspended (e.g., Collapsed) members
    // so they cannot block convergence of visible Grids.
    bool hasStaleMembers = false;
    for (CDefinitionBase* member : m_registry)
    {
        if (IsMemberLayoutSuspended(member))
        {
            continue;
        }

        if (member->GetMeasuredUserSizeVersion() != currentUserSizeVersion)
        {
            hasStaleMembers = true;
            CDependencyObject* parent = member->GetParentInternal(false);
            if (parent && parent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                static_cast<CGrid*>(parent)->InvalidateMeasure();
            }
        }
    }

    if (hasStaleMembers)
    {
        m_broadcastInvalidation = true;
        return;
    }

    float sharedMinSize = 0.0f;
    for (CDefinitionBase* member : m_registry)
    {
        if (member->GetMeasuredUserSizeVersion() == currentUserSizeVersion)
        {
            sharedMinSize = std::max(sharedMinSize, member->GetRawEffectiveMinSize());
        }
    }

    const bool sharedMinSizeChanged = !AreSizesClose(m_minSize, sharedMinSize);
    const float currentMinSize = GetMinSize();

    for (CDefinitionBase* member : m_registry)
    {
        const float memberRawMin = member->GetRawEffectiveMinSize();
        const bool useSharedMinimum = !AreSizesClose(memberRawMin, sharedMinSize);

        bool measureIsValid = false;
        if (!member->GetUseSharedMinimum())
        {
            measureIsValid = !useSharedMinimum;
        }
        else if (useSharedMinimum)
        {
            measureIsValid = !sharedMinSizeChanged;
        }
        else
        {
            measureIsValid = member->GetLayoutWasUpdated()
                && (memberRawMin >= currentMinSize || AreSizesClose(memberRawMin, currentMinSize));
        }

        if (!IsMemberLayoutSuspended(member))
        {
            CDependencyObject* parent = member->GetParentInternal(false);
            if (parent && parent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                auto grid = static_cast<CGrid*>(parent);
                if (!measureIsValid)
                {
                    grid->InvalidateMeasure();
                }
                else if (!AreSizesClose(sharedMinSize, member->GetMeasureArrangeSize()))
                {
                    grid->InvalidateArrange();
                }
            }
        }

        member->SetUseSharedMinimum(useSharedMinimum);
        member->SetLayoutWasUpdated(false);
    }

    m_minSize = sharedMinSize;
    m_broadcastInvalidation = true;
}

CDefinitionBase::~CDefinitionBase()
{
    DetachSharedSizeState();
}

_Check_return_ HRESULT CDefinitionBase::RemoveParent(_In_ CDependencyObject* pDO)
{
    IFC_RETURN(CDependencyObject::RemoveParent(pDO));
    DetachSharedSizeState();
    return S_OK;
}

_Check_return_ HRESULT CDefinitionBase::SetValue(_In_ const SetValueParams& args)
{
    if (args.m_pDP->GetIndex() == KnownPropertyIndex::ColumnDefinition_SharedSizeGroup
        || args.m_pDP->GetIndex() == KnownPropertyIndex::RowDefinition_SharedSizeGroup)
    {
        xstring_ptr strValue;
        if (args.m_value.GetType() == valueString)
        {
            strValue = args.m_value.AsString();
        }
        else if (args.m_value.GetType() == valueObject)
        {
            if (auto* pString = do_pointer_cast<CString>(args.m_value.AsObject()))
            {
                strValue = pString->m_strString;
            }
            else if (args.m_value.AsObject() != nullptr)
            {
                IFC_RETURN(E_INVALIDARG);
            }
        }
        else if (!args.m_value.IsNull() && !args.m_value.IsUnset())
        {
            IFC_RETURN(E_INVALIDARG);
        }

        if (!IsValidSharedSizeGroupName(strValue))
        {
            IFC_RETURN(E_INVALIDARG);
        }
    }

    IFC_RETURN(CDependencyObject::SetValue(args));
    return S_OK;
}

void CDefinitionBase::OnBeforeLayout(_In_ CGrid* grid)
{
    m_effectiveMinSize = 0.0f;
    m_layoutWasUpdated = true;

    if (m_sharedState)
    {
        m_measuredUserSizeVersion = m_sharedState->GetUserSizeVersion();
        CLayoutManager* layoutManager = VisualTree::GetLayoutManagerForElement(grid);
        if (!layoutManager && grid->GetContext())
        {
            layoutManager = grid->GetContext()->GetMainLayoutManager();
        }
        m_sharedState->EnsureDeferredValidation(layoutManager);
    }
    else
    {
        m_measuredUserSizeVersion = 0;
    }
}

xstring_ptr CDefinitionBase::GetSharedSizeGroup() const
{
    const KnownPropertyIndex propIndex = (GetTypeIndex() == KnownTypeIndex::ColumnDefinition)
        ? KnownPropertyIndex::ColumnDefinition_SharedSizeGroup
        : KnownPropertyIndex::RowDefinition_SharedSizeGroup;

    if (IsPropertyDefaultByIndex(propIndex))
    {
        return xstring_ptr::NullString();
    }

    CValue value;
    VERIFYHR(GetValueByIndex(propIndex, &value));
    return value.AsString();
}

void CDefinitionBase::SyncSharedSizeState(_In_opt_ const std::shared_ptr<GridSharedSizeScope>& scope)
{
    xstring_ptr groupName = GetSharedSizeGroup();
    std::shared_ptr<GridSharedSizeState> targetState;
    if (scope && !groupName.IsNullOrEmpty())
    {
        std::wstring key(groupName.GetBuffer(), groupName.GetCount());
        targetState = scope->EnsureSharedState(key);
    }

    if (m_sharedState == targetState)
    {
        return;
    }

    if (m_sharedState)
    {
        m_sharedState->RemoveMember(this);
        m_sharedState.reset();
        m_useSharedMinimum = false;
        m_measuredUserSizeVersion = 0;
    }

    if (targetState)
    {
        m_sharedState = std::move(targetState);
        m_sharedState->AddMember(this);
    }
}

void CDefinitionBase::DetachSharedSizeState()
{
    m_finalOffset = 0.0f;
    m_publicFinalOffset = 0.0f;
    if (m_sharedState)
    {
        m_sharedState->RemoveMember(this);
        m_sharedState.reset();
        m_useSharedMinimum = false;
        m_measuredUserSizeVersion = 0;
    }
}

_Check_return_ HRESULT CDefinitionBase::ActualSize(
    _In_ CDependencyObject *pObject,
    _In_ XUINT32 cArgs,
    _In_reads_(cArgs) CValue *pArgs,
    _In_opt_ IInspectable* pValueOuter,
    _Out_ CValue *pResult
)
{
    if (!cArgs && !pArgs && pResult)
    {
        auto def = static_cast<CDefinitionBase*>(pObject);
        pResult->SetFloat(def->GetActualSize());
    }
    else
    {
        IFC_RETURN(E_INVALIDARG);
    }

    return S_OK;
}

_Check_return_ HRESULT CDefinitionBase::Offset(
    _In_ CDependencyObject *pObject,
    _In_ XUINT32 cArgs,
    _In_reads_(cArgs) CValue *pArgs,
    _In_opt_ IInspectable* pValueOuter,
    _Out_ CValue *pResult
)
{
    if (!cArgs && !pArgs && pResult)
    {
        auto def = static_cast<CDefinitionBase*>(pObject);
        pResult->SetFloat(def->GetOffset());
    }
    else
    {
        IFC_RETURN(E_INVALIDARG);
    }

    return S_OK;
}

float CDefinitionBase::GetActualSize() const
{
    CDependencyObject* parent = GetParentInternal(false);

    return (parent && parent->OfTypeByIndex<KnownTypeIndex::Grid>())
        ? m_measureArrangeSize
        : 0.0f;
}

float CDefinitionBase::GetOffset() const
{
    CDependencyObject* parent = GetParentInternal(false);

    return (parent && parent->OfTypeByIndex<KnownTypeIndex::Grid>())
        ? m_publicFinalOffset
        : 0.0f;
}

_Check_return_ HRESULT CRowDefinition::OnPropertyChanged(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(CDependencyObject::OnPropertyChanged(args));

    switch (args.m_pDP->GetIndex())
    {
        case KnownPropertyIndex::RowDefinition_Height:
        {
            if (IsShared())
            {
                // Re-evaluate shared user size and invalidate all participating grids.
                SyncSharedSizeState(nullptr);
                CDependencyObject* pParent = GetParentInternal(false);
                if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
                {
                    auto grid = static_cast<CGrid*>(pParent);
                    SyncSharedSizeState(grid->FindEnclosingSharedSizeScope());
                    grid->InvalidateDefinitions();
                }
            }
            else
            {
                CDependencyObject* pParent = GetParentInternal(false);
                if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
                {
                    static_cast<CGrid*>(pParent)->InvalidateDefinitions();
                }
            }
            break;
        }
        case KnownPropertyIndex::RowDefinition_MaxHeight:
        case KnownPropertyIndex::RowDefinition_MinHeight:
        {
            CDependencyObject* pParent = GetParentInternal(false);
            if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                static_cast<CGrid*>(pParent)->InvalidateDefinitions();
            }
            break;
        }
        case KnownPropertyIndex::RowDefinition_SharedSizeGroup:
        {
            CDependencyObject* pParent = GetParentInternal(false);
            if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                auto grid = static_cast<CGrid*>(pParent);
                SyncSharedSizeState(grid->FindEnclosingSharedSizeScope());
                if (IsShared())
                {
                    grid->SetHasSharedSizeRegistrations(true);
                }
                grid->InvalidateDefinitions();
                grid->InvalidateMeasure();
            }
            else
            {
                DetachSharedSizeState();
            }
            break;
        }
        default:
            break;
    }

    RRETURN(S_OK);
}

_Check_return_ HRESULT CColumnDefinition::OnPropertyChanged(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(CDependencyObject::OnPropertyChanged(args));

    switch (args.m_pDP->GetIndex())
    {
        case KnownPropertyIndex::ColumnDefinition_Width:
        {
            if (IsShared())
            {
                SyncSharedSizeState(nullptr);
                CDependencyObject* pParent = GetParentInternal(false);
                if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
                {
                    auto grid = static_cast<CGrid*>(pParent);
                    SyncSharedSizeState(grid->FindEnclosingSharedSizeScope());
                    grid->InvalidateDefinitions();
                }
            }
            else
            {
                CDependencyObject* pParent = GetParentInternal(false);
                if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
                {
                    static_cast<CGrid*>(pParent)->InvalidateDefinitions();
                }
            }
            break;
        }
        case KnownPropertyIndex::ColumnDefinition_MaxWidth:
        case KnownPropertyIndex::ColumnDefinition_MinWidth:
        {
            CDependencyObject* pParent = GetParentInternal(false);
            if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                static_cast<CGrid*>(pParent)->InvalidateDefinitions();
            }
            break;
        }
        case KnownPropertyIndex::ColumnDefinition_SharedSizeGroup:
        {
            CDependencyObject* pParent = GetParentInternal(false);
            if (pParent && pParent->OfTypeByIndex<KnownTypeIndex::Grid>())
            {
                auto grid = static_cast<CGrid*>(pParent);
                SyncSharedSizeState(grid->FindEnclosingSharedSizeScope());
                if (IsShared())
                {
                    grid->SetHasSharedSizeRegistrations(true);
                }
                grid->InvalidateDefinitions();
                grid->InvalidateMeasure();
            }
            else
            {
                DetachSharedSizeState();
            }
            break;
        }
        default:
            break;
    }

    RRETURN(S_OK);
}

_Check_return_ HRESULT CDefinitionBase::FromString(_In_ CREATEPARAMETERS* pCreate) 
{
    if ((pCreate->m_value).AsString().IsNullOrEmpty())
    {
        IFC_RETURN(E_INVALIDARG);
    }
  
    IFC_RETURN(GridLengthFromString((pCreate->m_value).AsString(), &(this->m_pUserSize)));

    return S_OK;
}

