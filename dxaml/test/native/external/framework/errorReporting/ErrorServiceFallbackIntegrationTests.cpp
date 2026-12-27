// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ErrorServiceFallbackIntegrationTests.h"
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <FileLoader.h>
#include <atomic>
#include <memory>
#include <string>
#include <restrictederrorinfo.h>
#include <Microsoft.UI.Xaml.h>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ErrorReporting {

    namespace
    {
        // Missing files make the image download fail. Valid file: an image that the foundation image tests also load.
        Platform::String^ ImageFolder()
        {
            return GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\image\\";
        }

        // A shared test resource dictionary (also used by the controls general tests). The test relies on it having no
        // top-level entries and exactly two theme dictionaries, "Dark" and "Light"; the test verifies this precondition
        // so that a change to the file fails with a clear message.
        Platform::StringReference c_sourceDictionaryUri(L"ms-appx:///resources/native/controls/General/SystemColorOverrideResourceDictionary.xaml");

        // CResourceDictionary::Add rejects a local entry in a dictionary whose Source has been loaded and originates
        // E_NER_INVALID_OPERATION, which the public API returns unchanged.
        constexpr HRESULT c_invalidOperation = static_cast<HRESULT>(0x800F1000); // E_NER_INVALID_OPERATION

        // The result of inserting an entry through the ABI of the dictionary's map interface, together with the error
        // information that the failure left on the calling thread.
        struct AbiInsertResult
        {
            HRESULT result = S_OK;
            bool hasErrorInfo = false;
            HRESULT errorInfoResult = S_OK;
            std::wstring restrictedDescription;
        };

        // Inserts through the ABI of the dictionary's map interface, so that Insert returns its HRESULT instead of throwing.
        AbiInsertResult InsertThroughAbi(ResourceDictionary^ dictionary, Platform::Object^ key, Platform::Object^ value)
        {
            wrl::ComPtr<ABI::Windows::Foundation::Collections::IMap<IInspectable*, IInspectable*>> map;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(dictionary)->QueryInterface(IID_PPV_ARGS(&map)));

            // Take any error information already on the thread, so that the information read below was recorded by this call.
            wrl::ComPtr<IRestrictedErrorInfo> previousErrorInfo;
            VERIFY_SUCCEEDED(::GetRestrictedErrorInfo(&previousErrorInfo));

            AbiInsertResult insert;
            boolean replaced = false;
            insert.result = map->Insert(reinterpret_cast<IInspectable*>(key), reinterpret_cast<IInspectable*>(value), &replaced);

            wrl::ComPtr<IRestrictedErrorInfo> errorInfo;
            VERIFY_SUCCEEDED(::GetRestrictedErrorInfo(&errorInfo));
            if (errorInfo)
            {
                insert.hasErrorInfo = true;
                wil::unique_bstr description;
                wil::unique_bstr restrictedDescription;
                wil::unique_bstr capabilitySid;
                VERIFY_SUCCEEDED(errorInfo->GetErrorDetails(&description, &insert.errorInfoResult, &restrictedDescription, &capabilitySid));
                if (restrictedDescription)
                {
                    insert.restrictedDescription = restrictedDescription.get();
                }
            }
            return insert;
        }

        // Counts image events. The handlers are invoked on the UI thread and only use state that they own.
        struct ImageEventLog
        {
            std::shared_ptr<Event> failed = std::make_shared<Event>();
            std::shared_ptr<Event> opened = std::make_shared<Event>();
            std::shared_ptr<std::atomic<int>> failedCount = std::make_shared<std::atomic<int>>(0);
            std::shared_ptr<std::atomic<int>> openedCount = std::make_shared<std::atomic<int>>(0);
            std::shared_ptr<std::atomic<int>> emptyMessageCount = std::make_shared<std::atomic<int>>(0);

            ExceptionRoutedEventHandler^ CreateFailedHandler()
            {
                auto failedEvent = failed;
                auto count = failedCount;
                auto emptyMessages = emptyMessageCount;
                return ref new ExceptionRoutedEventHandler([failedEvent, count, emptyMessages](Platform::Object^, ExceptionRoutedEventArgs^ args)
                {
                    if (args->ErrorMessage == nullptr || args->ErrorMessage->Length() == 0)
                    {
                        ++(*emptyMessages);
                    }
                    ++(*count);
                    failedEvent->Set();
                });
            }

            RoutedEventHandler^ CreateOpenedHandler()
            {
                auto openedEvent = opened;
                auto count = openedCount;
                return ref new RoutedEventHandler([openedEvent, count](Platform::Object^, RoutedEventArgs^)
                {
                    ++(*count);
                    openedEvent->Set();
                });
            }
        };

        // COM identity of a WinRT object (the IUnknown pointer), or null for a null object.
        IUnknown* Identity(Platform::Object^ object)
        {
            if (object == nullptr)
            {
                return nullptr;
            }
            Microsoft::WRL::ComPtr<IUnknown> identity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity)));
            return identity.Get();
        }

        // Verifies that the visual tree built by the test is still in place: a recoverable error must not reset it.
        void VerifyTreeIntact(Grid^ root, Image^ image, BitmapImage^ bitmap)
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(Identity(root), Identity(TestServices::WindowHelper->WindowContent), L"The window content must not be reset.");
                VERIFY_ARE_EQUAL(1u, root->Children->Size);
                VERIFY_ARE_EQUAL(Identity(image), Identity(root->Children->GetAt(0)));
                VERIFY_ARE_EQUAL(Identity(root), Identity(VisualTreeHelper::GetParent(image)));
                VERIFY_IS_TRUE(image->IsLoaded);
                VERIFY_ARE_EQUAL(Identity(bitmap), Identity(image->Source));
            });
        }
    }

    bool ErrorServiceFallbackIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ErrorServiceFallbackIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ErrorServiceFallbackIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // An image load failure whose sender has no ImageFailed handler is not fatal: the app keeps running, the visual tree
    // stays intact, and the same Image and BitmapImage load a valid image afterwards. The test cannot observe where
    // the unhandled failure is reported, only that the app recovers from it. imageHandlesFailure selects which sender
    // has no ImageFailed handler: the BitmapImage (true) or the Image element (false). The handled event of the other
    // sender is used to wait for each failure.
    void ErrorServiceFallbackIntegrationTests::RunUnhandledImageFailureScenario(bool imageHandlesFailure)
    {
        ImageEventLog imageLog;
        ImageEventLog bitmapLog;

        Grid^ root = nullptr;
        Image^ image = nullptr;
        BitmapImage^ bitmap = nullptr;

        auto imageFailedRegistration = CreateSafeEventRegistration(Image, ImageFailed);
        auto imageOpenedRegistration = CreateSafeEventRegistration(Image, ImageOpened);
        auto bitmapFailedRegistration = CreateSafeEventRegistration(BitmapImage, ImageFailed);
        auto bitmapOpenedRegistration = CreateSafeEventRegistration(BitmapImage, ImageOpened);

        RunOnUIThread([&]()
        {
            root = ref new Grid();
            image = ref new Image();
            image->Width = 100;
            image->Height = 100;
            root->Children->Append(image);
            bitmap = ref new BitmapImage();

            // The Image always has an ImageOpened listener, so its error events are raised.
            imageOpenedRegistration.Attach(image, imageLog.CreateOpenedHandler());
            if (imageHandlesFailure)
            {
                imageFailedRegistration.Attach(image, imageLog.CreateFailedHandler());
            }
            else
            {
                bitmapFailedRegistration.Attach(bitmap, bitmapLog.CreateFailedHandler());
                bitmapOpenedRegistration.Attach(bitmap, bitmapLog.CreateOpenedHandler());
            }

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        ImageEventLog& handledLog = imageHandlesFailure ? imageLog : bitmapLog;

        const wchar_t* missingImages[] = { L"DoesNotExist.png", L"AlsoDoesNotExist.jpg" };
        int expectedFailures = 0;
        for (const wchar_t* missingImage : missingImages)
        {
            LOG_OUTPUT(L"Loading the missing image '%s'.", missingImage);
            handledLog.failed->Reset();
            Platform::String^ uri = ImageFolder() + Platform::StringReference(missingImage);
            RunOnUIThread([&]()
            {
                bitmap->UriSource = ref new ::Windows::Foundation::Uri(uri);
                if (expectedFailures == 0)
                {
                    image->Source = bitmap;
                }
            });
            handledLog.failed->WaitForDefault();
            ++expectedFailures;

            // Let any work that the failure queued complete before checking the tree.
            TestServices::WindowHelper->WaitForIdle();

            VERIFY_ARE_EQUAL(expectedFailures, handledLog.failedCount->load(), L"Each failure is reported exactly once to the handled sender.");
            VERIFY_ARE_EQUAL(0, handledLog.emptyMessageCount->load(), L"ImageFailed carries an error message.");
            VERIFY_ARE_EQUAL(0, imageLog.openedCount->load());
            VERIFY_ARE_EQUAL(0, bitmapLog.openedCount->load());
            VerifyTreeIntact(root, image, bitmap);
        }

        LOG_OUTPUT(L"The same BitmapImage and Image load a valid image after the unhandled failures.");
        imageLog.opened->Reset();
        Platform::String^ validUri = ImageFolder() + L"barcelona.png";
        RunOnUIThread([&]()
        {
            bitmap->UriSource = ref new ::Windows::Foundation::Uri(validUri);
        });
        imageLog.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(1, imageLog.openedCount->load());
        VERIFY_ARE_EQUAL(imageHandlesFailure ? 0 : 1, bitmapLog.openedCount->load());
        VERIFY_ARE_EQUAL(expectedFailures, handledLog.failedCount->load(), L"Loading a valid image raises no further failure.");
        VerifyTreeIntact(root, image, bitmap);
        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(bitmap->PixelWidth, 0);
            VERIFY_IS_GREATER_THAN(bitmap->PixelHeight, 0);
        });

        RunOnUIThread([&]()
        {
            if (imageFailedRegistration.IsAttached()) { imageFailedRegistration.Detach(); }
            if (imageOpenedRegistration.IsAttached()) { imageOpenedRegistration.Detach(); }
            if (bitmapFailedRegistration.IsAttached()) { bitmapFailedRegistration.Detach(); }
            if (bitmapOpenedRegistration.IsAttached()) { bitmapOpenedRegistration.Detach(); }
            image->Source = nullptr;
        });
    }

    void ErrorServiceFallbackIntegrationTests::UnhandledBitmapImageFailureIsRecoverable()
    {
        TestCleanupWrapper cleanup;
        RunUnhandledImageFailureScenario(true /* imageHandlesFailure */);
    }

    void ErrorServiceFallbackIntegrationTests::UnhandledImageElementFailureKeepsTreeAndLaterLoadSucceeds()
    {
        TestCleanupWrapper cleanup;
        RunUnhandledImageFailureScenario(false /* imageHandlesFailure */);
    }

    void ErrorServiceFallbackIntegrationTests::SourcedResourceDictionaryRejectsLocalEntries()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Control: a dictionary without a Source accepts a local entry.");
            auto plainDictionary = ref new ResourceDictionary();
            plainDictionary->Insert(L"LocalBrush", ref new SolidColorBrush(Microsoft::UI::Colors::Red));
            VERIFY_IS_TRUE(plainDictionary->HasKey(L"LocalBrush"));
            VERIFY_ARE_EQUAL(1u, plainDictionary->Size);

            LOG_OUTPUT(L"A dictionary whose Source was loaded rejects a local entry added from code.");
            auto sourcedDictionary = ref new ResourceDictionary();
            sourcedDictionary->Source = ref new ::Windows::Foundation::Uri(c_sourceDictionaryUri);
            const unsigned int sizeAfterSource = sourcedDictionary->Size;
            const unsigned int themeCountAfterSource = sourcedDictionary->ThemeDictionaries->Size;
            LOG_OUTPUT(L"Precondition: the Source file has no top-level entries and the Dark and Light theme dictionaries.");
            VERIFY_ARE_EQUAL(0u, sizeAfterSource, L"Precondition on the shared Source file: no top-level entries.");
            VERIFY_ARE_EQUAL(2u, themeCountAfterSource, L"Precondition on the shared Source file: two theme dictionaries.");
            VERIFY_IS_TRUE(sourcedDictionary->ThemeDictionaries->HasKey(L"Dark"), L"The Source content was loaded.");
            VERIFY_IS_TRUE(sourcedDictionary->ThemeDictionaries->HasKey(L"Light"), L"The Source content was loaded.");

            HRESULT insertResult = S_OK;
            try
            {
                sourcedDictionary->Insert(L"LocalBrush", ref new SolidColorBrush(Microsoft::UI::Colors::Red));
            }
            catch (Platform::Exception^ e)
            {
                insertResult = e->HResult;
            }
            LOG_OUTPUT(L"Insert into the sourced dictionary returned 0x%08x.", insertResult);
            VERIFY_ARE_EQUAL(c_invalidOperation, insertResult, L"Local entries are not allowed in a dictionary with a Source.");
            VERIFY_IS_FALSE(sourcedDictionary->HasKey(L"LocalBrush"), L"The rejected entry must not be added.");
            VERIFY_ARE_EQUAL(sizeAfterSource, sourcedDictionary->Size);
            VERIFY_ARE_EQUAL(themeCountAfterSource, sourcedDictionary->ThemeDictionaries->Size);
            VERIFY_IS_TRUE(sourcedDictionary->ThemeDictionaries->HasKey(L"Dark"));

            LOG_OUTPUT(L"The same dictionary still accepts merged dictionaries, which are not local entries.");
            sourcedDictionary->MergedDictionaries->Append(plainDictionary);
            VERIFY_ARE_EQUAL(1u, sourcedDictionary->MergedDictionaries->Size);
            VERIFY_ARE_EQUAL(sizeAfterSource, sourcedDictionary->Size, L"A merged dictionary does not add local entries.");

            LOG_OUTPUT(L"A second rejected entry, with a different key and a value that is not a dependency object, is rejected the same way.");
            HRESULT secondInsertResult = S_OK;
            try
            {
                sourcedDictionary->Insert(L"LocalNumber", 42.0);
            }
            catch (Platform::Exception^ e)
            {
                secondInsertResult = e->HResult;
            }
            LOG_OUTPUT(L"The second insert returned 0x%08x.", secondInsertResult);
            VERIFY_ARE_EQUAL(c_invalidOperation, secondInsertResult);

            // XAML originates its own error for the rejection: the error information on the thread has the same HRESULT
            // and a description from XAML. Both rejections have the same cause and so the same description.
            LOG_OUTPUT(L"Inserting through the ABI leaves the originated error information on the thread.");
            const AbiInsertResult firstAbiInsert = InsertThroughAbi(sourcedDictionary, L"AbiBrush", ref new SolidColorBrush(Microsoft::UI::Colors::Red));
            const AbiInsertResult secondAbiInsert = InsertThroughAbi(sourcedDictionary, L"AbiNumber", 42.0);
            for (const auto* insert : { &firstAbiInsert, &secondAbiInsert })
            {
                LOG_OUTPUT(L"ABI insert returned 0x%08x; error info %d, 0x%08x, description '%s'.", insert->result,
                    insert->hasErrorInfo ? 1 : 0, insert->errorInfoResult, insert->restrictedDescription.c_str());
                VERIFY_ARE_EQUAL(c_invalidOperation, insert->result);
                VERIFY_IS_TRUE(insert->hasErrorInfo, L"The rejection is originated as an error.");
                VERIFY_ARE_EQUAL(c_invalidOperation, insert->errorInfoResult, L"The originated error has the returned HRESULT.");
                VERIFY_IS_FALSE(insert->restrictedDescription.empty(), L"The originated error has a description.");
            }
            VERIFY_IS_TRUE(firstAbiInsert.restrictedDescription == secondAbiInsert.restrictedDescription, L"Both rejections carry the same description.");
            VERIFY_IS_FALSE(sourcedDictionary->HasKey(L"AbiBrush"));
            VERIFY_IS_FALSE(sourcedDictionary->HasKey(L"AbiNumber"));
            VERIFY_ARE_EQUAL(sizeAfterSource, sourcedDictionary->Size);
            VERIFY_IS_FALSE(sourcedDictionary->HasKey(L"LocalNumber"));
            VERIFY_ARE_EQUAL(sizeAfterSource, sourcedDictionary->Size);
        });
    }

    void ErrorServiceFallbackIntegrationTests::XamlObjectsExposeSupportErrorInfo()
    {
        TestCleanupWrapper cleanup;

        // Verifies the COM contract of the ISupportErrorInfo that a XAML object exposes: the owner answers QueryInterface
        // for it, it reports rich error information for an interface the owner implements, and it belongs to the owner's
        // COM identity (it answers for itself and forwards every other interface to the owner).
        auto verifySupportErrorInfo = [](const wchar_t* what, IInspectable* owner, REFIID ownerInterface)
        {
            LOG_OUTPUT(L"%s exposes ISupportErrorInfo as part of its COM identity.", what);
            wrl::ComPtr<IUnknown> ownerIdentity;
            wrl::ComPtr<IUnknown> ownerInterfacePointer;
            VERIFY_SUCCEEDED(owner->QueryInterface(IID_PPV_ARGS(&ownerIdentity)));
            VERIFY_SUCCEEDED(owner->QueryInterface(ownerInterface, reinterpret_cast<void**>(ownerInterfacePointer.GetAddressOf())));

            wrl::ComPtr<ISupportErrorInfo> supportErrorInfo;
            VERIFY_SUCCEEDED(owner->QueryInterface(IID_PPV_ARGS(&supportErrorInfo)));
            VERIFY_IS_NOT_NULL(supportErrorInfo.Get());
            VERIFY_ARE_EQUAL(S_OK, supportErrorInfo->InterfaceSupportsErrorInfo(ownerInterface));

            LOG_OUTPUT(L"  QueryInterface on the ISupportErrorInfo pointer answers ISupportErrorInfo itself.");
            wrl::ComPtr<ISupportErrorInfo> supportErrorInfoAgain;
            VERIFY_SUCCEEDED(supportErrorInfo.As(&supportErrorInfoAgain));
            VERIFY_IS_NOT_NULL(supportErrorInfoAgain.Get());
            VERIFY_ARE_EQUAL(S_OK, supportErrorInfoAgain->InterfaceSupportsErrorInfo(ownerInterface));

            LOG_OUTPUT(L"  Other interfaces resolve to the owner: same IUnknown identity, same interface pointer.");
            wrl::ComPtr<IUnknown> identityFromSupportErrorInfo;
            VERIFY_SUCCEEDED(supportErrorInfo.As(&identityFromSupportErrorInfo));
            VERIFY_ARE_EQUAL(ownerIdentity.Get(), identityFromSupportErrorInfo.Get());
            wrl::ComPtr<IUnknown> interfaceFromSupportErrorInfo;
            VERIFY_SUCCEEDED(supportErrorInfo->QueryInterface(ownerInterface, reinterpret_cast<void**>(interfaceFromSupportErrorInfo.GetAddressOf())));
            VERIFY_ARE_EQUAL(ownerInterfacePointer.Get(), interfaceFromSupportErrorInfo.Get());

            LOG_OUTPUT(L"  An interface the owner does not implement is not available through ISupportErrorInfo either.");
            wrl::ComPtr<IUnknown> unsupported;
            VERIFY_ARE_EQUAL(E_NOINTERFACE, supportErrorInfo->QueryInterface(__uuidof(IStream), reinterpret_cast<void**>(unsupported.GetAddressOf())));
            VERIFY_IS_NULL(unsupported.Get());
            VERIFY_ARE_EQUAL(E_NOINTERFACE, owner->QueryInterface(__uuidof(IStream), reinterpret_cast<void**>(unsupported.GetAddressOf())));
        };

        RunOnUIThread([&]()
        {
            auto grid = ref new Grid();
            grid->Width = 120.0;
            verifySupportErrorInfo(L"A Grid", reinterpret_cast<IInspectable*>(grid), __uuidof(ABI::Microsoft::UI::Xaml::IUIElement));
            LOG_OUTPUT(L"The Grid is still usable after its ISupportErrorInfo pointers were released.");
            VERIFY_ARE_EQUAL(120.0, grid->Width);
            grid->Width = 64.0;
            VERIFY_ARE_EQUAL(64.0, grid->Width);

            auto opacityProperty = UIElement::OpacityProperty;
            verifySupportErrorInfo(L"UIElement.OpacityProperty", reinterpret_cast<IInspectable*>(opacityProperty), __uuidof(ABI::Microsoft::UI::Xaml::IDependencyProperty));
            LOG_OUTPUT(L"The dependency property is still usable after its ISupportErrorInfo pointers were released.");
            VERIFY_ARE_EQUAL(1.0, safe_cast<double>(opacityProperty->GetMetadata(UIElement::typeid)->DefaultValue));
            grid->SetValue(opacityProperty, 0.25);
            VERIFY_ARE_EQUAL(0.25, grid->Opacity);

            wrl::ComPtr<IActivationFactory> gridFactory;
            VERIFY_SUCCEEDED(RoGetActivationFactory(wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.Grid").Get(), IID_PPV_ARGS(&gridFactory)));
            verifySupportErrorInfo(L"The Grid activation factory", gridFactory.Get(), __uuidof(IActivationFactory));
            LOG_OUTPUT(L"The activation factory still creates Grids after its ISupportErrorInfo pointers were released.");
            wrl::ComPtr<IInspectable> created;
            VERIFY_SUCCEEDED(gridFactory->ActivateInstance(&created));
            VERIFY_IS_NOT_NULL(created.Get());
            wrl::ComPtr<ABI::Microsoft::UI::Xaml::IUIElement> createdElement;
            VERIFY_SUCCEEDED(created.As(&createdElement));
            Platform::String^ createdTypeName = reinterpret_cast<Platform::Object^>(created.Get())->GetType()->FullName;
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Microsoft.UI.Xaml.Controls.Grid"), createdTypeName);
        });
    }

} } } } } }
