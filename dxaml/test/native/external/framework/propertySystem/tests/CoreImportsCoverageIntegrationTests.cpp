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
            HRESULT contentOverWidth = E_FAIL;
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

        VERIFY_IS_TRUE(FAILED(r.contentOverWidth));
        VERIFY_IS_TRUE(std::isnan(r.widthAfterContent), L"Width was cleared.");
        VERIFY_IS_TRUE(r.tagKeptA, L"Only unsupported properties are cleared.");

        for (const auto& b : blocked)
        {
            LOG_OUTPUT(L"%s: set=0x%08x setBefore=%d content=0x%08x cleared=%d", b.name, b.set, b.setBefore, b.content, b.cleared);
            VERIFY_ARE_EQUAL(S_OK, b.set, b.name);
            VERIFY_IS_TRUE(b.setBefore, b.name);
            VERIFY_IS_TRUE(FAILED(b.content), b.name);
            VERIFY_IS_TRUE(b.cleared, b.name);
        }

        VERIFY_ARE_EQUAL(S_OK, r.contentClean);
        VERIFY_ARE_EQUAL(S_OK, r.tag);
        VERIFY_IS_TRUE(r.tagKept);
        VERIFY_IS_TRUE(FAILED(r.opacity));
        VERIFY_ARE_EQUAL(1.0, r.opacityAfter, L"Opacity was reset to its default.");
        VERIFY_IS_TRUE(FAILED(r.margin));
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

        VERIFY_IS_TRUE(FAILED(r.reparent));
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
            bool propertySetResultNull = false;
            HRESULT calendar = S_OK;
            bool calendarResultNull = false;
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
                Platform::Object^ converted = nullptr;
                r.propertySet = CiCaptureHResult([&]() { converted = CiConvert(wfx::Collections::PropertySet::typeid, L"abc"); });
                r.propertySetResultNull = converted == nullptr;
                converted = nullptr;
                r.calendar = CiCaptureHResult([&]() { converted = CiConvert(::Windows::Globalization::Calendar::typeid, L"2024"); });
                r.calendarResultNull = converted == nullptr;
            });
        }

        LOG_OUTPUT(L"uri=0x%08x propertySet=0x%08x calendar=0x%08x", r.uri, r.propertySet, r.calendar);

        VERIFY_ARE_EQUAL(S_OK, r.uri);
        VERIFY_IS_TRUE(CiEqualsIgnoreCase(r.uriText, L"https://example.com/x/y.html"));

        VERIFY_ARE_EQUAL(E_INVALIDARG, r.propertySet);
        VERIFY_IS_TRUE(r.propertySetResultNull);
        VERIFY_ARE_EQUAL(E_INVALIDARG, r.calendar);
        VERIFY_IS_TRUE(r.calendarResultNull);
    }

} } } } } }
