// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include "MergedDictionariesTests.h"
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <TreeHelper.h>
#include <CustomTypeMetadataProvider.h>
#include "ReentrantResourceTemplateSelector.h"

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { 
    namespace Tests { namespace Framework {

    bool MergedDictionariesTests::ClassSetup()
    {
        // It's very important to call EnsureInitialized on TestServices
        // from ClassSetup. This method will wait for the window to be
        // activated on launch, which avoids a race condition that will block
        // input from being routed to the app. It will also wait for the
        // debugger to attach when the waitForDebugger runtime parameter is
        // specified.
        CommonTestSetupHelper::CommonTestClassSetup();

        return true;
    }
     
        bool MergedDictionariesTests::TestSetup()
        {
            test_infra::TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider());
            return true;
        }

    bool MergedDictionariesTests::TestCleanup()
    {
        // It's very important to have your test clean up the window contents
        // when it completes. When creating new tests be sure to copy this
        // method over or implement it in a similar way. By cleaning
        // up the window content and waiting for the page to go idle you ensure
        // that if your test fails while the UI element tree is being torn down
        // that the failure is associated with your test and doesn't occur
        // nondeterministically in the future. By waiting for the page to go
        // idle you ensure that all transitions have completed and that jupiter
        // is in a 'tabula rasa' state for the next test.
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Regression test for issue 12780. Two merged dictionaries refer to each other's selectors and templates,
    // so materializing a template looks up a selector that's still being undeferred. That temporary miss must
    // not be cached by the parent dictionary, or a later lookup of the same key fails.
    void MergedDictionariesTests::ReentrantMergedDictionaryTemplateSelector()
    {
        using namespace ::Tests::Native::External::Framework;

        RuntimeEnabledFeatureOverride enforceXbfV2(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);
        ResourceDictionary^ originalResources;
        UIElement^ originalContent;
        ResourceDictionary^ selectorResources;
        ContentControl^ root;
        Platform::String^ setupError;

        RunOnUIThread([&]
        {
            originalResources = Application::Current->Resources;
            originalContent = TestServices::WindowHelper->WindowContent;
        });
        TestCleanupWrapper cleanup([&]
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            RunOnUIThread([&]
            {
                Application::Current->Resources = originalResources;
                TestServices::WindowHelper->WindowContent = originalContent;
            });
            TestServices::WindowHelper->WaitForIdle();
        });

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(Application::Current->DebugSettings->IsXamlResourceReferenceTracingEnabled,
                L"Resource tracing must not bypass the negative cache in this regression.");

            Application::Current->Resources = ref new ResourceDictionary();
            selectorResources = ref new ResourceDictionary();
            selectorResources->Source = ref new ::Windows::Foundation::Uri(L"ms-appx:///ReentrantSelectorResources.xaml");
            Application::Current->Resources->MergedDictionaries->Append(selectorResources);
            auto sectionResources = ref new ResourceDictionary();
            sectionResources->Source = ref new ::Windows::Foundation::Uri(L"ms-appx:///ReentrantSectionResources.xaml");
            Application::Current->Resources->MergedDictionaries->Append(sectionResources);

            // Only request the outer selector: its deferred templates must drive the recursive lookup.
            root = ref new ContentControl();
            root->Content = ref new ReentrantSectionItem();
            root->ContentTemplateSelector = safe_cast<DataTemplateSelector^>(
                Application::Current->Resources->Lookup(L"SectionTemplateSelector"));
            TestServices::WindowHelper->WindowContent = root;
            try
            {
                root->UpdateLayout();
            }
            catch (Platform::Exception^ ex)
            {
                setupError = ex->Message;
                // Remove the content so layout doesn't keep failing and block the test cleanup.
                TestServices::WindowHelper->WindowContent = nullptr;
            }
        });
        if (setupError)
        {
            VERIFY_FAIL((L"Materializing the templates threw an exception: " + setupError)->Data());
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            auto leaf = dynamic_cast<TextBlock^>(TreeHelper::GetVisualChildByName(root, L"ExpectedLeaf"));
            VERIFY_IS_NOT_NULL(leaf, L"The leaf template must actually materialize without a XAML exception.");
            VERIFY_ARE_EQUAL(L"Resource lookup succeeded.", leaf->Text->Data());

            auto contentControl = safe_cast<ContentControl^>(TreeHelper::GetVisualChildByName(root, L"ExpectedContent"));
            auto itemsControl = safe_cast<ItemsControl^>(TreeHelper::GetVisualChildByName(root, L"ExpectedItems"));
            auto contentItem = safe_cast<ReentrantContentItem^>(contentControl->Content);
            auto leafItem = safe_cast<ReentrantLeafItem^>(itemsControl->Items->GetAt(0));
            auto selector = contentItem->SelectedBy;
            VERIFY_IS_NOT_NULL(selector);
            VERIFY_IS_TRUE(selector == leafItem->SelectedBy, L"Both item types must use the same selector instance.");
            // Compare same-typed handles: C++/CX == compares raw interface pointers, which differ
            // between Object^ and DataTemplateSelector^ for a composed custom selector.
            VERIFY_IS_TRUE(selector == safe_cast<DataTemplateSelector^>(selectorResources->Lookup(L"SharedItemTemplateSelector")));
            VERIFY_IS_TRUE(selector == safe_cast<DataTemplateSelector^>(Application::Current->Resources->Lookup(L"SharedItemTemplateSelector")));
        });
    }

    // Based on the issue 12780 repro. The selector's dictionary merges a child dictionary whose template
    // refers back to the selector, so creating the selector looks it up again while it's in progress.
    // The provider is searched before a sibling that genuinely lacks the key, and the failing lookup comes
    // from a second, independent template rather than from the chain that created the selector.
    void MergedDictionariesTests::ReentrantNestedMergedDictionarySelector()
    {
        VerifyReentrantSelectorFromIndependentTemplates(L"ms-appx:///ReentrantNestedProviderResources.xaml");
    }

    // Same as ReentrantNestedMergedDictionarySelector, but the selector and its back-reference live in the
    // provider's theme dictionary, so the in-progress key must be reported up through the theme dictionary lookup.
    void MergedDictionariesTests::ReentrantThemeDictionarySelector()
    {
        VerifyReentrantSelectorFromIndependentTemplates(L"ms-appx:///ReentrantThemeProviderResources.xaml");
    }

    void MergedDictionariesTests::VerifyReentrantSelectorFromIndependentTemplates(Platform::String^ providerUri)
    {
        using namespace ::Tests::Native::External::Framework;

        RuntimeEnabledFeatureOverride enforceXbfV2(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);
        ResourceDictionary^ originalResources;
        UIElement^ originalContent;
        ResourceDictionary^ providerResources;
        StackPanel^ root;
        Platform::String^ setupError;

        RunOnUIThread([&]
        {
            originalResources = Application::Current->Resources;
            originalContent = TestServices::WindowHelper->WindowContent;
        });
        TestCleanupWrapper cleanup([&]
        {
            TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            RunOnUIThread([&]
            {
                Application::Current->Resources = originalResources;
                TestServices::WindowHelper->WindowContent = originalContent;
            });
            TestServices::WindowHelper->WaitForIdle();
        });

        RunOnUIThread([&]
        {
            VERIFY_IS_FALSE(Application::Current->DebugSettings->IsXamlResourceReferenceTracingEnabled,
                L"Resource tracing must not bypass the negative cache in this regression.");

            // Merged dictionaries are searched last to first, so the provider is searched before this
            // sibling, whose ordinary miss must not hide the provider's in-progress key.
            Application::Current->Resources = ref new ResourceDictionary();
            auto unrelatedResources = ref new ResourceDictionary();
            unrelatedResources->Insert(L"UnrelatedKey", ref new Platform::String(L"Unrelated"));
            Application::Current->Resources->MergedDictionaries->Append(unrelatedResources);
            providerResources = ref new ResourceDictionary();
            providerResources->Source = ref new ::Windows::Foundation::Uri(providerUri);
            Application::Current->Resources->MergedDictionaries->Append(providerResources);

            try
            {
                // Like the repro's page, both templates are resolved by StaticResource while the page is parsed.
                root = safe_cast<StackPanel^>(XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\n"
                    L"    <StackPanel.Resources>\n"
                    L"        <DataTemplate x:Key='FirstTemplate'>\n"
                    L"            <ItemsControl x:Name='FirstItems' ItemTemplateSelector='{StaticResource NestedSelector}' />\n"
                    L"        </DataTemplate>\n"
                    L"        <DataTemplate x:Key='SecondTemplate'>\n"
                    L"            <ItemsControl x:Name='SecondItems' ItemTemplateSelector='{StaticResource NestedSelector}' />\n"
                    L"        </DataTemplate>\n"
                    L"    </StackPanel.Resources>\n"
                    L"    <ContentControl Content='first' ContentTemplate='{StaticResource FirstTemplate}' />\n"
                    L"    <ContentControl Content='second' ContentTemplate='{StaticResource SecondTemplate}' />\n"
                    L"</StackPanel>"));

                TestServices::WindowHelper->WindowContent = root;
                root->UpdateLayout();
            }
            catch (Platform::Exception^ ex)
            {
                setupError = ex->Message;
                // Remove the content so layout doesn't keep failing and block the test cleanup.
                TestServices::WindowHelper->WindowContent = nullptr;
            }
        });
        if (setupError)
        {
            VERIFY_FAIL((L"Materializing the templates threw an exception: " + setupError)->Data());
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            auto firstItems = dynamic_cast<ItemsControl^>(TreeHelper::GetVisualChildByName(root, L"FirstItems"));
            auto secondItems = dynamic_cast<ItemsControl^>(TreeHelper::GetVisualChildByName(root, L"SecondItems"));
            VERIFY_IS_NOT_NULL(firstItems, L"The first template must materialize without a XAML exception.");
            VERIFY_IS_NOT_NULL(secondItems, L"The second template must materialize without a XAML exception.");

            auto selector = firstItems->ItemTemplateSelector;
            VERIFY_IS_NOT_NULL(selector);
            VERIFY_IS_TRUE(selector == secondItems->ItemTemplateSelector, L"Both templates must use the same selector instance.");
            // Compare same-typed handles: C++/CX == compares raw interface pointers, which differ
            // between Object^ and DataTemplateSelector^ for a composed custom selector.
            VERIFY_IS_TRUE(selector == safe_cast<DataTemplateSelector^>(providerResources->Lookup(L"NestedSelector")));
            VERIFY_IS_TRUE(selector == safe_cast<DataTemplateSelector^>(Application::Current->Resources->Lookup(L"NestedSelector")));

            // The back-reference must not leave the selector half-initialized.
            auto group = safe_cast<ReentrantGroupTemplateSelector^>(selector)->Group;
            VERIFY_IS_NOT_NULL(group, L"The selector's Group template must be resolved.");
            VERIFY_IS_TRUE(group == safe_cast<DataTemplate^>(providerResources->Lookup(L"NestedGroupTemplate")));
        });
    }

    // Validates that if a key is present in both the primary and merged 
    // dictionaries, the value in the primary dictionary wins.
    void MergedDictionariesTests::VerifyPrimaryOverridesMergedDictionaries_CodeBehind()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyAlpha");

            // Create the primary dictionary
            auto primaryDict = CreatePrimaryDictionary();

            // Create a dictionary to merge with the primary, and which contains
            // a key that is also present in the primary
            auto mergedDict = ref new ResourceDictionary();
            mergedDict->Insert(targetKey, ref new Platform::String(L"ValueAlpha from Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyDelta"), ref new Platform::String(L"ValueDelta from Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyEpsilon"), ref new Platform::String(L"ValueEpsilon from Merged dictionary"));
            primaryDict->MergedDictionaries->Append(mergedDict);

            // Verify that the value from the primary dictionary wins
            auto value = safe_cast<Platform::String^>(primaryDict->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueAlpha from Primary dictionary")));
        });
    }

    // Validates that if a key is present in both the primary and merged 
    // dictionaries, the value in the primary dictionary wins.
    void MergedDictionariesTests::VerifyPrimaryOverridesMergedDictionaries_Markup()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyAlpha");

            // Create the dictionary
            auto dictionary = safe_cast<ResourceDictionary^>(XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\n"
                L"    <ResourceDictionary.MergedDictionaries>\n"
                L"        <ResourceDictionary>\n"
                L"            <x:String x:Key='KeyAlpha'>ValueAlpha from Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyDelta'>ValueDelta from Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyEpsilon'>ValueEpsilon from Merged dictionary</x:String>\n"
                L"        </ResourceDictionary>\n"
                L"    </ResourceDictionary.MergedDictionaries>\n"
                L"    <x:String x:Key='KeyAlpha'>ValueAlpha from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyBeta'>ValueBeta from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyGamma'>ValueGamma from Primary dictionary</x:String>\n"
                L"</ResourceDictionary>"
                ));

            // Verify that the value from the primary dictionary wins
            auto value = safe_cast<Platform::String^>(dictionary->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueAlpha from Primary dictionary")));
        });
    }

    // Validates that if a key is not found in the primary resource
    // dictionary, the lookup falls back to the merged dictionaries.
    void MergedDictionariesTests::VerifyFallbackToMergedDictionaries_CodeBehind()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyDelta");

            // Create the primary dictionary
            auto primaryDict = CreatePrimaryDictionary();

            // Create a dictionary to merge with the primary, and which contains
            // a key that is not present in the primary
            auto mergedDict = ref new ResourceDictionary();
            mergedDict->Insert(targetKey, ref new Platform::String(L"ValueDelta from Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyEpsilon"), ref new Platform::String(L"ValueEpsilon from Merged dictionary"));
            primaryDict->MergedDictionaries->Append(mergedDict);

            // Verify that the value from the merged dictionary is returned
            auto value = safe_cast<Platform::String^>(primaryDict->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueDelta from Merged dictionary")));
        });
    }

    // Validates that if a key is not found in the primary resource
    // dictionary, the lookup falls back to the merged dictionaries.
    void MergedDictionariesTests::VerifyFallbackToMergedDictionaries_Markup()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyDelta");

            // Create the dictionary
            auto dictionary = safe_cast<ResourceDictionary^>(XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\n"
                L"    <ResourceDictionary.MergedDictionaries>\n"
                L"        <ResourceDictionary>\n"
                L"            <x:String x:Key='KeyDelta'>ValueDelta from Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyEpsilon'>ValueEpsilon from Merged dictionary</x:String>\n"
                L"        </ResourceDictionary>\n"
                L"    </ResourceDictionary.MergedDictionaries>\n"
                L"    <x:String x:Key='KeyAlpha'>ValueAlpha from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyBeta'>ValueBeta from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyGamma'>ValueGamma from Primary dictionary</x:String>\n"
                L"</ResourceDictionary>"
                ));

            // Verify that the value from the primary dictionary wins
            auto value = safe_cast<Platform::String^>(dictionary->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueDelta from Merged dictionary")));
        });
    }

    // Validates that if a key is not found in the primary resource
    // dictionary, the lookup can properly fall back to a nested merged dictionary
    void MergedDictionariesTests::VerifyFallbackToNestedMergedDictionaries_CodeBehind()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyZeta");

            // Create the primary dictionary
            auto primaryDict = CreatePrimaryDictionary();

            // Create a dictionary to merge with the primary, and which contains
            // a key that is not present in the primary
            auto mergedDict = ref new ResourceDictionary();
            mergedDict->Insert(ref new Platform::String(L"KeyDelta"), ref new Platform::String(L"ValueDelta from Primary Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyEpsilon"), ref new Platform::String(L"ValueEpsilon from Primary Merged dictionary"));

            // Create a dictionary to merge with the first merged dictionary,
            // and which contains a key that is not present in either ancestor dictionary
            auto secondMergedDict = ref new ResourceDictionary();
            secondMergedDict->Insert(targetKey, ref new Platform::String(L"ValueZeta from Secondary Merged dictionary"));
            secondMergedDict->Insert(ref new Platform::String(L"KeyEta"), ref new Platform::String(L"ValueEta from Secondary Merged dictionary"));

            // Add the merged dictionaries
            mergedDict->MergedDictionaries->Append(secondMergedDict);
            primaryDict->MergedDictionaries->Append(mergedDict);

            // Verify that the value from the merged dictionary is returned
            auto value = safe_cast<Platform::String^>(primaryDict->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueZeta from Secondary Merged dictionary")));
        });
    }

    // Validates that if a key is not found in the primary resource
    // dictionary,the lookup can properly fall back to a nested merged dictionary
    void MergedDictionariesTests::VerifyFallbackToNestedMergedDictionaries_Markup()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyZeta");

            // Create the dictionary
            auto dictionary = safe_cast<ResourceDictionary^>(XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\n"
                L"    <ResourceDictionary.MergedDictionaries>\n"
                L"        <ResourceDictionary>\n"
                L"            <ResourceDictionary.MergedDictionaries>\n"
                L"                <ResourceDictionary>\n"
                L"                    <x:String x:Key='KeyZeta'>ValueZeta from Secondary Merged dictionary</x:String>\n"
                L"                    <x:String x:Key='KeyEta'>ValueEta from Secondary Merged dictionary</x:String>\n"
                L"                </ResourceDictionary>\n"
                L"            </ResourceDictionary.MergedDictionaries>\n"
                L"            <x:String x:Key='KeyDelta'>ValueDelta from Primary Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyEpsilon'>ValueEpsilon from Primary Merged dictionary</x:String>\n"
                L"        </ResourceDictionary>\n"
                L"    </ResourceDictionary.MergedDictionaries>\n"
                L"    <x:String x:Key='KeyAlpha'>ValueAlpha from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyBeta'>ValueBeta from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyGamma'>ValueGamma from Primary dictionary</x:String>\n"
                L"</ResourceDictionary>"
                ));

            // Verify that the value from the primary dictionary wins
            auto value = safe_cast<Platform::String^>(dictionary->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueZeta from Secondary Merged dictionary")));
        });
    }

    // Validates the fallback sequence within MergedDictionaries if a
    // key is not found in the primary dictionary.
    void MergedDictionariesTests::VerifyIntraMergedDictionariesFallback_CodeBehind()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyDelta");

            // Create the primary dictionary
            auto primaryDict = CreatePrimaryDictionary();

            // Create a dictionary to merge with the primary, and which does not
            // contain the target key
            auto mergedDict = ref new ResourceDictionary();

            mergedDict->Insert(ref new Platform::String(L"KeyEpsilon"), ref new Platform::String(L"ValueEpsilon from First Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyZeta"), ref new Platform::String(L"ValueZeta from First Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyEta"), ref new Platform::String(L"ValueEta from First Merged dictionary"));
            primaryDict->MergedDictionaries->Append(mergedDict);

            mergedDict = ref new ResourceDictionary();
            mergedDict->Insert(targetKey, ref new Platform::String(L"ValueDelta from Second Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyEpsilon"), ref new Platform::String(L"ValueEpsilon from Second Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyZeta"), ref new Platform::String(L"ValueZeta from Second Merged dictionary"));
            mergedDict->Insert(ref new Platform::String(L"KeyEta"), ref new Platform::String(L"ValueEta from Second Merged dictionary"));
            primaryDict->MergedDictionaries->Append(mergedDict);

            // Verify that the value from the merged dictionary is returned
            auto value = safe_cast<Platform::String^>(primaryDict->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueDelta from Second Merged dictionary")));
        });
    }

    // Validates the fallback sequence within MergedDictionaries if a
    // key is not found in the primary dictionary.
    void MergedDictionariesTests::VerifyIntraMergedDictionariesFallback_Markup()
    {
        TestCleanupWrapper cleanup;
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, true);

        RunOnUIThread([&]()
        {
            auto targetKey = ref new Platform::String(L"KeyDelta");

            // Create the dictionary
            auto dictionary = safe_cast<ResourceDictionary^>(XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\n"
                L"    <ResourceDictionary.MergedDictionaries>\n"
                L"        <ResourceDictionary>\n"
                L"            <x:String x:Key='KeyEpsilon'>ValueEpsilon from First Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyZeta'>ValueZeta from First Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyEta'>ValueEta from First Merged dictionary</x:String>\n"
                L"        </ResourceDictionary>\n"
                L"        <ResourceDictionary>\n"
                L"            <x:String x:Key='KeyDelta'>ValueDelta from Second Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyEpsilon'>ValueEpsilon from Second Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyZeta'>ValueZeta from Second Merged dictionary</x:String>\n"
                L"            <x:String x:Key='KeyEta'>ValueEta from Second Merged dictionary</x:String>\n"
                L"        </ResourceDictionary>\n"
                L"    </ResourceDictionary.MergedDictionaries>\n"
                L"    <x:String x:Key='KeyAlpha'>ValueAlpha from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyBeta'>ValueBeta from Primary dictionary</x:String>\n"
                L"    <x:String x:Key='KeyGamma'>ValueGamma from Primary dictionary</x:String>\n"
                L"</ResourceDictionary>"
                ));

            // Verify that the value from the primary dictionary wins
            auto value = safe_cast<Platform::String^>(dictionary->Lookup(targetKey));
            VERIFY_IS_TRUE(value->Equals(ref new Platform::String(L"ValueDelta from Second Merged dictionary")));
        });
    }

    // Validates that a resource dictionary cannot be added to its
    // own MergedDictionaries.
    void MergedDictionariesTests::VerifyMergedDictionariesCycleCheck()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto dictionary = CreatePrimaryDictionary();

            VERIFY_THROWS_WINRT(dictionary->MergedDictionaries->Append(dictionary), Platform::Exception^,
                L"An exception should be thrown if a ResourceDictionary is added to its own MergedDictionaries collection");
        });
    }

#pragma region Helper methods

    // Helper method which creates the primary resource dictionary,
    // containing the keys 'KeyAlpha', 'KeyBeta', and 'KeyGamma'
    ResourceDictionary^ MergedDictionariesTests::CreatePrimaryDictionary()
    {
        auto dictionary = ref new ResourceDictionary();
        dictionary->Insert(ref new Platform::String(L"KeyAlpha"), ref new Platform::String(L"ValueAlpha from Primary dictionary"));
        dictionary->Insert(ref new Platform::String(L"KeyBeta"), ref new Platform::String(L"ValueBeta from Primary dictionary"));
        dictionary->Insert(ref new Platform::String(L"KeyGamma"), ref new Platform::String(L"ValueGamma from Primary dictionary"));

        return dictionary;
    }

#pragma endregion Helper methods

} } } } }
