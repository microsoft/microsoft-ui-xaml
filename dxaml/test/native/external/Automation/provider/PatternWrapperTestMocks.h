// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// App-side automation provider mocks and raw UIA provider helpers shared by the pattern wrapper tests.
//
// The mocks are plain (non-DependencyObject) objects returned from a standalone AutomationPeer's GetPatternCore, so
// XAML wraps them and the peer does not reference itself through a pattern. Every provider member increments m_calls,
// which lets a test prove whether a XAML pattern wrapper forwarded a call to the app.

#include <UIAutomation.h>
#include <collection.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <XamlTailored.h>
#include <AutomationClient\AutomationClientManager.h>
#include <UIAutomationHelper.h>

namespace PatternWrapperMocks {

    namespace xap = ::Microsoft::UI::Xaml::Automation::Provider;
    namespace xa = ::Microsoft::UI::Xaml::Automation;
    namespace xapeers = ::Microsoft::UI::Xaml::Automation::Peers;
    namespace wf = ::Windows::Foundation;

    // Local declaration of IWindowNative (microsoft.ui.xaml.window.h is not on this project's include path).
    MIDL_INTERFACE("EECDBF0E-BAE9-4CB6-A68E-9598E1CB57BB")
    IPatternTestWindowNative : public IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE get_WindowHandle(_Out_ HWND* hwnd) = 0;
    };

    // A pointer value no provider returns, used to detect whether a call wrote an output pointer.
    template <typename T>
    T SentinelPointer()
    {
        return reinterpret_cast<T>(static_cast<UINT_PTR>(0x5EED0));
    }

    inline void VerifyStringEquals(const wchar_t* expected, BSTR actual)
    {
        VERIFY_IS_NOT_NULL(actual);
        VERIFY_ARE_EQUAL(0, wcscmp(expected, actual));
    }

    // Length of a one-dimensional, zero-based SAFEARRAY returned through a UIA provider.
    inline LONG SafeArrayCount(SAFEARRAY* values)
    {
        VERIFY_IS_NOT_NULL(values);
        LONG lower = 0;
        LONG upper = -1;
        VERIFY_SUCCEEDED(SafeArrayGetLBound(values, 1, &lower));
        VERIFY_SUCCEEDED(SafeArrayGetUBound(values, 1, &upper));
        VERIFY_ARE_EQUAL(0L, lower);
        return upper - lower + 1;
    }

    inline ::Windows::UI::Color MakeColor(unsigned char a, unsigned char r, unsigned char g, unsigned char b)
    {
        ::Windows::UI::Color color = {};
        color.A = a;
        color.R = r;
        color.G = g;
        color.B = b;
        return color;
    }

    inline Platform::Array<xap::IRawElementProviderSimple^>^ EmptyProviders()
    {
        return ref new Platform::Array<xap::IRawElementProviderSimple^>(0);
    }

    // Text range provider. Answers with fixed values; GetBoundingRectangles returns one rectangle (four doubles).
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class RangeMock sealed : public xap::ITextRangeProvider2
    {
    public:
        RangeMock() : m_calls(0), m_emptyRectangles(false) {}

        virtual xap::ITextRangeProvider^ Clone() { ++m_calls; return this; }
        virtual bool Compare(xap::ITextRangeProvider^ textRangeProvider) { ++m_calls; return true; }
        virtual int CompareEndpoints(xa::Text::TextPatternRangeEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, xa::Text::TextPatternRangeEndpoint targetEndpoint) { ++m_calls; return 0; }
        virtual void ExpandToEnclosingUnit(xa::Text::TextUnit unit) { ++m_calls; }
        virtual xap::ITextRangeProvider^ FindAttribute(int attributeId, Platform::Object^ value, bool backward) { ++m_calls; return nullptr; }
        virtual xap::ITextRangeProvider^ FindText(Platform::String^ text, bool backward, bool ignoreCase) { ++m_calls; return nullptr; }
        virtual Platform::Object^ GetAttributeValue(int attributeId) { ++m_calls; return nullptr; }
        virtual void GetBoundingRectangles(Platform::Array<double>^* returnValue)
        {
            ++m_calls;
            *returnValue = ref new Platform::Array<double>(m_emptyRectangles ? 0 : 4);
        }
        virtual xap::IRawElementProviderSimple^ GetEnclosingElement() { ++m_calls; return nullptr; }
        virtual Platform::String^ GetText(int maxLength) { ++m_calls; return L"range"; }
        virtual int Move(xa::Text::TextUnit unit, int count) { ++m_calls; return 0; }
        virtual int MoveEndpointByUnit(xa::Text::TextPatternRangeEndpoint endpoint, xa::Text::TextUnit unit, int count) { ++m_calls; return 0; }
        virtual void MoveEndpointByRange(xa::Text::TextPatternRangeEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, xa::Text::TextPatternRangeEndpoint targetEndpoint) { ++m_calls; }
        virtual void Select() { ++m_calls; }
        virtual void AddToSelection() { ++m_calls; }
        virtual void RemoveFromSelection() { ++m_calls; }
        virtual void ScrollIntoView(bool alignToTop) { ++m_calls; }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetChildren() { ++m_calls; return EmptyProviders(); }
        virtual void ShowContextMenu() { ++m_calls; }

    internal:
        int m_calls;
        bool m_emptyRectangles;
    };

    // A text range that is a DependencyObject (XAML handles DependencyObject pattern objects differently from plain
    // objects), returned as the same instance on every request.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class DependencyObjectRange sealed : public ::Microsoft::UI::Xaml::DependencyObject, public xap::ITextRangeProvider
    {
    public:
        DependencyObjectRange() {}

        virtual xap::ITextRangeProvider^ Clone() { return this; }
        virtual bool Compare(xap::ITextRangeProvider^ textRangeProvider) { return true; }
        virtual int CompareEndpoints(xa::Text::TextPatternRangeEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, xa::Text::TextPatternRangeEndpoint targetEndpoint) { return 0; }
        virtual void ExpandToEnclosingUnit(xa::Text::TextUnit unit) {}
        virtual xap::ITextRangeProvider^ FindAttribute(int attributeId, Platform::Object^ value, bool backward) { return nullptr; }
        virtual xap::ITextRangeProvider^ FindText(Platform::String^ text, bool backward, bool ignoreCase) { return nullptr; }
        virtual Platform::Object^ GetAttributeValue(int attributeId) { return nullptr; }
        virtual void GetBoundingRectangles(Platform::Array<double>^* returnValue) { *returnValue = ref new Platform::Array<double>(0); }
        virtual xap::IRawElementProviderSimple^ GetEnclosingElement() { return nullptr; }
        virtual Platform::String^ GetText(int maxLength) { return L"document"; }
        virtual int Move(xa::Text::TextUnit unit, int count) { return 0; }
        virtual int MoveEndpointByUnit(xa::Text::TextPatternRangeEndpoint endpoint, xa::Text::TextUnit unit, int count) { return 0; }
        virtual void MoveEndpointByRange(xa::Text::TextPatternRangeEndpoint endpoint, xap::ITextRangeProvider^ textRangeProvider, xa::Text::TextPatternRangeEndpoint targetEndpoint) {}
        virtual void Select() {}
        virtual void AddToSelection() {}
        virtual void RemoveFromSelection() {}
        virtual void ScrollIntoView(bool alignToTop) {}
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetChildren() { return EmptyProviders(); }
    };

    // Invoke, Dock, ExpandCollapse, GridItem, Grid, MultipleView, ScrollItem, Scroll and Toggle.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class CoreMockA sealed :
        public xap::IInvokeProvider, public xap::IDockProvider, public xap::IExpandCollapseProvider, public xap::IGridItemProvider,
        public xap::IGridProvider, public xap::IMultipleViewProvider, public xap::IScrollItemProvider, public xap::IScrollProvider,
        public xap::IToggleProvider
    {
    public:
        CoreMockA() : m_calls(0), m_supportedViewCount(2) {}

        virtual void Invoke() { ++m_calls; }
        virtual property xa::DockPosition DockPosition { xa::DockPosition get() { ++m_calls; return xa::DockPosition::Left; } }
        virtual void SetDockPosition(xa::DockPosition dockPosition) { ++m_calls; }
        virtual property xa::ExpandCollapseState ExpandCollapseState { xa::ExpandCollapseState get() { ++m_calls; return xa::ExpandCollapseState::Expanded; } }
        virtual void Collapse() { ++m_calls; }
        virtual void Expand() { ++m_calls; }
        virtual property int Column { int get() { ++m_calls; return 7; } }
        virtual property int ColumnSpan { int get() { ++m_calls; return 3; } }
        virtual property xap::IRawElementProviderSimple^ ContainingGrid { xap::IRawElementProviderSimple^ get() { ++m_calls; return nullptr; } }
        virtual property int Row { int get() { ++m_calls; return 6; } }
        virtual property int RowSpan { int get() { ++m_calls; return 2; } }
        virtual property int ColumnCount { int get() { ++m_calls; return 4; } }
        virtual property int RowCount { int get() { ++m_calls; return 5; } }
        virtual xap::IRawElementProviderSimple^ GetItem(int row, int column) { ++m_calls; return nullptr; }
        virtual property int CurrentView { int get() { ++m_calls; return 9; } }
        virtual Platform::Array<int>^ GetSupportedViews()
        {
            ++m_calls;
            auto views = ref new Platform::Array<int>(m_supportedViewCount);
            for (unsigned int i = 0; i < m_supportedViewCount; ++i)
            {
                views[i] = static_cast<int>(i) + 7;
            }
            return views;
        }
        virtual Platform::String^ GetViewName(int viewId) { ++m_calls; return L"View"; }
        virtual void SetCurrentView(int viewId) { ++m_calls; }
        virtual void ScrollIntoView() { ++m_calls; }
        virtual property bool HorizontallyScrollable { bool get() { ++m_calls; return true; } }
        virtual property double HorizontalScrollPercent { double get() { ++m_calls; return 10.0; } }
        virtual property double HorizontalViewSize { double get() { ++m_calls; return 50.0; } }
        virtual property bool VerticallyScrollable { bool get() { ++m_calls; return true; } }
        virtual property double VerticalScrollPercent { double get() { ++m_calls; return 20.0; } }
        virtual property double VerticalViewSize { double get() { ++m_calls; return 60.0; } }
        virtual void Scroll(xa::ScrollAmount horizontalAmount, xa::ScrollAmount verticalAmount) { ++m_calls; }
        virtual void SetScrollPercent(double horizontalPercent, double verticalPercent) { ++m_calls; }
        virtual property xa::ToggleState ToggleState { xa::ToggleState get() { ++m_calls; return xa::ToggleState::On; } }
        virtual void Toggle() { ++m_calls; }

    internal:
        int m_calls;
        unsigned int m_supportedViewCount;
    };

    // RangeValue, SelectionItem and Selection.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class CoreMockB sealed : public xap::IRangeValueProvider, public xap::ISelectionItemProvider, public xap::ISelectionProvider
    {
    public:
        CoreMockB() : m_calls(0) {}

        virtual property bool IsReadOnly { bool get() { ++m_calls; return false; } }
        virtual property double LargeChange { double get() { ++m_calls; return 10.0; } }
        virtual property double Maximum { double get() { ++m_calls; return 100.0; } }
        virtual property double Minimum { double get() { ++m_calls; return 1.0; } }
        virtual property double SmallChange { double get() { ++m_calls; return 2.0; } }
        virtual property double Value { double get() { ++m_calls; return 42.0; } }
        virtual void SetValue(double value) { ++m_calls; }
        virtual property bool IsSelected { bool get() { ++m_calls; return true; } }
        virtual property xap::IRawElementProviderSimple^ SelectionContainer { xap::IRawElementProviderSimple^ get() { ++m_calls; return nullptr; } }
        virtual void AddToSelection() { ++m_calls; }
        virtual void RemoveFromSelection() { ++m_calls; }
        virtual void Select() { ++m_calls; }
        virtual property bool CanSelectMultiple { bool get() { ++m_calls; return true; } }
        virtual property bool IsSelectionRequired { bool get() { ++m_calls; return false; } }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetSelection() { ++m_calls; return EmptyProviders(); }

    internal:
        int m_calls;
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ValueMock sealed : public xap::IValueProvider
    {
    public:
        ValueMock() : m_calls(0) {}

        virtual property bool IsReadOnly { bool get() { ++m_calls; return false; } }
        virtual property Platform::String^ Value { Platform::String^ get() { ++m_calls; return L"value"; } }
        virtual void SetValue(Platform::String^ value) { ++m_calls; }

    internal:
        int m_calls;
    };

    // TableItem, Table, Transform2, Window, ItemContainer, VirtualizedItem and SynchronizedInput.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class TableMock sealed :
        public xap::ITableItemProvider, public xap::ITableProvider, public xap::ITransformProvider2, public xap::IWindowProvider,
        public xap::IItemContainerProvider, public xap::IVirtualizedItemProvider, public xap::ISynchronizedInputProvider
    {
    public:
        TableMock() : m_calls(0) {}

        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetColumnHeaderItems() { ++m_calls; return EmptyProviders(); }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetRowHeaderItems() { ++m_calls; return EmptyProviders(); }
        virtual property xa::RowOrColumnMajor RowOrColumnMajor { xa::RowOrColumnMajor get() { ++m_calls; return xa::RowOrColumnMajor::ColumnMajor; } }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetColumnHeaders() { ++m_calls; return EmptyProviders(); }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetRowHeaders() { ++m_calls; return EmptyProviders(); }
        virtual property bool CanMove { bool get() { ++m_calls; return true; } }
        virtual property bool CanResize { bool get() { ++m_calls; return true; } }
        virtual property bool CanRotate { bool get() { ++m_calls; return true; } }
        virtual void Move(double x, double y) { ++m_calls; }
        virtual void Resize(double width, double height) { ++m_calls; }
        virtual void Rotate(double degrees) { ++m_calls; }
        virtual property bool CanZoom { bool get() { ++m_calls; return true; } }
        virtual property double ZoomLevel { double get() { ++m_calls; return 1.5; } }
        virtual property double MaxZoom { double get() { ++m_calls; return 4.0; } }
        virtual property double MinZoom { double get() { ++m_calls; return 0.5; } }
        virtual void Zoom(double zoom) { ++m_calls; }
        virtual void ZoomByUnit(xa::ZoomUnit zoomUnit) { ++m_calls; }
        virtual property bool IsModal { bool get() { ++m_calls; return true; } }
        virtual property bool IsTopmost { bool get() { ++m_calls; return true; } }
        virtual property bool Maximizable { bool get() { ++m_calls; return true; } }
        virtual property bool Minimizable { bool get() { ++m_calls; return true; } }
        virtual property xa::WindowInteractionState InteractionState { xa::WindowInteractionState get() { ++m_calls; return xa::WindowInteractionState::Running; } }
        virtual property xa::WindowVisualState VisualState { xa::WindowVisualState get() { ++m_calls; return xa::WindowVisualState::Normal; } }
        virtual void Close() { ++m_calls; }
        virtual void SetVisualState(xa::WindowVisualState state) { ++m_calls; }
        virtual bool WaitForInputIdle(int milliseconds) { ++m_calls; return true; }
        virtual xap::IRawElementProviderSimple^ FindItemByProperty(xap::IRawElementProviderSimple^ startAfter, xa::AutomationProperty^ automationProperty, Platform::Object^ value) { ++m_calls; return nullptr; }
        virtual void Realize() { ++m_calls; }
        virtual void Cancel() { ++m_calls; }
        virtual void StartListening(xa::SynchronizedInputType inputType) { ++m_calls; }

    internal:
        int m_calls;
    };

    // Transform only (no ITransformProvider2).
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class TransformOnlyMock sealed : public xap::ITransformProvider
    {
    public:
        virtual property bool CanMove { bool get() { return true; } }
        virtual property bool CanResize { bool get() { return false; } }
        virtual property bool CanRotate { bool get() { return false; } }
        virtual void Move(double x, double y) {}
        virtual void Resize(double width, double height) {}
        virtual void Rotate(double degrees) {}
    };

    // Text2, TextEdit, TextChild and Annotation. Ranges are RangeMock instances owned by this object.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class TextMock sealed : public xap::ITextProvider2, public xap::ITextEditProvider, public xap::ITextChildProvider, public xap::IAnnotationProvider
    {
    public:
        TextMock() : m_calls(0), m_range(ref new RangeMock()) {}

        virtual Platform::Array<xap::ITextRangeProvider^>^ GetSelection() { ++m_calls; return ref new Platform::Array<xap::ITextRangeProvider^>(0); }
        virtual Platform::Array<xap::ITextRangeProvider^>^ GetVisibleRanges() { ++m_calls; return ref new Platform::Array<xap::ITextRangeProvider^>(0); }
        virtual xap::ITextRangeProvider^ RangeFromChild(xap::IRawElementProviderSimple^ childElement) { ++m_calls; return m_range; }
        virtual xap::ITextRangeProvider^ RangeFromPoint(wf::Point screenLocation) { ++m_calls; return m_range; }
        virtual property xap::ITextRangeProvider^ DocumentRange { xap::ITextRangeProvider^ get() { ++m_calls; return m_range; } }
        virtual property xa::SupportedTextSelection SupportedTextSelection { xa::SupportedTextSelection get() { ++m_calls; return xa::SupportedTextSelection::Single; } }
        virtual xap::ITextRangeProvider^ RangeFromAnnotation(xap::IRawElementProviderSimple^ annotationElement) { ++m_calls; return m_range; }
        virtual xap::ITextRangeProvider^ GetCaretRange(bool* isActive) { ++m_calls; *isActive = false; return m_range; }
        virtual xap::ITextRangeProvider^ GetActiveComposition() { ++m_calls; return nullptr; }
        virtual xap::ITextRangeProvider^ GetConversionTarget() { ++m_calls; return nullptr; }
        virtual property xap::IRawElementProviderSimple^ TextContainer { xap::IRawElementProviderSimple^ get() { ++m_calls; return nullptr; } }
        virtual property xap::ITextRangeProvider^ TextRange { xap::ITextRangeProvider^ get() { ++m_calls; return m_range; } }
        virtual property int AnnotationTypeId { int get() { ++m_calls; return static_cast<int>(xa::AnnotationType::Comment); } }
        virtual property Platform::String^ AnnotationTypeName { Platform::String^ get() { ++m_calls; return L"Comment"; } }
        virtual property Platform::String^ Author { Platform::String^ get() { ++m_calls; return L"Ann"; } }
        virtual property Platform::String^ DateTime { Platform::String^ get() { ++m_calls; return L"2026-01-02"; } }
        virtual property xap::IRawElementProviderSimple^ Target { xap::IRawElementProviderSimple^ get() { ++m_calls; return nullptr; } }

    internal:
        int m_calls;
        RangeMock^ m_range;
    };

    // Drag, ObjectModel, Spreadsheet, SpreadsheetItem and Styles.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class DocumentMock sealed :
        public xap::IDragProvider, public xap::IObjectModelProvider, public xap::ISpreadsheetProvider,
        public xap::ISpreadsheetItemProvider, public xap::IStylesProvider
    {
    public:
        DocumentMock() : m_calls(0), m_annotationTypeCount(2) {}

        virtual property bool IsGrabbed { bool get() { ++m_calls; return true; } }
        virtual property Platform::String^ DropEffect { Platform::String^ get() { ++m_calls; return L"copy"; } }
        virtual property Platform::Array<Platform::String^>^ DropEffects { Platform::Array<Platform::String^>^ get() { ++m_calls; return ref new Platform::Array<Platform::String^>(0); } }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetGrabbedItems() { ++m_calls; return EmptyProviders(); }
        virtual Platform::Object^ GetUnderlyingObjectModel() { ++m_calls; return nullptr; }
        virtual xap::IRawElementProviderSimple^ GetItemByName(Platform::String^ name) { ++m_calls; return nullptr; }
        virtual property Platform::String^ Formula { Platform::String^ get() { ++m_calls; return L"=A1"; } }
        virtual Platform::Array<xap::IRawElementProviderSimple^>^ GetAnnotationObjects() { ++m_calls; return EmptyProviders(); }
        virtual Platform::Array<xa::AnnotationType>^ GetAnnotationTypes()
        {
            ++m_calls;
            auto types = ref new Platform::Array<xa::AnnotationType>(m_annotationTypeCount);
            for (unsigned int i = 0; i < m_annotationTypeCount; ++i)
            {
                types[i] = (i % 2 == 0) ? xa::AnnotationType::Comment : xa::AnnotationType::SpellingError;
            }
            return types;
        }
        virtual property Platform::String^ ExtendedProperties { Platform::String^ get() { ++m_calls; return L"ext=1"; } }
        virtual property ::Windows::UI::Color FillColor { ::Windows::UI::Color get() { ++m_calls; return MakeColor(0x7F, 0x12, 0x34, 0x56); } }
        virtual property ::Windows::UI::Color FillPatternColor { ::Windows::UI::Color get() { ++m_calls; return MakeColor(0x40, 0xAB, 0xCD, 0xEF); } }
        virtual property Platform::String^ FillPatternStyle { Platform::String^ get() { ++m_calls; return L"dots"; } }
        virtual property Platform::String^ Shape { Platform::String^ get() { ++m_calls; return L"circle"; } }
        virtual property int StyleId { int get() { ++m_calls; return 70010; } }
        virtual property Platform::String^ StyleName { Platform::String^ get() { ++m_calls; return L"Custom Style"; } }

    internal:
        int m_calls;
        unsigned int m_annotationTypeCount;
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class DropTargetMock sealed : public xap::IDropTargetProvider
    {
    public:
        DropTargetMock() : m_calls(0) {}

        virtual property Platform::String^ DropEffect { Platform::String^ get() { ++m_calls; return L"move"; } }
        virtual property Platform::Array<Platform::String^>^ DropEffects
        {
            Platform::Array<Platform::String^>^ get()
            {
                ++m_calls;
                auto effects = ref new Platform::Array<Platform::String^>(static_cast<unsigned int>(m_effects.size()));
                for (unsigned int i = 0; i < effects->Length; ++i)
                {
                    effects[i] = ref new Platform::String(m_effects[i].c_str());
                }
                return effects;
            }
        }

    internal:
        int m_calls;
        std::vector<std::wstring> m_effects;
    };

    // A standalone automation peer (no owner element) whose patterns come from separate mock objects.
    // m_destroyed is set when the peer is destroyed.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PatternSourcePeer sealed : public xapeers::AutomationPeer
    {
    public:
        PatternSourcePeer(Platform::String^ name) : m_name(name), m_destroyed(std::make_shared<bool>(false)) {}

        virtual ~PatternSourcePeer()
        {
            *m_destroyed = true;
        }

    internal:
        void SetPattern(xapeers::PatternInterface pattern, Platform::Object^ provider)
        {
            m_patterns.push_back(std::make_pair(pattern, provider));
        }

        std::shared_ptr<bool> DestroyedFlag() { return m_destroyed; }

    protected:
        Platform::Object^ GetPatternCore(xapeers::PatternInterface patternInterface) override
        {
            for (const auto& entry : m_patterns)
            {
                if (entry.first == patternInterface)
                {
                    return entry.second;
                }
            }
            return nullptr;
        }

        Platform::String^ GetNameCore() override { return m_name; }
        Platform::String^ GetAutomationIdCore() override { return m_name; }
        xapeers::AutomationControlType GetAutomationControlTypeCore() override { return xapeers::AutomationControlType::Custom; }
        bool IsControlElementCore() override { return true; }
        bool IsContentElementCore() override { return true; }

    private:
        Platform::String^ m_name;
        std::vector<std::pair<xapeers::PatternInterface, Platform::Object^>> m_patterns;
        std::shared_ptr<bool> m_destroyed;
    };

    // Button peer that reports app-supplied child peers.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ChildHostPeer sealed : public xapeers::ButtonAutomationPeer
    {
    public:
        ChildHostPeer(::Microsoft::UI::Xaml::Controls::Button^ owner, ::Windows::Foundation::Collections::IVector<xapeers::AutomationPeer^>^ children)
            : xapeers::ButtonAutomationPeer(owner), m_children(children) {}

    protected:
        ::Windows::Foundation::Collections::IVector<xapeers::AutomationPeer^>^ GetChildrenCore() override { return m_children; }

    private:
        ::Windows::Foundation::Collections::IVector<xapeers::AutomationPeer^>^ m_children;
    };

    // Button whose automation peer exposes m_children as its UIA children.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ChildHostButton sealed : public ::Microsoft::UI::Xaml::Controls::Button
    {
    internal:
        ChildHostButton() : m_children(ref new Platform::Collections::Vector<xapeers::AutomationPeer^>()) {}

        Platform::Collections::Vector<xapeers::AutomationPeer^>^ m_children;

    protected:
        xapeers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new ChildHostPeer(this, m_children);
        }
    };

    // One instance of every provider mock, attached to a PatternSourcePeer for all patterns they implement.
    // Create, attach and release on the UI thread.
    struct MockSet
    {
        CoreMockA^ coreA = nullptr;
        CoreMockB^ coreB = nullptr;
        ValueMock^ value = nullptr;
        TableMock^ table = nullptr;
        TextMock^ text = nullptr;
        DocumentMock^ document = nullptr;
        DropTargetMock^ dropTarget = nullptr;

        void Create()
        {
            coreA = ref new CoreMockA();
            coreB = ref new CoreMockB();
            value = ref new ValueMock();
            table = ref new TableMock();
            text = ref new TextMock();
            document = ref new DocumentMock();
            dropTarget = ref new DropTargetMock();
        }

        void Attach(PatternSourcePeer^ peer)
        {
            using PI = xapeers::PatternInterface;
            for (auto pattern : { PI::Invoke, PI::Dock, PI::ExpandCollapse, PI::GridItem, PI::Grid, PI::MultipleView, PI::ScrollItem, PI::Scroll, PI::Toggle })
            {
                peer->SetPattern(pattern, coreA);
            }
            for (auto pattern : { PI::RangeValue, PI::SelectionItem, PI::Selection })
            {
                peer->SetPattern(pattern, coreB);
            }
            peer->SetPattern(PI::Value, value);
            for (auto pattern : { PI::TableItem, PI::Table, PI::Transform, PI::Transform2, PI::Window, PI::ItemContainer, PI::VirtualizedItem, PI::SynchronizedInput })
            {
                peer->SetPattern(pattern, table);
            }
            for (auto pattern : { PI::Text, PI::Text2, PI::TextEdit, PI::TextChild, PI::Annotation })
            {
                peer->SetPattern(pattern, text);
            }
            for (auto pattern : { PI::Drag, PI::ObjectModel, PI::Spreadsheet, PI::SpreadsheetItem, PI::Styles })
            {
                peer->SetPattern(pattern, document);
            }
            peer->SetPattern(PI::DropTarget, dropTarget);
        }

        int TotalCalls() const
        {
            return coreA->m_calls + coreB->m_calls + value->m_calls + table->m_calls + text->m_calls + text->m_range->m_calls +
                document->m_calls + dropTarget->m_calls;
        }
    };

    // Builds a StackPanel with a ChildHostButton named hostName that exposes the given peers. UI thread only.
    inline ::Microsoft::UI::Xaml::Controls::StackPanel^ CreateHostTree(Platform::String^ hostName, ChildHostButton^* host)
    {
        auto root = ref new ::Microsoft::UI::Xaml::Controls::StackPanel();
        auto button = ref new ChildHostButton();
        button->Content = hostName;
        xa::AutomationProperties::SetName(button, hostName);
        root->Children->Append(button);
        *host = button;
        return root;
    }

    // Locates a UIA element by name (in the given top-level window, or the test window when hwnd is null), which makes
    // XAML create the UIA provider for its peer. UI thread only.
    inline wrl::ComPtr<IUIAutomationElement> FindUiaElement(const wchar_t* name, HWND hwnd = nullptr)
    {
        ::Microsoft::UI::Xaml::Tests::Automation::AutomationClient::UIAElementInfo info = {};
        info.m_Name = name;
        auto manager = hwnd
            ? ::Microsoft::UI::Xaml::Tests::Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(info, reinterpret_cast<UIA_HWND>(hwnd))
            : ::Microsoft::UI::Xaml::Tests::Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(info);
        wrl::ComPtr<IUIAutomationElement> element;
        manager->GetCurrentUIAutomationElement(&element);
        return element;
    }

    // Finds the element on the thread UIA requires. Release it with ReleaseOnUiaThread.
    inline wrl::ComPtr<IUIAutomationElement> FindOnUiaThread(const wchar_t* name, HWND hwnd = nullptr)
    {
        wrl::ComPtr<IUIAutomationElement> element;
        ::Microsoft::UI::Xaml::Tests::Common::UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { element = FindUiaElement(name, hwnd); });
        VERIFY_IS_NOT_NULL(element.Get(), name);
        return element;
    }

    inline void ReleaseOnUiaThread(wrl::ComPtr<IUIAutomationElement>& element)
    {
        ::Microsoft::UI::Xaml::Tests::Common::UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { element = nullptr; });
    }

    // Returns XAML's UIA provider for a peer that UIA has already reached (AutomationPeer answers
    // IRawElementProviderFragment with its existing provider). UI thread only.
    inline wrl::ComPtr<::IRawElementProviderSimple> GetRawProvider(xapeers::AutomationPeer^ peer)
    {
        wrl::ComPtr<::IRawElementProviderFragment> fragment;
        const HRESULT hr = reinterpret_cast<IInspectable*>(peer)->QueryInterface(IID_PPV_ARGS(&fragment));
        if (FAILED(hr))
        {
            LOG_OUTPUT(L"QueryInterface(IRawElementProviderFragment) on the peer failed with 0x%08x.", hr);
        }
        wrl::ComPtr<::IRawElementProviderSimple> simple;
        if (SUCCEEDED(hr) && fragment)
        {
            VERIFY_SUCCEEDED(fragment.As(&simple));
        }
        return simple;
    }

    // Returns XAML's pattern provider object for patternId, queried for TInterface. UI thread only.
    template <typename TInterface>
    wrl::ComPtr<TInterface> GetRawPattern(::IRawElementProviderSimple* provider, PATTERNID patternId)
    {
        wrl::ComPtr<IUnknown> unknown;
        const HRESULT hr = provider->GetPatternProvider(patternId, &unknown);
        if (FAILED(hr) || !unknown)
        {
            LOG_OUTPUT(L"GetPatternProvider(%d) returned 0x%08x with %s provider.", patternId, hr, unknown ? L"a" : L"no");
        }
        wrl::ComPtr<TInterface> result;
        if (SUCCEEDED(hr) && unknown)
        {
            VERIFY_SUCCEEDED(unknown.As(&result));
        }
        return result;
    }

    inline wrl::ComPtr<IUnknown> Identity(IUnknown* object)
    {
        wrl::ComPtr<IUnknown> identity;
        if (object)
        {
            VERIFY_SUCCEEDED(object->QueryInterface(IID_PPV_ARGS(&identity)));
        }
        return identity;
    }

    inline HWND GetWindowHwnd(::Microsoft::UI::Xaml::Window^ window)
    {
        wrl::ComPtr<IPatternTestWindowNative> native;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&native)));
        HWND hwnd = nullptr;
        VERIFY_SUCCEEDED(native->get_WindowHandle(&hwnd));
        return hwnd;
    }

    // A standalone peer that is its own pattern provider (a DependencyObject pattern object) for the patterns below.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class SelfPatternPeer sealed :
        public xapeers::AutomationPeer, public xap::IDockProvider, public xap::IScrollItemProvider, public xap::IVirtualizedItemProvider,
        public xap::ITextChildProvider, public xap::ITextProvider, public xap::IObjectModelProvider, public xap::ISpreadsheetProvider,
        public xap::ISynchronizedInputProvider, public xap::ICustomNavigationProvider
    {
    public:
        SelfPatternPeer(Platform::String^ name) : m_name(name), m_calls(0), m_range(ref new DependencyObjectRange()) {}

        virtual property xa::DockPosition DockPosition { xa::DockPosition get() { ++m_calls; return xa::DockPosition::Bottom; } }
        virtual void SetDockPosition(xa::DockPosition dockPosition) { ++m_calls; }
        virtual void ScrollIntoView() { ++m_calls; }
        virtual void Realize() { ++m_calls; }
        virtual property xap::IRawElementProviderSimple^ TextContainer { xap::IRawElementProviderSimple^ get() { ++m_calls; return nullptr; } }
        virtual property xap::ITextRangeProvider^ TextRange { xap::ITextRangeProvider^ get() { ++m_calls; return nullptr; } }
        virtual Platform::Array<xap::ITextRangeProvider^>^ GetSelection() { ++m_calls; return ref new Platform::Array<xap::ITextRangeProvider^>(0); }
        virtual Platform::Array<xap::ITextRangeProvider^>^ GetVisibleRanges() { ++m_calls; return ref new Platform::Array<xap::ITextRangeProvider^>(0); }
        virtual xap::ITextRangeProvider^ RangeFromChild(xap::IRawElementProviderSimple^ childElement) { ++m_calls; return nullptr; }
        virtual xap::ITextRangeProvider^ RangeFromPoint(wf::Point screenLocation) { ++m_calls; return nullptr; }
        virtual property xap::ITextRangeProvider^ DocumentRange { xap::ITextRangeProvider^ get() { ++m_calls; return m_range; } }
        virtual property xa::SupportedTextSelection SupportedTextSelection { xa::SupportedTextSelection get() { ++m_calls; return xa::SupportedTextSelection::None; } }
        virtual Platform::Object^ GetUnderlyingObjectModel() { ++m_calls; return nullptr; }
        virtual xap::IRawElementProviderSimple^ GetItemByName(Platform::String^ name) { ++m_calls; return nullptr; }
        virtual void Cancel() { ++m_calls; }
        virtual void StartListening(xa::SynchronizedInputType inputType) { ++m_calls; }
        virtual Platform::Object^ NavigateCustom(xapeers::AutomationNavigationDirection direction) { ++m_calls; return nullptr; }

    internal:
        int m_calls;
        DependencyObjectRange^ m_range;

    protected:
        Platform::Object^ GetPatternCore(xapeers::PatternInterface patternInterface) override
        {
            using PI = xapeers::PatternInterface;
            switch (patternInterface)
            {
            case PI::Dock:
            case PI::ScrollItem:
            case PI::VirtualizedItem:
            case PI::TextChild:
            case PI::Text:
            case PI::ObjectModel:
            case PI::Spreadsheet:
            case PI::SynchronizedInput:
            case PI::CustomNavigation:
                return this;
            default:
                return nullptr;
            }
        }

        Platform::String^ GetNameCore() override { return m_name; }
        Platform::String^ GetAutomationIdCore() override { return m_name; }
        xapeers::AutomationControlType GetAutomationControlTypeCore() override { return xapeers::AutomationControlType::Custom; }
        bool IsControlElementCore() override { return true; }
        bool IsContentElementCore() override { return true; }

    private:
        Platform::String^ m_name;
    };

    // A standalone peer that is itself the provider object (one DependencyObject) for the Invoke, ObjectModel and
    // CustomNavigation patterns, and counts the calls of each pattern separately.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class SharedObjectPatternPeer sealed :
        public xapeers::AutomationPeer, public xap::IInvokeProvider, public xap::IObjectModelProvider, public xap::ICustomNavigationProvider
    {
    public:
        SharedObjectPatternPeer(Platform::String^ name) : m_name(name), m_invokeCalls(0), m_objectModelCalls(0), m_navigationCalls(0) {}

        virtual void Invoke() { ++m_invokeCalls; }
        virtual Platform::Object^ GetUnderlyingObjectModel() { ++m_objectModelCalls; return nullptr; }
        virtual Platform::Object^ NavigateCustom(xapeers::AutomationNavigationDirection direction) { ++m_navigationCalls; return nullptr; }

    internal:
        int m_invokeCalls;
        int m_objectModelCalls;
        int m_navigationCalls;

    protected:
        Platform::Object^ GetPatternCore(xapeers::PatternInterface patternInterface) override
        {
            using PI = xapeers::PatternInterface;
            return (patternInterface == PI::Invoke || patternInterface == PI::ObjectModel || patternInterface == PI::CustomNavigation) ? this : nullptr;
        }

        Platform::String^ GetNameCore() override { return m_name; }
        Platform::String^ GetAutomationIdCore() override { return m_name; }
        xapeers::AutomationControlType GetAutomationControlTypeCore() override { return xapeers::AutomationControlType::Custom; }
        bool IsControlElementCore() override { return true; }
        bool IsContentElementCore() override { return true; }

    private:
        Platform::String^ m_name;
    };

    // A non-XAML UIA element (IRawElementProviderSimple that is also IInspectable) that an app can return from
    // ICustomNavigationProvider.NavigateCustom.
    class NativeElementNode : public IInspectable, public ::IRawElementProviderSimple
    {
    public:
        ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_refs); }
        ULONG STDMETHODCALLTYPE Release() override
        {
            const ULONG refs = InterlockedDecrement(&m_refs);
            if (refs == 0)
            {
                delete this;
            }
            return refs;
        }
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (riid == __uuidof(IUnknown) || riid == __uuidof(IInspectable))
            {
                *ppv = static_cast<IInspectable*>(this);
            }
            else if (riid == __uuidof(::IRawElementProviderSimple))
            {
                *ppv = static_cast<::IRawElementProviderSimple*>(this);
            }
            else
            {
                *ppv = nullptr;
                return E_NOINTERFACE;
            }
            AddRef();
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetIids(ULONG* count, IID** iids) override { *count = 0; *iids = nullptr; return S_OK; }
        HRESULT STDMETHODCALLTYPE GetRuntimeClassName(HSTRING* name) override { *name = nullptr; return S_OK; }
        HRESULT STDMETHODCALLTYPE GetTrustLevel(TrustLevel* level) override { *level = BaseTrust; return S_OK; }
        HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override
        {
            *options = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown** provider) override { *provider = nullptr; return S_OK; }
        HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID, VARIANT* value) override { value->vt = VT_EMPTY; return S_OK; }
        HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(::IRawElementProviderSimple** provider) override { *provider = nullptr; return S_OK; }

        virtual ~NativeElementNode() = default;

    private:
        ULONG m_refs = 1;
    };

    // Peer whose CustomNavigation pattern returns m_firstChild for NavigateDirection_FirstChild.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class NavigationSourcePeer sealed : public xapeers::AutomationPeer, public xap::ICustomNavigationProvider
    {
    public:
        NavigationSourcePeer(Platform::String^ name) : m_name(name), m_calls(0) {}

        virtual Platform::Object^ NavigateCustom(xapeers::AutomationNavigationDirection direction)
        {
            ++m_calls;
            return direction == xapeers::AutomationNavigationDirection::FirstChild ? m_firstChild : nullptr;
        }

    internal:
        Platform::Object^ m_firstChild;
        int m_calls;

    protected:
        Platform::Object^ GetPatternCore(xapeers::PatternInterface patternInterface) override
        {
            return patternInterface == xapeers::PatternInterface::CustomNavigation ? this : nullptr;
        }

        Platform::String^ GetNameCore() override { return m_name; }
        Platform::String^ GetAutomationIdCore() override { return m_name; }
        xapeers::AutomationControlType GetAutomationControlTypeCore() override { return xapeers::AutomationControlType::Custom; }
        bool IsControlElementCore() override { return true; }
        bool IsContentElementCore() override { return true; }

    private:
        Platform::String^ m_name;
    };

    // A COM text range that is not a XAML range. Every member fails and is counted.
    class ForeignTextRange : public ::ITextRangeProvider
    {
    public:
        ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_refs); }
        ULONG STDMETHODCALLTYPE Release() override
        {
            const ULONG refs = InterlockedDecrement(&m_refs);
            if (refs == 0)
            {
                delete this;
            }
            return refs;
        }
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (riid == __uuidof(IUnknown) || riid == __uuidof(::ITextRangeProvider))
            {
                *ppv = static_cast<::ITextRangeProvider*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        HRESULT STDMETHODCALLTYPE Clone(::ITextRangeProvider**) override { return Count(); }
        HRESULT STDMETHODCALLTYPE Compare(::ITextRangeProvider*, BOOL*) override { return Count(); }
        HRESULT STDMETHODCALLTYPE CompareEndpoints(TextPatternRangeEndpoint, ::ITextRangeProvider*, TextPatternRangeEndpoint, int*) override { return Count(); }
        HRESULT STDMETHODCALLTYPE ExpandToEnclosingUnit(TextUnit) override { return Count(); }
        HRESULT STDMETHODCALLTYPE FindAttribute(TEXTATTRIBUTEID, VARIANT, BOOL, ::ITextRangeProvider**) override { return Count(); }
        HRESULT STDMETHODCALLTYPE FindText(BSTR, BOOL, BOOL, ::ITextRangeProvider**) override { return Count(); }
        HRESULT STDMETHODCALLTYPE GetAttributeValue(TEXTATTRIBUTEID, VARIANT*) override { return Count(); }
        HRESULT STDMETHODCALLTYPE GetBoundingRectangles(SAFEARRAY**) override { return Count(); }
        HRESULT STDMETHODCALLTYPE GetEnclosingElement(::IRawElementProviderSimple**) override { return Count(); }
        HRESULT STDMETHODCALLTYPE GetText(int, BSTR*) override { return Count(); }
        HRESULT STDMETHODCALLTYPE Move(TextUnit, int, int*) override { return Count(); }
        HRESULT STDMETHODCALLTYPE MoveEndpointByUnit(TextPatternRangeEndpoint, TextUnit, int, int*) override { return Count(); }
        HRESULT STDMETHODCALLTYPE MoveEndpointByRange(TextPatternRangeEndpoint, ::ITextRangeProvider*, TextPatternRangeEndpoint) override { return Count(); }
        HRESULT STDMETHODCALLTYPE Select() override { return Count(); }
        HRESULT STDMETHODCALLTYPE AddToSelection() override { return Count(); }
        HRESULT STDMETHODCALLTYPE RemoveFromSelection() override { return Count(); }
        HRESULT STDMETHODCALLTYPE ScrollIntoView(BOOL) override { return Count(); }
        HRESULT STDMETHODCALLTYPE GetChildren(SAFEARRAY**) override { return Count(); }

        LONG m_calls = 0;

        virtual ~ForeignTextRange() = default;

    private:
        HRESULT Count() { InterlockedIncrement(&m_calls); return E_NOTIMPL; }
        ULONG m_refs = 1;
    };

    // XAML's pattern provider objects for one PatternSourcePeer, obtained directly from its UIA provider.
    struct WrapperSet
    {
        wrl::ComPtr<::IInvokeProvider> invoke;
        wrl::ComPtr<::IDockProvider> dock;
        wrl::ComPtr<::IExpandCollapseProvider> expandCollapse;
        wrl::ComPtr<::IGridItemProvider> gridItem;
        wrl::ComPtr<::IGridProvider> grid;
        wrl::ComPtr<::IMultipleViewProvider> multipleView;
        wrl::ComPtr<::IRangeValueProvider> rangeValue;
        wrl::ComPtr<::IScrollItemProvider> scrollItem;
        wrl::ComPtr<::IScrollProvider> scroll;
        wrl::ComPtr<::ISelectionItemProvider> selectionItem;
        wrl::ComPtr<::ISelectionProvider> selection;
        wrl::ComPtr<::IToggleProvider> toggle;
        wrl::ComPtr<::IValueProvider> value;
        wrl::ComPtr<::ITableItemProvider> tableItem;
        wrl::ComPtr<::ITableProvider> table;
        wrl::ComPtr<::ITransformProvider2> transform;
        wrl::ComPtr<::IWindowProvider> window;
        wrl::ComPtr<::IItemContainerProvider> itemContainer;
        wrl::ComPtr<::IVirtualizedItemProvider> virtualizedItem;
        wrl::ComPtr<::ISynchronizedInputProvider> synchronizedInput;
        wrl::ComPtr<::ITextProvider2> text;
        wrl::ComPtr<::ITextRangeProvider2> textRange;
        wrl::ComPtr<::ITextChildProvider> textChild;
        wrl::ComPtr<::IAnnotationProvider> annotation;
        wrl::ComPtr<::IDragProvider> drag;
        wrl::ComPtr<::IDropTargetProvider> dropTarget;
        wrl::ComPtr<::IObjectModelProvider> objectModel;
        wrl::ComPtr<::ISpreadsheetProvider> spreadsheet;
        wrl::ComPtr<::ISpreadsheetItemProvider> spreadsheetItem;
        wrl::ComPtr<::IStylesProvider> styles;

        // UI thread. Every pattern must be available.
        void Acquire(::IRawElementProviderSimple* provider)
        {
            invoke = GetRawPattern<::IInvokeProvider>(provider, UIA_InvokePatternId);
            dock = GetRawPattern<::IDockProvider>(provider, UIA_DockPatternId);
            expandCollapse = GetRawPattern<::IExpandCollapseProvider>(provider, UIA_ExpandCollapsePatternId);
            gridItem = GetRawPattern<::IGridItemProvider>(provider, UIA_GridItemPatternId);
            grid = GetRawPattern<::IGridProvider>(provider, UIA_GridPatternId);
            multipleView = GetRawPattern<::IMultipleViewProvider>(provider, UIA_MultipleViewPatternId);
            rangeValue = GetRawPattern<::IRangeValueProvider>(provider, UIA_RangeValuePatternId);
            scrollItem = GetRawPattern<::IScrollItemProvider>(provider, UIA_ScrollItemPatternId);
            scroll = GetRawPattern<::IScrollProvider>(provider, UIA_ScrollPatternId);
            selectionItem = GetRawPattern<::ISelectionItemProvider>(provider, UIA_SelectionItemPatternId);
            selection = GetRawPattern<::ISelectionProvider>(provider, UIA_SelectionPatternId);
            toggle = GetRawPattern<::IToggleProvider>(provider, UIA_TogglePatternId);
            value = GetRawPattern<::IValueProvider>(provider, UIA_ValuePatternId);
            tableItem = GetRawPattern<::ITableItemProvider>(provider, UIA_TableItemPatternId);
            table = GetRawPattern<::ITableProvider>(provider, UIA_TablePatternId);
            transform = GetRawPattern<::ITransformProvider2>(provider, UIA_TransformPattern2Id);
            window = GetRawPattern<::IWindowProvider>(provider, UIA_WindowPatternId);
            itemContainer = GetRawPattern<::IItemContainerProvider>(provider, UIA_ItemContainerPatternId);
            virtualizedItem = GetRawPattern<::IVirtualizedItemProvider>(provider, UIA_VirtualizedItemPatternId);
            synchronizedInput = GetRawPattern<::ISynchronizedInputProvider>(provider, UIA_SynchronizedInputPatternId);
            text = GetRawPattern<::ITextProvider2>(provider, UIA_TextPattern2Id);
            textChild = GetRawPattern<::ITextChildProvider>(provider, UIA_TextChildPatternId);
            annotation = GetRawPattern<::IAnnotationProvider>(provider, UIA_AnnotationPatternId);
            drag = GetRawPattern<::IDragProvider>(provider, UIA_DragPatternId);
            dropTarget = GetRawPattern<::IDropTargetProvider>(provider, UIA_DropTargetPatternId);
            objectModel = GetRawPattern<::IObjectModelProvider>(provider, UIA_ObjectModelPatternId);
            spreadsheet = GetRawPattern<::ISpreadsheetProvider>(provider, UIA_SpreadsheetPatternId);
            spreadsheetItem = GetRawPattern<::ISpreadsheetItemProvider>(provider, UIA_SpreadsheetItemPatternId);
            styles = GetRawPattern<::IStylesProvider>(provider, UIA_StylesPatternId);

            for (IUnknown* acquired : std::initializer_list<IUnknown*>{ invoke.Get(), dock.Get(), expandCollapse.Get(), gridItem.Get(), grid.Get(),
                multipleView.Get(), rangeValue.Get(), scrollItem.Get(), scroll.Get(), selectionItem.Get(), selection.Get(), toggle.Get(),
                value.Get(), tableItem.Get(), table.Get(), transform.Get(), window.Get(), itemContainer.Get(), virtualizedItem.Get(),
                synchronizedInput.Get(), text.Get(), textChild.Get(), annotation.Get(), drag.Get(), dropTarget.Get(), objectModel.Get(),
                spreadsheet.Get(), spreadsheetItem.Get(), styles.Get() })
            {
                VERIFY_IS_NOT_NULL(acquired);
            }

            wrl::ComPtr<::ITextRangeProvider> range;
            VERIFY_SUCCEEDED(text->get_DocumentRange(&range));
            VERIFY_IS_NOT_NULL(range.Get());
            VERIFY_SUCCEEDED(range.As(&textRange));
        }
    };

    // Scene used by the wrapper tests: a ChildHostButton whose UIA children are standalone peers. UI thread only.
    struct SourceScene
    {
        ChildHostButton^ host = nullptr;
        PatternSourcePeer^ source = nullptr;
        PatternSourcePeer^ survivor = nullptr;
        MockSet mocks;
        MockSet survivorMocks;

        ::Microsoft::UI::Xaml::Controls::StackPanel^ Build(const wchar_t* sourceName, const wchar_t* survivorName)
        {
            mocks.Create();
            survivorMocks.Create();
            source = ref new PatternSourcePeer(ref new Platform::String(sourceName));
            survivor = ref new PatternSourcePeer(ref new Platform::String(survivorName));
            mocks.Attach(source);
            survivorMocks.Attach(survivor);
            auto root = CreateHostTree(L"PatternHost", &host);
            host->m_children->Append(source);
            host->m_children->Append(survivor);
            return root;
        }

        void Release()
        {
            mocks = MockSet();
            survivorMocks = MockSet();
            source = nullptr;
            survivor = nullptr;
            host = nullptr;
        }
    };
}
