// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreImportsCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace mux = ::Microsoft::UI::Xaml;
namespace xc = ::Microsoft::UI::Xaml::Controls;
namespace wfx = ::Windows::Foundation;

namespace {

    // Runs a public API call that may throw and returns its HRESULT (S_OK when it did not throw).
    template <typename Func>
    HRESULT CiCaptureHResult(Func&& func)
    {
        try
        {
            func();
            return S_OK;
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
    }

    bool CiSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
        Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
        return first && second &&
            SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity))) &&
            SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))) &&
            firstIdentity.Get() == secondIdentity.Get();
    }

    Platform::Object^ CiConvert(Platform::Type^ type, const wchar_t* text)
    {
        return mux::Markup::XamlBindingHelper::ConvertValue(type, ref new Platform::String(text));
    }

    bool CiEqualsIgnoreCase(Platform::String^ actual, const wchar_t* expected)
    {
        return actual != nullptr && _wcsicmp(actual->Data(), expected) == 0;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace PropertySystem {

    bool CoreImportsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CoreImportsCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CoreImportsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CoreImportsCoverageIntegrationTests::VerifyConvertValueParsesPointAndRectFromString()
    {
        TestCleanupWrapper cleanup;

        struct
        {
            HRESULT point = E_FAIL;
            wfx::Point pointValue{};
            HRESULT rect = E_FAIL;
            wfx::Rect rectValue{};
            HRESULT spacedRect = E_FAIL;
            wfx::Rect spacedRectValue{};
            HRESULT zeroRect = E_FAIL;
            wfx::Rect zeroRectValue{ 9, 9, 9, 9 };
            HRESULT negativeWidth = S_OK;
            HRESULT negativeHeight = S_OK;
            HRESULT malformedPoint = S_OK;
        } r;

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                r.point = CiCaptureHResult([&]() { r.pointValue = safe_cast<wfx::Point>(CiConvert(wfx::Point::typeid, L"3.5,-2")); });
                r.rect = CiCaptureHResult([&]() { r.rectValue = safe_cast<wfx::Rect>(CiConvert(wfx::Rect::typeid, L"1,2,30,40")); });
                r.spacedRect = CiCaptureHResult([&]() { r.spacedRectValue = safe_cast<wfx::Rect>(CiConvert(wfx::Rect::typeid, L" 0.5 , 4 ,7,9 ")); });
                r.zeroRect = CiCaptureHResult([&]() { r.zeroRectValue = safe_cast<wfx::Rect>(CiConvert(wfx::Rect::typeid, L"6,7,0,0")); });
                r.negativeWidth = CiCaptureHResult([&]() { CiConvert(wfx::Rect::typeid, L"0,0,-1,5"); });
                r.negativeHeight = CiCaptureHResult([&]() { CiConvert(wfx::Rect::typeid, L"0,0,5,-1"); });
                r.malformedPoint = CiCaptureHResult([&]() { CiConvert(wfx::Point::typeid, L"abc"); });
            });
        }

        LOG_OUTPUT(L"point=0x%08x rect=0x%08x spaced=0x%08x zero=0x%08x negW=0x%08x negH=0x%08x bad=0x%08x",
            r.point, r.rect, r.spacedRect, r.zeroRect, r.negativeWidth, r.negativeHeight, r.malformedPoint);

        VERIFY_ARE_EQUAL(S_OK, r.point);
        VERIFY_ARE_EQUAL(3.5f, r.pointValue.X);
        VERIFY_ARE_EQUAL(-2.0f, r.pointValue.Y);

        VERIFY_ARE_EQUAL(S_OK, r.rect);
        VERIFY_ARE_EQUAL(1.0f, r.rectValue.X);
        VERIFY_ARE_EQUAL(2.0f, r.rectValue.Y);
        VERIFY_ARE_EQUAL(30.0f, r.rectValue.Width);
        VERIFY_ARE_EQUAL(40.0f, r.rectValue.Height);

        VERIFY_ARE_EQUAL(S_OK, r.spacedRect);
        VERIFY_ARE_EQUAL(0.5f, r.spacedRectValue.X);
        VERIFY_ARE_EQUAL(4.0f, r.spacedRectValue.Y);
        VERIFY_ARE_EQUAL(7.0f, r.spacedRectValue.Width);
        VERIFY_ARE_EQUAL(9.0f, r.spacedRectValue.Height);

        // A zero size is valid; only negative sizes are rejected.
        VERIFY_ARE_EQUAL(S_OK, r.zeroRect);
        VERIFY_ARE_EQUAL(6.0f, r.zeroRectValue.X);
        VERIFY_ARE_EQUAL(7.0f, r.zeroRectValue.Y);
        VERIFY_ARE_EQUAL(0.0f, r.zeroRectValue.Width);
        VERIFY_ARE_EQUAL(0.0f, r.zeroRectValue.Height);

        VERIFY_ARE_EQUAL(E_INVALIDARG, r.negativeWidth);
        VERIFY_ARE_EQUAL(E_INVALIDARG, r.negativeHeight);
        VERIFY_ARE_EQUAL(E_INVALIDARG, r.malformedPoint);
    }

    void CoreImportsCoverageIntegrationTests::VerifyClearValueRejectsReadOnlyDependencyProperty()
    {
        TestCleanupWrapper cleanup;

        struct
        {
            HRESULT layout = E_FAIL;
            double actualWidthBefore = 0;
            HRESULT clearReadOnly = S_OK;
            double actualWidthAfterFailure = 0;
            double widthAfterFailure = 0;
            HRESULT clearWritable = E_FAIL;
            double widthAfterClear = 0;
            bool widthLocalValueUnset = false;
            double heightAfterClear = 0;
        } r;

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                // The element is laid out directly rather than through the window, so the checks below never depend on
                // the window's frame loop (which also clears values internally) reaching idle.
                auto border = ref new xc::Border();
                border->Width = 120;
                border->Height = 40;
                r.layout = CiCaptureHResult([&]()
                {
                    border->Measure(wfx::Size(300, 300));
                    border->Arrange(wfx::Rect(0, 0, 300, 300));
                });

                r.actualWidthBefore = border->ActualWidth;
                r.clearReadOnly = CiCaptureHResult([&]() { border->ClearValue(mux::FrameworkElement::ActualWidthProperty); });
                r.actualWidthAfterFailure = border->ActualWidth;
                r.widthAfterFailure = border->Width;

                r.clearWritable = CiCaptureHResult([&]() { border->ClearValue(mux::FrameworkElement::WidthProperty); });
                r.widthAfterClear = border->Width;
                r.widthLocalValueUnset = border->ReadLocalValue(mux::FrameworkElement::WidthProperty) == mux::DependencyProperty::UnsetValue;
                r.heightAfterClear = border->Height;
            });
        }

        VERIFY_ARE_EQUAL(S_OK, r.layout);
        VERIFY_ARE_EQUAL(120.0, r.actualWidthBefore);
        VERIFY_ARE_EQUAL(E_INVALIDARG, r.clearReadOnly);
        VERIFY_ARE_EQUAL(120.0, r.actualWidthAfterFailure);
        VERIFY_ARE_EQUAL(120.0, r.widthAfterFailure);

        VERIFY_ARE_EQUAL(S_OK, r.clearWritable);
        VERIFY_IS_TRUE(std::isnan(r.widthAfterClear));
        VERIFY_IS_TRUE(r.widthLocalValueUnset);
        VERIFY_ARE_EQUAL(40.0, r.heightAfterClear, L"Clearing Width leaves other local values alone.");
    }

    void CoreImportsCoverageIntegrationTests::VerifyPageWithSwapChainBackgroundPanelRejectsUnsupportedProperties()
    {
        TestCleanupWrapper cleanup;

        struct
        {
            HRESULT contentOverWidth = S_OK;
            double widthAfterContent = 0;
            bool tagKeptA = false;
            HRESULT contentClean = E_FAIL;
            HRESULT tag = E_FAIL;
            bool tagKept = false;
            HRESULT opacity = S_OK;
            double opacityAfter = 0;
            HRESULT margin = S_OK;
            mux::Thickness marginAfter{ 9, 9, 9, 9 };
            HRESULT controlOpacity = E_FAIL;
            double controlOpacityAfter = 0;
            HRESULT controlMargin = E_FAIL;
            mux::Thickness controlMarginAfter{};
            HRESULT reparent = S_OK;
            bool contentKeptB = false;
            HRESULT controlReparent = E_FAIL;
        } r;

        static const size_t c_blockedCount = 13;
        struct
        {
            const wchar_t* name = L"";
            HRESULT set = E_FAIL;
            bool setBefore = false;
            HRESULT content = S_OK;
            bool cleared = false;
        } blocked[c_blockedCount];

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                // A blocked property set before the panel arrives is cleared, and the content assignment fails.
                auto pageWithWidth = ref new xc::Page();
                pageWithWidth->Width = 100;
                pageWithWidth->Tag = ref new Platform::String(L"kept");
                auto panelA = ref new xc::SwapChainBackgroundPanel();
                r.contentOverWidth = CiCaptureHResult([&]() { pageWithWidth->Content = panelA; });
                r.widthAfterContent = pageWithWidth->Width;
                auto keptTag = dynamic_cast<Platform::String^>(pageWithWidth->Tag);
                r.tagKeptA = keptTag != nullptr && Platform::String::CompareOrdinal(keptTag, L"kept") == 0;

                // Each unsupported property, set alone on its own Page before the panel arrives, makes the content
                // assignment fail and is cleared (one property per Page, because the first offending property stops the check).
                struct BlockedCase
                {
                    const wchar_t* name;
                    mux::DependencyProperty^ property;
                    std::function<void(xc::Page^)> set;
                };
                const BlockedCase cases[] =
                {
                    { L"Clip", mux::UIElement::ClipProperty, [](xc::Page^ p)
                        {
                            auto clip = ref new mux::Media::RectangleGeometry();
                            clip->Rect = wfx::Rect(1, 2, 30, 40);
                            p->Clip = clip;
                        } },
                    { L"Opacity", mux::UIElement::OpacityProperty, [](xc::Page^ p) { p->Opacity = 0.5; } },
                    { L"RenderTransform", mux::UIElement::RenderTransformProperty, [](xc::Page^ p) { p->RenderTransform = ref new mux::Media::TranslateTransform(); } },
                    { L"Projection", mux::UIElement::ProjectionProperty, [](xc::Page^ p) { p->Projection = ref new mux::Media::PlaneProjection(); } },
                    { L"RenderTransformOrigin", mux::UIElement::RenderTransformOriginProperty, [](xc::Page^ p) { p->RenderTransformOrigin = wfx::Point(0.5f, 0.25f); } },
                    { L"Width", mux::FrameworkElement::WidthProperty, [](xc::Page^ p) { p->Width = 100; } },
                    { L"Height", mux::FrameworkElement::HeightProperty, [](xc::Page^ p) { p->Height = 50; } },
                    { L"MinWidth", mux::FrameworkElement::MinWidthProperty, [](xc::Page^ p) { p->MinWidth = 10; } },
                    { L"MaxWidth", mux::FrameworkElement::MaxWidthProperty, [](xc::Page^ p) { p->MaxWidth = 200; } },
                    { L"MinHeight", mux::FrameworkElement::MinHeightProperty, [](xc::Page^ p) { p->MinHeight = 10; } },
                    { L"MaxHeight", mux::FrameworkElement::MaxHeightProperty, [](xc::Page^ p) { p->MaxHeight = 200; } },
                    { L"Margin", mux::FrameworkElement::MarginProperty, [](xc::Page^ p) { p->Margin = mux::Thickness{ 1, 2, 3, 4 }; } },
                    { L"Background", xc::Control::BackgroundProperty, [](xc::Page^ p) { p->Background = ref new mux::Media::SolidColorBrush(); } },
                };
                static_assert(ARRAYSIZE(cases) == c_blockedCount, "one result per blocked property");
                for (size_t i = 0; i < c_blockedCount; i++)
                {
                    auto blockedPage = ref new xc::Page();
                    blocked[i].name = cases[i].name;
                    blocked[i].set = CiCaptureHResult([&]() { cases[i].set(blockedPage); });
                    blocked[i].setBefore = blockedPage->ReadLocalValue(cases[i].property) != mux::DependencyProperty::UnsetValue;
                    blocked[i].content = CiCaptureHResult([&]() { blockedPage->Content = ref new xc::SwapChainBackgroundPanel(); });
                    blocked[i].cleared = blockedPage->ReadLocalValue(cases[i].property) == mux::DependencyProperty::UnsetValue;
                }

                auto page = ref new xc::Page();
                auto panelB = ref new xc::SwapChainBackgroundPanel();
                r.contentClean = CiCaptureHResult([&]() { page->Content = panelB; });
                r.tag = CiCaptureHResult([&]() { page->Tag = ref new Platform::String(L"kept"); });
                auto tag = dynamic_cast<Platform::String^>(page->Tag);
                r.tagKept = tag != nullptr && Platform::String::CompareOrdinal(tag, L"kept") == 0;
                r.opacity = CiCaptureHResult([&]() { page->Opacity = 0.5; });
                r.opacityAfter = page->Opacity;
                r.margin = CiCaptureHResult([&]() { page->Margin = mux::Thickness{ 1, 2, 3, 4 }; });
                r.marginAfter = page->Margin;

                // The same properties are fine on a Page with ordinary content.
                auto controlPage = ref new xc::Page();
                controlPage->Content = ref new xc::Grid();
                r.controlOpacity = CiCaptureHResult([&]() { controlPage->Opacity = 0.5; });
                r.controlOpacityAfter = controlPage->Opacity;
                r.controlMargin = CiCaptureHResult([&]() { controlPage->Margin = mux::Thickness{ 1, 2, 3, 4 }; });
                r.controlMarginAfter = controlPage->Margin;

                // Such a Page must be the root visual.
                auto host = ref new xc::Grid();
                r.reparent = CiCaptureHResult([&]() { host->Children->Append(page); });
                r.contentKeptB = CiSameObject(page->Content, panelB);

                auto controlHost = ref new xc::Grid();
                r.controlReparent = CiCaptureHResult([&]() { controlHost->Children->Append(controlPage); });
            });
        }

        LOG_OUTPUT(L"contentOverWidth=0x%08x width=%f contentClean=0x%08x tag=0x%08x opacity=0x%08x (%f) margin=0x%08x (%f,%f,%f,%f) controlOpacity=0x%08x reparent=0x%08x controlReparent=0x%08x",
            r.contentOverWidth, r.widthAfterContent, r.contentClean, r.tag, r.opacity, r.opacityAfter, r.margin,
            r.marginAfter.Left, r.marginAfter.Top, r.marginAfter.Right, r.marginAfter.Bottom,
            r.controlOpacity, r.reparent, r.controlReparent);

        // CErrorService::OriginateInvalidOperationError returns E_FAIL for every SwapChainBackgroundPanel rejection.
        VERIFY_ARE_EQUAL(E_FAIL, r.contentOverWidth);
        VERIFY_IS_TRUE(std::isnan(r.widthAfterContent), L"Width was cleared.");
        VERIFY_IS_TRUE(r.tagKeptA, L"Only unsupported properties are cleared.");

        for (const auto& b : blocked)
        {
            LOG_OUTPUT(L"%s: set=0x%08x setBefore=%d content=0x%08x cleared=%d", b.name, b.set, b.setBefore, b.content, b.cleared);
            VERIFY_ARE_EQUAL(S_OK, b.set, b.name);
            VERIFY_IS_TRUE(b.setBefore, b.name);
            VERIFY_ARE_EQUAL(E_FAIL, b.content, b.name);
            VERIFY_IS_TRUE(b.cleared, b.name);
        }

        VERIFY_ARE_EQUAL(S_OK, r.contentClean);
        VERIFY_ARE_EQUAL(S_OK, r.tag);
        VERIFY_IS_TRUE(r.tagKept);
        VERIFY_ARE_EQUAL(E_FAIL, r.opacity);
        VERIFY_ARE_EQUAL(1.0, r.opacityAfter, L"Opacity was reset to its default.");
        VERIFY_ARE_EQUAL(E_FAIL, r.margin);
        VERIFY_ARE_EQUAL(0.0, r.marginAfter.Left);
        VERIFY_ARE_EQUAL(0.0, r.marginAfter.Top);
        VERIFY_ARE_EQUAL(0.0, r.marginAfter.Right);
        VERIFY_ARE_EQUAL(0.0, r.marginAfter.Bottom);

        VERIFY_ARE_EQUAL(S_OK, r.controlOpacity);
        VERIFY_ARE_EQUAL(0.5, r.controlOpacityAfter);
        VERIFY_ARE_EQUAL(S_OK, r.controlMargin);
        VERIFY_ARE_EQUAL(1.0, r.controlMarginAfter.Left);
        VERIFY_ARE_EQUAL(2.0, r.controlMarginAfter.Top);
        VERIFY_ARE_EQUAL(3.0, r.controlMarginAfter.Right);
        VERIFY_ARE_EQUAL(4.0, r.controlMarginAfter.Bottom);

        VERIFY_ARE_EQUAL(E_FAIL, r.reparent);
        VERIFY_IS_TRUE(r.contentKeptB);
        VERIFY_ARE_EQUAL(S_OK, r.controlReparent);
    }

    void CoreImportsCoverageIntegrationTests::VerifyBaseUriAndRelativeUriPropertyResolution()
    {
        TestCleanupWrapper cleanup;

        static const wchar_t c_componentUri[] = L"ms-appx:///resources/native/framework/naming/NamedUserControlWithNamedChild.xaml";

        struct
        {
            HRESULT load = E_FAIL;
            Platform::String^ baseUri = nullptr;
            bool looseBaseUriNull = false;
            HRESULT relativePage = E_FAIL;
            Platform::String^ resolvedPage = nullptr;
            HRESULT relativeImage = E_FAIL;
            Platform::String^ resolvedImage = nullptr;
            HRESULT absolute = E_FAIL;
            Platform::String^ resolvedAbsolute = nullptr;
            HRESULT parsedRelative = E_FAIL;
            Platform::String^ parsedNavigateUri = nullptr;
        } r;

        // Stores the text as the raw property value; NavigateUri resolves it when read.
        auto setAndReadNavigateUri = [](const wchar_t* text, Platform::String^& resolved)
        {
            return CiCaptureHResult([&]()
            {
                auto link = ref new mux::Documents::Hyperlink();
                mux::Markup::XamlBindingHelper::SetPropertyFromString(link, mux::Documents::Hyperlink::NavigateUriProperty, ref new Platform::String(text));
                auto uri = link->NavigateUri;
                resolved = uri ? uri->AbsoluteUri : nullptr;
            });
        };

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                auto component = ref new xc::UserControl();
                r.load = CiCaptureHResult([&]()
                {
                    mux::Application::LoadComponent(component, ref new wfx::Uri(ref new Platform::String(c_componentUri)),
                        xc::Primitives::ComponentResourceLocation::Application);
                });
                auto baseUri = component->BaseUri;
                r.baseUri = baseUri ? baseUri->AbsoluteCanonicalUri : nullptr;
                r.looseBaseUriNull = (ref new xc::Border())->BaseUri == nullptr;

                r.relativePage = setAndReadNavigateUri(L"docs/page.html", r.resolvedPage);
                r.relativeImage = setAndReadNavigateUri(L"img/pic.png", r.resolvedImage);
                r.absolute = setAndReadNavigateUri(L"https://example.com/a/b.html", r.resolvedAbsolute);

                r.parsedRelative = CiCaptureHResult([&]()
                {
                    auto text = safe_cast<xc::TextBlock^>(mux::Markup::XamlReader::Load(
                        L"<TextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                        L"<Hyperlink NavigateUri='docs/page.html'>a</Hyperlink></TextBlock>"));
                    auto parsedLink = safe_cast<mux::Documents::Hyperlink^>(text->Inlines->GetAt(0));
                    auto uri = parsedLink->NavigateUri;
                    r.parsedNavigateUri = uri ? uri->AbsoluteUri : nullptr;
                });
            });
        }

        LOG_OUTPUT(L"load=0x%08x base=%s page=0x%08x %s image=0x%08x %s absolute=0x%08x parsed=0x%08x %s",
            r.load, r.baseUri ? r.baseUri->Data() : L"<null>",
            r.relativePage, r.resolvedPage ? r.resolvedPage->Data() : L"<null>",
            r.relativeImage, r.resolvedImage ? r.resolvedImage->Data() : L"<null>", r.absolute,
            r.parsedRelative, r.parsedNavigateUri ? r.parsedNavigateUri->Data() : L"<null>");

        VERIFY_ARE_EQUAL(S_OK, r.load);
        VERIFY_IS_TRUE(CiEqualsIgnoreCase(r.baseUri, c_componentUri));
        VERIFY_IS_TRUE(r.looseBaseUriNull);

        // A relative value becomes <application base URI> + <relative text>; the base itself depends on the host package.
        VERIFY_ARE_EQUAL(S_OK, r.relativePage);
        VERIFY_ARE_EQUAL(S_OK, r.relativeImage);
        VERIFY_IS_NOT_NULL(r.resolvedPage);
        VERIFY_IS_NOT_NULL(r.resolvedImage);
        const std::wstring page(r.resolvedPage->Data());
        const std::wstring pageSuffix(L"docs/page.html");
        VERIFY_IS_TRUE(page.size() > pageSuffix.size() && page.compare(page.size() - pageSuffix.size(), pageSuffix.size(), pageSuffix) == 0);
        const std::wstring basePrefix = page.substr(0, page.size() - pageSuffix.size());
        LOG_OUTPUT(L"Resolved base: %s", basePrefix.c_str());
        VERIFY_IS_TRUE(basePrefix.find(L":///") != std::wstring::npos && basePrefix.back() == L'/');
        VERIFY_IS_TRUE(CiEqualsIgnoreCase(r.resolvedImage, (basePrefix + L"img/pic.png").c_str()));

        // Absolute values are not rebased, and markup resolves relative values the same way.
        VERIFY_ARE_EQUAL(S_OK, r.absolute);
        VERIFY_IS_TRUE(CiEqualsIgnoreCase(r.resolvedAbsolute, L"https://example.com/a/b.html"));
        VERIFY_ARE_EQUAL(S_OK, r.parsedRelative);
        VERIFY_IS_TRUE(CiEqualsIgnoreCase(r.parsedNavigateUri, page.c_str()));
    }

    void CoreImportsCoverageIntegrationTests::VerifyConvertValueRejectsTypesWithoutStringConversion()
    {
        TestCleanupWrapper cleanup;

        struct
        {
            HRESULT uri = E_FAIL;
            Platform::String^ uriText = nullptr;
            HRESULT propertySet = S_OK;
            HRESULT calendar = S_OK;
        } r;

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                // Positive control: a string converts to a Uri.
                r.uri = CiCaptureHResult([&]()
                {
                    auto uri = dynamic_cast<wfx::Uri^>(CiConvert(wfx::Uri::typeid, L"https://example.com/x/y.html"));
                    r.uriText = uri ? uri->AbsoluteUri : nullptr;
                });

                // Runtime classes outside XAML's type table have no string conversion.
                r.propertySet = CiCaptureHResult([&]() { CiConvert(wfx::Collections::PropertySet::typeid, L"abc"); });
                r.calendar = CiCaptureHResult([&]() { CiConvert(::Windows::Globalization::Calendar::typeid, L"2024"); });
            });
        }

        LOG_OUTPUT(L"uri=0x%08x propertySet=0x%08x calendar=0x%08x", r.uri, r.propertySet, r.calendar);

        VERIFY_ARE_EQUAL(S_OK, r.uri);
        VERIFY_IS_TRUE(CiEqualsIgnoreCase(r.uriText, L"https://example.com/x/y.html"));

        // ConvertValue reports every converter failure as E_INVALIDARG, so this checks the public contract only; it does
        // not identify which internal conversion step rejected the type.
        VERIFY_ARE_EQUAL(E_INVALIDARG, r.propertySet);
        VERIFY_ARE_EQUAL(E_INVALIDARG, r.calendar);
    }

    void CoreImportsCoverageIntegrationTests::VerifyInvalidStructValuesStyleSettersAndTimerRegistrations()
    {
        TestCleanupWrapper cleanup;

        // One row per misuse; each row runs on its own in a try/catch and reports the HRESULT of its operation.
        struct Row
        {
            const wchar_t* name;
            std::function<void()> action;
            HRESULT result;
        };

        const wchar_t* const c_presentationNs = L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'";
        xc::Border^ styledBorder = nullptr;
        Platform::Object^ styledBackground = nullptr;
        bool timersEnabled = true;

        std::vector<Row> rows;
        rows.push_back({ L"Markup CornerRadius with a negative radius", [&]()
        {
            mux::Markup::XamlReader::Load(ref new Platform::String((std::wstring(L"<Border ") + c_presentationNs + L" CornerRadius='-1'/>").c_str()));
        }, S_OK });
        rows.push_back({ L"Markup Size with negative width and height", [&]()
        {
            mux::Markup::XamlReader::Load(ref new Platform::String((std::wstring(L"<ArcSegment ") + c_presentationNs + L" Size='-1,-1'/>").c_str()));
        }, S_OK });
        rows.push_back({ L"GridLength with a negative pixel value", [&]()
        {
            mux::GridLength length;
            length.Value = -1.0;
            length.GridUnitType = mux::GridUnitType::Pixel;
            (ref new xc::RowDefinition())->Height = length;
        }, S_OK });
        rows.push_back({ L"GridLength with an undefined unit type", [&]()
        {
            mux::GridLength length;
            length.Value = 1.0;
            length.GridUnitType = static_cast<mux::GridUnitType>(7);
            (ref new xc::ColumnDefinition())->Width = length;
        }, S_OK });
        rows.push_back({ L"Border Style with a setter for Control.Background", [&]()
        {
            // Style never checks a setter's property against its target type; applying it skips the setter.
            auto style = ref new mux::Style(::Windows::UI::Xaml::Interop::TypeName(xc::Border::typeid));
            style->Setters->Append(ref new mux::Setter(xc::Control::BackgroundProperty, ref new mux::Media::SolidColorBrush(::Microsoft::UI::Colors::Red)));
            styledBorder = ref new xc::Border();
            styledBorder->Width = 40;
            styledBorder->Height = 40;
            TestServices::WindowHelper->WindowContent = styledBorder;
            styledBorder->Style = style;
            styledBackground = styledBorder->Background;
        }, S_OK });
        rows.push_back({ L"DispatcherTimer.Tick removal with another timer's token, then with its own", [&]()
        {
            auto first = ref new mux::DispatcherTimer();
            auto second = ref new mux::DispatcherTimer();
            auto noop = [](Platform::Object^, Platform::Object^) {};
            auto firstToken = first->Tick += ref new wfx::EventHandler<Platform::Object^>(noop);
            auto secondToken = second->Tick += ref new wfx::EventHandler<Platform::Object^>(noop);
            first->Tick -= secondToken;
            first->Tick -= firstToken;
            second->Tick -= secondToken;
            timersEnabled = first->IsEnabled || second->IsEnabled;
        }, S_OK });

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                for (auto& row : rows)
                {
                    row.result = CiCaptureHResult(row.action);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        for (const auto& row : rows)
        {
            LOG_OUTPUT(L"%s: 0x%08X", row.name, static_cast<unsigned int>(row.result));
        }

        VERIFY_ARE_EQUAL(static_cast<size_t>(6), rows.size());
        // Markup values are rejected by the parser (E_XAMLPARSEFAILED); GridLength values by property validation.
        const HRESULT c_eXamlParseFailed = static_cast<HRESULT>(0x802B000A);
        VERIFY_ARE_EQUAL(c_eXamlParseFailed, rows[0].result);
        VERIFY_ARE_EQUAL(c_eXamlParseFailed, rows[1].result);
        VERIFY_ARE_EQUAL(E_INVALIDARG, rows[2].result);
        VERIFY_ARE_EQUAL(E_INVALIDARG, rows[3].result);
        VERIFY_ARE_EQUAL(S_OK, rows[4].result);
        VERIFY_IS_NOT_NULL(styledBorder);
        VERIFY_IS_NULL(styledBackground);
        VERIFY_ARE_EQUAL(S_OK, rows[5].result);
        VERIFY_IS_FALSE(timersEnabled);
    }

    void CoreImportsCoverageIntegrationTests::VerifyObjectKeyFrameWithoutValueOnValueTypedTargets()
    {
        TestCleanupWrapper cleanup;

        // One storyboard per target: SkipToFill stops at the first animation that fails, so targets sharing a storyboard
        // would leave the later ones unapplied.
        static const wchar_t* const targetNames[] = { L"Orientation", L"HorizontalAlignment", L"Color" };
        constexpr size_t targetCount = ARRAYSIZE(targetNames);
        struct Observed
        {
            int unhandled = 0;
            HRESULT begin[targetCount] = { E_PENDING, E_PENDING, E_PENDING };
            HRESULT skipToFill[targetCount] = { E_PENDING, E_PENDING, E_PENDING };
            HRESULT stop[targetCount] = { E_PENDING, E_PENDING, E_PENDING };
            mux::Controls::Orientation orientation = mux::Controls::Orientation::Horizontal;
            mux::HorizontalAlignment alignment = mux::HorizontalAlignment::Left;
            bool colorUnchanged = false;
        };
        auto observed = std::make_shared<Observed>();
        wfx::EventRegistrationToken unhandledToken = {};
        std::vector<mux::Media::Animation::Storyboard^> storyboards;

        // Mark any reported animation failure handled, and remove the handler and stop the storyboards on any exit.
        auto restore = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (auto storyboard : storyboards)
                    {
                        try { storyboard->Stop(); } catch (...) {}
                    }
                    storyboards.clear();
                    if (unhandledToken.Value != 0)
                    {
                        mux::Application::Current->UnhandledException -= unhandledToken;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring the animation state failed.");
            }
        });

        xc::StackPanel^ panel = nullptr;
        mux::Media::SolidColorBrush^ brush = nullptr;
        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                unhandledToken = mux::Application::Current->UnhandledException += ref new mux::UnhandledExceptionEventHandler(
                    [observed](Platform::Object^, mux::UnhandledExceptionEventArgs^ args)
                    {
                        ++observed->unhandled;
                        args->Handled = true;
                    });

                brush = ref new mux::Media::SolidColorBrush(::Microsoft::UI::Colors::Blue);
                panel = ref new xc::StackPanel();
                panel->Width = 40;
                panel->Height = 40;
                panel->Background = brush;
                TestServices::WindowHelper->WindowContent = panel;

                // An ObjectAnimationUsingKeyFrames whose only key frame has no Value animates an enum, another enum
                // and a Color property: the null object cannot be converted to those value types.
                mux::DependencyObject^ targets[] = { panel, panel, brush };
                static_assert(ARRAYSIZE(targets) == ARRAYSIZE(targetNames), "one target per name");
                for (size_t i = 0; i < ARRAYSIZE(targets); ++i)
                {
                    auto animation = ref new mux::Media::Animation::ObjectAnimationUsingKeyFrames();
                    auto frame = ref new mux::Media::Animation::DiscreteObjectKeyFrame();
                    frame->KeyTime = mux::Media::Animation::KeyTimeHelper::FromTimeSpan(wfx::TimeSpan{ 0 });
                    animation->KeyFrames->Append(frame);
                    mux::Media::Animation::Storyboard::SetTarget(animation, targets[i]);
                    mux::Media::Animation::Storyboard::SetTargetProperty(animation, ref new Platform::String(targetNames[i]));
                    auto storyboard = ref new mux::Media::Animation::Storyboard();
                    storyboard->Children->Append(animation);
                    storyboards.push_back(storyboard);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            // Begin, SkipToFill and Stop each storyboard in one UI thread turn: SkipToFill applies the key frame value
            // synchronously, and stopping before the next frame keeps the failing animation out of the frame ticks.
            RunOnUIThread([&]()
            {
                for (size_t i = 0; i < storyboards.size() && i < ARRAYSIZE(targetNames); ++i)
                {
                    auto storyboard = storyboards[i];
                    observed->begin[i] = CiCaptureHResult([&]() { storyboard->Begin(); });
                    observed->skipToFill[i] = CiCaptureHResult([&]() { storyboard->SkipToFill(); });
                    observed->stop[i] = CiCaptureHResult([&]() { storyboard->Stop(); });
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        int unhandled = -1;
        RunOnUIThread([&]()
        {
            observed->orientation = panel->Orientation;
            observed->alignment = panel->HorizontalAlignment;
            const auto color = brush->Color;
            observed->colorUnchanged = color.A == 0xFF && color.R == 0 && color.G == 0 && color.B == 0xFF;
            unhandled = observed->unhandled;
        });

        LOG_OUTPUT(L"Orientation %d; HorizontalAlignment %d; color unchanged %d; unhandled reports %d.",
            static_cast<int>(observed->orientation), static_cast<int>(observed->alignment), observed->colorUnchanged, unhandled);
        for (size_t i = 0; i < targetCount; ++i)
        {
            LOG_OUTPUT(L"%s: Begin 0x%08X; SkipToFill 0x%08X; Stop 0x%08X.", targetNames[i],
                static_cast<unsigned int>(observed->begin[i]), static_cast<unsigned int>(observed->skipToFill[i]), static_cast<unsigned int>(observed->stop[i]));
            VERIFY_ARE_EQUAL(S_OK, observed->begin[i], targetNames[i]);
            // The failed animated value is originated as E_NER_ARGUMENT_EXCEPTION (CAnimation::DoAnimationValueOperation).
            VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x800F1001), observed->skipToFill[i], targetNames[i]);
            VERIFY_ARE_EQUAL(S_OK, observed->stop[i], targetNames[i]);
        }
        VERIFY_ARE_EQUAL(mux::Controls::Orientation::Vertical, observed->orientation);
        VERIFY_ARE_EQUAL(mux::HorizontalAlignment::Stretch, observed->alignment);
        VERIFY_IS_TRUE(observed->colorUnchanged);
    }

    void CoreImportsCoverageIntegrationTests::VerifyNestedComponentUidLookupValues()
    {
        TestCleanupWrapper cleanup;

        // AKScenario.xaml has x:Uid elements; a nested component's x:Uid resources are looked up under its first folder.
        // The second row addresses the same file with an empty first path segment.
        struct Row
        {
            const wchar_t* name;
            const wchar_t* uri;
            HRESULT result;
        };
        Row rows[] = {
            { L"component folder", L"ms-appx:///resources/native/external/foundation/input/AccessKeys/AKScenario.xaml", E_PENDING },
            { L"empty first segment", L"ms-appx:////resources/native/external/foundation/input/AccessKeys/AKScenario.xaml", E_PENDING },
        };

        {
            DisableErrorReportingScopeGuard errorGuard;
            RunOnUIThread([&]()
            {
                for (auto& row : rows)
                {
                    row.result = CiCaptureHResult([&]()
                    {
                        mux::Application::LoadComponent(ref new xc::Grid(), ref new wfx::Uri(ref new Platform::String(row.uri)),
                            xc::Primitives::ComponentResourceLocation::Nested);
                    });
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        for (const auto& row : rows)
        {
            LOG_OUTPUT(L"LoadComponent (nested, %s) returned 0x%08X.", row.name, static_cast<unsigned int>(row.result));
        }
        VERIFY_ARE_EQUAL(S_OK, rows[0].result);
        // The same markup addressed with an empty first path segment is not loaded; LoadComponent reports E_XAMLPARSEFAILED.
        VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x802B000A), rows[1].result);
    }

} } } } } }
