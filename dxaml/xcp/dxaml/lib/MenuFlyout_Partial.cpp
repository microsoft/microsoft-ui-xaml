// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "MenuFlyout.g.h"
#include "MenuFlyoutItemBaseCollection.g.h"
#include "MenuFlyoutPresenter.g.h"
#include "AutomationPeer.g.h"
#include "FrameworkApplication.g.h"
#include "Rectangle.g.h"
#include "Popup.g.h"
#include "SolidColorBrush.g.h"
#include "Window.g.h"
#include "Storyboard.g.h"
#include "Canvas.g.h"
#include "ScaleTransform.g.h"
#include "Image.g.h"
#include "RenderTargetBitmap.g.h"
#include "RoutedEventArgs.h"
#include "InputPointEventArgs.h"
#include "InputServices.h"
#include "namespacealiases.h"
#include "VisualTreeHelper.h"
#include "MenuFlyoutItemBase.g.h"
#include "MenuFlyoutItem.g.h"
#include "DataTemplate.g.h"
#include "DataTemplateSelector.g.h"
#include "FlyoutShowOptions.g.h"
#include "ElevationHelper.h"
#include "WrlHelper.h"
#include "XamlTelemetry.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

MenuFlyout::MenuFlyout()
{
    m_isPositionedAtPoint = true;
    m_inputDeviceTypeUsedToOpen = DirectUI::InputDeviceType::None;
}

MenuFlyout::~MenuFlyout()
{
    DetachItemsSourceHandlers();
}

// Prepares object's state
_Check_return_ HRESULT MenuFlyout::PrepareState()
{
    ctl::ComPtr<MenuFlyoutItemBaseCollection> spItems;

    IFC_RETURN(MenuFlyoutGenerated::PrepareState());

    IFC_RETURN(ctl::make(&spItems));
    IFC_RETURN(CoreImports::Collection_SetOwner(static_cast<CCollection*>(spItems->GetHandle()), GetHandle()));
    SetPtrValue(m_tpItems, spItems);

    IFC_RETURN(put_Items(spItems.Get()));

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::DisconnectFrameworkPeerCore()
{
    HRESULT hr = S_OK;

    //
    // DXAML Structure
    // ---------------
    //   DXAML::MenuFlyout (this)   -------------->   DXAML::MenuFlyoutItemBase
    //      |                           |
    //      |                           +--------->   DXAML::MenuFlyoutItemBase
    //      V
    //   DXAML::MenuFlyoutItemBaseCollection (m_tpItems)
    //
    // CORE Structure
    // --------------
    //   Core::CControl (this)              < - - +         < - - +
    //            |                               :               :
    //            V                               :               :
    //   Core::CMenuFlyoutItemBaseCollection  - - + (m_pOwner)    :
    //      |                  |                                  :
    //      V                  V                                  :
    //   Core::CControl   Core::CControl      - - - - - - - - - - + (m_pParent)
    //
    // To clear the m_pParent association of the MenuFlyoutItemBase, we have to clear the
    // Core::CMenuFlyoutItemBaseCollection's children, which calls SetParent(NULL) on each of its
    // children. Once this association to MenuFlyout is broken, we can safely destroy MenuFlyout.
    //

    // Detach any ItemsSource collection-change handlers before clearing items.
    DetachItemsSourceHandlers();

    // clear the children in the MenuFlyoutItemBaseCollection
    if (m_tpItems.GetAsCoreDO() != nullptr)
    {
       IFC(CoreImports::Collection_Clear(static_cast<CCollection*>(m_tpItems.GetAsCoreDO())));
       IFC(CoreImports::Collection_SetOwner(static_cast<CCollection*>(m_tpItems.GetAsCoreDO()), nullptr));
    }

    IFC(MenuFlyoutGenerated::DisconnectFrameworkPeerCore());

Cleanup:
    RRETURN(hr);
}

// Handle the custom property changed event and call the
// OnPropertyChanged2 methods.
_Check_return_ HRESULT MenuFlyout::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(MenuFlyoutGenerated::OnPropertyChanged2(args));

    switch (args.m_pDP->GetIndex())
    {
        case KnownPropertyIndex::MenuFlyout_MenuFlyoutPresenterStyle:
            if (GetPresenter() != nullptr)
            {
                ctl::ComPtr<IInspectable> spInspectable;
                ctl::ComPtr<IStyle> spStyle;
                IFC_RETURN(CValueBoxer::UnboxObjectValue(args.m_pNewValue, args.m_pDP->GetPropertyType(), &spInspectable));
                IFC_RETURN(spInspectable.As(&spStyle));
                IFC_RETURN(SetPresenterStyle(GetPresenter(), spStyle.Get()));
            }
            break;

        case KnownPropertyIndex::MenuFlyout_ItemsSource:
        {
            ctl::ComPtr<IInspectable> spNewValue;
            IFC_RETURN(CValueBoxer::UnboxObjectValue(args.m_pNewValue, args.m_pDP->GetPropertyType(), &spNewValue));
            IFC_RETURN(OnItemsSourceChanged(spNewValue.Get()));
            break;
        }

        case KnownPropertyIndex::MenuFlyout_ItemTemplate:
        case KnownPropertyIndex::MenuFlyout_ItemTemplateSelector:
        case KnownPropertyIndex::MenuFlyout_ItemContainerStyle:
        {
            ctl::ComPtr<IInspectable> spItemsSource;
            IFC_RETURN(get_ItemsSource(&spItemsSource));
            if (spItemsSource)
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;
        }
    }

    return S_OK;
}

IFACEMETHODIMP MenuFlyout::CreatePresenter(
    _Outptr_ IControl** ppReturnValue)
{
    ctl::ComPtr<MenuFlyoutPresenter> presenter;
    ctl::ComPtr<IStyle> style;

    *ppReturnValue = NULL;

    IFC_RETURN(ctl::make(&presenter));
    IFC_RETURN(presenter->SetParentMenuFlyout(this));

    IFC_RETURN(get_MenuFlyoutPresenterStyle(&style));
    IFC_RETURN(SetPresenterStyle(presenter.Get(), style.Get()));

    IFC_RETURN(presenter.MoveTo(ppReturnValue));

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::ShowAtCore(
    _In_ xaml::IFrameworkElement* pPlacementTarget,
    _Out_ bool& openDelayed)
{
    openDelayed = false;

    if (m_openWindowed)
    {
        IFC_RETURN(SetIsWindowedPopup());
    }
    else
    {
        m_openWindowed = true;
    }

    ctl::ComPtr<IFrameworkElement> placementTarget(pPlacementTarget);
    IFC_RETURN(CacheInputDeviceTypeUsedToOpen(static_cast<CUIElement*>(placementTarget.AsOrNull<DependencyObject>()->GetHandle())));

    IFC_RETURN(MenuFlyoutGenerated::ShowAtCore(pPlacementTarget, openDelayed));

    return S_OK;
}

// Raise Opening event.
_Check_return_ HRESULT MenuFlyout::OnOpening()
{
    // Update the TemplateSettings as it is about to open.
    ctl::ComPtr<IControl> presenter = GetPresenter();
    ctl::ComPtr<MenuFlyoutPresenter> menuFlyoutPresenter = presenter.AsOrNull<MenuFlyoutPresenter>();

    if (menuFlyoutPresenter)
    {
        ctl::ComPtr<IMenu> parentMenu;
        IFC_RETURN(get_ParentMenu(&parentMenu));

        IFC_RETURN(menuFlyoutPresenter->put_OwningMenu(parentMenu ? parentMenu.Get() : this));
        IFC_RETURN(menuFlyoutPresenter->UpdateTemplateSettings());
    }

    IFC_RETURN(MenuFlyoutGenerated::OnOpening());

    // Reset the presenter's ItemsSource.  Since MenuFlyout.Items is not an IObservableVector, we don't
    // automatically respond to changes within the vector.  Clearing the property when the presenter
    // unloads and resetting it before we reopen ensures any changes to MenuFlyout.Items are reflected
    // when the MenuFlyoutPresenter shows.  It also allows sharing of MenuFlyouts; since MenuFlyoutItemBases
    // are UIElements they must be unparented when leaving the tree before they can be inserted elsewhere.
    IFC_RETURN(menuFlyoutPresenter->put_ItemsSource(ctl::as_iinspectable(m_tpItems.Get())));

    // An Opening handler that called Hide() cancels the open, so no MenuClosed will follow.
    if (IsOpeningCanceled())
    {
        return S_OK;
    }

    IFC_RETURN(AutomationPeer::RaiseEventIfListener(menuFlyoutPresenter.Get(), xaml_automation_peers::AutomationEvents_MenuOpened));

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnClosing(bool* cancel)
{
    IFC_RETURN(__super::OnClosing(cancel));

    if (!(*cancel))
    {
        IFC_RETURN(CloseSubMenu());
    }

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnClosed()
{
    IFC_RETURN(CloseSubMenu());

    IFC_RETURN(AutomationPeer::RaiseEventIfListener(static_cast<MenuFlyoutPresenter*>(GetPresenter()), xaml_automation_peers::AutomationEvents_MenuClosed));

    IFC_RETURN(MenuFlyoutGenerated::OnClosed());

    static_cast<MenuFlyoutPresenter*>(GetPresenter())->m_iFocusedIndex = -1;
    IFC_RETURN(static_cast<ItemsControl*>(GetPresenter())->put_ItemsSource(nullptr));

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::CloseSubMenu()
{
    MenuFlyoutPresenter* presenter = static_cast<MenuFlyoutPresenter*>(GetPresenter());

    if (presenter)
    {
        ctl::ComPtr<IMenuPresenter> subPresenter;
        IFC_RETURN(presenter->get_SubPresenter(&subPresenter));

        if (subPresenter)
        {
            IFC_RETURN(subPresenter->CloseSubMenu());
        }
    }

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::PreparePopupTheme(
    _In_ Popup* pPopup,
    MajorPlacementMode placementMode,
    _In_ xaml::IFrameworkElement* pPlacementTarget)
{
    BOOLEAN areOpenCloseAnimationsEnabled = FALSE;
    IFC_RETURN(get_AreOpenCloseAnimationsEnabled(&areOpenCloseAnimationsEnabled));

    if (!areOpenCloseAnimationsEnabled)
    {
        return S_OK;
    }

    double openedLength = 0;
    xaml_primitives::AnimationDirection direction = xaml_primitives::AnimationDirection_Bottom;

    if (!m_tpMenuPopupThemeTransition)
    {
        ctl::ComPtr<xaml_animation::ITransition> spMenuPopupChildTransition;
        IFC_RETURN(MenuFlyout::PreparePopupThemeTransitionsAndShadows(pPopup, 0.5 /* closedRatioConstant */, 0 /* depth */, &spMenuPopupChildTransition));
        SetPtrValue(m_tpMenuPopupThemeTransition, spMenuPopupChildTransition.Get());
    }

    IFC_RETURN(static_cast<Control*>(GetPresenter())->get_ActualHeight(&openedLength));
    IFC_RETURN(m_tpMenuPopupThemeTransition.Cast<MenuPopupThemeTransition>()->put_OpenedLength(openedLength));
    direction = (placementMode == MajorPlacementMode::Top) ? xaml_primitives::AnimationDirection_Bottom : xaml_primitives::AnimationDirection_Top;
    IFC_RETURN(m_tpMenuPopupThemeTransition.Cast<MenuPopupThemeTransition>()->put_Direction(direction));

    return S_OK;
}


/*static*/
_Check_return_ HRESULT MenuFlyout::PreparePopupThemeTransitionsAndShadows(
    _In_ Popup* popup,
    double closedRatioConstant,
    UINT depth,
    _Outptr_ xaml_animation::ITransition** transition)
{
    ctl::ComPtr<ITransition> spTransition;
    ctl::ComPtr<TransitionCollection> spTransitionCollection;
    ctl::ComPtr<MenuPopupThemeTransition> spMenuPopupChildTransition;

    *transition = nullptr;

    IFC_RETURN(ctl::make(&spMenuPopupChildTransition));
    IFC_RETURN(ctl::make(&spTransitionCollection));

    IFC_RETURN(spMenuPopupChildTransition->put_ClosedRatio(closedRatioConstant));

    ctl::ComPtr<xaml::IFrameworkElement> overlayElement;
    IFC_RETURN(popup->get_OverlayElement(&overlayElement));
    spMenuPopupChildTransition->SetOverlayElement(overlayElement.Get());

    IFC_RETURN(spMenuPopupChildTransition.As(&spTransition));
    IFC_RETURN(spTransitionCollection->Append(spTransition.Get()));

    // For windowed popups, the transition needs to target the grandchild of the popup.
    // Otherwise, the transition LTE is going to live in the main window and get clipped.
    if (static_cast<CPopup*>(popup->GetHandle())->IsWindowed())
    {
        ctl::ComPtr<IUIElement> popupChild;
        IFC_RETURN(popup->get_Child(&popupChild));

        if (popupChild)
        {
            int childrenCount;
            IFC_RETURN(VisualTreeHelper::GetChildrenCountStatic(static_cast<UIElement*>(popupChild.Get()), &childrenCount));

            if (childrenCount == 1)
            {
                ctl::ComPtr<xaml::IDependencyObject> popupGrandChildAsDO;
                IFC_RETURN(VisualTreeHelper::GetChildStatic(static_cast<UIElement*>(popupChild.Get()), 0, &popupGrandChildAsDO));

                if (popupGrandChildAsDO)
                {
                    ctl::ComPtr<IUIElement> popupGrandChildAsUE;
                    IFC_RETURN(popupGrandChildAsDO.As(&popupGrandChildAsUE));
                    IFC_RETURN(popupGrandChildAsUE->put_Transitions(spTransitionCollection.Get()));
                    IFC_RETURN(popupGrandChildAsUE->InvalidateMeasure());
                }
            }
        }
    }
    else
    {
        IFC_RETURN(popup->put_ChildTransitions(spTransitionCollection.Get()));
    }

    *transition = spMenuPopupChildTransition.Detach();
    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::UpdatePresenterVisualState(
    FlyoutBase::MajorPlacementMode placement,
    BOOLEAN doForceTransitions)
{
    IFC_RETURN(MenuFlyoutGenerated::UpdatePresenterVisualState(placement));

    // DEAD_CODE_REMOVAL: Execution should never get here, this was just for phone.
    XAML_FAIL_FAST();

    // MenuFlyoutPresenter has different visual states depending on the flyout's placement.
    if (doForceTransitions)
    {
        // In order to play the storyboards of the visual states that belong to the
        // MenuFlyoutPresenter, we need to force a visual state transition.
        IFC_RETURN(static_cast<MenuFlyoutPresenter*>(GetPresenter())->ResetVisualState());
    }

    IFC_RETURN(static_cast<MenuFlyoutPresenter*>(GetPresenter())->UpdateVisualStateForPlacement(placement));
    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::AutoAdjustPlacement(
    _Inout_ FlyoutBase::MajorPlacementMode* pPlacement)
{
    HRESULT hr = S_OK;
    wf::Rect windowRect = {};

    IFC(DXamlCore::GetCurrent()->GetContentBoundsForElement(GetHandle(), &windowRect));

Cleanup:
    RRETURN(hr);
}

_Check_return_ HRESULT MenuFlyout::UpdatePresenterVisualState(
    FlyoutBase::MajorPlacementMode placement)
{
    RRETURN(UpdatePresenterVisualState(placement, TRUE /*doForceTransitions*/));
}

_Check_return_ HRESULT
MenuFlyout::ShowAt(
    _In_ xaml::IFrameworkElement* pPlacementTarget)
{
    bool ignoredOpenDelayed = false;

    m_openWindowed = false;
    IFC_RETURN(ShowAtCore(pPlacementTarget, ignoredOpenDelayed));
    return S_OK;
}

_Check_return_ HRESULT
MenuFlyout::ShowAtImpl(
    _In_opt_ xaml::IUIElement* pTargetElement,
    wf::Point targetPoint)
{
    PerfXamlEvent_RAII perfXamlEvent(reinterpret_cast<uint64_t>(this), "MenuFlyout::ShowAt", true);

    ctl::ComPtr<IUIElement> targetElement = pTargetElement;

    ctl::ComPtr<xaml::IDependencyObject> targetAsDO;
    IFC_RETURN(targetElement.As(&targetAsDO));

    ctl::ComPtr<FlyoutShowOptions> showOptions;
    IFC_RETURN(ctl::make(&showOptions));

    ctl::ComPtr<wf::IReference<wf::Point>> targetPointReference;
    IFC_RETURN(PropertyValue::CreateTypedReference<wf::Point>(targetPoint, &targetPointReference));
    IFC_RETURN(showOptions->put_Position(targetPointReference.Get()));

    ctl::ComPtr<IFlyoutShowOptions> showOptionsAsI;
    IFC_RETURN(showOptions.As(&showOptionsAsI));

    ctl::ComPtr<IFlyoutBase> thisAsFlyoutBase;
    IFC_RETURN(ctl::do_query_interface(thisAsFlyoutBase, this));

    IFC_RETURN(thisAsFlyoutBase->ShowAtWithOptions(targetAsDO.Get(), showOptionsAsI.Get()));

    return S_OK;
}

_Check_return_ HRESULT
MenuFlyout::CacheInputDeviceTypeUsedToOpen(
    _In_ CUIElement *pTargetElement)
{
    CContentRoot* contentRoot = VisualTree::GetContentRootForElement(pTargetElement);
    m_inputDeviceTypeUsedToOpen = contentRoot->GetInputManager().GetLastInputDeviceType();

    return S_OK;
}

// Callback for ShowAt() from core layer
_Check_return_ HRESULT MenuFlyout::ShowAtStatic(
    _In_ CMenuFlyout* pCoreMenuFlyout,
    _In_ CUIElement* pCoreTarget,
    wf::Point point)
{
    ASSERT(pCoreMenuFlyout);
    ASSERT(pCoreTarget);

    ctl::ComPtr<DependencyObject> menuFlyout;
    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(reinterpret_cast<CDependencyObject*>(pCoreMenuFlyout), &menuFlyout));
    ASSERT(ctl::is<IMenuFlyout>(menuFlyout));

    ctl::ComPtr<DependencyObject> target;
    IFC_RETURN(DXamlCore::GetCurrent()->GetPeer(pCoreTarget, &target));
    ASSERT(ctl::is<IFrameworkElement>(target));

    IFC_RETURN(menuFlyout.Cast<MenuFlyout>()->ShowAtImpl(target.Cast<FrameworkElement>(), point));

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnProcessKeyboardAcceleratorsImpl(_In_ xaml_input::IProcessKeyboardAcceleratorEventArgs* pArgs)
{
    unsigned int itemCount = 0;

    if (m_tpItems != nullptr)
    {
        IFC_RETURN(m_tpItems->get_Size(&itemCount));

        for (unsigned int i = 0; i < itemCount; i++)
        {
            ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spItem;
            IFC_RETURN(m_tpItems->GetAt(i, spItem.ReleaseAndGetAddressOf()));
            IFC_RETURN(spItem.Cast<MenuFlyoutItemBase>()->TryInvokeKeyboardAccelerator(pArgs));

            BOOLEAN handled = FALSE;
            IFC_RETURN(pArgs->get_Handled(&handled));
            if (handled)
            {
                break;
            }
        }
    }
    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::get_ParentMenuImpl(_Outptr_result_maybenull_ IMenu** ppValue)
{
    ctl::ComPtr<IMenu> parentMenu;
    parentMenu = m_wrParentMenu.AsOrNull<IMenu>();
    *ppValue = parentMenu.Detach();

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::put_ParentMenuImpl(_In_opt_ IMenu* pValue)
{
    IFC_RETURN(ctl::AsWeak(pValue, &m_wrParentMenu));

    // If we have a parent menu, then we want to disable the light-dismiss overlay -
    // in that circumstance, the parent menu will have a light-dismiss overlay that we'll use instead.
    IFC_RETURN(put_IsLightDismissOverlayEnabled(!pValue));

    IFC_RETURN(EnsurePopupAndPresenter());

    ctl::ComPtr<IControl> presenter = GetPresenter();
    ctl::ComPtr<MenuFlyoutPresenter> menuFlyoutPresenter;
    IFC_RETURN(presenter.As(&menuFlyoutPresenter));

    const bool isSubMenu = pValue != nullptr;

    IFC_RETURN(m_tpPopup.Cast<Popup>()->put_IsSubMenu(!!isSubMenu));
    menuFlyoutPresenter->m_isSubPresenter = !!isSubMenu;
    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::CloseImpl()
{
    IFC_RETURN(Hide());
    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::QueueRefreshItemsSource()
{
    // The items source might change multiple times in a single tick, so we'll coalesce the refresh
    // into a single event once all of the changes have completed.
    if (GetPresenter() && !m_itemsSourceRefreshPending)
    {
        ctl::ComPtr<msy::IDispatcherQueueStatics> dispatcherQueueStatics;
        ctl::ComPtr<msy::IDispatcherQueue> dispatcherQueue;

        IFC_RETURN(wf::GetActivationFactory(
            wrl_wrappers::HStringReference(RuntimeClass_Microsoft_UI_Dispatching_DispatcherQueue).Get(),
            dispatcherQueueStatics.ReleaseAndGetAddressOf()));

        IFC_RETURN(dispatcherQueueStatics->GetForCurrentThread(&dispatcherQueue));

        ctl::WeakRefPtr wrThis;
        boolean enqueued = false;

        IFC_RETURN(ctl::ComPtr<IMenuFlyout>(this).AsWeak(&wrThis));

        IFC_RETURN(dispatcherQueue->TryEnqueue(
            WRLHelper::MakeAgileCallback<msy::IDispatcherQueueHandler>([wrThis]() mutable {
                ctl::ComPtr<IMenuFlyout> thisMenuFlyout;
                IFC_RETURN(wrThis.As(&thisMenuFlyout));

                if (thisMenuFlyout)
                {
                    thisMenuFlyout.Cast<MenuFlyout>()->RefreshItemsSource();
                }

                return S_OK;
            }).Get(),
            &enqueued));

        IFCEXPECT_RETURN(enqueued);
        m_itemsSourceRefreshPending = true;
    }

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::RefreshItemsSource()
{
    m_itemsSourceRefreshPending = false;

    ctl::ComPtr<IControl> presenter = GetPresenter();

    ASSERT(presenter);

    ctl::ComPtr<MenuFlyoutPresenter> menuFlyoutPresenter;
    IFC_RETURN(presenter.As(&menuFlyoutPresenter));

    // Setting the items source to null and then back to Items causes the presenter to pick up any changes.
    IFC_RETURN(menuFlyoutPresenter->put_ItemsSource(nullptr));
    IFC_RETURN(menuFlyoutPresenter->put_ItemsSource(ctl::as_iinspectable(m_tpItems.Get())));

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnItemsSourceChanged(_In_opt_ IInspectable* pNewValue)
{
    DetachItemsSourceHandlers();

    if (pNewValue != nullptr)
    {
        IFC_RETURN(AttachItemsSourceHandlers(pNewValue));
    }

    IFC_RETURN(SyncItemsFromItemsSource());

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::AttachItemsSourceHandlers(_In_ IInspectable* pSource)
{
    ctl::ComPtr<IInspectable> spSource(pSource);
    ctl::ComPtr<wfc::IObservableVector<IInspectable*>> spObservableVector =
        spSource.AsOrNull<wfc::IObservableVector<IInspectable*>>();
    ctl::ComPtr<xaml_interop::INotifyCollectionChanged> spINCC;
    ctl::ComPtr<xaml_interop::IBindableObservableVector> spBindableObservableVector;

    if (!spObservableVector)
    {
        spINCC = spSource.AsOrNull<xaml_interop::INotifyCollectionChanged>();
        if (!spINCC)
        {
            spBindableObservableVector = spSource.AsOrNull<xaml_interop::IBindableObservableVector>();
        }
    }

    if (!spObservableVector && !spINCC && !spBindableObservableVector)
    {
        ctl::ComPtr<IInspectable> spWrapper;
        spWrapper.Attach(ReferenceTrackerManager::GetTrackerTarget(pSource));
        if (spWrapper)
        {
            spINCC = spWrapper.AsOrNull<xaml_interop::INotifyCollectionChanged>();
            if (!spINCC)
            {
                spBindableObservableVector = spWrapper.AsOrNull<xaml_interop::IBindableObservableVector>();
            }
        }
    }

    if (spObservableVector)
    {
        SetPtrValue(m_tpObservableItemsSource, spObservableVector.Get());
        IFC_RETURN(m_epVectorChangedHandler.AttachEventHandler(
            m_tpObservableItemsSource.Get(),
            [this](wfc::IObservableVector<IInspectable*>* pSender, wfc::IVectorChangedEventArgs* pArgs)
            {
                return OnObservableVectorChanged(pSender, pArgs);
            }));
    }
    else if (spINCC)
    {
        SetPtrValue(m_tpINCCItemsSource, spINCC.Get());
        IFC_RETURN(m_epCollectionChangedHandler.AttachEventHandler(
            m_tpINCCItemsSource.Get(),
            [this](IInspectable* pSender, xaml_interop::INotifyCollectionChangedEventArgs* pArgs)
            {
                return OnNotifyCollectionChanged(pSender, pArgs);
            }));
    }
    else if (spBindableObservableVector)
    {
        SetPtrValue(m_tpBindableObservableItemsSource, spBindableObservableVector.Get());
        IFC_RETURN(m_epBindableVectorChangedHandler.AttachEventHandler(
            m_tpBindableObservableItemsSource.Get(),
            [this](xaml_interop::IBindableObservableVector* pSender, IInspectable* pArgs)
            {
                return OnBindableVectorChanged(pSender, pArgs);
            }));
    }

    return S_OK;
}

void MenuFlyout::DetachItemsSourceHandlers()
{
    if (m_epVectorChangedHandler)
    {
        auto spObservableVector = m_tpObservableItemsSource.GetSafeReference();
        if (spObservableVector)
        {
            VERIFYHR(m_epVectorChangedHandler.DetachEventHandler(spObservableVector.Get()));
        }
        m_tpObservableItemsSource.Clear();
    }

    if (m_epCollectionChangedHandler)
    {
        auto spINCC = m_tpINCCItemsSource.GetSafeReference();
        if (spINCC)
        {
            VERIFYHR(m_epCollectionChangedHandler.DetachEventHandler(spINCC.Get()));
        }
        m_tpINCCItemsSource.Clear();
    }

    if (m_epBindableVectorChangedHandler)
    {
        auto spBindableObservableVector = m_tpBindableObservableItemsSource.GetSafeReference();
        if (spBindableObservableVector)
        {
            VERIFYHR(m_epBindableVectorChangedHandler.DetachEventHandler(spBindableObservableVector.Get()));
        }
        m_tpBindableObservableItemsSource.Clear();
    }
}

_Check_return_ HRESULT MenuFlyout::SyncItemsFromItemsSource()
{
    if (!m_tpItems)
    {
        return S_OK;
    }

    IFC_RETURN(m_tpItems->Clear());

    ctl::ComPtr<IInspectable> spItemsSource;
    IFC_RETURN(get_ItemsSource(&spItemsSource));
    if (!spItemsSource)
    {
        return S_OK;
    }

    ctl::ComPtr<wfc::IIterable<IInspectable*>> spIterable =
        spItemsSource.AsOrNull<wfc::IIterable<IInspectable*>>();
    ctl::ComPtr<xaml_interop::IBindableIterable> spBindableIterable;

    if (!spIterable)
    {
        spBindableIterable = spItemsSource.AsOrNull<xaml_interop::IBindableIterable>();
    }

    if (!spIterable && !spBindableIterable)
    {
        ctl::ComPtr<IInspectable> spWrapper;
        spWrapper.Attach(ReferenceTrackerManager::GetTrackerTarget(spItemsSource.Get()));
        if (spWrapper)
        {
            spBindableIterable = spWrapper.AsOrNull<xaml_interop::IBindableIterable>();
        }
    }

    if (spIterable)
    {
        ctl::ComPtr<wfc::IIterator<IInspectable*>> spIterator;
        IFC_RETURN(spIterable->First(&spIterator));
        if (spIterator)
        {
            boolean hasCurrent = FALSE;
            IFC_RETURN(spIterator->get_HasCurrent(&hasCurrent));
            while (hasCurrent)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spIterator->get_Current(&spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->Append(spMenuFlyoutItem.Get()));
                IFC_RETURN(spIterator->MoveNext(&hasCurrent));
            }
        }
    }
    else if (spBindableIterable)
    {
        ctl::ComPtr<xaml_interop::IBindableIterator> spIterator;
        IFC_RETURN(spBindableIterable->First(&spIterator));
        if (spIterator)
        {
            boolean hasCurrent = FALSE;
            IFC_RETURN(spIterator->get_HasCurrent(&hasCurrent));
            while (hasCurrent)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spIterator->get_Current(&spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->Append(spMenuFlyoutItem.Get()));
                IFC_RETURN(spIterator->MoveNext(&hasCurrent));
            }
        }
    }

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::CreateMenuFlyoutItemForDataItem(
    _In_opt_ IInspectable* pDataItem,
    _Outptr_ xaml_controls::IMenuFlyoutItemBase** ppMenuFlyoutItem)
{
    *ppMenuFlyoutItem = nullptr;

    ctl::ComPtr<IStyle> spItemContainerStyle;
    IFC_RETURN(get_ItemContainerStyle(&spItemContainerStyle));

    ctl::ComPtr<IInspectable> spDataItem(pDataItem);
    ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem =
        spDataItem.AsOrNull<xaml_controls::IMenuFlyoutItemBase>();

    if (!spMenuFlyoutItem)
    {
        ctl::ComPtr<IDataTemplate> spDataTemplate;
        IFC_RETURN(get_ItemTemplate(&spDataTemplate));

        if (!spDataTemplate)
        {
            ctl::ComPtr<IDataTemplateSelector> spTemplateSelector;
            IFC_RETURN(get_ItemTemplateSelector(&spTemplateSelector));
            if (spTemplateSelector)
            {
                IFC_RETURN(spTemplateSelector->SelectTemplate(pDataItem, this, &spDataTemplate));
            }
        }

        if (spDataTemplate)
        {
            ctl::ComPtr<IDependencyObject> spLoadedContent;
            IFC_RETURN(spDataTemplate->LoadContent(&spLoadedContent));
            if (spLoadedContent)
            {
                spMenuFlyoutItem = spLoadedContent.AsOrNull<xaml_controls::IMenuFlyoutItemBase>();
                if (spMenuFlyoutItem)
                {
                    ctl::ComPtr<IFrameworkElement> spItemAsFE;
                    IFC_RETURN(spMenuFlyoutItem.As(&spItemAsFE));
                    IFC_RETURN(spItemAsFE->put_DataContext(pDataItem));
                }
            }
        }
    }

    if (!spMenuFlyoutItem)
    {
        ctl::ComPtr<MenuFlyoutItem> spDefaultItem;
        IFC_RETURN(ctl::make(&spDefaultItem));
        IFC_RETURN(spDefaultItem->put_DataContext(pDataItem));

        if (pDataItem != nullptr)
        {
            wrl_wrappers::HString strText;
            if (SUCCEEDED(FrameworkElement::GetStringFromObject(pDataItem, strText.ReleaseAndGetAddressOf())) &&
                !strText.IsEmpty())
            {
                IFC_RETURN(spDefaultItem->put_Text(strText.Get()));
            }
        }

        IFC_RETURN(spDefaultItem.As(&spMenuFlyoutItem));
    }

    if (spItemContainerStyle)
    {
        ctl::ComPtr<IFrameworkElement> spItemAsFE = spMenuFlyoutItem.AsOrNull<IFrameworkElement>();
        if (spItemAsFE)
        {
            ctl::ComPtr<IStyle> spExistingStyle;
            IFC_RETURN(spItemAsFE->get_Style(&spExistingStyle));
            if (!spExistingStyle)
            {
                IFC_RETURN(spItemAsFE->put_Style(spItemContainerStyle.Get()));
            }
        }
    }

    *ppMenuFlyoutItem = spMenuFlyoutItem.Detach();
    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnObservableVectorChanged(
    _In_ wfc::IObservableVector<IInspectable*>* pSender,
    _In_ wfc::IVectorChangedEventArgs* pArgs)
{
    if (!m_tpItems || !pSender || !pArgs)
    {
        return S_OK;
    }

    wfc::CollectionChange action = wfc::CollectionChange_Reset;
    UINT index = 0;
    IFC_RETURN(pArgs->get_CollectionChange(&action));
    IFC_RETURN(pArgs->get_Index(&index));

    ctl::ComPtr<wfc::IVector<IInspectable*>> spVector;
    IFC_RETURN(ctl::do_query_interface(spVector, pSender));

    UINT currentSize = 0;
    IFC_RETURN(m_tpItems->get_Size(&currentSize));

    switch (action)
    {
        case wfc::CollectionChange_ItemInserted:
            if (index <= currentSize)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spVector->GetAt(index, &spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->InsertAt(index, spMenuFlyoutItem.Get()));
            }
            else
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;

        case wfc::CollectionChange_ItemRemoved:
            if (index < currentSize)
            {
                IFC_RETURN(m_tpItems->RemoveAt(index));
            }
            else
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;

        case wfc::CollectionChange_ItemChanged:
            if (index < currentSize)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spVector->GetAt(index, &spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->SetAt(index, spMenuFlyoutItem.Get()));
            }
            else
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;

        case wfc::CollectionChange_Reset:
        default:
            IFC_RETURN(SyncItemsFromItemsSource());
            break;
    }

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnBindableVectorChanged(
    _In_ xaml_interop::IBindableObservableVector* pSender,
    _In_ IInspectable* pArgs)
{
    if (!m_tpItems || !pSender)
    {
        return S_OK;
    }

    ctl::ComPtr<IInspectable> spArgs(pArgs);
    ctl::ComPtr<wfc::IVectorChangedEventArgs> spVectorArgs =
        spArgs.AsOrNull<wfc::IVectorChangedEventArgs>();
    ctl::ComPtr<xaml_interop::IBindableVector> spVector;
    IFC_RETURN(ctl::do_query_interface(spVector, pSender));

    if (!spVectorArgs || !spVector)
    {
        IFC_RETURN(SyncItemsFromItemsSource());
        return S_OK;
    }

    wfc::CollectionChange action = wfc::CollectionChange_Reset;
    UINT index = 0;
    IFC_RETURN(spVectorArgs->get_CollectionChange(&action));
    IFC_RETURN(spVectorArgs->get_Index(&index));

    UINT currentSize = 0;
    IFC_RETURN(m_tpItems->get_Size(&currentSize));

    switch (action)
    {
        case wfc::CollectionChange_ItemInserted:
            if (index <= currentSize)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spVector->GetAt(index, &spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->InsertAt(index, spMenuFlyoutItem.Get()));
            }
            else
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;

        case wfc::CollectionChange_ItemRemoved:
            if (index < currentSize)
            {
                IFC_RETURN(m_tpItems->RemoveAt(index));
            }
            else
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;

        case wfc::CollectionChange_ItemChanged:
            if (index < currentSize)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spVector->GetAt(index, &spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->SetAt(index, spMenuFlyoutItem.Get()));
            }
            else
            {
                IFC_RETURN(SyncItemsFromItemsSource());
            }
            break;

        case wfc::CollectionChange_Reset:
        default:
            IFC_RETURN(SyncItemsFromItemsSource());
            break;
    }

    return S_OK;
}

_Check_return_ HRESULT MenuFlyout::OnNotifyCollectionChanged(
    _In_ IInspectable* /*pSender*/,
    _In_ xaml_interop::INotifyCollectionChangedEventArgs* pArgs)
{
    if (!m_tpItems || !pArgs)
    {
        return S_OK;
    }

    xaml_interop::NotifyCollectionChangedAction action = xaml_interop::NotifyCollectionChangedAction_Reset;
    IFC_RETURN(pArgs->get_Action(&action));

    UINT currentSize = 0;
    IFC_RETURN(m_tpItems->get_Size(&currentSize));

    switch (action)
    {
        case xaml_interop::NotifyCollectionChangedAction_Add:
        {
            ctl::ComPtr<xaml_interop::IBindableVector> spNewItems;
            INT newStartingIndex = -1;
            IFC_RETURN(pArgs->get_NewItems(&spNewItems));
            IFC_RETURN(pArgs->get_NewStartingIndex(&newStartingIndex));

            if (!spNewItems)
            {
                IFC_RETURN(SyncItemsFromItemsSource());
                break;
            }

            UINT newCount = 0;
            IFC_RETURN(spNewItems->get_Size(&newCount));

            UINT insertIndex = (newStartingIndex >= 0 && static_cast<UINT>(newStartingIndex) <= currentSize)
                ? static_cast<UINT>(newStartingIndex)
                : currentSize;

            for (UINT i = 0; i < newCount; ++i)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spNewItems->GetAt(i, &spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->InsertAt(insertIndex + i, spMenuFlyoutItem.Get()));
            }
            break;
        }

        case xaml_interop::NotifyCollectionChangedAction_Remove:
        {
            ctl::ComPtr<xaml_interop::IBindableVector> spOldItems;
            INT oldStartingIndex = -1;
            IFC_RETURN(pArgs->get_OldItems(&spOldItems));
            IFC_RETURN(pArgs->get_OldStartingIndex(&oldStartingIndex));

            if (!spOldItems || oldStartingIndex < 0)
            {
                IFC_RETURN(SyncItemsFromItemsSource());
                break;
            }

            UINT oldCount = 0;
            IFC_RETURN(spOldItems->get_Size(&oldCount));

            if (static_cast<UINT>(oldStartingIndex) + oldCount > currentSize)
            {
                IFC_RETURN(SyncItemsFromItemsSource());
                break;
            }

            for (UINT i = 0; i < oldCount; ++i)
            {
                IFC_RETURN(m_tpItems->RemoveAt(static_cast<UINT>(oldStartingIndex)));
            }
            break;
        }

        case xaml_interop::NotifyCollectionChangedAction_Replace:
        {
            ctl::ComPtr<xaml_interop::IBindableVector> spOldItems;
            ctl::ComPtr<xaml_interop::IBindableVector> spNewItems;
            INT newStartingIndex = -1;
            IFC_RETURN(pArgs->get_OldItems(&spOldItems));
            IFC_RETURN(pArgs->get_NewItems(&spNewItems));
            IFC_RETURN(pArgs->get_NewStartingIndex(&newStartingIndex));

            UINT oldCount = 0;
            UINT newCount = 0;
            if (spOldItems)
            {
                IFC_RETURN(spOldItems->get_Size(&oldCount));
            }
            if (spNewItems)
            {
                IFC_RETURN(spNewItems->get_Size(&newCount));
            }

            if (!spNewItems ||
                newStartingIndex < 0 ||
                oldCount != newCount ||
                static_cast<UINT>(newStartingIndex) + newCount > currentSize)
            {
                IFC_RETURN(SyncItemsFromItemsSource());
                break;
            }

            for (UINT i = 0; i < newCount; ++i)
            {
                ctl::ComPtr<IInspectable> spDataItem;
                ctl::ComPtr<xaml_controls::IMenuFlyoutItemBase> spMenuFlyoutItem;
                IFC_RETURN(spNewItems->GetAt(i, &spDataItem));
                IFC_RETURN(CreateMenuFlyoutItemForDataItem(spDataItem.Get(), &spMenuFlyoutItem));
                IFC_RETURN(m_tpItems->SetAt(static_cast<UINT>(newStartingIndex) + i, spMenuFlyoutItem.Get()));
            }
            break;
        }

        case xaml_interop::NotifyCollectionChangedAction_Move:
        case xaml_interop::NotifyCollectionChangedAction_Reset:
        default:
            IFC_RETURN(SyncItemsFromItemsSource());
            break;
    }

    return S_OK;
}