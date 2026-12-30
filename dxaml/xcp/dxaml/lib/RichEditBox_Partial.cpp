// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "RichEditBox.g.h"
#include "TextBox.g.h"
#include "RichEditBoxAutomationPeer.g.h"
#include "RichEditBoxTextChangingEventArgs.g.h"
#include "ContextMenuEventArgs.g.h"
#include "DoubleAnimation.g.h"
#include "Storyboard.g.h"
#include "SizeChangedEventArgs.g.h"
#include "IsEnabledChangedEventArgs.g.h"
#include "CharacterReceivedRoutedEventArgs.g.h"
#include "TextAlternativesAsyncOperation.h"
#include <xstrutil.h>
#include "StaticStore.h"
#include "TextBoxPlaceholderTextHelper.h"
#include "TextControlHelper.h"
#include "RichTextDocumentBridge.h"
#include "Launcher.h"
#include "TextBoxView.h"
#include "RichTextBlock.g.h"
#include "Paragraph.g.h"
#include "Run.g.h"
#include "Span.g.h"
#include "Hyperlink.g.h"
#include "LineBreak.g.h"
#include "SolidColorBrush.g.h"
#include <windowscollections.h>
#include <cmath>
#include <sstream>
#include <iomanip>

using namespace Microsoft::WRL;
using namespace Microsoft::WRL::Wrappers;
using namespace DirectUI;
using namespace DirectUISynonyms;
using namespace std::placeholders;

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Initializes a new instance.
//
//---------------------------------------------------------------------------
RichEditBox::RichEditBox()
    : m_isInitializing(TRUE),
      m_isAnimatingHeight(FALSE)
{
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Releases resources held by an instance.
//
//---------------------------------------------------------------------------
RichEditBox::~RichEditBox()
{
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerEntered(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerEntered(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerEntered));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerExited(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerExited(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerExited));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerPressed(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerPressed(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerPressed));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerMoved(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerMoved(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerMoved));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerReleased(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerReleased(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerReleased));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerCaptureLost(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerCaptureLost(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerCaptureLost));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnPointerCanceled(_In_ xaml_input::IPointerRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnPointerCanceled(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_PointerCanceled));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnDoubleTapped(_In_ xaml_input::IDoubleTappedRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnDoubleTapped(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_DoubleTapped));

Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnTapped(_In_ xaml_input::ITappedRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnTapped(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_Tapped));

Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnRightTapped(_In_ xaml_input::IRightTappedRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnRightTapped(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_RightTapped));

Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnHolding(_In_ xaml_input::IHoldingRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnHolding(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_Holding));

Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnManipulationStarted(_In_ xaml_input::IManipulationStartedRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnManipulationStarted(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_ManipulationStarted));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnManipulationCompleted(_In_ xaml_input::IManipulationCompletedRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnManipulationCompleted(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_ManipulationCompleted));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnKeyUp(_In_ IKeyRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    IFC(RichEditBoxGenerated::OnKeyUp(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_KeyUp));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnKeyDown(_In_ IKeyRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    IFC(RichEditBoxGenerated::OnKeyDown(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_KeyDown));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnGotFocus(_In_ xaml::IRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    IFC(RichEditBoxGenerated::OnGotFocus(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_GotFocus));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnLostFocus(_In_ xaml::IRoutedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    IFC(RichEditBoxGenerated::OnLostFocus(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::UIElement_LostFocus));

Cleanup:
    return hr;
}


//---------------------------------------------------------------------------
//
//  Synopsis:
//      Create RichEditBoxAutomationPeer to represent the RichEditBox.
//
//---------------------------------------------------------------------------
IFACEMETHODIMP RichEditBox::OnCreateAutomationPeer(_Outptr_ xaml_automation_peers::IAutomationPeer** ppAutomationPeer)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<xaml_automation_peers::IRichEditBoxAutomationPeer> spRichEditBoxAutomationPeer;
    ctl::ComPtr<xaml_automation_peers::IRichEditBoxAutomationPeerFactory> spRichEditBoxAPFactory;
    ctl::ComPtr<IActivationFactory> spActivationFactory;
    ctl::ComPtr<IInspectable> spInner;

    spActivationFactory.Attach(ctl::ActivationFactoryCreator<DirectUI::RichEditBoxAutomationPeerFactory>::CreateActivationFactory());
    IFC(spActivationFactory.As(&spRichEditBoxAPFactory));

    IFC(spRichEditBoxAPFactory.Cast<RichEditBoxAutomationPeerFactory>()->CreateInstanceWithOwner(this,
        NULL,
        &spInner,
        &spRichEditBoxAutomationPeer));
    IFC(spRichEditBoxAutomationPeer.CopyTo(ppAutomationPeer));

Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Returns a plain text string to provide a default AutomationProperties.Name
//      in the absence of an explicitly defined one
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::GetPlainText(_Out_ HSTRING* strPlainText)
{
    ctl::ComPtr<IInspectable> spHeader;
    *strPlainText = nullptr;
    XUINT32 pLength = 0;

    IFC_RETURN(get_Header(&spHeader));

    if (spHeader != nullptr)
    {
        IFC_RETURN(FrameworkElement::GetStringFromObject(spHeader.Get(), strPlainText));
        pLength = ::WindowsGetStringLen(*strPlainText); 
    }

    if (pLength == 0)
    {
        IFC_RETURN(get_PlaceholderText(strPlainText));
    }

    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, passes control to core layer.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::OnCharacterReceivedImpl(_In_ xaml_input::ICharacterReceivedRoutedEventArgs* pArgs)
{
    IFC_RETURN(TextBox::RaiseNative(this, ctl::as_iinspectable(pArgs), KnownEventIndex::UIElement_CharacterReceived));
    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Event handler override, raises event in the core layer
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::OnInheritedPropertyChanged(_In_ IInspectable* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnInheritedPropertyChanged(pArgs));
    IFC(TextBox::RaiseNative(this, pArgs, KnownEventIndex::Control_InheritedPropertyChanged));
Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      IsEnabled property changed override, raises event in the core layer
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::OnIsEnabledChanged(_In_ IsEnabledChangedEventArgs* pArgs)
{
    HRESULT hr = S_OK;
    IFC(RichEditBoxGenerated::OnIsEnabledChanged(pArgs));
    IFC(TextBox::RaiseNative(this, ctl::iinspectable_cast(pArgs), KnownEventIndex::Control_IsEnabledChanged));
Cleanup:
    RRETURN(hr);
}

_Check_return_ HRESULT RichEditBox::get_DocumentImpl(_COM_Outptr_ mut::ITextDocument** returnValue)
{
    *returnValue = nullptr;

    ctl::ComPtr<IUnknown> spDocument;
    IFC_RETURN(CoreImports::RichEditBox_GetDocument(GetHandle(), __uuidof(mut::ITextDocument), &spDocument));

    IFC_RETURN(spDocument.CopyTo(returnValue));

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::get_TextDocumentImpl(_COM_Outptr_ mut::ITextDocument** returnValue)
{
    IFC_RETURN(get_DocumentImpl(returnValue));

    return S_OK;
}

IFACEMETHODIMP RichEditBox::add_CandidateWindowBoundsChanged(_In_ wf::ITypedEventHandler<xaml_controls::RichEditBox*, xaml_controls::CandidateWindowBoundsChangedEventArgs*>* pValue, _Out_ EventRegistrationToken* ptToken)
{
    // This may fail when text services are not functioning
    // TODO: https://task.ms/1887013
    IGNOREHR(static_cast<CTextBoxBase*>(GetHandle())->EnableCandidateWindowBoundsTracking(EventHandle(KnownEventIndex::RichEditBox_CandidateWindowBoundsChanged)));
    return RichEditBoxGenerated::add_CandidateWindowBoundsChanged(pValue, ptToken);
}

//------------------------------------------------------------------------
//
//  Synopsis:
//      Navigates a hyperlink by invoking the Launcher
//
//------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::HandleHyperlinkNavigation(
    _In_reads_(cLinkText) WCHAR* pLinkText,
    XUINT32 cLinkText)
{
    ctl::ComPtr<wf::IUriRuntimeClassFactory> spUriFactory;
    IFC_RETURN(StaticStore::GetUriFactory(&spUriFactory));

    wrl_wrappers::HStringReference uriString(pLinkText);
    ctl::ComPtr<wf::IUriRuntimeClass> spUri;
    IFC_RETURN(spUriFactory->CreateUri(uriString.Get(), &spUri));

    IFC_RETURN(Launcher::TryInvokeLauncher(spUri.Get()));

    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      OnApplyTemplate callback from core, keeps templated parts around
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::OnApplyTemplateHandler(_In_ CDependencyObject *pNativeRichEditBox)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<DependencyObject> spPeer;
    ctl::ComPtr<IUIElement> spPlaceholderTextPresenter;
    RichEditBox* pRichEditBoxNoRef = NULL;
    ctl::ComPtr<mut::ITextRange> spTextRange;
    ctl::ComPtr<mut::ITextDocument> spTextDocument;
    INT32 storyLength = 0;

    //
    // Get the framework peer.
    //

    IFC(DXamlCore::GetCurrent()->GetPeer(pNativeRichEditBox, &spPeer));
    pRichEditBoxNoRef = spPeer.Cast<RichEditBox>();

    //
    // Cleanup any state from a previous template.
    //

    pRichEditBoxNoRef->ReleaseTemplateParts();

    IFC(pRichEditBoxNoRef->GetTemplatePart<IUIElement>(STR_LEN_PAIR(L"PlaceholderTextContentPresenter"), spPlaceholderTextPresenter.ReleaseAndGetAddressOf()));

    pRichEditBoxNoRef->SetPlaceholderTextPresenter(spPlaceholderTextPresenter.Get());

    IFC(pRichEditBoxNoRef->UpdateHeaderPresenterVisibility());

    IFC(pRichEditBoxNoRef->get_Document(&spTextDocument));
    IFC(spTextDocument->GetRange(0, 2, &spTextRange));
    IFC(spTextRange->get_StoryLength(&storyLength));

    // I'm unable to use IsEmpty() on the native peer to check if the RichEditBox is empty, so instead I use
    // the same logic, checking if storyLength is <= 1.
    IFC(pRichEditBoxNoRef->UpdatePlaceholderTextPresenterVisibility(storyLength <= 1));

Cleanup:
    if (pRichEditBoxNoRef)
    {
        pRichEditBoxNoRef->m_isInitializing = FALSE;
    }
    RRETURN(hr);
}

// static
_Check_return_ HRESULT RichEditBox::OnTextChangingHandler(_In_ CDependencyObject *pNativeRichEditBox, _In_ bool fTextChanged)
{
    ctl::ComPtr<DependencyObject> peer;
    IFC_RETURN(DXamlCore::GetCurrent()->TryGetPeer(pNativeRichEditBox, &peer));

    if (!peer)
    {
        // There is no need to fire the TextChanging event if there is no peer, since no one is listening
        return S_FALSE;
    }

    ctl::ComPtr<IRichEditBox> control;
    IFC_RETURN(peer.As(&control));
    IFCPTR_RETURN(control);

    ctl::ComPtr<RichEditBox> peerAsRichEditBox = control.Cast<RichEditBox>();

    if (!peerAsRichEditBox->m_textChangingEventArgs)
    {
        IFC_RETURN(ctl::make(&(peerAsRichEditBox->m_textChangingEventArgs)));
    }

    peerAsRichEditBox->m_textChangingEventArgs->put_IsContentChanging(fTextChanged);

    RichEditBox::TextChangingEventSourceType* eventSource = nullptr;
    IFC_RETURN(control.Cast<RichEditBox>()->GetTextChangingEventSourceNoRef(&eventSource));
    IFC_RETURN(eventSource->Raise(control.Get(), peerAsRichEditBox->m_textChangingEventArgs.Get()));

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::OnSelectionChangingHandler(
    _In_ CDependencyObject* const nativeRichEditBox,
    _In_ long selectionStart,
    _In_ long selectionLength,
    _Out_ BOOLEAN* wasCanceled)
{
    *wasCanceled = FALSE;

    ctl::ComPtr<DependencyObject> peer;
    IFC_RETURN(DXamlCore::GetCurrent()->TryGetPeer(nativeRichEditBox, &peer));

    if (!peer)
    {
        return S_OK;
    }

    ctl::ComPtr<IRichEditBox> richEditBox;
    IFC_RETURN(peer.As(&richEditBox));
    IFCPTR_RETURN(richEditBox);

    ctl::ComPtr<RichEditBox> peerAsRichEditBox;
    IFC_RETURN(peer.As(&peerAsRichEditBox));
    IFCPTR_RETURN(peerAsRichEditBox);

    if (!peerAsRichEditBox->m_selectionChangingEventArgs)
    {
        IFC_RETURN(ctl::make(&(peerAsRichEditBox->m_selectionChangingEventArgs)));
    }

    IFC_RETURN(peerAsRichEditBox->m_selectionChangingEventArgs->put_SelectionStart(selectionStart));
    IFC_RETURN(peerAsRichEditBox->m_selectionChangingEventArgs->put_SelectionLength(selectionLength));
    IFC_RETURN(peerAsRichEditBox->m_selectionChangingEventArgs->put_Cancel(FALSE));

    RichEditBox::SelectionChangingEventSourceType* eventSource = nullptr;
    IFC_RETURN(richEditBox.Cast<RichEditBox>()->GetSelectionChangingEventSourceNoRef(&eventSource));
    IFC_RETURN(eventSource->Raise(richEditBox.Get(), peerAsRichEditBox->m_selectionChangingEventArgs.Get()));

    IFC_RETURN(peerAsRichEditBox->m_selectionChangingEventArgs->get_Cancel(wasCanceled));

    return S_OK;
}
//---------------------------------------------------------------------------
//
//  Synopsis:
//      Prepare handlers.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::Initialize()
{
    HRESULT hr = S_OK;
    ctl::ComPtr<xaml::ISizeChangedEventHandler> spSizeChangedHandler;
    EventRegistrationToken sizeChangedToken;

    IFC(RichEditBoxGenerated::Initialize());

    spSizeChangedHandler.Attach(
        new ClassMemberEventHandler<
            RichEditBox,
            IRichEditBox,
            xaml::ISizeChangedEventHandler,
            IInspectable,
            xaml::ISizeChangedEventArgs>(this, &RichEditBox::OnSizeChanged, true /* subscribingToSelf */ ));
    IFC(add_SizeChanged(spSizeChangedHandler.Get(), &sizeChangedToken));

Cleanup:
    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      SizeChanged Handler
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::OnSizeChanged(
    _In_ IInspectable* pSender,
    _In_ xaml::ISizeChangedEventArgs* pArgs)
{
    HRESULT hr = S_OK;

    if (m_isAnimatingHeight)
    {
        goto Cleanup;
    }

    wf::Size previousSize;
    wf::Size newSize;

    // Get the sizes and set the animation values.
    IFC(pArgs->get_PreviousSize(&previousSize));
    IFC(pArgs->get_NewSize(&newSize));

    // Do not animate if the RichEditBox is setting its initial height.
    if (previousSize.Height == 0)
    {
        goto Cleanup;
    }

    // Make sure that we are not currently animating and that we do not animate a subpixel
    // Height change.
    if (DoubleUtil::Abs(newSize.Height - previousSize.Height) >= 1)
    {
        // Skip the animation if this control does not have focus.
        ctl::ComPtr<DependencyObject> spFocused;
        IFC(GetFocusedElement(&spFocused));
        if (spFocused.Get() != static_cast<DependencyObject*>(this))
        {
            goto Cleanup;
        }

        // Skip the animation if the current height is different from NaN.
        ctl::ComPtr<IInspectable> spSender(pSender);
        ctl::ComPtr<IFrameworkElement> spSenderAsFE;
        IFC(spSender.As(&spSenderAsFE));
        DOUBLE startHeight = 0.0;
        IFC(spSenderAsFE->get_Height(&startHeight));
        if (!DoubleUtil::IsNaN(startHeight))
        {
            goto Cleanup;
        }

        // Skip the animation when TextWrapping is turned off and AcceptsReturn is false.
        xaml::TextWrapping textWrapping = xaml::TextWrapping_NoWrap;
        IFC(get_TextWrapping(&textWrapping));
        BOOLEAN acceptsReturn = false;
        IFC(get_AcceptsReturn(&acceptsReturn));
        if (textWrapping == xaml::TextWrapping_NoWrap && !acceptsReturn)
        {
            goto Cleanup;
        }

        // Variables.
        ctl::ComPtr<IActivationFactory> spActivationFactory;
        ctl::ComPtr<xaml_animation::IStoryboardStatics> spStoryboardStatics;
        ctl::ComPtr<xaml::IDependencyObject> spSenderAsDO;

        ctl::ComPtr<Storyboard> spStoryboard;
        ctl::ComPtr<wfc::IVector<xaml_animation::Timeline*>> spTimelines;
        ctl::ComPtr<DoubleAnimation> spDoubleAnimation;

        ctl::ComPtr<IInspectable> spFrom;
        ctl::ComPtr<IInspectable> spTo;
        ctl::ComPtr<wf::IReference<DOUBLE>> spFromReference;
        ctl::ComPtr<wf::IReference<DOUBLE>> spToReference;

        wrl_wrappers::HStringReference strPropertyName(L"Height");

        // Set the duration for the animation.
        INT64 durationTime = 1000000L; // 100 ms.
        xaml::Duration duration = {{durationTime}, xaml::DurationType::DurationType_TimeSpan};

        // Get the statics
        spActivationFactory.Attach(ctl::ActivationFactoryCreator<StoryboardFactory>::CreateActivationFactory());
        IFC(spActivationFactory.As(&spStoryboardStatics));

        // Create the animation and the storyboard.
        IFC(ctl::make(&spDoubleAnimation));
        IFC(ctl::make(&spStoryboard));

        // Enable dependent animation, as we are animating height.
        IFC(spDoubleAnimation->put_EnableDependentAnimation(TRUE));
        IFC(spDoubleAnimation->put_Duration(duration));

        // Add the from/to properties to the animation.
        IFC(PropertyValue::CreateFromDouble(previousSize.Height, &spFrom));
        IFC(spFrom.As(&spFromReference));
        IFC(spDoubleAnimation->put_From(spFromReference.Get()));
        IFC(PropertyValue::CreateFromDouble(newSize.Height, &spTo));
        IFC(spTo.As(&spToReference));
        IFC(spDoubleAnimation->put_To(spToReference.Get()));

        // Set the targets.
        IFC(spSender.As(&spSenderAsDO));
        IFC(spStoryboardStatics->SetTargetProperty(spDoubleAnimation.Get(), strPropertyName.Get()));
        IFC(spStoryboardStatics->SetTarget(spDoubleAnimation.Get(), spSenderAsDO.Get()));

        // Add the double animation to the storyboard.
        IFC(spStoryboard->get_Children(&spTimelines));
        IFC(spTimelines->Append(spDoubleAnimation.Get()));

        // Add a completed handler.
        IFC(spStoryboard->add_Completed(Microsoft::WRL::Callback<wf::IEventHandler<IInspectable*>>(
            [this, spSenderAsFE](IInspectable* pSender, IInspectable* pArgs)
            {
                RRETURN(this->OnHeightAnimationCompleted(pSender, spSenderAsFE.Get()));
            }).Get(), &m_storyboardCompletedToken));

        // Start the storyboard and block animation events.
        IFC(spStoryboard->Begin());
        m_isAnimatingHeight = TRUE;

        // Prevent the caret from being brought into view until the animation is complete.
        static_cast<CRichEditBox*>(GetHandle())->DisableEnsureRectVisible();

        // Prevent this event from continuing to bubble up because we are animating from the
        // "old" value.
        IFC(static_cast<SizeChangedEventArgs*>(pArgs)->SetHandled(TRUE));
    }

Cleanup:
    RRETURN(hr);
}

_Check_return_ HRESULT RichEditBox::OnHeightAnimationCompleted(IInspectable* pSender, IFrameworkElement* pSenderAsFE)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<IInspectable> spSenderAsI (pSender);
    ctl::ComPtr<ITimeline> spSenderAsIT;
    CRichEditBox *pRichEditBoxCore = static_cast<CRichEditBox*>(GetHandle());

    // Set the height to NaN, as the "completion height" will
    // force the textbox to keep its current size.  This allows
    // the textbox to expand.
    IFC(pSenderAsFE->put_Height(DoubleUtil::NaN));

    IFC(spSenderAsI.As(&spSenderAsIT));
    IFC(spSenderAsIT->remove_Completed(m_storyboardCompletedToken));

    m_storyboardCompletedToken = EventRegistrationToken();

    IFC(pRichEditBoxCore->GetView()->UpdateCaretElement());
    IFC(pRichEditBoxCore->RaisePendingBringLastVisibleRectIntoView(TRUE /* forceIntoView */, false /* focusChanged */));

Cleanup:
    // Allow height to animate on a new size change (we
    // didn't get this event from the animation size change).
    this->m_isAnimatingHeight = FALSE;

    RRETURN(hr);
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Callback from core, toggles the visiblity of Placeholder Text
//      whenever text is changed.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::ShowPlaceholderTextHandler(_In_ CDependencyObject* pNativeRichEditBox, _In_ bool isEnabled)
{
    HRESULT hr = S_OK;
    ctl::ComPtr<DependencyObject> spPeer;
    RichEditBox* pRichEditBoxNoRef = NULL;

    //
    // Get the framework peer.
    //

    IFC(DXamlCore::GetCurrent()->GetPeer(pNativeRichEditBox, &spPeer));
    pRichEditBoxNoRef = spPeer.Cast<RichEditBox>();

    IFC(pRichEditBoxNoRef->UpdatePlaceholderTextPresenterVisibility(isEnabled));

Cleanup:
    return hr;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Releases resources associated with the current template.
//
//---------------------------------------------------------------------------
void RichEditBox::ReleaseTemplateParts()
{
    m_tpHeaderPresenter.Clear();
    m_tpPlaceholderTextPresenter.Clear();
    m_requiredHeaderPresenter.Clear();
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Updates the visibility of the Header property. If Header and Header
//      Template are not set, it should collapse the property.
//
//---------------------------------------------------------------------------
_Check_return_
HRESULT
RichEditBox::UpdateHeaderPresenterVisibility()
{
    ctl::ComPtr<xaml::IDataTemplate> spHeaderTemplate;
    ctl::ComPtr<IInspectable> spHeader;

    IFC_RETURN(get_HeaderTemplate(&spHeaderTemplate));
    IFC_RETURN(get_Header(&spHeader));

    IFC_RETURN(ConditionallyGetTemplatePartAndUpdateVisibility(
        XSTRING_PTR_EPHEMERAL(L"HeaderContentPresenter"),
        (spHeader || spHeaderTemplate),
        m_tpHeaderPresenter));

    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Updates PlaceholderText visibility whenever text is updated
//
//---------------------------------------------------------------------------
_Check_return_
HRESULT
RichEditBox::UpdatePlaceholderTextPresenterVisibility(_In_ bool isEnabled)
{
    if (m_tpPlaceholderTextPresenter.Get())
    {
        IFC_RETURN(TextBoxPlaceholderTextHelper::UpdatePlaceholderTextPresenterVisibility(
            this, m_tpPlaceholderTextPresenter.Get(), isEnabled));
    }
    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Handles the custom property changed event and calls OnPropertyChanged2
//      Methods.
//
//---------------------------------------------------------------------------
_Check_return_
HRESULT
RichEditBox::OnPropertyChanged2(_In_ const PropertyChangedParams& args)
{
    IFC_RETURN(RichEditBoxGenerated::OnPropertyChanged2(args));

    // We will ignore property changes during initialization and take care of them when we have a template.
    if (!m_isInitializing)
    {
        switch(args.m_pDP->GetIndex())
        {
            case KnownPropertyIndex::RichEditBox_Header:
            case KnownPropertyIndex::RichEditBox_HeaderTemplate:
                IFC_RETURN(UpdateHeaderPresenterVisibility());
                static_cast<CRichEditBox*>(GetHandle())->InvalidateView();
                break;
            case KnownPropertyIndex::RichEditBox_PlaceholderText:
                //UpdatePlaceholder visibility here
                IFC_RETURN(UpdatePlaceholderTextPresenterVisibility(
                    TextBoxPlaceholderTextHelper::ShouldMakePlaceholderTextVisible(
                        m_tpPlaceholderTextPresenter.Get(), this)));
                break;
            default:
                break;
        }
    }

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::GetLinguisticAlternativesAsyncImpl(_Outptr_ wf::IAsyncOperation<wfc::IVectorView<HSTRING>*>** ppReturnValue)
{
    Microsoft::WRL::ComPtr<TextAlternativesOperation> spLoadMoreItemsOperation;

    IFC_RETURN(Microsoft::WRL::MakeAndInitialize<TextAlternativesOperation>(&spLoadMoreItemsOperation));
    IFC_RETURN(spLoadMoreItemsOperation->Init(static_cast<CTextBoxBase*>(GetHandle())));
    IFC_RETURN(spLoadMoreItemsOperation->Start());

    IFC_RETURN(spLoadMoreItemsOperation.CopyTo(ppReturnValue));

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::OnContextMenuOpeningHandler(_In_ CDependencyObject* const pNativeRichEditBox, _In_ XFLOAT cursorLeft, _In_ XFLOAT cursorTop, _Out_ bool& handled)
{
    return (TextControlHelper::OnContextMenuOpeningHandler<IRichEditBox, RichEditBox>(pNativeRichEditBox, cursorLeft, cursorTop, handled));
}

_Check_return_ HRESULT RichEditBox::QueueUpdateSelectionFlyoutVisibility(_In_ CDependencyObject *pNativeRichEditBox)
{
    return TextControlHelper::QueueUpdateSelectionFlyoutVisibility<RichEditBox>(pNativeRichEditBox);
}

_Check_return_ HRESULT RichEditBox::UpdateSelectionFlyoutVisibility()
{
    return TextControlHelper::UpdateSelectionFlyoutVisibility<CRichEditBox>(this);
}

_Check_return_ HRESULT RichEditBox::GetRangeAsBlocksImpl(
    INT startPosition,
    INT endPosition,
    _Outptr_ wfc::IVector<xaml_docs::Block*>** ppReturnValue)
{
    IFCPTR_RETURN(ppReturnValue);
    *ppReturnValue = nullptr;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_DocumentImpl(&spDocument));

    xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;
    IGNOREHR(get_FlowDirection(&flowDirection));

    IFC_RETURN(RichTextDocumentBridge::ExtractBlocksFromDocument(spDocument.Get(), startPosition, endPosition, flowDirection, ppReturnValue));
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::ReplaceRangeWithBlocksImpl(
    INT startPosition,
    INT endPosition,
    _In_ wfc::IIterable<xaml_docs::Block*>* pBlocks)
{
    IFCPTR_RETURN(pBlocks);

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_DocumentImpl(&spDocument));

    xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;
    IGNOREHR(get_FlowDirection(&flowDirection));

    IFC_RETURN(RichTextDocumentBridge::ReplaceRangeWithBlocksInDocument(spDocument.Get(), startPosition, endPosition, pBlocks, flowDirection));
    return S_OK;
}

namespace
{
    constexpr WCHAR kObjectReplacementChar = L'\uFFFC';

    class ScopedUndoGroup
    {
    public:
        explicit ScopedUndoGroup(_In_ mut::ITextDocument* pDocument)
            : m_spDocument(pDocument)
        {
            if (m_spDocument && SUCCEEDED(m_spDocument->BeginUndoGroup()))
            {
                m_active = true;
            }
        }

        ~ScopedUndoGroup()
        {
            if (m_active && m_spDocument)
            {
                IGNOREHR(m_spDocument->EndUndoGroup());
            }
        }

        ScopedUndoGroup(const ScopedUndoGroup&) = delete;
        ScopedUndoGroup& operator=(const ScopedUndoGroup&) = delete;

    private:
        ctl::ComPtr<mut::ITextDocument> m_spDocument;
        bool m_active = false;
    };

    std::wstring EscapeXmlText(const std::wstring& input)
    {
        std::wstring out;
        out.reserve(input.size());
        for (WCHAR ch : input)
        {
            switch (ch)
            {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            default: out.push_back(ch); break;
            }
        }
        return out;
    }

    std::wstring EscapeXmlAttr(const std::wstring& input)
    {
        std::wstring out;
        out.reserve(input.size());
        for (WCHAR ch : input)
        {
            switch (ch)
            {
            case L'&': out += L"&amp;"; break;
            case L'<': out += L"&lt;"; break;
            case L'>': out += L"&gt;"; break;
            case L'"': out += L"&quot;"; break;
            default: out.push_back(ch); break;
            }
        }
        return out;
    }

    std::wstring FormatColorHex(const wu::Color& color)
    {
        WCHAR buf[16] = {};
        swprintf_s(buf, L"#%02X%02X%02X%02X", color.A, color.R, color.G, color.B);
        return buf;
    }

    std::wstring TrimWhitespace(const std::wstring& input)
    {
        size_t start = 0;
        while (start < input.size() && iswspace(input[start]))
        {
            ++start;
        }
        size_t end = input.size();
        while (end > start && iswspace(input[end - 1]))
        {
            --end;
        }
        return input.substr(start, end - start);
    }

    bool StartsWithElementTag(const std::wstring& str, const std::wstring& openTagPrefix)
    {
        if (str.size() < openTagPrefix.size() || str.compare(0, openTagPrefix.size(), openTagPrefix) != 0)
        {
            return false;
        }
        if (str.size() == openTagPrefix.size())
        {
            return true;
        }
        const WCHAR next = str[openTagPrefix.size()];
        return iswspace(next) != 0 || next == L'>' || next == L'/';
    }

    std::wstring EnsureXmlSpacePreserveOnRootTag(const std::wstring& xaml)
    {
        const size_t openTagEnd = xaml.find(L'>');
        if (openTagEnd == std::wstring::npos)
        {
            return xaml;
        }

        const std::wstring openTag = xaml.substr(0, openTagEnd + 1);
        if (openTag.find(L"xml:space") != std::wstring::npos)
        {
            return xaml;
        }

        const size_t insertPos = (openTagEnd > 0 && xaml[openTagEnd - 1] == L'/') ? (openTagEnd - 1) : openTagEnd;
        return xaml.substr(0, insertPos) + L" xml:space=\"preserve\"" + xaml.substr(insertPos);
    }

    std::wstring PrepareRichTextBlockXaml(const std::wstring& rawXaml, _Out_ bool* pIsEmptyDocument)
    {
        *pIsEmptyDocument = false;
        std::wstring trimmed = TrimWhitespace(rawXaml);
        if (trimmed.empty())
        {
            *pIsEmptyDocument = true;
            return L"";
        }

        if (StartsWithElementTag(trimmed, L"<RichTextBlock"))
        {
            return EnsureXmlSpacePreserveOnRootTag(trimmed);
        }

        if (StartsWithElementTag(trimmed, L"<Section"))
        {
            const size_t openTagEnd = trimmed.find(L'>');
            if (openTagEnd == std::wstring::npos)
            {
                return trimmed;
            }

            // Preserve all attributes and namespace declarations (e.g., xmlns, xmlns:x) on <Section>.
            std::wstring adapted = L"<RichTextBlock" + trimmed.substr(8);
            const bool isSelfClosing = (openTagEnd > 0 && trimmed[openTagEnd - 1] == L'/');
            if (!isSelfClosing)
            {
                const size_t closeTagStart = adapted.rfind(L"</Section>");
                if (closeTagStart != std::wstring::npos)
                {
                    adapted.replace(closeTagStart, 10, L"</RichTextBlock>");
                }
            }

            return EnsureXmlSpacePreserveOnRootTag(adapted);
        }

        if (StartsWithElementTag(trimmed, L"<Paragraph"))
        {
            return L"<RichTextBlock xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" xml:space=\"preserve\">" +
                trimmed +
                L"</RichTextBlock>";
        }

        return trimmed;
    }

    std::wstring FormatFontWeightAttr(UINT16 weight)
    {
        switch (weight)
        {
        case 400: return L"Normal";
        case 700: return L"Bold";
        case 600: return L"SemiBold";
        case 500: return L"Medium";
        case 300: return L"Light";
        case 200: return L"ExtraLight";
        case 100: return L"Thin";
        case 800: return L"ExtraBold";
        case 900: return L"Black";
        default: return std::to_wstring(weight);
        }
    }
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Spelling error query APIs backed by CTextBoxBase's EM_GETSPELLINGINFOFORCP.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::GetSpellingErrorSuggestionsImpl(
    _In_ INT32 position,
    _Outptr_ wfc::IVectorView<HSTRING>** ppReturnValue)
{
    IFCPTR_RETURN(ppReturnValue);
    *ppReturnValue = nullptr;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(RichTextDocumentBridge::GetDocumentLength(spDocument.Get(), &logicalLen));

    if (position < 0 || position > logicalLen)
    {
        IFC_RETURN(E_INVALIDARG);
    }

    wrl::ComPtr<wfci_::Vector<HSTRING>> spVector;
    IFC_RETURN(wfci_::Vector<HSTRING>::Make(&spVector));

    CTextBoxBase* pCore = static_cast<CTextBoxBase*>(GetHandle());
    GETCONTEXTMENUEX gcmex{};
    if (pCore && SUCCEEDED(pCore->GetSpellingInfoForPosition(position, gcmex)))
    {
        Microsoft::WRL::ComPtr<IEnumString> spSuggestions;
        spSuggestions.Attach(gcmex.pSpellingSuggestions);
        wil::unique_bstr bstrAutoCorrected(gcmex.bstrAutoCorrectedWord);

        if (spSuggestions && (gcmex.dwFlags & GCMF_SPELLING))
        {
            ULONG fetched = 0;
            wil::unique_cotaskmem_string suggestion;
            while (SUCCEEDED(spSuggestions->Next(1, &suggestion, &fetched)) && fetched == 1)
            {
                if (suggestion.get())
                {
                    wrl_wrappers::HString hstr;
                    IFC_RETURN(hstr.Set(suggestion.get()));
                    IFC_RETURN(spVector->Append(hstr.Get()));
                }
                suggestion.reset();
            }
        }
    }

    IFC_RETURN(spVector->GetView(ppReturnValue));
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::GetSpellingErrorRangeImpl(
    _In_ INT32 position,
    _Out_ xaml_docs::TextRange* pReturnValue)
{
    IFCPTR_RETURN(pReturnValue);
    *pReturnValue = { 0, 0 };

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(RichTextDocumentBridge::GetDocumentLength(spDocument.Get(), &logicalLen));

    if (position < 0 || position > logicalLen)
    {
        IFC_RETURN(E_INVALIDARG);
    }

    CTextBoxBase* pCore = static_cast<CTextBoxBase*>(GetHandle());
    GETCONTEXTMENUEX gcmex{};
    if (!pCore || FAILED(pCore->GetSpellingInfoForPosition(position, gcmex)))
    {
        return S_OK;
    }

    Microsoft::WRL::ComPtr<IEnumString> spSuggestions;
    spSuggestions.Attach(gcmex.pSpellingSuggestions);
    wil::unique_bstr bstrAutoCorrected(gcmex.bstrAutoCorrectedWord);

    if ((gcmex.dwFlags & (GCMF_SPELLING | GCMF_SPELLING_REPEATEDWORD)) == 0)
    {
        return S_OK;
    }

    if (gcmex.chrg.cpMax > gcmex.chrg.cpMin && gcmex.chrg.cpMin >= 0)
    {
        const INT32 start = std::min<INT32>(gcmex.chrg.cpMin, logicalLen);
        const INT32 end = std::min<INT32>(gcmex.chrg.cpMax, logicalLen);
        if (end > start)
        {
            pReturnValue->StartIndex = start;
            pReturnValue->Length = end - start;
            return S_OK;
        }
    }

    ctl::ComPtr<mut::ITextRange> spWordRange;
    IFC_RETURN(spDocument->GetRange(position, position, &spWordRange));
    INT32 delta = 0;
    IGNOREHR(spWordRange->Expand(mut::TextRangeUnit_Word, &delta));

    INT32 start = 0;
    INT32 end = 0;
    IFC_RETURN(spWordRange->get_StartPosition(&start));
    IFC_RETURN(spWordRange->get_EndPosition(&end));
    end = std::min<INT32>(end, logicalLen);

    if (end > start)
    {
        ctl::ComPtr<mut::ITextRange> spTrimRange;
        IFC_RETURN(spDocument->GetRange(start, end, &spTrimRange));
        wrl_wrappers::HString wordText;
        if (SUCCEEDED(spTrimRange->GetText(mut::TextGetOptions_None, wordText.GetAddressOf())) && wordText.Get())
        {
            UINT32 len = 0;
            LPCWSTR pBuf = wordText.GetRawBuffer(&len);
            while (len > 0 && iswspace(pBuf[len - 1]))
            {
                --len;
            }
            end = start + static_cast<INT32>(len);
        }
    }

    if (end > start)
    {
        pReturnValue->StartIndex = start;
        pReturnValue->Length = end - start;
    }

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::GetNextSpellingErrorPositionImpl(
    _In_ INT32 position,
    _In_ BOOLEAN forward,
    _Out_ INT32* pReturnValue)
{
    IFCPTR_RETURN(pReturnValue);
    *pReturnValue = -1;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(RichTextDocumentBridge::GetDocumentLength(spDocument.Get(), &logicalLen));

    if (position < 0 || position > logicalLen)
    {
        IFC_RETURN(E_INVALIDARG);
    }

    if (logicalLen == 0)
    {
        return S_OK;
    }

    CTextBoxBase* pCore = static_cast<CTextBoxBase*>(GetHandle());
    if (!pCore)
    {
        return S_OK;
    }

    auto hasSpellingErrorAt = [&](INT32 cp) -> bool
    {
        GETCONTEXTMENUEX gcmex{};
        if (FAILED(pCore->GetSpellingInfoForPosition(cp, gcmex)))
        {
            return false;
        }
        Microsoft::WRL::ComPtr<IEnumString> spSuggestions;
        spSuggestions.Attach(gcmex.pSpellingSuggestions);
        wil::unique_bstr bstrAutoCorrected(gcmex.bstrAutoCorrectedWord);
        return (gcmex.dwFlags & (GCMF_SPELLING | GCMF_SPELLING_REPEATEDWORD)) != 0;
    };

    ctl::ComPtr<mut::ITextRange> spFullRange;
    IFC_RETURN(spDocument->GetRange(0, logicalLen, &spFullRange));
    wrl_wrappers::HString fullText;
    IFC_RETURN(spFullRange->GetText(mut::TextGetOptions_None, fullText.GetAddressOf()));

    UINT32 textLen = 0;
    LPCWSTR pBuf = fullText.GetRawBuffer(&textLen);
    if (!pBuf || textLen == 0)
    {
        return S_OK;
    }

    std::vector<INT32> wordStarts;
    bool inWord = false;
    for (UINT32 i = 0; i < textLen; ++i)
    {
        const bool isWordChar = iswalnum(pBuf[i]) != 0 || pBuf[i] == L'\'';
        if (isWordChar && !inWord)
        {
            wordStarts.push_back(static_cast<INT32>(i));
            inWord = true;
        }
        else if (!isWordChar)
        {
            inWord = false;
        }
    }

    if (forward)
    {
        for (INT32 wordStart : wordStarts)
        {
            if (wordStart >= position && hasSpellingErrorAt(wordStart))
            {
                *pReturnValue = wordStart;
                return S_OK;
            }
        }
    }
    else
    {
        for (auto it = wordStarts.rbegin(); it != wordStarts.rend(); ++it)
        {
            if (*it < position && hasSpellingErrorAt(*it))
            {
                *pReturnValue = *it;
                return S_OK;
            }
        }
    }

    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Loads rich text XAML (<Section>, <RichTextBlock>, or <Paragraph> markup)
//      into RichEditBox.Document via RichTextDocumentBridge.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::LoadFromXamlImpl(_In_opt_ HSTRING xaml)
{
    UINT32 rawLen = 0;
    LPCWSTR pRaw = xaml ? WindowsGetStringRawBuffer(xaml, &rawLen) : nullptr;
    std::wstring rawStr(pRaw ? pRaw : L"", rawLen);

    bool isEmptyDocument = false;
    std::wstring preparedXaml = PrepareRichTextBlockXaml(rawStr, &isEmptyDocument);

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    if (isEmptyDocument)
    {
        ScopedUndoGroup undoGroup(spDocument.Get());
        wrl_wrappers::HStringReference emptyRef(L"");
        IFC_RETURN(spDocument->SetText(mut::TextSetOptions_None, emptyRef.Get()));
        return S_OK;
    }

    DXamlCore* pCore = DXamlCore::GetCurrent();
    IFCEXPECT_RETURN(pCore);

    CValue parsedVal;
    HRESULT parseHr = CoreImports::Host_CreateFromXaml(
        pCore->GetHandle(),
        static_cast<XUINT32>(preparedXaml.size()),
        preparedXaml.c_str(),
        TRUE /* bCreateNameScope */,
        TRUE /* bRequireDefaultNamespace */,
        FALSE /* bExpandTemplatesDuringParse */,
        &parsedVal);

    if (FAILED(parseHr))
    {
        IFC_RETURN(MAKE_HRESULT(SEVERITY_ERROR, FACILITY_XAML, E_XAMLPARSEFAILED));
    }

    ctl::ComPtr<IInspectable> spParsedObj;
    IFC_RETURN(CValueBoxer::UnboxObjectValue(&parsedVal, nullptr, &spParsedObj));

    ctl::ComPtr<xaml::IDependencyObject> spParsedDO;
    if (SUCCEEDED(spParsedObj.As(&spParsedDO)) && spParsedDO)
    {
        static_cast<DependencyObject*>(spParsedDO.Get())->UnpegNoRef();
    }

    ctl::ComPtr<xaml_controls::IRichTextBlock> spRichTextBlock;
    if (FAILED(spParsedObj.As(&spRichTextBlock)) || !spRichTextBlock)
    {
        IFC_RETURN(E_INVALIDARG);
    }

    ctl::ComPtr<wfc::IVector<xaml_docs::Block*>> spBlocks;
    IFC_RETURN(spRichTextBlock->get_Blocks(&spBlocks));

    ctl::ComPtr<wfc::IIterable<xaml_docs::Block*>> spBlocksIterable;
    IFC_RETURN(spBlocks.As(&spBlocksIterable));

    // Use this RichEditBox's FlowDirection (not the parsed RichTextBlock's) so alignment maps the same way as SaveToXaml.
    xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;
    IGNOREHR(get_FlowDirection(&flowDirection));

    IFC_RETURN(RichTextDocumentBridge::ReplaceRangeWithBlocksInDocument(
        spDocument.Get(),
        0,
        INT_MAX,
        spBlocksIterable.Get(),
        flowDirection,
        spRichTextBlock.Cast<RichTextBlock>()));

    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Serializes RichEditBox.Document into XAML <Section> rich-text markup
//      using RichTextDocumentBridge::ExtractBlocksFromDocument.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::SaveToXamlImpl(_Out_ HSTRING* pReturnValue)
{
    IFCPTR_RETURN(pReturnValue);
    *pReturnValue = nullptr;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(RichTextDocumentBridge::GetDocumentLength(spDocument.Get(), &logicalLen));

    // Reject documents containing embedded objects (such as images) rather than silently dropping them.
    if (logicalLen > 0)
    {
        ctl::ComPtr<mut::ITextRange> spFullRange;
        IFC_RETURN(spDocument->GetRange(0, logicalLen, &spFullRange));
        wrl_wrappers::HString fullText;
        IFC_RETURN(spFullRange->GetText(mut::TextGetOptions_None, fullText.GetAddressOf()));
        UINT32 textLen = 0;
        LPCWSTR pBuf = fullText.GetRawBuffer(&textLen);
        if (pBuf)
        {
            for (UINT32 i = 0; i < textLen; ++i)
            {
                if (pBuf[i] == kObjectReplacementChar)
                {
                    IFC_RETURN(E_NOTIMPL);
                }
            }
        }
    }

    ctl::ComPtr<mut::ITextCharacterFormat> spDefaultFormat;
    IFC_RETURN(spDocument->GetDefaultCharacterFormat(&spDefaultFormat));

    wrl_wrappers::HString defaultFontName;
    IGNOREHR(spDefaultFormat->get_Name(defaultFontName.GetAddressOf()));

    UINT16 defaultWeight = 400;
    INT32 rawDefWeight = 0;
    mut::FormatEffect defBold = mut::FormatEffect_Undefined;
    if (SUCCEEDED(spDefaultFormat->get_Weight(&rawDefWeight)) && rawDefWeight > 0 && rawDefWeight <= 999)
    {
        defaultWeight = static_cast<UINT16>(rawDefWeight);
    }
    else if (SUCCEEDED(spDefaultFormat->get_Bold(&defBold)) && defBold == mut::FormatEffect_On)
    {
        defaultWeight = 700;
    }

    wut::FontStyle defaultFontStyle = wut::FontStyle_Normal;
    mut::FormatEffect defItalic = mut::FormatEffect_Undefined;
    if (SUCCEEDED(spDefaultFormat->get_Italic(&defItalic)) && defItalic == mut::FormatEffect_On)
    {
        defaultFontStyle = wut::FontStyle_Italic;
    }
    else
    {
        wut::FontStyle fs = wut::FontStyle_Normal;
        if (SUCCEEDED(spDefaultFormat->get_FontStyle(&fs)) &&
            (fs == wut::FontStyle_Normal || fs == wut::FontStyle_Italic || fs == wut::FontStyle_Oblique))
        {
            defaultFontStyle = fs;
        }
    }

    wut::TextDecorations defaultDecorations = wut::TextDecorations_None;
    mut::UnderlineType defUnderline = mut::UnderlineType_Undefined;
    if (SUCCEEDED(spDefaultFormat->get_Underline(&defUnderline)) &&
        defUnderline != mut::UnderlineType_Undefined &&
        defUnderline != mut::UnderlineType_None)
    {
        defaultDecorations |= wut::TextDecorations_Underline;
    }
    mut::FormatEffect defStrike = mut::FormatEffect_Undefined;
    if (SUCCEEDED(spDefaultFormat->get_Strikethrough(&defStrike)) && defStrike == mut::FormatEffect_On)
    {
        defaultDecorations |= wut::TextDecorations_Strikethrough;
    }

    xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;
    IGNOREHR(get_FlowDirection(&flowDirection));

    ctl::ComPtr<wfc::IVector<xaml_docs::Block*>> spBlocks;
    IFC_RETURN(RichTextDocumentBridge::ExtractBlocksFromDocument(spDocument.Get(), 0, logicalLen, flowDirection, &spBlocks));

    std::wostringstream out;
    out << L"<Section xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\">";

    UINT32 blockCount = 0;
    IFC_RETURN(spBlocks->get_Size(&blockCount));

    if (blockCount == 0)
    {
        out << L"<Paragraph /></Section>";
        wrl_wrappers::HString result;
        IFC_RETURN(result.Set(out.str().c_str()));
        *pReturnValue = result.Detach();
        return S_OK;
    }

    std::function<HRESULT(wfc::IVector<xaml_docs::Inline*>*)> serializeInlines;
    serializeInlines = [&](wfc::IVector<xaml_docs::Inline*>* pInlines) -> HRESULT
    {
        UINT32 inlineCount = 0;
        IFC_RETURN(pInlines->get_Size(&inlineCount));

        for (UINT32 i = 0; i < inlineCount; ++i)
        {
            ctl::ComPtr<xaml_docs::IInline> spInline;
            IFC_RETURN(pInlines->GetAt(i, &spInline));
            if (!spInline)
            {
                continue;
            }

            ctl::ComPtr<xaml_docs::ILineBreak> spLineBreak;
            if (SUCCEEDED(spInline.As(&spLineBreak)) && spLineBreak)
            {
                out << L"<LineBreak />";
                continue;
            }

            ctl::ComPtr<xaml_docs::IHyperlink> spHyperlink;
            if (SUCCEEDED(spInline.As(&spHyperlink)) && spHyperlink)
            {
                out << L"<Hyperlink";
                ctl::ComPtr<wf::IUriRuntimeClass> spUri;
                if (SUCCEEDED(spHyperlink->get_NavigateUri(&spUri)) && spUri)
                {
                    wrl_wrappers::HString rawUri;
                    if (SUCCEEDED(spUri->get_AbsoluteUri(rawUri.GetAddressOf())) && rawUri.Get())
                    {
                        out << L" NavigateUri=\"" << EscapeXmlAttr(rawUri.GetRawBuffer(nullptr)) << L"\"";
                    }
                }
                out << L">";

                ctl::ComPtr<xaml_docs::ISpan> spLinkSpan;
                if (SUCCEEDED(spInline.As(&spLinkSpan)) && spLinkSpan)
                {
                    ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spLinkInlines;
                    IFC_RETURN(spLinkSpan->get_Inlines(&spLinkInlines));
                    IFC_RETURN(serializeInlines(spLinkInlines.Get()));
                }
                out << L"</Hyperlink>";
                continue;
            }

            ctl::ComPtr<xaml_docs::ISpan> spSpan;
            if (SUCCEEDED(spInline.As(&spSpan)) && spSpan)
            {
                ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spSpanInlines;
                IFC_RETURN(spSpan->get_Inlines(&spSpanInlines));
                IFC_RETURN(serializeInlines(spSpanInlines.Get()));
                continue;
            }

            ctl::ComPtr<xaml_docs::IRun> spRun;
            if (SUCCEEDED(spInline.As(&spRun)) && spRun)
            {
                wrl_wrappers::HString textHstr;
                IFC_RETURN(spRun->get_Text(textHstr.GetAddressOf()));
                UINT32 runLen = 0;
                LPCWSTR pRunText = textHstr.GetRawBuffer(&runLen);
                if (!pRunText || runLen == 0)
                {
                    continue;
                }

                ctl::ComPtr<xaml_docs::ITextElement> spTE;
                IFC_RETURN(spRun.As(&spTE));
                ctl::ComPtr<DependencyObject> spDO;
                IFC_RETURN(spRun.As(&spDO));
                CDependencyObject* pCoreDO = spDO->GetHandle();

                out << L"<Run";

                if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontFamily))
                {
                    ctl::ComPtr<xaml_media::IFontFamily> spFF;
                    if (SUCCEEDED(spTE->get_FontFamily(&spFF)) && spFF)
                    {
                        wrl_wrappers::HString ffName;
                        if (SUCCEEDED(spFF->get_Source(ffName.GetAddressOf())) && ffName.Get())
                        {
                            LPCWSTR pName = ffName.GetRawBuffer(nullptr);
                            LPCWSTR pDefName = defaultFontName.GetRawBuffer(nullptr);
                            if (pName && pName[0] != L'\0' && (!pDefName || wcscmp(pName, pDefName) != 0))
                            {
                                out << L" FontFamily=\"" << EscapeXmlAttr(pName) << L"\"";
                            }
                        }
                    }
                }

                // The bridge sets FontSize only when it differs from the document default, in logical DIPs.
                if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontSize))
                {
                    DOUBLE sizeDips = 0.0;
                    if (SUCCEEDED(spTE->get_FontSize(&sizeDips)) && sizeDips > 0.0)
                    {
                        out << L" FontSize=\"" << std::fixed << std::setprecision(2) << sizeDips << L"\"";
                    }
                }

                if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontWeight))
                {
                    wut::FontWeight fw{};
                    if (SUCCEEDED(spTE->get_FontWeight(&fw)) && fw.Weight > 0 &&
                        (fw.Weight != defaultWeight || fw.Weight != 400))
                    {
                        out << L" FontWeight=\"" << FormatFontWeightAttr(fw.Weight) << L"\"";
                    }
                }

                if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontStyle))
                {
                    wut::FontStyle fs = wut::FontStyle_Normal;
                    if (SUCCEEDED(spTE->get_FontStyle(&fs)) &&
                        (fs != defaultFontStyle || fs != wut::FontStyle_Normal))
                    {
                        switch (fs)
                        {
                        case wut::FontStyle_Italic: out << L" FontStyle=\"Italic\""; break;
                        case wut::FontStyle_Oblique: out << L" FontStyle=\"Oblique\""; break;
                        default: out << L" FontStyle=\"Normal\""; break;
                        }
                    }
                }

                if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_TextDecorations))
                {
                    wut::TextDecorations dec = wut::TextDecorations_None;
                    if (SUCCEEDED(spTE->get_TextDecorations(&dec)) &&
                        (dec != defaultDecorations || dec != wut::TextDecorations_None))
                    {
                        const bool hasU = (dec & wut::TextDecorations_Underline) != 0;
                        const bool hasS = (dec & wut::TextDecorations_Strikethrough) != 0;
                        if (hasU && hasS)
                        {
                            out << L" TextDecorations=\"Underline,Strikethrough\"";
                        }
                        else if (hasU)
                        {
                            out << L" TextDecorations=\"Underline\"";
                        }
                        else if (hasS)
                        {
                            out << L" TextDecorations=\"Strikethrough\"";
                        }
                        else
                        {
                            out << L" TextDecorations=\"None\"";
                        }
                    }
                }

                if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_Foreground))
                {
                    ctl::ComPtr<xaml_media::IBrush> spBrush;
                    if (SUCCEEDED(spTE->get_Foreground(&spBrush)) && spBrush)
                    {
                        ctl::ComPtr<xaml_media::ISolidColorBrush> spSolid;
                        if (SUCCEEDED(spBrush.As(&spSolid)) && spSolid)
                        {
                            wu::Color fg{};
                            if (SUCCEEDED(spSolid->get_Color(&fg)) && fg.A != 0)
                            {
                                out << L" Foreground=\"" << FormatColorHex(fg) << L"\"";
                            }
                        }
                    }
                }

                out << L">" << EscapeXmlText(std::wstring(pRunText, runLen)) << L"</Run>";
            }
        }

        return S_OK;
    };

    for (UINT32 b = 0; b < blockCount; ++b)
    {
        ctl::ComPtr<xaml_docs::IBlock> spBlock;
        IFC_RETURN(spBlocks->GetAt(b, &spBlock));
        if (!spBlock)
        {
            continue;
        }

        ctl::ComPtr<xaml_docs::IParagraph> spParagraph;
        if (FAILED(spBlock.As(&spParagraph)) || !spParagraph)
        {
            continue;
        }

        out << L"<Paragraph";
        xaml::TextAlignment align = xaml::TextAlignment_DetectFromContent;
        if (SUCCEEDED(spBlock->get_TextAlignment(&align)))
        {
            switch (align)
            {
            case xaml::TextAlignment_Center: out << L" TextAlignment=\"Center\""; break;
            case xaml::TextAlignment_Right: out << L" TextAlignment=\"Right\""; break;
            case xaml::TextAlignment_Justify: out << L" TextAlignment=\"Justify\""; break;
            case xaml::TextAlignment_Left:
                // Under RightToLeft, Left is the visually right-aligned start edge, so the paragraph default can't stand in for it.
                if (flowDirection == xaml::FlowDirection_RightToLeft)
                {
                    out << L" TextAlignment=\"Left\"";
                }
                break;
            default: break;
            }
        }
        out << L">";

        ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spInlines;
        IFC_RETURN(spParagraph->get_Inlines(&spInlines));
        IFC_RETURN(serializeInlines(spInlines.Get()));

        out << L"</Paragraph>";
    }

    out << L"</Section>";

    wrl_wrappers::HString result;
    IFC_RETURN(result.Set(out.str().c_str()));
    *pReturnValue = result.Detach();
    return S_OK;
}