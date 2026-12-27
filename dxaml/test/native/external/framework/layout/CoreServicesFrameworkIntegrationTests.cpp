// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreServicesFrameworkIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <IslandCoreTestHelpers.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace IslandCoreTestHelpers;

namespace {

    // XamlParseFailed (FACILITY_XAML, E_XAMLPARSEFAILED).
    const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

    UIElement^ CurrentLayoutExceptionElement()
    {
        return Primitives::LayoutInformation::GetLayoutExceptionElement(TestServices::WindowHelper->CurrentDispatcher);
    }

    bool SameRect(::Windows::Foundation::Rect actual, float x, float y, float width, float height)
    {
        return actual.X == x && actual.Y == y && actual.Width == width && actual.Height == height;
    }

    Platform::String^ GridWithDictionary(const wchar_t* dictionary)
    {
        return ref new Platform::String((std::wstring(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'><Grid.Resources>") +
            dictionary + L"</Grid.Resources></Grid>").c_str());
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

namespace CoreServicesFrameworkDetail
{
    // Counts the queries of the properties that AutomationPeer.InvalidatePeer recalculates. Touched on the UI thread only.
    ref class QueryCountingPeer sealed : public Automation::Peers::FrameworkElementAutomationPeer
    {
    public:
        QueryCountingPeer(FrameworkElement^ owner) : FrameworkElementAutomationPeer(owner)
        {
        }

        property int NameQueries { int get() { return m_nameQueries; } }
        property int ItemStatusQueries { int get() { return m_itemStatusQueries; } }
        property int IsEnabledQueries { int get() { return m_isEnabledQueries; } }

    protected:
        Platform::String^ GetNameCore() override
        {
            ++m_nameQueries;
            return L"Counting peer";
        }

        Platform::String^ GetItemStatusCore() override
        {
            ++m_itemStatusQueries;
            return L"Idle";
        }

        bool IsEnabledCore() override
        {
            ++m_isEnabledQueries;
            return true;
        }

    private:
        int m_nameQueries = 0;
        int m_itemStatusQueries = 0;
        int m_isEnabledQueries = 0;
    };
}

    bool CoreServicesFrameworkIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CoreServicesFrameworkIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CoreServicesFrameworkIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CoreServicesFrameworkIntegrationTests::MeasureAndArrangeResetSeededLayoutExceptionElement()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(::Windows::Foundation::Size(400, 300), 1.0f);

        // The hook holds a reference to the seeded element: always clear it before the content is reset.
        auto clearSeed = wil::scope_exit([]()
        {
            try
            {
                TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
            }
            catch (...)
            {
            }
        });

        StackPanel^ root = nullptr;
        Border^ first = nullptr;
        Border^ second = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            root = nullptr;
            first = nullptr;
            second = nullptr;
        });
        RunOnUIThread([&]()
        {
            root = ref new StackPanel();
            root->HorizontalAlignment = HorizontalAlignment::Left;
            root->VerticalAlignment = VerticalAlignment::Top;
            first = ref new Border();
            first->Width = 120;
            first->Height = 40;
            second = ref new Border();
            second->Width = 60;
            second->Height = 90;
            root->Children->Append(first);
            root->Children->Append(second);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct
        {
            bool firstSlotBefore = false;
            bool secondSlotBefore = false;
            bool seededFirst = false;
            bool seededFirstStable = false;
            bool measureRan = false;
            bool clearedByMeasure = false;
            bool seededSecond = false;
            bool arrangeRan = false;
            bool clearedByArrange = false;
            bool seededAgain = false;
            bool clearedByLayoutPass = false;
            bool firstSlotAfter = false;
            bool secondSlotAfter = false;
        } r;

        // Every step runs in one UI callback so that no layout tick can run between seeding and reading.
        RunOnUIThread([&]()
        {
            r.firstSlotBefore = SameRect(Primitives::LayoutInformation::GetLayoutSlot(first), 0, 0, 120, 40);
            r.secondSlotBefore = SameRect(Primitives::LayoutInformation::GetLayoutSlot(second), 0, 40, 120, 90);

            // Measure only: 'second' is not measure dirty, but a new constraint makes it measure again (no arrange).
            TestServices::WindowHelper->SetLastLayoutExceptionElement(first);
            r.seededFirst = SameObject(CurrentLayoutExceptionElement(), first);
            r.seededFirstStable = SameObject(CurrentLayoutExceptionElement(), first);
            second->Measure(::Windows::Foundation::Size(200, 150));
            const auto available = Primitives::LayoutInformation::GetAvailableSize(second);
            r.measureRan = available.Width == 200 && available.Height == 150;
            r.clearedByMeasure = CurrentLayoutExceptionElement() == nullptr;

            // Arrange only: 'first' is measure clean and gets a new slot.
            TestServices::WindowHelper->SetLastLayoutExceptionElement(second);
            r.seededSecond = SameObject(CurrentLayoutExceptionElement(), second);
            first->Arrange(::Windows::Foundation::Rect(5, 7, 120, 40));
            r.arrangeRan = SameRect(Primitives::LayoutInformation::GetLayoutSlot(first), 5, 7, 120, 40);
            r.clearedByArrange = CurrentLayoutExceptionElement() == nullptr;

            // A full layout pass restores the panel's own layout.
            TestServices::WindowHelper->SetLastLayoutExceptionElement(first);
            r.seededAgain = SameObject(CurrentLayoutExceptionElement(), first);
            root->InvalidateMeasure();
            root->UpdateLayout();
            r.clearedByLayoutPass = CurrentLayoutExceptionElement() == nullptr;
            r.firstSlotAfter = SameRect(Primitives::LayoutInformation::GetLayoutSlot(first), 0, 0, 120, 40);
            r.secondSlotAfter = SameRect(Primitives::LayoutInformation::GetLayoutSlot(second), 0, 40, 120, 90);
        });

        VERIFY_IS_TRUE(r.firstSlotBefore);
        VERIFY_IS_TRUE(r.secondSlotBefore);

        VERIFY_IS_TRUE(r.seededFirst, L"The hook seeds the reported layout exception element.");
        VERIFY_IS_TRUE(r.seededFirstStable, L"Reading the element does not clear it.");
        VERIFY_IS_TRUE(r.measureRan, L"The measure ran with the new constraint.");
        VERIFY_IS_TRUE(r.clearedByMeasure, L"A new measure clears the stale layout exception element.");

        VERIFY_IS_TRUE(r.seededSecond);
        VERIFY_IS_TRUE(r.arrangeRan, L"The arrange ran with the new slot.");
        VERIFY_IS_TRUE(r.clearedByArrange, L"A new arrange clears the stale layout exception element.");

        VERIFY_IS_TRUE(r.seededAgain);
        VERIFY_IS_TRUE(r.clearedByLayoutPass, L"A full layout pass clears the stale layout exception element.");
        VERIFY_IS_TRUE(r.firstSlotAfter, L"The layout pass restores the panel layout.");
        VERIFY_IS_TRUE(r.secondSlotAfter);
    }

    void CoreServicesFrameworkIntegrationTests::InheritedTextDecorationsAndRunFlowDirectionMetadataDefaults()
    {
        TestCleanupWrapper cleanup;

        struct DecorationsDefault
        {
            bool isSet = false;
            ::Windows::UI::Text::TextDecorations metadata = ::Windows::UI::Text::TextDecorations::Strikethrough;
            ::Windows::UI::Text::TextDecorations element = ::Windows::UI::Text::TextDecorations::Strikethrough;
        };

        struct
        {
            HRESULT read = E_FAIL;
            DecorationsDefault textBlock;
            DecorationsDefault richTextBlock;
            DecorationsDefault run;
            bool flowDirectionIsSet = false;
            FlowDirection flowDirectionMetadata = FlowDirection::RightToLeft;
            FlowDirection flowDirectionElement = FlowDirection::RightToLeft;
        } r;

        RunOnUIThread([&]()
        {
            const auto readDecorations = [](DependencyProperty^ property, ::Windows::UI::Xaml::Interop::TypeName ownerType, DecorationsDefault& result)
            {
                auto value = property->GetMetadata(ownerType)->DefaultValue;
                result.isSet = value != nullptr && value != DependencyProperty::UnsetValue;
                if (result.isSet)
                {
                    result.metadata = safe_cast<::Windows::UI::Text::TextDecorations>(value);
                }
            };

            r.read = CaptureHResult([&]()
            {
                readDecorations(TextBlock::TextDecorationsProperty, TextBlock::typeid, r.textBlock);
                readDecorations(RichTextBlock::TextDecorationsProperty, RichTextBlock::typeid, r.richTextBlock);
                readDecorations(Documents::TextElement::TextDecorationsProperty, Documents::Run::typeid, r.run);

                auto flowDirection = Documents::Run::FlowDirectionProperty->GetMetadata(Documents::Run::typeid)->DefaultValue;
                r.flowDirectionIsSet = flowDirection != nullptr && flowDirection != DependencyProperty::UnsetValue;
                if (r.flowDirectionIsSet)
                {
                    r.flowDirectionMetadata = safe_cast<FlowDirection>(flowDirection);
                }

                auto run = ref new Documents::Run();
                r.textBlock.element = (ref new TextBlock())->TextDecorations;
                r.richTextBlock.element = (ref new RichTextBlock())->TextDecorations;
                r.run.element = run->TextDecorations;
                r.flowDirectionElement = run->FlowDirection;
            });
        });

        VERIFY_ARE_EQUAL(S_OK, r.read, L"Every inherited property reports a metadata default.");
        for (const auto* entry : { &r.textBlock, &r.richTextBlock, &r.run })
        {
            VERIFY_IS_TRUE(entry->isSet);
            VERIFY_ARE_EQUAL(static_cast<int>(::Windows::UI::Text::TextDecorations::None), static_cast<int>(entry->metadata));
            VERIFY_ARE_EQUAL(static_cast<int>(entry->metadata), static_cast<int>(entry->element), L"A fresh element reports the metadata default.");
        }
        VERIFY_IS_TRUE(r.flowDirectionIsSet);
        VERIFY_ARE_EQUAL(static_cast<int>(FlowDirection::LeftToRight), static_cast<int>(r.flowDirectionMetadata));
        VERIFY_ARE_EQUAL(static_cast<int>(FlowDirection::LeftToRight), static_cast<int>(r.flowDirectionElement));
    }

    void CoreServicesFrameworkIntegrationTests::MutableSetterChangeAfterStyledElementsDestroyed()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride featureOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);

        StackPanel^ panel = nullptr;
        Style^ style = nullptr;
        Setter^ setter = nullptr;
        TextBlock^ survivor = nullptr;
        Platform::WeakReference weakSecond;
        Platform::WeakReference weakThird;
        Platform::WeakReference weakSurvivor;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            survivor = nullptr;
            setter = nullptr;
            style = nullptr;
            panel = nullptr;
        });

        struct
        {
            bool loaded = false;
            Platform::String^ survivorInitial;
            bool secondGone = false;
            bool thirdGone = false;
            Platform::String^ survivorAfterFirstChange;
            Platform::String^ survivorAfterSecondChange;
            bool survivorGone = false;
            Platform::String^ lateInitial;
            Platform::String^ lateAfterChange;
        } r;

        RunOnUIThread([&]()
        {
            // The named Setter (x:ConnectionId) is mutable: changing its Value updates the elements that use the Style.
            panel = safe_cast<StackPanel^>(XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/client/2007' "
                L"  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Resources>"
                L"    <Style x:Key='theStyle' TargetType='TextBlock'>"
                L"      <Setter Property='Text' Value='v0' x:Name='setter0' x:ConnectionId='0' />"
                L"    </Style>"
                L"  </StackPanel.Resources>"
                L"</StackPanel>"));
            style = safe_cast<Style^>(panel->Resources->Lookup(Platform::StringReference(L"theStyle")));
            setter = dynamic_cast<Setter^>(panel->FindName(L"setter0"));
            r.loaded = style != nullptr && setter != nullptr;
            if (!r.loaded)
            {
                return;
            }

            survivor = ref new TextBlock();
            survivor->Style = style;
            panel->Children->Append(survivor);
            r.survivorInitial = survivor->Text;

            // Two of the three styled elements are destroyed at the end of this callback.
            auto second = ref new TextBlock();
            second->Style = style;
            weakSecond = Platform::WeakReference(second);
            auto third = ref new TextBlock();
            third->Style = style;
            weakThird = Platform::WeakReference(third);

            TestServices::WindowHelper->WindowContent = panel;
        });
        VERIFY_IS_TRUE(r.loaded);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            r.secondGone = weakSecond.Resolve<TextBlock>() == nullptr;
            r.thirdGone = weakThird.Resolve<TextBlock>() == nullptr;

            setter->Value = Platform::StringReference(L"v1");
            r.survivorAfterFirstChange = survivor->Text;

            // The live element must still be listed after the destroyed ones were dropped.
            setter->Value = Platform::StringReference(L"v2");
            r.survivorAfterSecondChange = survivor->Text;

            panel->Children->Clear();
            weakSurvivor = Platform::WeakReference(survivor);
            survivor = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            r.survivorGone = weakSurvivor.Resolve<TextBlock>() == nullptr;

            // No styled element is left; the change must not fail, and a newly styled element must be listened to.
            setter->Value = Platform::StringReference(L"v3");
            auto late = ref new TextBlock();
            late->Style = style;
            panel->Children->Append(late);
            r.lateInitial = late->Text;
            setter->Value = Platform::StringReference(L"v4");
            r.lateAfterChange = late->Text;
        });

        VERIFY_ARE_EQUAL(Platform::StringReference(L"v0"), r.survivorInitial);
        VERIFY_IS_TRUE(r.secondGone, L"Precondition: the second styled element was destroyed.");
        VERIFY_IS_TRUE(r.thirdGone, L"Precondition: the third styled element was destroyed.");
        VERIFY_ARE_EQUAL(Platform::StringReference(L"v1"), r.survivorAfterFirstChange);
        VERIFY_ARE_EQUAL(Platform::StringReference(L"v2"), r.survivorAfterSecondChange);
        VERIFY_IS_TRUE(r.survivorGone, L"Precondition: the last styled element was destroyed.");
        VERIFY_ARE_EQUAL(Platform::StringReference(L"v3"), r.lateInitial, L"A newly styled element gets the Setter's current value.");
        VERIFY_ARE_EQUAL(Platform::StringReference(L"v4"), r.lateAfterChange, L"A newly styled element gets later Setter changes.");
    }

    void CoreServicesFrameworkIntegrationTests::RejectsNonPackageAndRootOnlyComponentUris()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        struct NonPackageLoad
        {
            HRESULT hr = S_OK;
            unsigned int children = 1;
            unsigned int resources = 1;
        };

        struct
        {
            NonPackageLoad http;
            NonPackageLoad file;
            HRESULT packageLoad = E_FAIL;
            bool packageContent = false;
            HRESULT missingRootRelative = S_OK;
            HRESULT rootOnly = S_OK;
            HRESULT existingRootRelative = E_FAIL;
            bool existingResolved = false;
            HRESULT noSource = E_FAIL;
            bool noSourceResolved = false;
            HRESULT rootRelativeBaseUriLoad = E_FAIL;
            Platform::String^ rootRelativeBaseUri;
            HRESULT absoluteBaseUriLoad = E_FAIL;
            Platform::String^ absoluteBaseUri;
        } r;

        // A dictionary file whose keyed resource is a FrameworkElement, named root-relative and as an absolute package URI.
        const std::wstring rootRelativeSource = L"/CoreServicesRootRelativeBaseUri.xaml";
        const std::wstring absoluteSource = L"ms-appx://" + rootRelativeSource;

        RunOnUIThread([&]()
        {
            const auto loadNonPackage = [](const wchar_t* uri, NonPackageLoad& result)
            {
                auto grid = ref new Grid();
                result.hr = CaptureHResult([&]() { Application::LoadComponent(grid, ref new ::Windows::Foundation::Uri(Platform::StringReference(uri))); });
                result.children = grid->Children->Size;
                result.resources = grid->Resources->Size;
            };
            loadNonPackage(L"http://contoso.com/CoreServicesComponent.xaml", r.http);
            loadNonPackage(L"file:///C:/CoreServicesComponent.xaml", r.file);

            // Positive control on the same thread: a package URI loads.
            auto page = ref new Page();
            r.packageLoad = CaptureHResult([&]()
            {
                Application::LoadComponent(page, ref new ::Windows::Foundation::Uri(L"ms-appx:///ResourceReferenceTraceDeferredTemplates.xaml"));
            });
            r.packageContent = page->Resources->HasKey(Platform::StringReference(L"StaticMiss"));

            // A Source with a leading '/' refers to the package root.
            r.missingRootRelative = CaptureHResult([&]()
            {
                XamlReader::Load(GridWithDictionary(L"<ResourceDictionary Source='/CoreServicesMissingDictionary.xaml'/>"));
            });
            r.rootOnly = CaptureHResult([&]()
            {
                XamlReader::Load(GridWithDictionary(L"<ResourceDictionary Source='/'/>"));
            });

            Grid^ existing = nullptr;
            r.existingRootRelative = CaptureHResult([&]()
            {
                existing = safe_cast<Grid^>(XamlReader::Load(GridWithDictionary(
                    L"<ResourceDictionary Source='/UserControlWithUnresolveableStaticResource.ResourceDictionary.xaml'/>")));
            });
            if (existing != nullptr)
            {
                auto brush = dynamic_cast<Media::SolidColorBrush^>(existing->Resources->Lookup(Platform::StringReference(L"BlueBrush")));
                r.existingResolved = brush != nullptr && brush->Color.A == 0xFF && brush->Color.R == 0 && brush->Color.G == 0 && brush->Color.B == 0xFF;
            }

            const auto loadBaseUri = [](const std::wstring& source, Platform::String^& baseUri)
            {
                return CaptureHResult([&]()
                {
                    auto grid = safe_cast<Grid^>(XamlReader::Load(GridWithDictionary(
                        (L"<ResourceDictionary Source='" + source + L"'/>").c_str())));
                    auto probe = dynamic_cast<FrameworkElement^>(grid->Resources->Lookup(Platform::StringReference(L"BaseUriProbe")));
                    baseUri = (probe != nullptr && probe->BaseUri != nullptr) ? probe->BaseUri->AbsoluteUri : nullptr;
                });
            };
            r.rootRelativeBaseUriLoad = loadBaseUri(rootRelativeSource, r.rootRelativeBaseUri);
            r.absoluteBaseUriLoad = loadBaseUri(absoluteSource, r.absoluteBaseUri);

            Grid^ inlineDictionary = nullptr;
            r.noSource = CaptureHResult([&]()
            {
                inlineDictionary = safe_cast<Grid^>(XamlReader::Load(GridWithDictionary(
                    L"<ResourceDictionary><x:String x:Key='k'>v</x:String></ResourceDictionary>")));
            });
            if (inlineDictionary != nullptr)
            {
                auto value = dynamic_cast<Platform::String^>(inlineDictionary->Resources->Lookup(Platform::StringReference(L"k")));
                r.noSourceResolved = value != nullptr && Platform::String::CompareOrdinal(value, L"v") == 0;
            }
        });

        LOG_OUTPUT(L"http 0x%08x, file 0x%08x, missing '/x' 0x%08x, '/' 0x%08x, existing '/x' 0x%08x",
            r.http.hr, r.file.hr, r.missingRootRelative, r.rootOnly, r.existingRootRelative);

        for (const auto* load : { &r.http, &r.file })
        {
            VERIFY_ARE_EQUAL(c_xamlParseFailed, load->hr, L"A non-package component URI is rejected as a parse failure.");
            VERIFY_ARE_EQUAL(0u, load->children, L"The rejected component stays empty.");
            VERIFY_ARE_EQUAL(0u, load->resources);
        }
        VERIFY_ARE_EQUAL(S_OK, r.packageLoad);
        VERIFY_IS_TRUE(r.packageContent);

        VERIFY_ARE_EQUAL(c_xamlParseFailed, r.missingRootRelative, L"A missing root-relative dictionary fails the load.");
        VERIFY_ARE_EQUAL(c_xamlParseFailed, r.rootOnly, L"A Source of only '/' names no file and fails the load.");
        VERIFY_ARE_EQUAL(S_OK, r.existingRootRelative);
        VERIFY_IS_TRUE(r.existingResolved, L"An existing root-relative dictionary resolves from the package root.");
        VERIFY_ARE_EQUAL(S_OK, r.noSource);
        VERIFY_IS_TRUE(r.noSourceResolved);

        // An element from the file reports that file as its BaseUri, whichever form of Source named it.
        LOG_OUTPUT(L"Element BaseUri: root-relative '%s', absolute '%s'",
            r.rootRelativeBaseUri ? r.rootRelativeBaseUri->Data() : L"<null>", r.absoluteBaseUri ? r.absoluteBaseUri->Data() : L"<null>");
        VERIFY_ARE_EQUAL(S_OK, r.rootRelativeBaseUriLoad);
        VERIFY_ARE_EQUAL(S_OK, r.absoluteBaseUriLoad);
        VERIFY_IS_NOT_NULL(r.rootRelativeBaseUri);
        VERIFY_IS_NOT_NULL(r.absoluteBaseUri);
        const auto namesSourceFile = [&](Platform::String^ baseUri)
        {
            const std::wstring uri(baseUri->Data());
            return uri.size() > rootRelativeSource.size() &&
                uri.compare(uri.size() - rootRelativeSource.size(), std::wstring::npos, rootRelativeSource) == 0;
        };
        VERIFY_IS_TRUE(namesSourceFile(r.rootRelativeBaseUri), L"A root-relative Source gives its elements a BaseUri that ends with the file's path.");
        VERIFY_IS_TRUE(namesSourceFile(r.absoluteBaseUri), L"Control: an absolute package Source does the same.");
    }

    void CoreServicesFrameworkIntegrationTests::InvalidatePeerRecalculatesPeerPropertiesOnTheUIThread()
    {
        TestCleanupWrapper cleanup;

        Border^ owner = nullptr;
        CoreServicesFrameworkDetail::QueryCountingPeer^ peer = nullptr;
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            peer = nullptr;
            owner = nullptr;
        });
        LoadMainWindowContent([&]()
        {
            owner = ref new Border();
            owner->Width = 80;
            owner->Height = 40;
            auto root = ref new StackPanel();
            root->Children->Append(owner);
            return root;
        });

        struct Counts
        {
            int name = 0;
            int itemStatus = 0;
            int isEnabled = 0;
        };
        const auto read = [&]()
        {
            Counts counts;
            RunOnUIThread([&]()
            {
                counts.name = peer->NameQueries;
                counts.itemStatus = peer->ItemStatusQueries;
                counts.isEnabled = peer->IsEnabledQueries;
            });
            return counts;
        };

        // The peer is not the owner's own peer, so nothing but InvalidatePeer asks it for its properties.
        RunOnUIThread([&]()
        {
            peer = ref new CoreServicesFrameworkDetail::QueryCountingPeer(owner);
        });
        TestServices::WindowHelper->WaitForIdle();
        const Counts before = read();
        TestServices::WindowHelper->WaitForIdle();
        const Counts idle = read();

        RunOnUIThread([&]()
        {
            peer->InvalidatePeer();
        });
        TestServices::WindowHelper->WaitForIdle();
        const Counts afterFirst = read();

        RunOnUIThread([&]()
        {
            peer->InvalidatePeer();
        });
        TestServices::WindowHelper->WaitForIdle();
        const Counts afterSecond = read();

        LOG_OUTPUT(L"Name queries: %d / %d / %d / %d; item status: %d / %d / %d / %d; IsEnabled: %d / %d / %d / %d",
            before.name, idle.name, afterFirst.name, afterSecond.name,
            before.itemStatus, idle.itemStatus, afterFirst.itemStatus, afterSecond.itemStatus,
            before.isEnabled, idle.isEnabled, afterFirst.isEnabled, afterSecond.isEnabled);

        VERIFY_ARE_EQUAL(before.name, idle.name, L"Control: an idle UI thread does not query the peer.");
        VERIFY_ARE_EQUAL(before.itemStatus, idle.itemStatus);
        VERIFY_ARE_EQUAL(before.isEnabled, idle.isEnabled);

        VERIFY_IS_GREATER_THAN(afterFirst.name, idle.name, L"InvalidatePeer recalculates the peer's Name.");
        VERIFY_IS_GREATER_THAN(afterFirst.itemStatus, idle.itemStatus, L"InvalidatePeer recalculates the peer's ItemStatus.");
        VERIFY_IS_GREATER_THAN(afterFirst.isEnabled, idle.isEnabled, L"InvalidatePeer recalculates the peer's IsEnabled.");

        VERIFY_IS_GREATER_THAN(afterSecond.name, afterFirst.name, L"Every InvalidatePeer call triggers a new recalculation.");
        VERIFY_IS_GREATER_THAN(afterSecond.itemStatus, afterFirst.itemStatus);
        VERIFY_IS_GREATER_THAN(afterSecond.isEnabled, afterFirst.isEnabled);
    }

} } } } } }
