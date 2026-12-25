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
#include "Launcher.h"
#include "TextBoxView.h"
#include "Border.g.h"
#include "Canvas.g.h"
#include "Grid.g.h"
#include "ScrollViewer.g.h"
#include "RectangleGeometry.g.h"
#include "RichTextBlock.g.h"
#include "Paragraph.g.h"
#include "Run.g.h"
#include "Bold.g.h"
#include "Italic.g.h"
#include "Underline.g.h"
#include "Span.g.h"
#include "Hyperlink.g.h"
#include "LineBreak.g.h"
#include "InlineUIContainer.g.h"
#include "SolidColorBrush.g.h"
#include "VisualTreeHelper.h"
#include <windowscollections.h>
#include <TrackerCollections.h>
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
    m_inlineUIElements.clear();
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
    DXamlCore* pCore = DXamlCore::GetCurrent();
    if (pCore && !pCore->IsShuttingDown())
    {
        UnsubscribeInlineEvents();
        CleanupInlineUIElements(false /* removeFromDocument */);
    }
    else
    {
        m_inlineUIElements.clear();
    }
    m_tpInlineOverlayCanvas.Clear();
    m_tpContentScrollViewer.Clear();
    m_tpInlineOverlayClip.Clear();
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
            case KnownPropertyIndex::RichEditBox_IsDocumentEnabled:
            case KnownPropertyIndex::RichEditBox_IsReadOnly:
                IFC_RETURN(UpdateInlineUIElementHitTesting());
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

namespace
{
    constexpr FLOAT kDipsPerPoint = 96.0f / 72.0f;
    constexpr FLOAT kPointsPerDip = 72.0f / 96.0f;
    constexpr FLOAT kTomUndefinedFloatThreshold = -9999990.0f;
    constexpr WCHAR kObjectReplacementChar = L'\uFFFC';
    constexpr WCHAR kInlineUIElementTagPrefix[] = L"__WinUI_InlineUIElement_";

    // Minimal valid 1x1 transparent PNG (67 bytes) used as an invisible layout-reserving
    // inline placeholder in RichEdit for embedded XAML UIElements.
    constexpr BYTE kTransparentPng1x1[] =
    {
        0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,
        0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
        0x08, 0x06, 0x00, 0x00, 0x00, 0x1F, 0x15, 0xC4,
        0x89, 0x00, 0x00, 0x00, 0x0A, 0x49, 0x44, 0x41,
        0x54, 0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00,
        0x05, 0x00, 0x01, 0x0D, 0x0A, 0x2D, 0xB4, 0x00,
        0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE,
        0x42, 0x60, 0x82
    };

    class ScopedUndoGroup
    {
    public:
        explicit ScopedUndoGroup(_In_ mut::ITextDocument* pDocument)
            : m_spDocument(pDocument)
        {
            if (m_spDocument)
            {
                if (SUCCEEDED(m_spDocument->BeginUndoGroup()))
                {
                    m_active = true;
                }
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

    _Check_return_ HRESULT GetLogicalDocumentLength(_In_ mut::ITextDocument* pDocument, _Out_ INT32* pLength)
    {
        *pLength = 0;
        ctl::ComPtr<mut::ITextRange> spRange;
        IFC_RETURN(pDocument->GetRange(0, 0, &spRange));
        INT32 storyLength = 0;
        IFC_RETURN(spRange->get_StoryLength(&storyLength));
        *pLength = storyLength > 1 ? storyLength - 1 : 0;
        return S_OK;
    }

    _Check_return_ HRESULT CreateTransparentPngStream(
        _Outptr_ ABI::Windows::Storage::Streams::IRandomAccessStream** ppStream)
    {
        *ppStream = nullptr;

        HGLOBAL hGlobal = ::GlobalAlloc(GMEM_MOVEABLE, sizeof(kTransparentPng1x1));
        IFCOOM_RETURN(hGlobal);

        void* pMem = ::GlobalLock(hGlobal);
        if (!pMem)
        {
            ::GlobalFree(hGlobal);
            return E_OUTOFMEMORY;
        }
        memcpy(pMem, kTransparentPng1x1, sizeof(kTransparentPng1x1));
        ::GlobalUnlock(hGlobal);

        Microsoft::WRL::ComPtr<IStream> spIStream;
        HRESULT hr = ::CreateStreamOnHGlobal(hGlobal, TRUE /* fDeleteOnRelease */, &spIStream);
        if (FAILED(hr))
        {
            ::GlobalFree(hGlobal);
            IFC_RETURN(hr);
        }

        using PFN_CreateRandomAccessStreamOverStream = HRESULT(WINAPI*)(IStream*, DWORD, REFIID, void**);
        static HMODULE s_hShcore = ::LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        static PFN_CreateRandomAccessStreamOverStream s_pfnCreateStream = s_hShcore
            ? reinterpret_cast<PFN_CreateRandomAccessStreamOverStream>(::GetProcAddress(s_hShcore, "CreateRandomAccessStreamOverStream"))
            : nullptr;

        if (!s_pfnCreateStream)
        {
            IFC_RETURN(E_NOTIMPL);
        }

        IFC_RETURN(s_pfnCreateStream(
            spIStream.Get(),
            0 /* BSOS_DEFAULT */,
            IID_PPV_ARGS(ppStream)));

        return S_OK;
    }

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

    std::wstring StripLinkQuotes(const std::wstring& link)
    {
        if (link.size() >= 2 && link.front() == L'"' && link.back() == L'"')
        {
            return link.substr(1, link.size() - 2);
        }
        return link;
    }

    std::wstring FormatColorHex(const wu::Color& color)
    {
        WCHAR buf[16] = {};
        swprintf_s(buf, L"#%02X%02X%02X%02X", color.A, color.R, color.G, color.B);
        return buf;
    }

    struct InheritedTextStyle
    {
        bool hasFontFamily = false;
        std::wstring fontFamily;
        bool hasFontSize = false;
        FLOAT fontSizeDips = 0.0f;
        bool hasBold = false;
        bool isBold = false;
        bool hasItalic = false;
        bool isItalic = false;
        bool hasUnderline = false;
        bool isUnderline = false;
        bool hasStrikethrough = false;
        bool isStrikethrough = false;
        bool hasForeground = false;
        wu::Color foregroundColor{};
    };

    _Check_return_ HRESULT ReadTextElementLocalStyle(
        _In_ xaml_docs::ITextElement* pTextElement,
        _Inout_ InheritedTextStyle& style)
    {
        ctl::ComPtr<xaml::IDependencyObject> spDO;
        IFC_RETURN(ctl::do_query_interface(spDO, pTextElement));

        ctl::ComPtr<IInspectable> spUnsetValue;
        IFC_RETURN(DependencyPropertyFactory::GetUnsetValue(&spUnsetValue));

        auto isLocallySet = [&](KnownPropertyIndex propIndex) -> bool
        {
            const CDependencyProperty* pDP = MetadataAPI::GetDependencyPropertyByIndex(propIndex);
            if (!pDP)
            {
                return false;
            }
            ctl::ComPtr<xaml::IDependencyProperty> spProp;
            if (FAILED(MetadataAPI::GetIDependencyProperty(propIndex, &spProp)) || !spProp)
            {
                return false;
            }
            ctl::ComPtr<IInspectable> spLocal;
            if (FAILED(spDO->ReadLocalValue(spProp.Get(), &spLocal)))
            {
                return false;
            }
            return spLocal.Get() != spUnsetValue.Get();
        };

        if (isLocallySet(KnownPropertyIndex::TextElement_FontFamily))
        {
            ctl::ComPtr<xaml_media::IFontFamily> spFontFamily;
            if (SUCCEEDED(pTextElement->get_FontFamily(&spFontFamily)) && spFontFamily)
            {
                wrl_wrappers::HString source;
                if (SUCCEEDED(spFontFamily->get_Source(source.GetAddressOf())) && source.Get())
                {
                    style.hasFontFamily = true;
                    style.fontFamily = source.GetRawBuffer(nullptr);
                }
            }
        }

        if (isLocallySet(KnownPropertyIndex::TextElement_FontSize))
        {
            DOUBLE fontSize = 0.0;
            if (SUCCEEDED(pTextElement->get_FontSize(&fontSize)) && fontSize > 0.0)
            {
                style.hasFontSize = true;
                style.fontSizeDips = static_cast<FLOAT>(fontSize);
            }
        }

        if (isLocallySet(KnownPropertyIndex::TextElement_FontWeight))
        {
            wut::FontWeight weight{};
            if (SUCCEEDED(pTextElement->get_FontWeight(&weight)))
            {
                style.hasBold = true;
                style.isBold = (weight.Weight >= 600);
            }
        }

        if (isLocallySet(KnownPropertyIndex::TextElement_FontStyle))
        {
            wut::FontStyle fontStyle = wut::FontStyle_Normal;
            if (SUCCEEDED(pTextElement->get_FontStyle(&fontStyle)))
            {
                style.hasItalic = true;
                style.isItalic = (fontStyle == wut::FontStyle_Italic || fontStyle == wut::FontStyle_Oblique);
            }
        }

        if (isLocallySet(KnownPropertyIndex::TextElement_Foreground))
        {
            ctl::ComPtr<xaml_media::IBrush> spBrush;
            if (SUCCEEDED(pTextElement->get_Foreground(&spBrush)) && spBrush)
            {
                ctl::ComPtr<xaml_media::ISolidColorBrush> spSolid;
                if (SUCCEEDED(spBrush.As(&spSolid)) && spSolid)
                {
                    wu::Color color{};
                    if (SUCCEEDED(spSolid->get_Color(&color)))
                    {
                        style.hasForeground = true;
                        style.foregroundColor = color;
                    }
                }
            }
        }

        if (isLocallySet(KnownPropertyIndex::TextElement_TextDecorations))
        {
            wut::TextDecorations decorations = wut::TextDecorations_None;
            if (SUCCEEDED(pTextElement->get_TextDecorations(&decorations)))
            {
                style.hasUnderline = true;
                style.isUnderline = (static_cast<UINT32>(decorations) & static_cast<UINT32>(wut::TextDecorations_Underline)) != 0;
                style.hasStrikethrough = true;
                style.isStrikethrough = (static_cast<UINT32>(decorations) & static_cast<UINT32>(wut::TextDecorations_Strikethrough)) != 0;
            }
        }

        return S_OK;
    }

    _Check_return_ HRESULT ApplyStyleToRange(
        _In_ mut::ITextDocument* pDocument,
        _In_ mut::ITextRange* pRange,
        _In_ const InheritedTextStyle& style)
    {
        ctl::ComPtr<mut::ITextCharacterFormat> spDefaultFormat;
        IFC_RETURN(pDocument->GetDefaultCharacterFormat(&spDefaultFormat));

        ctl::ComPtr<mut::ITextCharacterFormat> spFormat;
        IFC_RETURN(spDefaultFormat->GetClone(&spFormat));

        if (style.hasFontFamily && !style.fontFamily.empty())
        {
            wrl_wrappers::HStringReference nameRef(style.fontFamily.c_str());
            IFC_RETURN(spFormat->put_Name(nameRef.Get()));
        }

        if (style.hasFontSize && style.fontSizeDips > 0.0f)
        {
            IFC_RETURN(spFormat->put_Size(style.fontSizeDips * kPointsPerDip));
        }

        if (style.hasBold)
        {
            IFC_RETURN(spFormat->put_Bold(style.isBold ? mut::FormatEffect_On : mut::FormatEffect_Off));
        }

        if (style.hasItalic)
        {
            IFC_RETURN(spFormat->put_Italic(style.isItalic ? mut::FormatEffect_On : mut::FormatEffect_Off));
        }

        if (style.hasUnderline)
        {
            IFC_RETURN(spFormat->put_Underline(style.isUnderline ? mut::UnderlineType_Single : mut::UnderlineType_None));
        }

        if (style.hasStrikethrough)
        {
            IFC_RETURN(spFormat->put_Strikethrough(style.isStrikethrough ? mut::FormatEffect_On : mut::FormatEffect_Off));
        }

        if (style.hasForeground)
        {
            IFC_RETURN(spFormat->put_ForegroundColor(style.foregroundColor));
        }

        IFC_RETURN(pRange->put_CharacterFormat(spFormat.Get()));
        return S_OK;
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

    std::wstring PrepareRichTextBlockXaml(const std::wstring& rawXaml, _Out_ bool* pIsEmptyDocument)
    {
        *pIsEmptyDocument = false;
        std::wstring trimmed = TrimWhitespace(rawXaml);
        if (trimmed.empty())
        {
            *pIsEmptyDocument = true;
            return L"";
        }

        constexpr LPCWSTR kRichTextBlockOpen = L"<RichTextBlock xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" xml:space=\"preserve\">";
        constexpr LPCWSTR kRichTextBlockClose = L"</RichTextBlock>";

        if (trimmed.rfind(L"<RichTextBlock", 0) == 0)
        {
            return trimmed;
        }

        if (trimmed.rfind(L"<Section", 0) == 0)
        {
            size_t openTagEnd = trimmed.find(L'>');
            if (openTagEnd == std::wstring::npos)
            {
                return trimmed;
            }
            if (openTagEnd > 0 && trimmed[openTagEnd - 1] == L'/')
            {
                *pIsEmptyDocument = true;
                return L"";
            }
            size_t closeTagStart = trimmed.rfind(L"</Section>");
            if (closeTagStart == std::wstring::npos || closeTagStart <= openTagEnd)
            {
                return trimmed;
            }
            std::wstring inner = TrimWhitespace(trimmed.substr(openTagEnd + 1, closeTagStart - (openTagEnd + 1)));
            if (inner.empty())
            {
                *pIsEmptyDocument = true;
                return L"";
            }
            return std::wstring(kRichTextBlockOpen) + inner + kRichTextBlockClose;
        }

        if (trimmed.rfind(L"<Paragraph", 0) == 0)
        {
            return std::wstring(kRichTextBlockOpen) + trimmed + kRichTextBlockClose;
        }

        return trimmed;
    }

    bool IsCharFormatEqual(
        _In_ mut::ITextCharacterFormat* pA,
        _In_ mut::ITextCharacterFormat* pB)
    {
        BOOLEAN equal = FALSE;
        if (SUCCEEDED(pA->IsEqual(pB, &equal)))
        {
            return equal != FALSE;
        }
        return false;
    }
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Ensures the overlay Canvas used to host embedded inline UIElements is
//      attached as a sibling of ContentElement in the control template.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::EnsureInlineUIElementHost()
{
    if (m_tpInlineOverlayCanvas)
    {
        return S_OK;
    }

    ctl::ComPtr<xaml::IUIElement> spContentElement;
    IFC_RETURN(GetTemplatePart<xaml::IUIElement>(STR_LEN_PAIR(L"ContentElement"), spContentElement.ReleaseAndGetAddressOf()));
    if (!spContentElement)
    {
        return S_OK;
    }

    ctl::ComPtr<xaml::IDependencyObject> spContentDO;
    IFC_RETURN(spContentElement.As(&spContentDO));

    ctl::ComPtr<xaml::IDependencyObject> spParentDO;
    IFC_RETURN(VisualTreeHelper::GetParentStatic(spContentDO.Get(), &spParentDO));
    if (!spParentDO)
    {
        return S_OK;
    }

    ctl::ComPtr<xaml_controls::IPanel> spParentPanel;
    if (FAILED(spParentDO.As(&spParentPanel)) || !spParentPanel)
    {
        return S_OK;
    }

    ctl::ComPtr<Canvas> spCanvas;
    IFC_RETURN(ctl::make(&spCanvas));

    ctl::ComPtr<xaml_controls::ICanvas> spICanvas;
    IFC_RETURN(spCanvas.As(&spICanvas));

    ctl::ComPtr<xaml::IFrameworkElement> spCanvasFE;
    IFC_RETURN(spCanvas.As(&spCanvasFE));
    IFC_RETURN(spCanvasFE->put_HorizontalAlignment(xaml::HorizontalAlignment_Stretch));
    IFC_RETURN(spCanvasFE->put_VerticalAlignment(xaml::VerticalAlignment_Stretch));

    // Mirror ContentElement's Grid placement and Margin so coordinates align cleanly.
    DependencyObject* pContentDO = static_cast<DependencyObject*>(spContentDO.Get());
    DependencyObject* pCanvasDO = static_cast<DependencyObject*>(spCanvas.Get());

    INT32 gridRow = 0;
    INT32 gridCol = 0;
    INT32 gridRowSpan = 1;
    INT32 gridColSpan = 1;
    if (SUCCEEDED(pContentDO->GetValueByKnownIndex(KnownPropertyIndex::Grid_Row, &gridRow)))
    {
        IFC_RETURN(pCanvasDO->SetValueByKnownIndex(KnownPropertyIndex::Grid_Row, gridRow));
    }
    if (SUCCEEDED(pContentDO->GetValueByKnownIndex(KnownPropertyIndex::Grid_Column, &gridCol)))
    {
        IFC_RETURN(pCanvasDO->SetValueByKnownIndex(KnownPropertyIndex::Grid_Column, gridCol));
    }
    if (SUCCEEDED(pContentDO->GetValueByKnownIndex(KnownPropertyIndex::Grid_RowSpan, &gridRowSpan)))
    {
        IFC_RETURN(pCanvasDO->SetValueByKnownIndex(KnownPropertyIndex::Grid_RowSpan, gridRowSpan));
    }
    if (SUCCEEDED(pContentDO->GetValueByKnownIndex(KnownPropertyIndex::Grid_ColumnSpan, &gridColSpan)))
    {
        IFC_RETURN(pCanvasDO->SetValueByKnownIndex(KnownPropertyIndex::Grid_ColumnSpan, gridColSpan));
    }

    ctl::ComPtr<xaml::IFrameworkElement> spContentFE;
    if (SUCCEEDED(spContentElement.As(&spContentFE)) && spContentFE)
    {
        xaml::Thickness contentMargin{};
        if (SUCCEEDED(spContentFE->get_Margin(&contentMargin)))
        {
            IFC_RETURN(spCanvasFE->put_Margin(contentMargin));
        }
    }

    // Create a clip geometry sized to ContentElement so scrolled inline controls clip at the viewport.
    ctl::ComPtr<RectangleGeometry> spClipGeometry;
    IFC_RETURN(ctl::make(&spClipGeometry));
    ctl::ComPtr<xaml_media::IRectangleGeometry> spIRectClip;
    IFC_RETURN(spClipGeometry.As(&spIRectClip));
    ctl::ComPtr<xaml::IUIElement> spCanvasUIE;
    IFC_RETURN(spCanvas.As(&spCanvasUIE));
    IFC_RETURN(spCanvasUIE->put_Clip(spIRectClip.Get()));

    ctl::ComPtr<wfc::IVector<xaml::UIElement*>> spChildren;
    IFC_RETURN(spParentPanel->get_Children(&spChildren));
    IFC_RETURN(spChildren->Append(spCanvasUIE.Get()));

    SetPtrValue(m_tpInlineOverlayCanvas, spICanvas.Get());
    SetPtrValue(m_tpInlineOverlayClip, spIRectClip.Get());

    ctl::ComPtr<xaml_controls::IScrollViewer> spScrollViewer;
    if (SUCCEEDED(spContentElement.As(&spScrollViewer)) && spScrollViewer)
    {
        SetPtrValue(m_tpContentScrollViewer, spScrollViewer.Get());

        ctl::WeakRefPtr weakThis;
        IFC_RETURN(ctl::AsWeak(this, &weakThis));

        if (m_inlineScrollViewChangedToken.value == 0)
        {
            IFC_RETURN(spScrollViewer->add_ViewChanged(
                Microsoft::WRL::Callback<wf::IEventHandler<xaml_controls::ScrollViewerViewChangedEventArgs*>>(
                    [weakThis](IInspectable*, xaml_controls::IScrollViewerViewChangedEventArgs*) mutable -> HRESULT
                    {
                        ctl::ComPtr<RichEditBox> spThis;
                        if (SUCCEEDED(weakThis.As(&spThis)) && spThis)
                        {
                            IGNOREHR(spThis->SyncInlineUIElements());
                        }
                        return S_OK;
                    }).Get(),
                &m_inlineScrollViewChangedToken));
        }

        ctl::ComPtr<xaml::IFrameworkElement> spScrollFE;
        if (SUCCEEDED(spScrollViewer.As(&spScrollFE)) && spScrollFE && m_inlineScrollSizeChangedToken.value == 0)
        {
            IFC_RETURN(spScrollFE->add_SizeChanged(
                Microsoft::WRL::Callback<xaml::ISizeChangedEventHandler>(
                    [weakThis](IInspectable*, xaml::ISizeChangedEventArgs*) mutable -> HRESULT
                    {
                        ctl::ComPtr<RichEditBox> spThis;
                        if (SUCCEEDED(weakThis.As(&spThis)) && spThis)
                        {
                            IGNOREHR(spThis->UpdateInlineOverlayClip());
                            IGNOREHR(spThis->SyncInlineUIElements());
                        }
                        return S_OK;
                    }).Get(),
                &m_inlineScrollSizeChangedToken));
        }
    }

    ctl::WeakRefPtr weakThis;
    IFC_RETURN(ctl::AsWeak(this, &weakThis));

    if (m_inlineTextChangedToken.value == 0)
    {
        IFC_RETURN(add_TextChanged(
            Microsoft::WRL::Callback<xaml::IRoutedEventHandler>(
                [weakThis](IInspectable*, xaml::IRoutedEventArgs*) mutable -> HRESULT
                {
                    ctl::ComPtr<RichEditBox> spThis;
                    if (SUCCEEDED(weakThis.As(&spThis)) && spThis && !spThis->m_inlineUIElements.empty())
                    {
                        IGNOREHR(spThis->SyncInlineUIElements());
                    }
                    return S_OK;
                }).Get(),
            &m_inlineTextChangedToken));
    }

    if (m_inlineLayoutUpdatedToken.value == 0)
    {
        IFC_RETURN(add_LayoutUpdated(
            Microsoft::WRL::Callback<wf::IEventHandler<IInspectable*>>(
                [weakThis](IInspectable*, IInspectable*) mutable -> HRESULT
                {
                    ctl::ComPtr<RichEditBox> spThis;
                    if (SUCCEEDED(weakThis.As(&spThis)) && spThis && !spThis->m_inlineUIElements.empty())
                    {
                        IGNOREHR(spThis->UpdateInlineOverlayClip());
                        IGNOREHR(spThis->SyncInlineUIElements());
                    }
                    return S_OK;
                }).Get(),
            &m_inlineLayoutUpdatedToken));
    }

    IFC_RETURN(UpdateInlineOverlayClip());
    return S_OK;
}

void RichEditBox::UnsubscribeInlineEvents()
{
    if (m_inlineTextChangedToken.value != 0)
    {
        IGNOREHR(remove_TextChanged(m_inlineTextChangedToken));
        m_inlineTextChangedToken.value = 0;
    }

    if (m_inlineLayoutUpdatedToken.value != 0)
    {
        IGNOREHR(remove_LayoutUpdated(m_inlineLayoutUpdatedToken));
        m_inlineLayoutUpdatedToken.value = 0;
    }

    if (m_tpContentScrollViewer)
    {
        if (m_inlineScrollViewChangedToken.value != 0)
        {
            IGNOREHR(m_tpContentScrollViewer->remove_ViewChanged(m_inlineScrollViewChangedToken));
            m_inlineScrollViewChangedToken.value = 0;
        }
        if (m_inlineScrollSizeChangedToken.value != 0)
        {
            ctl::ComPtr<xaml::IFrameworkElement> spScrollFE;
            if (SUCCEEDED(m_tpContentScrollViewer.As(&spScrollFE)) && spScrollFE)
            {
                IGNOREHR(spScrollFE->remove_SizeChanged(m_inlineScrollSizeChangedToken));
            }
            m_inlineScrollSizeChangedToken.value = 0;
        }
    }
}

void RichEditBox::DetachInlineUIElementEntry(_Inout_ InlineUIElementEntry& entry)
{
    ctl::ComPtr<xaml_controls::IBorder> spBorder;
    if (SUCCEEDED(entry.hostBorderWeakRef.As(&spBorder)) && spBorder)
    {
        IGNOREHR(spBorder->put_Child(nullptr));

        if (m_tpInlineOverlayCanvas)
        {
            ctl::ComPtr<xaml_controls::IPanel> spCanvasPanel;
            ctl::ComPtr<wfc::IVector<xaml::UIElement*>> spChildren;
            ctl::ComPtr<xaml::IUIElement> spBorderUIE;
            if (SUCCEEDED(m_tpInlineOverlayCanvas.As(&spCanvasPanel)) && spCanvasPanel &&
                SUCCEEDED(spCanvasPanel->get_Children(&spChildren)) && spChildren &&
                SUCCEEDED(spBorder.As(&spBorderUIE)) && spBorderUIE)
            {
                UINT32 index = 0;
                BOOLEAN found = FALSE;
                if (SUCCEEDED(spChildren->IndexOf(spBorderUIE.Get(), &index, &found)) && found)
                {
                    IGNOREHR(spChildren->RemoveAt(index));
                }
            }
        }
    }
    entry.elementWeakRef.Reset();
    entry.hostBorderWeakRef.Reset();
}

void RichEditBox::CleanupInlineUIElements(_In_ bool removeFromDocument)
{
    if (removeFromDocument && !m_inlineUIElements.empty())
    {
        ctl::ComPtr<mut::ITextDocument> spDocument;
        if (SUCCEEDED(get_Document(&spDocument)) && spDocument)
        {
            INT32 logicalLen = 0;
            if (SUCCEEDED(GetLogicalDocumentLength(spDocument.Get(), &logicalLen)) && logicalLen > 0)
            {
                ctl::ComPtr<mut::ITextRange> spFullRange;
                wrl_wrappers::HString fullText;
                if (SUCCEEDED(spDocument->GetRange(0, logicalLen, &spFullRange)) &&
                    SUCCEEDED(spFullRange->GetText(mut::TextGetOptions_None, fullText.GetAddressOf())) &&
                    fullText.Get())
                {
                    UINT32 textLen = 0;
                    LPCWSTR pBuf = fullText.GetRawBuffer(&textLen);
                    for (INT32 i = static_cast<INT32>(textLen) - 1; i >= 0; --i)
                    {
                        if (pBuf[i] == kObjectReplacementChar)
                        {
                            ctl::ComPtr<mut::ITextRange> spObjRange;
                            wrl_wrappers::HString objText;
                            if (SUCCEEDED(spDocument->GetRange(i, i + 1, &spObjRange)) &&
                                SUCCEEDED(spObjRange->GetText(mut::TextGetOptions_UseObjectText, objText.GetAddressOf())) &&
                                objText.Get())
                            {
                                LPCWSTR pObj = objText.GetRawBuffer(nullptr);
                                if (wcsncmp(pObj, kInlineUIElementTagPrefix, ARRAYSIZE(kInlineUIElementTagPrefix) - 1) == 0)
                                {
                                    IGNOREHR(spObjRange->SetText(mut::TextSetOptions_None, nullptr));
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    for (auto& entry : m_inlineUIElements)
    {
        DetachInlineUIElementEntry(entry);
    }
    m_inlineUIElements.clear();
}

_Check_return_ HRESULT RichEditBox::UpdateInlineOverlayClip()
{
    if (!m_tpInlineOverlayClip || !m_tpContentScrollViewer)
    {
        return S_OK;
    }

    ctl::ComPtr<xaml::IFrameworkElement> spScrollFE;
    IFC_RETURN(m_tpContentScrollViewer.As(&spScrollFE));

    DOUBLE actualWidth = 0.0;
    DOUBLE actualHeight = 0.0;
    IFC_RETURN(spScrollFE->get_ActualWidth(&actualWidth));
    IFC_RETURN(spScrollFE->get_ActualHeight(&actualHeight));

    if (actualWidth > 0.0 && actualHeight > 0.0)
    {
        wf::Rect clipRect{ 0.0f, 0.0f, static_cast<FLOAT>(actualWidth), static_cast<FLOAT>(actualHeight) };
        IFC_RETURN(m_tpInlineOverlayClip->put_Rect(clipRect));
    }

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::UpdateInlineUIElementHitTesting()
{
    BOOLEAN isDocumentEnabled = FALSE;
    BOOLEAN isReadOnly = FALSE;
    IFC_RETURN(get_IsDocumentEnabled(&isDocumentEnabled));
    IFC_RETURN(get_IsReadOnly(&isReadOnly));

    const BOOLEAN isInteractive = (isDocumentEnabled || isReadOnly) ? TRUE : FALSE;

    for (auto& entry : m_inlineUIElements)
    {
        ctl::ComPtr<xaml_controls::IBorder> spBorder;
        if (SUCCEEDED(entry.hostBorderWeakRef.As(&spBorder)) && spBorder)
        {
            ctl::ComPtr<xaml::IUIElement> spBorderUIE;
            if (SUCCEEDED(spBorder.As(&spBorderUIE)) && spBorderUIE)
            {
                IFC_RETURN(spBorderUIE->put_IsHitTestVisible(isInteractive));
            }
        }
    }

    return S_OK;
}

_Check_return_ HRESULT RichEditBox::SyncInlineUIElements()
{
    if (m_isSyncingInlineElements || m_inlineUIElements.empty())
    {
        return S_OK;
    }

    m_isSyncingInlineElements = true;
    auto resetSyncing = wil::scope_exit([this]()
    {
        m_isSyncingInlineElements = false;
    });

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

    // Scan live document for all U+FFFC placeholder positions and map tag -> CP.
    std::vector<std::pair<std::wstring, INT32>> tagPositions;
    if (logicalLen > 0)
    {
        ctl::ComPtr<mut::ITextRange> spFullRange;
        IFC_RETURN(spDocument->GetRange(0, logicalLen, &spFullRange));

        wrl_wrappers::HString fullText;
        IFC_RETURN(spFullRange->GetText(mut::TextGetOptions_None, fullText.GetAddressOf()));

        UINT32 textLen = 0;
        LPCWSTR pBuf = fullText.GetRawBuffer(&textLen);
        for (UINT32 i = 0; i < textLen; ++i)
        {
            if (pBuf[i] == kObjectReplacementChar)
            {
                ctl::ComPtr<mut::ITextRange> spObjRange;
                if (SUCCEEDED(spDocument->GetRange(static_cast<INT32>(i), static_cast<INT32>(i + 1), &spObjRange)))
                {
                    wrl_wrappers::HString objText;
                    if (SUCCEEDED(spObjRange->GetText(mut::TextGetOptions_UseObjectText, objText.GetAddressOf())) && objText.Get())
                    {
                        LPCWSTR pObj = objText.GetRawBuffer(nullptr);
                        if (wcsncmp(pObj, kInlineUIElementTagPrefix, ARRAYSIZE(kInlineUIElementTagPrefix) - 1) == 0)
                        {
                            tagPositions.emplace_back(pObj, static_cast<INT32>(i));
                        }
                    }
                }
            }
        }
    }

    // Determine scroll and padding offsets from CTextBoxView / ContentElement.
    FLOAT scrollOffsetX = 0.0f;
    FLOAT scrollOffsetY = 0.0f;
    FLOAT paddingLeft = 0.0f;
    FLOAT paddingTop = 0.0f;

    CRichEditBox* pCore = static_cast<CRichEditBox*>(GetHandle());
    if (pCore && pCore->GetView())
    {
        const CTextBoxView_ScrollData* pScrollData = pCore->GetView()->GetScrollData();
        if (pScrollData)
        {
            scrollOffsetX = static_cast<FLOAT>(pScrollData->HorizontalOffset);
            scrollOffsetY = static_cast<FLOAT>(pScrollData->VerticalOffset);
        }
    }

    if (m_tpContentScrollViewer)
    {
        ctl::ComPtr<xaml_controls::IControl> spScrollControl;
        if (SUCCEEDED(m_tpContentScrollViewer.As(&spScrollControl)) && spScrollControl)
        {
            xaml::Thickness pad{};
            if (SUCCEEDED(spScrollControl->get_Padding(&pad)))
            {
                paddingLeft = static_cast<FLOAT>(pad.Left);
                paddingTop = static_cast<FLOAT>(pad.Top);
            }
        }
    }

    // Reconcile entries: detach any whose placeholder was deleted, reposition those still present.
    std::vector<InlineUIElementEntry> surviving;
    surviving.reserve(m_inlineUIElements.size());

    for (auto& entry : m_inlineUIElements)
    {
        INT32 foundCp = -1;
        for (const auto& tp : tagPositions)
        {
            if (tp.first == entry.tag)
            {
                foundCp = tp.second;
                break;
            }
        }

        if (foundCp < 0)
        {
            DetachInlineUIElementEntry(entry);
            continue;
        }

        ctl::ComPtr<xaml_controls::IBorder> spBorder;
        if (SUCCEEDED(entry.hostBorderWeakRef.As(&spBorder)) && spBorder)
        {
            ctl::ComPtr<mut::ITextRange> spObjRange;
            if (SUCCEEDED(spDocument->GetRange(foundCp, foundCp + 1, &spObjRange)))
            {
                wf::Rect rect{};
                INT32 hit = 0;
                const auto options = static_cast<mut::PointOptions>(
                    static_cast<UINT32>(mut::PointOptions_ClientCoordinates) |
                    static_cast<UINT32>(mut::PointOptions_AllowOffClient));

                if (SUCCEEDED(spObjRange->GetRect(options, &rect, &hit)))
                {
                    const DOUBLE canvasLeft = static_cast<DOUBLE>(rect.X - scrollOffsetX + paddingLeft);
                    const DOUBLE canvasTop = static_cast<DOUBLE>(rect.Y - scrollOffsetY + paddingTop);

                    ctl::ComPtr<xaml::IDependencyObject> spBorderDO;
                    if (SUCCEEDED(spBorder.As(&spBorderDO)) && spBorderDO)
                    {
                        DependencyObject* pBorderDO = static_cast<DependencyObject*>(spBorderDO.Get());
                        IGNOREHR(pBorderDO->SetValueByKnownIndex(KnownPropertyIndex::Canvas_Left, canvasLeft));
                        IGNOREHR(pBorderDO->SetValueByKnownIndex(KnownPropertyIndex::Canvas_Top, canvasTop));
                    }
                }
            }
        }

        surviving.push_back(std::move(entry));
    }

    m_inlineUIElements = std::move(surviving);
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::InsertInlineUIElementInternal(
    _In_opt_ INT32* pPosition,
    _In_ xaml::IUIElement* pElement)
{
    IFCPTRRC_RETURN(pElement, E_INVALIDARG);

    // Reject duplicate insertion of an already-embedded element.
    for (auto& existing : m_inlineUIElements)
    {
        ctl::ComPtr<xaml::IUIElement> spExisting;
        if (SUCCEEDED(existing.elementWeakRef.As(&spExisting)) && spExisting.Get() == pElement)
        {
            IFC_RETURN(E_INVALIDARG);
        }
    }

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

    ctl::ComPtr<mut::ITextRange> spTargetRange;
    if (pPosition != nullptr)
    {
        if (*pPosition < 0 || *pPosition > logicalLen)
        {
            IFC_RETURN(E_INVALIDARG);
        }
        IFC_RETURN(spDocument->GetRange(*pPosition, *pPosition, &spTargetRange));
    }
    else
    {
        ctl::ComPtr<mut::ITextSelection> spSelection;
        IFC_RETURN(spDocument->get_Selection(&spSelection));
        IFC_RETURN(spSelection.As(&spTargetRange));
    }

    // Ensure template overlay Canvas exists and attach wrapper BEFORE measuring so
    // templated controls (Button, CheckBox, etc.) apply their ControlTemplate and
    // report their real DesiredSize for RichEdit's inline placeholder reservation.
    IFC_RETURN(EnsureInlineUIElementHost());

    ctl::ComPtr<Border> spBorder;
    IFC_RETURN(ctl::make(&spBorder));
    ctl::ComPtr<xaml_controls::IBorder> spIBorder;
    IFC_RETURN(spBorder.As(&spIBorder));
    IFC_RETURN(spIBorder->put_Child(pElement));

    BOOLEAN isDocumentEnabled = FALSE;
    BOOLEAN isReadOnly = FALSE;
    IFC_RETURN(get_IsDocumentEnabled(&isDocumentEnabled));
    IFC_RETURN(get_IsReadOnly(&isReadOnly));

    ctl::ComPtr<xaml::IUIElement> spBorderUIE;
    IFC_RETURN(spBorder.As(&spBorderUIE));
    IFC_RETURN(spBorderUIE->put_IsHitTestVisible((isDocumentEnabled || isReadOnly) ? TRUE : FALSE));

    bool addedToOverlay = false;
    ctl::ComPtr<wfc::IVector<xaml::UIElement*>> spOverlayChildren;
    if (m_tpInlineOverlayCanvas)
    {
        ctl::ComPtr<xaml_controls::IPanel> spCanvasPanel;
        IFC_RETURN(m_tpInlineOverlayCanvas.As(&spCanvasPanel));
        IFC_RETURN(spCanvasPanel->get_Children(&spOverlayChildren));
        IFC_RETURN(spOverlayChildren->Append(spBorderUIE.Get()));
        addedToOverlay = true;
    }

    auto rollbackOverlay = wil::scope_exit([&]()
    {
        IGNOREHR(spIBorder->put_Child(nullptr));
        if (addedToOverlay && spOverlayChildren)
        {
            UINT32 idx = 0;
            BOOLEAN found = FALSE;
            if (SUCCEEDED(spOverlayChildren->IndexOf(spBorderUIE.Get(), &idx, &found)) && found)
            {
                IGNOREHR(spOverlayChildren->RemoveAt(idx));
            }
        }
    });

    // Measure element in the live tree to determine inline space to reserve in RichEdit's text flow.
    wf::Size availableSize{ static_cast<FLOAT>(DoubleUtil::PositiveInfinity), static_cast<FLOAT>(DoubleUtil::PositiveInfinity) };
    IFC_RETURN(spBorderUIE->Measure(availableSize));

    wf::Size desiredSize{};
    IFC_RETURN(spBorderUIE->get_DesiredSize(&desiredSize));

    FLOAT width = desiredSize.Width;
    FLOAT height = desiredSize.Height;

    ctl::ComPtr<xaml::IFrameworkElement> spElementFE;
    if (SUCCEEDED(ctl::do_query_interface(spElementFE, pElement)) && spElementFE)
    {
        DOUBLE explicitW = DoubleUtil::NaN;
        DOUBLE explicitH = DoubleUtil::NaN;
        if (SUCCEEDED(spElementFE->get_Width(&explicitW)) && !DoubleUtil::IsNaN(explicitW) && explicitW > 0.0)
        {
            width = static_cast<FLOAT>(explicitW);
        }
        if (SUCCEEDED(spElementFE->get_Height(&explicitH)) && !DoubleUtil::IsNaN(explicitH) && explicitH > 0.0)
        {
            height = static_cast<FLOAT>(explicitH);
        }
    }

    const INT32 reserveWidth = std::max<INT32>(1, static_cast<INT32>(std::ceil(width)));
    const INT32 reserveHeight = std::max<INT32>(1, static_cast<INT32>(std::ceil(height)));

    const UINT32 id = m_nextInlineUIElementId++;
    std::wstring tag = std::wstring(kInlineUIElementTagPrefix) + std::to_wstring(id);

    ctl::ComPtr<ABI::Windows::Storage::Streams::IRandomAccessStream> spPngStream;
    IFC_RETURN(CreateTransparentPngStream(&spPngStream));

    {
        ScopedUndoGroup undoGroup(spDocument.Get());
        wrl_wrappers::HStringReference tagRef(tag.c_str());
        IFC_RETURN(spTargetRange->InsertImage(
            reserveWidth,
            reserveHeight,
            0 /* ascent */,
            mut::VerticalCharacterAlignment_Baseline,
            tagRef.Get(),
            spPngStream.Get()));
    }

    rollbackOverlay.release();

    InlineUIElementEntry entry;
    entry.id = id;
    entry.tag = std::move(tag);
    entry.width = static_cast<FLOAT>(reserveWidth);
    entry.height = static_cast<FLOAT>(reserveHeight);
    IFC_RETURN(ctl::AsWeak(pElement, &entry.elementWeakRef));
    IFC_RETURN(ctl::AsWeak(spIBorder.Get(), &entry.hostBorderWeakRef));
    m_inlineUIElements.push_back(std::move(entry));

    IFC_RETURN(SyncInlineUIElements());
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::InsertInlineUIElementImpl(_In_ xaml::IUIElement* pElement)
{
    IFC_RETURN(InsertInlineUIElementInternal(nullptr, pElement));
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::InsertInlineUIElementAtImpl(_In_ INT32 position, _In_ xaml::IUIElement* pElement)
{
    IFC_RETURN(InsertInlineUIElementInternal(&position, pElement));
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::RemoveInlineUIElementImpl(
    _In_ xaml::IUIElement* pElement,
    _Out_ BOOLEAN* pReturnValue)
{
    *pReturnValue = FALSE;
    IFCPTRRC_RETURN(pElement, E_INVALIDARG);

    auto it = m_inlineUIElements.end();
    for (auto iter = m_inlineUIElements.begin(); iter != m_inlineUIElements.end(); ++iter)
    {
        ctl::ComPtr<xaml::IUIElement> spExisting;
        if (SUCCEEDED(iter->elementWeakRef.As(&spExisting)) && spExisting.Get() == pElement)
        {
            it = iter;
            break;
        }
    }

    if (it == m_inlineUIElements.end())
    {
        return S_OK;
    }

    const std::wstring targetTag = it->tag;
    DetachInlineUIElementEntry(*it);
    m_inlineUIElements.erase(it);

    // Delete the corresponding U+FFFC placeholder from the RichEdit document.
    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));
    if (logicalLen > 0)
    {
        ctl::ComPtr<mut::ITextRange> spFullRange;
        IFC_RETURN(spDocument->GetRange(0, logicalLen, &spFullRange));
        wrl_wrappers::HString fullText;
        IFC_RETURN(spFullRange->GetText(mut::TextGetOptions_None, fullText.GetAddressOf()));

        UINT32 textLen = 0;
        LPCWSTR pBuf = fullText.GetRawBuffer(&textLen);
        for (UINT32 i = 0; i < textLen; ++i)
        {
            if (pBuf[i] == kObjectReplacementChar)
            {
                ctl::ComPtr<mut::ITextRange> spObjRange;
                if (SUCCEEDED(spDocument->GetRange(static_cast<INT32>(i), static_cast<INT32>(i + 1), &spObjRange)))
                {
                    wrl_wrappers::HString objText;
                    if (SUCCEEDED(spObjRange->GetText(mut::TextGetOptions_UseObjectText, objText.GetAddressOf())) &&
                        objText.Get() &&
                        targetTag == objText.GetRawBuffer(nullptr))
                    {
                        ScopedUndoGroup undoGroup(spDocument.Get());
                        IFC_RETURN(spObjRange->SetText(mut::TextSetOptions_None, nullptr));
                        break;
                    }
                }
            }
        }
    }

    IFC_RETURN(SyncInlineUIElements());
    *pReturnValue = TRUE;
    return S_OK;
}

_Check_return_ HRESULT RichEditBox::GetInlineUIElementsImpl(
    _Outptr_ wfc::IVectorView<xaml::UIElement*>** ppReturnValue)
{
    *ppReturnValue = nullptr;

    IFC_RETURN(SyncInlineUIElements());

    ctl::ComPtr<TrackerCollection<xaml::UIElement*>> spCollection;
    IFC_RETURN(ctl::make(&spCollection));

    // Return elements in document order by scanning live placeholder positions.
    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

    if (logicalLen > 0 && !m_inlineUIElements.empty())
    {
        ctl::ComPtr<mut::ITextRange> spFullRange;
        IFC_RETURN(spDocument->GetRange(0, logicalLen, &spFullRange));
        wrl_wrappers::HString fullText;
        IFC_RETURN(spFullRange->GetText(mut::TextGetOptions_None, fullText.GetAddressOf()));

        UINT32 textLen = 0;
        LPCWSTR pBuf = fullText.GetRawBuffer(&textLen);
        for (UINT32 i = 0; i < textLen; ++i)
        {
            if (pBuf[i] == kObjectReplacementChar)
            {
                ctl::ComPtr<mut::ITextRange> spObjRange;
                if (SUCCEEDED(spDocument->GetRange(static_cast<INT32>(i), static_cast<INT32>(i + 1), &spObjRange)))
                {
                    wrl_wrappers::HString objText;
                    if (SUCCEEDED(spObjRange->GetText(mut::TextGetOptions_UseObjectText, objText.GetAddressOf())) && objText.Get())
                    {
                        LPCWSTR pObj = objText.GetRawBuffer(nullptr);
                        for (auto& entry : m_inlineUIElements)
                        {
                            if (entry.tag == pObj)
                            {
                                ctl::ComPtr<xaml::IUIElement> spElem;
                                if (SUCCEEDED(entry.elementWeakRef.As(&spElem)) && spElem)
                                {
                                    IFC_RETURN(spCollection->Append(spElem.Get()));
                                }
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    IFC_RETURN(spCollection->GetView(ppReturnValue));
    return S_OK;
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
    *ppReturnValue = nullptr;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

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
    *pReturnValue = { 0, 0 };

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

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

    // Fallback: expand the word containing position and trim trailing whitespace.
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
    *pReturnValue = -1;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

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

    // Collect word start positions (contiguous runs of alphanumeric characters).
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
//      into RichEditBox.Document inside a single undo group.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::LoadFromXamlImpl(_In_ HSTRING xaml)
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
        CleanupInlineUIElements(false /* removeFromDocument */);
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

    ScopedUndoGroup undoGroup(spDocument.Get());
    CleanupInlineUIElements(false /* removeFromDocument */);

    wrl_wrappers::HStringReference emptyRef(L"");
    IFC_RETURN(spDocument->SetText(mut::TextSetOptions_None, emptyRef.Get()));

    INT32 currentPos = 0;

    std::function<HRESULT(wfc::IVector<xaml_docs::Inline*>*, const InheritedTextStyle&)> processInlines;
    processInlines = [&](wfc::IVector<xaml_docs::Inline*>* pInlines, const InheritedTextStyle& parentStyle) -> HRESULT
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

            InheritedTextStyle localStyle = parentStyle;
            ctl::ComPtr<xaml_docs::ITextElement> spTextElement;
            if (SUCCEEDED(spInline.As(&spTextElement)) && spTextElement)
            {
                IFC_RETURN(ReadTextElementLocalStyle(spTextElement.Get(), localStyle));
            }

            ctl::ComPtr<xaml_docs::IRun> spRun;
            if (SUCCEEDED(spInline.As(&spRun)) && spRun)
            {
                wrl_wrappers::HString text;
                IFC_RETURN(spRun->get_Text(text.GetAddressOf()));
                UINT32 len = 0;
                LPCWSTR pText = text.GetRawBuffer(&len);
                if (pText && len > 0)
                {
                    ctl::ComPtr<mut::ITextRange> spInsertRange;
                    IFC_RETURN(spDocument->GetRange(currentPos, currentPos, &spInsertRange));
                    IFC_RETURN(spInsertRange->SetText(mut::TextSetOptions_None, text.Get()));

                    ctl::ComPtr<mut::ITextRange> spFormatRange;
                    IFC_RETURN(spDocument->GetRange(currentPos, currentPos + static_cast<INT32>(len), &spFormatRange));
                    IFC_RETURN(ApplyStyleToRange(spDocument.Get(), spFormatRange.Get(), localStyle));
                    currentPos += static_cast<INT32>(len);
                }
                continue;
            }

            ctl::ComPtr<xaml_docs::ILineBreak> spLineBreak;
            if (SUCCEEDED(spInline.As(&spLineBreak)) && spLineBreak)
            {
                ctl::ComPtr<mut::ITextRange> spInsertRange;
                IFC_RETURN(spDocument->GetRange(currentPos, currentPos, &spInsertRange));
                wrl_wrappers::HStringReference vtab(L"\v");
                IFC_RETURN(spInsertRange->SetText(mut::TextSetOptions_None, vtab.Get()));
                currentPos += 1;
                continue;
            }

            ctl::ComPtr<xaml_docs::IInlineUIContainer> spContainer;
            if (SUCCEEDED(spInline.As(&spContainer)) && spContainer)
            {
                ctl::ComPtr<xaml::IUIElement> spChild;
                IFC_RETURN(spContainer->get_Child(&spChild));
                if (spChild)
                {
                    IFC_RETURN(spContainer->put_Child(nullptr));
                    IFC_RETURN(InsertInlineUIElementInternal(&currentPos, spChild.Get()));
                    currentPos += 1;
                }
                continue;
            }

            ctl::ComPtr<xaml_docs::ISpan> spSpan;
            if (SUCCEEDED(spInline.As(&spSpan)) && spSpan)
            {
                ctl::ComPtr<xaml_docs::IBold> spBold;
                if (SUCCEEDED(spInline.As(&spBold)) && spBold)
                {
                    localStyle.hasBold = true;
                    localStyle.isBold = true;
                }

                ctl::ComPtr<xaml_docs::IItalic> spItalic;
                if (SUCCEEDED(spInline.As(&spItalic)) && spItalic)
                {
                    localStyle.hasItalic = true;
                    localStyle.isItalic = true;
                }

                ctl::ComPtr<xaml_docs::IUnderline> spUnderline;
                if (SUCCEEDED(spInline.As(&spUnderline)) && spUnderline)
                {
                    localStyle.hasUnderline = true;
                    localStyle.isUnderline = true;
                }

                ctl::ComPtr<xaml_docs::IHyperlink> spHyperlink;
                const bool isHyperlink = SUCCEEDED(spInline.As(&spHyperlink)) && spHyperlink;

                const INT32 spanStart = currentPos;
                ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spChildInlines;
                IFC_RETURN(spSpan->get_Inlines(&spChildInlines));
                IFC_RETURN(processInlines(spChildInlines.Get(), localStyle));

                if (isHyperlink && currentPos > spanStart)
                {
                    ctl::ComPtr<wf::IUriRuntimeClass> spUri;
                    if (SUCCEEDED(spHyperlink->get_NavigateUri(&spUri)) && spUri)
                    {
                        wrl_wrappers::HString rawUri;
                        if (SUCCEEDED(spUri->get_AbsoluteUri(rawUri.GetAddressOf())) && rawUri.Get())
                        {
                            std::wstring quotedUri = std::wstring(L"\"") + rawUri.GetRawBuffer(nullptr) + L"\"";
                            ctl::ComPtr<mut::ITextRange> spLinkRange;
                            IFC_RETURN(spDocument->GetRange(spanStart, currentPos, &spLinkRange));
                            wrl_wrappers::HStringReference linkRef(quotedUri.c_str());
                            IFC_RETURN(spLinkRange->put_Link(linkRef.Get()));
                            // Applying a hyperlink inserts hidden field codes; advance currentPos to the new document end.
                            IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &currentPos));
                        }
                    }
                }
                continue;
            }
        }

        return S_OK;
    };

    UINT32 blockCount = 0;
    IFC_RETURN(spBlocks->get_Size(&blockCount));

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

        if (b > 0)
        {
            ctl::ComPtr<mut::ITextRange> spBreakRange;
            IFC_RETURN(spDocument->GetRange(currentPos, currentPos, &spBreakRange));
            wrl_wrappers::HStringReference crRef(L"\r");
            IFC_RETURN(spBreakRange->SetText(mut::TextSetOptions_None, crRef.Get()));
            currentPos += 1;
        }

        const INT32 paraStart = currentPos;

        InheritedTextStyle paraStyle;
        ctl::ComPtr<xaml_docs::ITextElement> spParaTextElement;
        if (SUCCEEDED(spParagraph.As(&spParaTextElement)) && spParaTextElement)
        {
            IFC_RETURN(ReadTextElementLocalStyle(spParaTextElement.Get(), paraStyle));
        }

        ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spInlines;
        IFC_RETURN(spParagraph->get_Inlines(&spInlines));
        IFC_RETURN(processInlines(spInlines.Get(), paraStyle));

        // Apply Paragraph TextAlignment if explicitly set.
        xaml::TextAlignment alignment = xaml::TextAlignment_DetectFromContent;
        if (SUCCEEDED(spBlock->get_TextAlignment(&alignment)))
        {
            mut::ParagraphAlignment paraAlign = mut::ParagraphAlignment_Undefined;
            switch (alignment)
            {
            case xaml::TextAlignment_Left: paraAlign = mut::ParagraphAlignment_Left; break;
            case xaml::TextAlignment_Center: paraAlign = mut::ParagraphAlignment_Center; break;
            case xaml::TextAlignment_Right: paraAlign = mut::ParagraphAlignment_Right; break;
            case xaml::TextAlignment_Justify: paraAlign = mut::ParagraphAlignment_Justify; break;
            default: break;
            }

            if (paraAlign != mut::ParagraphAlignment_Undefined)
            {
                ctl::ComPtr<mut::ITextRange> spParaRange;
                IFC_RETURN(spDocument->GetRange(paraStart, std::max<INT32>(paraStart, currentPos), &spParaRange));
                ctl::ComPtr<mut::ITextParagraphFormat> spParaFormat;
                IFC_RETURN(spParaRange->get_ParagraphFormat(&spParaFormat));
                IFC_RETURN(spParaFormat->put_Alignment(paraAlign));
            }
        }
    }

    return S_OK;
}

//---------------------------------------------------------------------------
//
//  Synopsis:
//      Serializes RichEditBox.Document into XAML <Section> rich-text markup.
//
//---------------------------------------------------------------------------
_Check_return_ HRESULT RichEditBox::SaveToXamlImpl(_Out_ HSTRING* pReturnValue)
{
    *pReturnValue = nullptr;

    ctl::ComPtr<mut::ITextDocument> spDocument;
    IFC_RETURN(get_Document(&spDocument));

    INT32 logicalLen = 0;
    IFC_RETURN(GetLogicalDocumentLength(spDocument.Get(), &logicalLen));

    ctl::ComPtr<mut::ITextCharacterFormat> spDefaultFormat;
    IFC_RETURN(spDocument->GetDefaultCharacterFormat(&spDefaultFormat));

    wrl_wrappers::HString defaultFontName;
    IGNOREHR(spDefaultFormat->get_Name(defaultFontName.GetAddressOf()));
    FLOAT defaultFontSizePts = 0.0f;
    IGNOREHR(spDefaultFormat->get_Size(&defaultFontSizePts));
    wu::Color defaultForeground{};
    IGNOREHR(spDefaultFormat->get_ForegroundColor(&defaultForeground));

    std::wostringstream out;
    out << L"<Section xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\">";

    if (logicalLen == 0)
    {
        out << L"<Paragraph /></Section>";
        wrl_wrappers::HString result;
        IFC_RETURN(result.Set(out.str().c_str()));
        *pReturnValue = result.Detach();
        return S_OK;
    }

    auto emitRun = [&](const std::wstring& runText, mut::ITextCharacterFormat* pFormat)
    {
        if (runText.empty())
        {
            return;
        }

        out << L"<Run";

        if (pFormat)
        {
            wrl_wrappers::HString fontName;
            if (SUCCEEDED(pFormat->get_Name(fontName.GetAddressOf())) && fontName.Get())
            {
                LPCWSTR pName = fontName.GetRawBuffer(nullptr);
                LPCWSTR pDefName = defaultFontName.GetRawBuffer(nullptr);
                if (pName && pName[0] != L'\0' && (!pDefName || wcscmp(pName, pDefName) != 0))
                {
                    out << L" FontFamily=\"" << EscapeXmlAttr(pName) << L"\"";
                }
            }

            FLOAT sizePts = 0.0f;
            if (SUCCEEDED(pFormat->get_Size(&sizePts)) &&
                sizePts > kTomUndefinedFloatThreshold &&
                sizePts > 0.0f &&
                std::fabs(sizePts - defaultFontSizePts) > 0.05f)
            {
                const FLOAT sizeDips = sizePts * kDipsPerPoint;
                out << L" FontSize=\"" << std::fixed << std::setprecision(2) << sizeDips << L"\"";
            }

            mut::FormatEffect bold = mut::FormatEffect_Off;
            if (SUCCEEDED(pFormat->get_Bold(&bold)) && bold == mut::FormatEffect_On)
            {
                out << L" FontWeight=\"Bold\"";
            }

            mut::FormatEffect italic = mut::FormatEffect_Off;
            if (SUCCEEDED(pFormat->get_Italic(&italic)) && italic == mut::FormatEffect_On)
            {
                out << L" FontStyle=\"Italic\"";
            }

            mut::UnderlineType underline = mut::UnderlineType_None;
            mut::FormatEffect strike = mut::FormatEffect_Off;
            const bool hasUnderline = SUCCEEDED(pFormat->get_Underline(&underline)) &&
                underline != mut::UnderlineType_None &&
                underline != mut::UnderlineType_Undefined;
            const bool hasStrike = SUCCEEDED(pFormat->get_Strikethrough(&strike)) && strike == mut::FormatEffect_On;

            if (hasUnderline && hasStrike)
            {
                out << L" TextDecorations=\"Underline,Strikethrough\"";
            }
            else if (hasUnderline)
            {
                out << L" TextDecorations=\"Underline\"";
            }
            else if (hasStrike)
            {
                out << L" TextDecorations=\"Strikethrough\"";
            }

            wu::Color fg{};
            if (SUCCEEDED(pFormat->get_ForegroundColor(&fg)))
            {
                if (fg.A != 0 &&
                    (fg.A != defaultForeground.A || fg.R != defaultForeground.R ||
                     fg.G != defaultForeground.G || fg.B != defaultForeground.B))
                {
                    out << L" Foreground=\"" << FormatColorHex(fg) << L"\"";
                }
            }
        }

        out << L">" << EscapeXmlText(runText) << L"</Run>";
    };

    INT32 cp = 0;
    while (cp <= logicalLen)
    {
        ctl::ComPtr<mut::ITextRange> spParaRange;
        IFC_RETURN(spDocument->GetRange(cp, cp, &spParaRange));
        INT32 delta = 0;
        IGNOREHR(spParaRange->Expand(mut::TextRangeUnit_Paragraph, &delta));

        INT32 paraStart = cp;
        INT32 paraEnd = logicalLen;
        IFC_RETURN(spParaRange->get_StartPosition(&paraStart));
        IFC_RETURN(spParaRange->get_EndPosition(&paraEnd));
        paraStart = std::max<INT32>(paraStart, cp);
        paraEnd = std::min<INT32>(paraEnd, logicalLen);

        // Trim trailing paragraph break (\r or \n) from paragraph content range.
        INT32 contentEnd = paraEnd;
        if (contentEnd > paraStart)
        {
            ctl::ComPtr<mut::ITextRange> spLastChar;
            IFC_RETURN(spDocument->GetRange(contentEnd - 1, contentEnd, &spLastChar));
            wrl_wrappers::HString lastText;
            if (SUCCEEDED(spLastChar->GetText(mut::TextGetOptions_None, lastText.GetAddressOf())) && lastText.Get())
            {
                LPCWSTR pLast = lastText.GetRawBuffer(nullptr);
                if (pLast && (pLast[0] == L'\r' || pLast[0] == L'\n'))
                {
                    --contentEnd;
                }
            }
        }

        out << L"<Paragraph";
        ctl::ComPtr<mut::ITextParagraphFormat> spParaFormat;
        if (SUCCEEDED(spParaRange->get_ParagraphFormat(&spParaFormat)) && spParaFormat)
        {
            mut::ParagraphAlignment align = mut::ParagraphAlignment_Undefined;
            if (SUCCEEDED(spParaFormat->get_Alignment(&align)))
            {
                switch (align)
                {
                case mut::ParagraphAlignment_Center: out << L" TextAlignment=\"Center\""; break;
                case mut::ParagraphAlignment_Right: out << L" TextAlignment=\"Right\""; break;
                case mut::ParagraphAlignment_Justify: out << L" TextAlignment=\"Justify\""; break;
                default: break;
                }
            }
        }
        out << L">";

        INT32 pos = paraStart;
        while (pos < contentEnd)
        {
            ctl::ComPtr<mut::ITextRange> spCharRange;
            IFC_RETURN(spDocument->GetRange(pos, pos + 1, &spCharRange));

            // Check for hidden text (such as hyperlink field codes).
            ctl::ComPtr<mut::ITextCharacterFormat> spCharFormat;
            IFC_RETURN(spCharRange->get_CharacterFormat(&spCharFormat));

            mut::FormatEffect hidden = mut::FormatEffect_Off;
            if (SUCCEEDED(spCharFormat->get_Hidden(&hidden)) && hidden == mut::FormatEffect_On)
            {
                ++pos;
                continue;
            }

            // Check for hyperlink run.
            wrl_wrappers::HString linkHstr;
            if (SUCCEEDED(spCharRange->get_Link(linkHstr.GetAddressOf())) && linkHstr.Get() &&
                WindowsGetStringLen(linkHstr.Get()) > 0)
            {
                std::wstring uri = StripLinkQuotes(linkHstr.GetRawBuffer(nullptr));
                INT32 linkEnd = pos + 1;
                while (linkEnd < contentEnd)
                {
                    ctl::ComPtr<mut::ITextRange> spNext;
                    IFC_RETURN(spDocument->GetRange(linkEnd, linkEnd + 1, &spNext));
                    wrl_wrappers::HString nextLink;
                    if (FAILED(spNext->get_Link(nextLink.GetAddressOf())) || !nextLink.Get() ||
                        StripLinkQuotes(nextLink.GetRawBuffer(nullptr)) != uri)
                    {
                        break;
                    }
                    ++linkEnd;
                }

                ctl::ComPtr<mut::ITextRange> spLinkRange;
                IFC_RETURN(spDocument->GetRange(pos, linkEnd, &spLinkRange));
                wrl_wrappers::HString visibleText;
                IFC_RETURN(spLinkRange->GetText(mut::TextGetOptions_NoHidden, visibleText.GetAddressOf()));

                std::wstring linkDisplay(visibleText.GetRawBuffer(nullptr) ? visibleText.GetRawBuffer(nullptr) : L"");
                if (!linkDisplay.empty())
                {
                    out << L"<Hyperlink NavigateUri=\"" << EscapeXmlAttr(uri) << L"\">";
                    out << L"<Run>" << EscapeXmlText(linkDisplay) << L"</Run>";
                    out << L"</Hyperlink>";
                }

                pos = linkEnd;
                continue;
            }

            // Read single character to check for soft line break or embedded object.
            wrl_wrappers::HString chHstr;
            IFC_RETURN(spCharRange->GetText(mut::TextGetOptions_NoHidden, chHstr.GetAddressOf()));
            UINT32 chLen = 0;
            LPCWSTR pCh = chHstr.GetRawBuffer(&chLen);
            if (!pCh || chLen == 0)
            {
                ++pos;
                continue;
            }

            if (pCh[0] == L'\v')
            {
                out << L"<LineBreak />";
                ++pos;
                continue;
            }

            if (pCh[0] == kObjectReplacementChar)
            {
                // Skip inline placeholder characters in XAML text output.
                ++pos;
                continue;
            }

            // Coalesce consecutive visible characters with identical character formatting and no hyperlink.
            std::wstring runText(pCh, chLen);
            INT32 runEnd = pos + 1;
            while (runEnd < contentEnd)
            {
                ctl::ComPtr<mut::ITextRange> spNextRange;
                IFC_RETURN(spDocument->GetRange(runEnd, runEnd + 1, &spNextRange));

                ctl::ComPtr<mut::ITextCharacterFormat> spNextFmt;
                IFC_RETURN(spNextRange->get_CharacterFormat(&spNextFmt));

                mut::FormatEffect nextHidden = mut::FormatEffect_Off;
                if (SUCCEEDED(spNextFmt->get_Hidden(&nextHidden)) && nextHidden == mut::FormatEffect_On)
                {
                    break;
                }

                wrl_wrappers::HString nextLink;
                if (SUCCEEDED(spNextRange->get_Link(nextLink.GetAddressOf())) && nextLink.Get() &&
                    WindowsGetStringLen(nextLink.Get()) > 0)
                {
                    break;
                }

                wrl_wrappers::HString nextCh;
                IFC_RETURN(spNextRange->GetText(mut::TextGetOptions_NoHidden, nextCh.GetAddressOf()));
                UINT32 nextChLen = 0;
                LPCWSTR pNextCh = nextCh.GetRawBuffer(&nextChLen);
                if (!pNextCh || nextChLen == 0 || pNextCh[0] == L'\v' || pNextCh[0] == kObjectReplacementChar)
                {
                    break;
                }

                if (!IsCharFormatEqual(spCharFormat.Get(), spNextFmt.Get()))
                {
                    break;
                }

                runText.append(pNextCh, nextChLen);
                ++runEnd;
            }

            emitRun(runText, spCharFormat.Get());
            pos = runEnd;
        }

        out << L"</Paragraph>";

        if (paraEnd >= logicalLen)
        {
            break;
        }
        cp = (paraEnd > cp) ? paraEnd : (cp + 1);
    }

    out << L"</Section>";

    wrl_wrappers::HString result;
    IFC_RETURN(result.Set(out.str().c_str()));
    *pReturnValue = result.Detach();
    return S_OK;
}