// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "CollectionViewSource.g.h"
#include "PropertyPath.g.h"
#include "CollectionViewManager.h"
#include "VectorCollectionView.g.h"
#include "CollectionViewLiveShapingProperties.h"

using namespace DirectUI;
using namespace xaml_data;
using namespace xaml_interop;

DirectUI::CollectionViewSource::CollectionViewSource():
    m_pCVSViewChangedEventSource(NULL)
{ }

DirectUI::CollectionViewSource::~CollectionViewSource()
{
    ctl::release_interface(m_pCVSViewChangedEventSource);

    // The reference tracker walk reads the live property lists.
    ctl::ComPtr<wfc::IObservableVector<HSTRING>> spLiveProperties[3];
    {
        AutoReentrantReferenceLock lock(DXamlServices::GetPeerTableHost());
        spLiveProperties[0] = std::move(m_spLiveSortingProperties);
        spLiveProperties[1] = std::move(m_spLiveFilteringProperties);
        spLiveProperties[2] = std::move(m_spLiveGroupingProperties);
    }
}

_Check_return_ HRESULT DirectUI::CollectionViewSource::GetValue(_In_ const CDependencyProperty* pProperty, _Out_ IInspectable** ppValue)
{
    HRESULT hr = S_OK;

    // If we're looking for the ItemsPath value, go directly through get_ItemsPath so the
    // string automatically gets wrapped in a PropertyPath object.
    if (pProperty->GetIndex() == KnownPropertyIndex::CollectionViewSource_ItemsPath)
    {
        ctl::ComPtr<xaml::IPropertyPath> spItemsPath;
        IFC(get_ItemsPath(&spItemsPath));
        *ppValue = spItemsPath.Detach();
    }
    else
    {
        IFC(CollectionViewSourceGenerated::GetValue(pProperty, ppValue));
    }

Cleanup:
    RRETURN(hr);
}

_Check_return_
HRESULT
DirectUI::CollectionViewSource::OnPropertyChanged2(
    _In_ const PropertyChangedParams& args)
{
    HRESULT hr = S_OK;

    IFC(CollectionViewSourceGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
    case KnownPropertyIndex::CollectionViewSource_Source:
        {
            ctl::ComPtr<IInspectable> spOldValue, spNewValue;
            IFC(CValueBoxer::UnboxObjectValue(args.m_pOldValue, args.m_pDP->GetPropertyType(), &spOldValue));
            IFC(CValueBoxer::UnboxObjectValue(args.m_pNewValue, args.m_pDP->GetPropertyType(), &spNewValue));
            IFC(OnSourceChanged(spOldValue.Get(), spNewValue.Get()));
        }
        break;

    case KnownPropertyIndex::CollectionViewSource_IsSourceGrouped:
        IFC(OnIsSourceGroupedChanged());
        break;

    case KnownPropertyIndex::CollectionViewSource_ItemsPath:
        IFC(OnItemsPathChanged());
        break;

    case KnownPropertyIndex::CollectionViewSource_IsLiveSortingRequested:
    case KnownPropertyIndex::CollectionViewSource_IsLiveFilteringRequested:
    case KnownPropertyIndex::CollectionViewSource_IsLiveGroupingRequested:
        IFC(ApplyLiveShapingToView());
        break;

    case KnownPropertyIndex::CollectionViewSource_Culture:
        IFC(OnCultureChanged(args));
        break;

    default:
        break;
    }

Cleanup:

    RRETURN(hr);
}

_Check_return_
HRESULT
DirectUI::CollectionViewSource::OnSourceChanged(_In_ IInspectable *pOldSource, _In_ IInspectable *pNewSource)
{
    HRESULT hr = S_OK;

    // Validate the source
    if( !IsSourceValid(pNewSource))
    {
        // If it's not valid as is, and this is a CLR application, try to make it valid by injecting a CLR wrapper

        //TODO: does this leak?
        IInspectable* const pWrapper = ReferenceTrackerManager::GetTrackerTarget(pNewSource);
        if( pWrapper != NULL )
        {
            pNewSource = pWrapper;
            if( !IsSourceValid(pNewSource) )
            {
                IFC( E_INVALIDARG );
            }
        }
        else
        {
            IFC( E_INVALIDARG );
        }
    }

    IFC(EnsureView(pNewSource));

Cleanup:

    RRETURN(hr);
}

_Check_return_
HRESULT
DirectUI::CollectionViewSource::OnIsSourceGroupedChanged()
{
    HRESULT hr = S_OK;
    IInspectable *pSource = NULL;

    IFC(get_Source(&pSource));

    // The source doesn't need to be checked again because it was checked
    // whenever it was set

    IFC(EnsureView(pSource));

Cleanup:

    ReleaseInterface(pSource);

    RRETURN(hr);
}

_Check_return_
HRESULT
DirectUI::CollectionViewSource::OnItemsPathChanged()
{
    HRESULT hr = S_OK;
    IInspectable *pSource = NULL;

    IFC(get_Source(&pSource));

    IFC(EnsureView(pSource));

Cleanup:

    ReleaseInterface(pSource);

    RRETURN(hr);
}

_Check_return_
HRESULT
DirectUI::CollectionViewSource::EnsureView(_In_ IInspectable *pNewSource)
{
    HRESULT hr = S_OK;
    ICollectionView *pView = NULL;
    BOOLEAN valid = false;
    bool isShapingRequested = false;
    bool isShapeable = false;
    bool isPublished = false;
    bool isFactorySource = false;
    // App code run here (a Filter or CurrentChanging handler) may re-enter EnsureView; the newest call publishes.
    const UINT generation = ++m_viewGeneration;
    auto isSuperseded = [&]() { return generation != m_viewGeneration; };

    // Under DeferRefresh, View stays as it is until the last deferral closes (EndDeferRefresh).
    if (m_deferRefreshLevel > 0)
    {
        m_isViewPending = true;
        goto Cleanup;
    }

    IFC(DetachShapingView());
    if (isSuperseded())
    {
        goto Cleanup;
    }

    m_isLiveShapingPending = false;

    // Only try to create a collection view if we have a source
    // otherwise we will just set the value to NULL
    if (pNewSource != NULL)
    {
#ifdef MUX_PRERELEASE
        // A factory's view is checked once it exists.
        isFactorySource = ctl::is<ICollectionViewFactory>(pNewSource);
        if (!isFactorySource)
        {
            IFC(CheckShapingSupported(pNewSource));
            IFC(IsShapingRequested(pNewSource, &isShapingRequested));
        }
#endif
        IFC(CollectionViewManager::GetViewRecord(pNewSource, this, isShapingRequested, &pView, &isShapeable));

        // A factory's CreateView can set Source, whose view is published already.
        if (isSuperseded())
        {
            goto Cleanup;
        }

        // A view should have been created by now, or we would have failed
        // if the source is not supported
        IFCEXPECT(pView);

#ifdef MUX_PRERELEASE
        if (isShapeable)
        {
            static_cast<VectorCollectionView*>(static_cast<CollectionView*>(pView))->SetSourceCollection(pNewSource);
            IFC(ApplyPropertiesToView(pView, ShapingTargetKind::Framework));
            if (isSuperseded())
            {
                goto Cleanup;
            }
        }
        else if (isFactorySource)
        {
            // As in GetViewRecord, IsSourceGrouped does not apply to a factory's view.
            if (ctl::is<ICollectionViewShaping>(pView))
            {
                IFC(ApplyPropertiesToView(pView, ShapingTargetKind::App));
                if (isSuperseded())
                {
                    goto Cleanup;
                }
            }
            else
            {
                IFC(CheckShapingSupported(pNewSource));
                if (ctl::is<ICollectionViewLiveShaping>(pView))
                {
                    IFC(AttachLiveShapingView(pView));
                    if (isSuperseded())
                    {
                        goto Cleanup;
                    }
                }
                else
                {
                    IFC(UpdateLiveShapingMirrorProperties(nullptr));
                    if (isSuperseded())
                    {
                        goto Cleanup;
                    }
                }
            }
        }
        else
        {
            IFC(UpdateLiveShapingMirrorProperties(nullptr));
            if (isSuperseded())
            {
                goto Cleanup;
            }
        }
#endif

        // Move the item to the first position on the newly created collection
        // if we have one
        IFC(pView->MoveCurrentToFirst(&valid));
        if (isSuperseded())
        {
            goto Cleanup;
        }
    }
#ifdef MUX_PRERELEASE
    else
    {
        IFC(UpdateLiveShapingMirrorProperties(nullptr));
        if (isSuperseded())
        {
            goto Cleanup;
        }
    }
#endif

    // Set the read only property
    // Now built-in collection views are DOs which are walkable so
    // storing it as the DP value is all that is needed to ensure
    // that they are walked during GC
    IFC(SetValueInternal(
        MetadataAPI::GetDependencyPropertyByIndex(KnownPropertyIndex::CollectionViewSource_View),
        pView,
        TRUE /*fAllowReadOnly*/));
    isPublished = true;

    // Notify of the changes
    if (m_pCVSViewChangedEventSource != NULL)
    {
        IFC(m_pCVSViewChangedEventSource->Raise(ctl::as_iinspectable(this), NULL));
    }

Cleanup:
    if (!isSuperseded())
    {
        // A view that is not published must not be shaped through this.
        if (FAILED(hr) && !isPublished && pView && (m_tpShapingView.Get() == pView || m_tpLiveShapingView.Get() == pView))
        {
            IGNOREHR(DetachShapingView());
        }
#ifdef MUX_PRERELEASE
        if (FAILED(hr) && !isPublished)
        {
            ctl::ComPtr<ICollectionView> spCurrentView;
            if (SUCCEEDED(get_View(spCurrentView.ReleaseAndGetAddressOf())))
            {
                if (spCurrentView && !m_tpShapingView && !ctl::is<ICollectionViewShaping>(spCurrentView.Get()) && ctl::is<ICollectionViewLiveShaping>(spCurrentView.Get()))
                {
                    SetPtrValue(m_tpLiveShapingView, spCurrentView.Get());
                }
                IGNOREHR(UpdateLiveShapingMirrorProperties(spCurrentView.Get()));
            }
        }
#endif
        m_isFactoryViewPending = !isPublished && isFactorySource;
    }
    ReleaseInterface(pView);
    RRETURN(hr);
}

bool DirectUI::CollectionViewSource::IsSourceValid(_In_ IInspectable *pSource)
{
    if ((pSource == NULL ||
        ctl::is<IBindableIterable>(pSource) ||
        ctl::is<wfc::IIterable<IInspectable *>>(pSource)
        ) &&
        !ctl::is<ICollectionView>(pSource))
    {
        return true;
    }
    return false;
}

_Check_return_
HRESULT
DirectUI::CollectionViewSource::GetCVSViewChangedSource(_Outptr_ ICVSViewChangedEventSource **ppSource)
{
    HRESULT hr = S_OK;

    if (m_pCVSViewChangedEventSource == NULL)
    {
        IFC(ctl::ComObject<CVSViewChangedEventSource>::CreateInstance(&m_pCVSViewChangedEventSource));
    }

    *ppSource = m_pCVSViewChangedEventSource;
    ctl::addref_interface(m_pCVSViewChangedEventSource);

Cleanup:

    RRETURN(hr);
}

void
DirectUI::CollectionViewSource::OnReferenceTrackerWalk(INT walkType )
{
    if( m_pCVSViewChangedEventSource )
        m_pCVSViewChangedEventSource->ReferenceTrackerWalk(static_cast<EReferenceTrackerWalkType>(walkType));

    if (m_spFilterEventSource)
    {
        m_spFilterEventSource->ReferenceTrackerWalk(static_cast<EReferenceTrackerWalkType>(walkType));
    }

    for (auto* pProperties : { m_spLiveSortingProperties.Get(), m_spLiveFilteringProperties.Get(), m_spLiveGroupingProperties.Get() })
    {
        if (pProperties)
        {
            static_cast<LiveShapingPropertyCollection*>(pProperties)->ReferenceTrackerWalk(static_cast<EReferenceTrackerWalkType>(walkType));
        }
    }

    CollectionViewSourceGenerated::OnReferenceTrackerWalk( walkType );

}
