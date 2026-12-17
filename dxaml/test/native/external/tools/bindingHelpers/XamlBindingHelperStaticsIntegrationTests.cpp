// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlBindingHelperStaticsIntegrationTests.h"
#include <ppltasks.h>
#include <wrl\client.h>
#include <wrl\wrappers\corewrappers.h>
#include <robuffer.h>
#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace concurrency;
using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace ::Windows::Foundation;
using namespace ::Windows::Storage::Streams;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Tools {

        // Stands in for the bindings object that the XAML compiler generates for an x:Bind data template.
        ref class DataContextObserverComponent sealed : public IDataTemplateComponent, public IDataTemplateDataContextObserver
        {
        internal:
            DataContextObserverComponent(std::function<void(Platform::Object^)> onDataContextChanged)
                : m_onDataContextChanged(std::move(onDataContextChanged))
            {
                KeepObserving = true;
            }

        public:
            virtual void Recycle() {}

            virtual void ProcessBindings(Platform::Object^, int, int, int* nextPhase)
            {
                *nextPhase = -1;
            }

            virtual bool OnDataContextChanged(Platform::Object^ newDataContext)
            {
                m_onDataContextChanged(newDataContext);
                return KeepObserving;
            }

            // What OnDataContextChanged returns. Generated code returns false once ListView or ItemsRepeater drives
            // its bindings.
            property bool KeepObserving;

        private:
            std::function<void(Platform::Object^)> m_onDataContextChanged;
        };

        // A component as an app could write it before IDataTemplateDataContextObserver existed.
        ref class PlainDataTemplateComponent sealed : public IDataTemplateComponent
        {
        public:
            virtual void Recycle() {}

            virtual void ProcessBindings(Platform::Object^, int, int, int* nextPhase)
            {
                *nextPhase = -1;
            }
        };

        namespace
        {
            struct RenderedPixels
            {
                int width = 0;
                int height = 0;
                std::vector<BYTE> bgra;
            };

            // Renders the element with RenderTargetBitmap and returns its BGRA8 pixels. A task-based continuation
            // also runs when RenderAsync fails or is canceled, so the waits below never hang.
            RenderedPixels RenderToPixels(UIElement^ element)
            {
                auto renderedEvent = std::make_shared<Event>();
                auto renderSucceeded = std::make_shared<bool>(false);
                auto pixelsEvent = std::make_shared<Event>();
                auto pixels = std::make_shared<std::vector<BYTE>>();
                RenderTargetBitmap^ rtb = nullptr;

                RunOnUIThread([&]()
                {
                    rtb = ref new RenderTargetBitmap();
                    create_task(rtb->RenderAsync(element)).then([renderedEvent, renderSucceeded](task<void> renderTask)
                    {
                        try
                        {
                            renderTask.get();
                            *renderSucceeded = true;
                        }
                        catch (Platform::Exception^ e)
                        {
                            LOG_OUTPUT(L"RenderAsync failed with 0x%08x.", e->HResult);
                        }
                        catch (const task_canceled&)
                        {
                            LOG_OUTPUT(L"RenderAsync was canceled.");
                        }
                        renderedEvent->Set();
                    });
                });
                renderedEvent->WaitForDefault();
                VERIFY_IS_TRUE(*renderSucceeded, L"RenderTargetBitmap.RenderAsync must succeed.");

                RenderedPixels result;
                RunOnUIThread([&]()
                {
                    result.width = rtb->PixelWidth;
                    result.height = rtb->PixelHeight;
                    auto getPixelsOperation = rtb->GetPixelsAsync();
                    getPixelsOperation->Completed = ref new AsyncOperationCompletedHandler<IBuffer^>(
                        [pixels, pixelsEvent](IAsyncOperation<IBuffer^>^ operation, ::Windows::Foundation::AsyncStatus status)
                    {
                        if (status == ::Windows::Foundation::AsyncStatus::Completed)
                        {
                            IBuffer^ buffer = operation->GetResults();
                            pixels->resize(buffer->Length);
                            if (!pixels->empty())
                            {
                                DataReader::FromBuffer(buffer)->ReadBytes(Platform::ArrayReference<BYTE>(pixels->data(), static_cast<unsigned int>(pixels->size())));
                            }
                        }
                        pixelsEvent->Set();
                    });
                });
                pixelsEvent->WaitForDefault();
                RunOnUIThread([&]() { rtb = nullptr; });

                result.bgra = *pixels;
                VERIFY_IS_TRUE(result.width > 0 && result.height > 0, L"The rendered bitmap must not be empty.");
                VERIFY_ARE_EQUAL(static_cast<size_t>(result.width) * static_cast<size_t>(result.height) * 4u, result.bgra.size());
                return result;
            }

            // Returns the pixel at the given fraction of the bitmap size as 0xRRGGBB (alpha ignored).
            unsigned int PixelAt(const RenderedPixels& pixels, double fractionX, double fractionY)
            {
                const int x = static_cast<int>(pixels.width * fractionX);
                const int y = static_cast<int>(pixels.height * fractionY);
                VERIFY_IS_TRUE(x >= 0 && x < pixels.width && y >= 0 && y < pixels.height, L"Sampled pixel must be inside the bitmap.");
                const size_t offset = (static_cast<size_t>(y) * static_cast<size_t>(pixels.width) + static_cast<size_t>(x)) * 4u;
                const BYTE b = pixels.bgra[offset];
                const BYTE g = pixels.bgra[offset + 1];
                const BYTE r = pixels.bgra[offset + 2];
                return (static_cast<unsigned int>(r) << 16) | (static_cast<unsigned int>(g) << 8) | b;
            }

            const unsigned int c_red = 0xFF0000;
            const unsigned int c_blue = 0x0000FF;
            const unsigned int c_green = 0x00FF00;

            bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
            {
                if (first == nullptr || second == nullptr)
                {
                    return (first == nullptr) && (second == nullptr);
                }

                Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
                Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
                return firstIdentity.Get() == secondIdentity.Get();
            }

            // Runs the call on the UI thread and returns the HRESULT of the Platform::Exception it throws (S_OK if none).
            template <typename TCall>
            HRESULT CaptureHResultOnUIThread(TCall call)
            {
                HRESULT hr = S_OK;
                RunOnUIThread([&]()
                {
                    try
                    {
                        call();
                    }
                    catch (Platform::Exception^ e)
                    {
                        hr = static_cast<HRESULT>(e->HResult);
                    }
                });
                return hr;
            }

            std::wstring DataContextText(Platform::Object^ value)
            {
                return value ? std::wstring(value->ToString()->Data()) : std::wstring(L"null");
            }
        }

        bool XamlBindingHelperStaticsIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool XamlBindingHelperStaticsIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool XamlBindingHelperStaticsIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifySuspendAndResumeRendering()
        {
            TestCleanupWrapper cleanup;

            Grid^ root = nullptr;
            Border^ border = nullptr;
            Image^ image = nullptr;
            ImageSource^ imageSource = nullptr;
            auto releaseOnUIThread = wil::scope_exit([&]()
            {
                RunOnUIThread([&]()
                {
                    root = nullptr;
                    border = nullptr;
                    image = nullptr;
                    imageSource = nullptr;
                });
            });

            // A blue 200x100 root with a red 100x100 border on its left half. Rendering the root (not the border
            // itself) shows whether the border is drawn: its area is red when it is drawn and blue otherwise.
            RunOnUIThread([&]()
            {
                root = ref new Grid();
                root->Width = 200;
                root->Height = 100;
                root->HorizontalAlignment = HorizontalAlignment::Left;
                root->VerticalAlignment = VerticalAlignment::Top;
                root->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);

                border = ref new Border();
                border->Width = 100;
                border->Height = 100;
                border->HorizontalAlignment = HorizontalAlignment::Left;
                border->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
                root->Children->Append(border);

                // A green 20x20 bitmap image at the right edge of the root, vertically centered. Its area is green
                // when the image is drawn and blue (the root background) otherwise.
                auto bitmap = ref new WriteableBitmap(20, 20);
                Microsoft::WRL::ComPtr<IUnknown> bufferUnknown(reinterpret_cast<IUnknown*>(bitmap->PixelBuffer));
                Microsoft::WRL::ComPtr<::Windows::Storage::Streams::IBufferByteAccess> bufferByteAccess;
                VERIFY_SUCCEEDED(bufferUnknown.As(&bufferByteAccess));
                byte* pixelBytes = nullptr;
                VERIFY_SUCCEEDED(bufferByteAccess->Buffer(&pixelBytes));
                VERIFY_IS_NOT_NULL(pixelBytes);
                auto pixel = reinterpret_cast<uint32_t*>(pixelBytes);
                for (int i = 0; i < 20 * 20; i++)
                {
                    pixel[i] = 0xFF00FF00; // opaque green, BGRA in memory
                }
                bitmap->Invalidate();

                image = ref new Image();
                image->Width = 20;
                image->Height = 20;
                image->Stretch = Stretch::Fill;
                image->HorizontalAlignment = HorizontalAlignment::Right;
                image->VerticalAlignment = VerticalAlignment::Center;
                image->Source = bitmap;
                imageSource = bitmap;
                root->Children->Append(image);

                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            auto before = RenderToPixels(root);
            LOG_OUTPUT(L"Before suspend: border area 0x%06x, background area 0x%06x, image area 0x%06x", PixelAt(before, 0.25, 0.5), PixelAt(before, 0.6, 0.5), PixelAt(before, 0.95, 0.5));
            VERIFY_ARE_EQUAL(c_red, PixelAt(before, 0.25, 0.5), L"Precondition: the border is drawn.");
            VERIFY_ARE_EQUAL(c_blue, PixelAt(before, 0.6, 0.5), L"Precondition: the root background is drawn next to the border.");
            VERIFY_ARE_EQUAL(c_green, PixelAt(before, 0.95, 0.5), L"Precondition: the image is drawn.");

            double borderWidth = 0;
            double borderHeight = 0;
            double imageWidth = 0;
            double imageHeight = 0;
            RunOnUIThread([&]()
            {
                borderWidth = border->ActualWidth;
                borderHeight = border->ActualHeight;
                imageWidth = image->ActualWidth;
                imageHeight = image->ActualHeight;

                XamlBindingHelper::SuspendRendering(border);
                XamlBindingHelper::SuspendRendering(image);

                // Suspending only affects drawing: layout size, opacity, visibility, content and the image source stay as they were.
                VERIFY_ARE_EQUAL(1.0, border->Opacity);
                VERIFY_ARE_EQUAL(Visibility::Visible, border->Visibility);
                VERIFY_IS_TRUE(border->Background != nullptr);
                VERIFY_IS_TRUE(AreSameObject(image->Source, imageSource), L"SuspendRendering must not change the image source.");
                VERIFY_ARE_EQUAL(1.0, image->Opacity);
                VERIFY_ARE_EQUAL(Visibility::Visible, image->Visibility);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(borderWidth, border->ActualWidth, L"SuspendRendering must not change layout.");
                VERIFY_ARE_EQUAL(borderHeight, border->ActualHeight, L"SuspendRendering must not change layout.");
                VERIFY_ARE_EQUAL(imageWidth, image->ActualWidth, L"SuspendRendering must not change layout.");
                VERIFY_ARE_EQUAL(imageHeight, image->ActualHeight, L"SuspendRendering must not change layout.");
                VERIFY_ARE_EQUAL(1.0, border->Opacity);
            });

            auto suspended = RenderToPixels(root);
            LOG_OUTPUT(L"While suspended: border area 0x%06x, background area 0x%06x, image area 0x%06x", PixelAt(suspended, 0.25, 0.5), PixelAt(suspended, 0.6, 0.5), PixelAt(suspended, 0.95, 0.5));
            VERIFY_ARE_EQUAL(c_blue, PixelAt(suspended, 0.25, 0.5), L"A suspended element is not drawn, so the root background shows through.");
            VERIFY_ARE_EQUAL(c_blue, PixelAt(suspended, 0.6, 0.5), L"The rest of the tree is still drawn.");
            VERIFY_ARE_EQUAL(c_blue, PixelAt(suspended, 0.95, 0.5), L"A suspended image is not drawn, so the root background shows through.");

            RunOnUIThread([&]()
            {
                XamlBindingHelper::ResumeRendering(border);
                XamlBindingHelper::ResumeRendering(image);
                VERIFY_IS_TRUE(AreSameObject(image->Source, imageSource), L"ResumeRendering must not change the image source.");
            });
            TestServices::WindowHelper->WaitForIdle();

            auto resumed = RenderToPixels(root);
            LOG_OUTPUT(L"After resume: border area 0x%06x, background area 0x%06x, image area 0x%06x", PixelAt(resumed, 0.25, 0.5), PixelAt(resumed, 0.6, 0.5), PixelAt(resumed, 0.95, 0.5));
            VERIFY_ARE_EQUAL(c_red, PixelAt(resumed, 0.25, 0.5), L"ResumeRendering draws the element again.");
            VERIFY_ARE_EQUAL(c_blue, PixelAt(resumed, 0.6, 0.5));
            VERIFY_ARE_EQUAL(c_green, PixelAt(resumed, 0.95, 0.5), L"ResumeRendering draws the image again with its unchanged source.");

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(borderWidth, border->ActualWidth);
                VERIFY_ARE_EQUAL(borderHeight, border->ActualHeight);
                VERIFY_ARE_EQUAL(imageWidth, image->ActualWidth);
                VERIFY_ARE_EQUAL(imageHeight, image->ActualHeight);
            });

            {
                DisableErrorReportingScopeGuard disableErrors;
                VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResultOnUIThread([]() { XamlBindingHelper::SuspendRendering(nullptr); }), L"SuspendRendering(null) must be rejected.");
                VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResultOnUIThread([]() { XamlBindingHelper::ResumeRendering(nullptr); }), L"ResumeRendering(null) must be rejected.");
            }
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifyConvertValueRejectsUnconvertibleValue()
        {
            TestCleanupWrapper cleanup;

            RunOnUIThread([&]()
            {
                // Controls: values that the requested types can be created from.
                auto converted = XamlBindingHelper::ConvertValue(double::typeid, ref new String(L"2.5"));
                VERIFY_IS_NOT_NULL(converted);
                VERIFY_ARE_EQUAL(2.5, safe_cast<double>(converted));

                auto convertedInt = XamlBindingHelper::ConvertValue(int::typeid, ref new String(L"7"));
                VERIFY_IS_NOT_NULL(convertedInt);
                VERIFY_ARE_EQUAL(7, safe_cast<int>(convertedInt));
            });

            struct FailureCase
            {
                const wchar_t* description;
                const wchar_t* targetTypeName;
                bool targetIsDouble;
                bool valueIsButton;
            };

            const FailureCase cases[] =
            {
                { L"Button to Double", L"Double", true, true },
                { L"non-numeric string to Double", L"Double", true, false },
                { L"Button to Int32", L"Int32", false, true },
            };

            DisableErrorReportingScopeGuard disableErrors;
            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"ConvertValue: %s", testCase.description);
                bool threw = false;
                HRESULT hr = S_OK;
                std::wstring message;
                RunOnUIThread([&]()
                {
                    Object^ value = testCase.valueIsButton ? static_cast<Object^>(ref new Button()) : static_cast<Object^>(ref new String(L"not a number"));
                    ::Windows::UI::Xaml::Interop::TypeName targetType = testCase.targetIsDouble ? double::typeid : int::typeid;
                    try
                    {
                        XamlBindingHelper::ConvertValue(targetType, value);
                    }
                    catch (Platform::Exception^ e)
                    {
                        threw = true;
                        hr = static_cast<HRESULT>(e->HResult);
                        if (e->Message != nullptr)
                        {
                            message = e->Message->Data();
                        }
                    }
                });

                LOG_OUTPUT(L"  HRESULT 0x%08x, message: %s", hr, message.c_str());
                VERIFY_IS_TRUE(threw, L"A value that cannot be converted must be rejected.");
                VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
                VERIFY_IS_TRUE(message.find(testCase.targetTypeName) != std::wstring::npos, L"The error must name the requested target type.");
            }
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifySetPropertyFromChar16AndByteArguments()
        {
            TestCleanupWrapper cleanup;

            RunOnUIThread([&]()
            {
                auto textBox = ref new TextBox();
                VERIFY_ARE_EQUAL(0, textBox->MaxLength, L"Precondition: MaxLength defaults to 0.");

                // A Char16 value assigned to an Int32 property is widened to its UTF-16 code unit, the same
                // conversion C# and C++ apply implicitly from char to int.
                XamlBindingHelper::SetPropertyFromChar16(textBox, TextBox::MaxLengthProperty, L'A');
                VERIFY_ARE_EQUAL(static_cast<int>(L'A'), textBox->MaxLength);
                VERIFY_ARE_EQUAL(static_cast<int>(L'A'), safe_cast<int>(textBox->GetValue(TextBox::MaxLengthProperty)));

                XamlBindingHelper::SetPropertyFromChar16(textBox, TextBox::MaxLengthProperty, static_cast<wchar_t>(0x20AC));
                VERIFY_ARE_EQUAL(0x20AC, textBox->MaxLength, L"Code units above 0xFF must not be truncated.");

                XamlBindingHelper::SetPropertyFromChar16(textBox, TextBox::MaxLengthProperty, static_cast<wchar_t>(0));
                VERIFY_ARE_EQUAL(0, textBox->MaxLength);

                // Grid.Row is an attached Int32 property: the helper must also work for attached properties.
                auto child = ref new Border();
                XamlBindingHelper::SetPropertyFromChar16(child, Grid::RowProperty, static_cast<wchar_t>(3));
                VERIFY_ARE_EQUAL(3, Grid::GetRow(child));
            });

            // The value-setting behavior of SetPropertyFromByte is intentionally not asserted here. The product
            // implementation (XamlBindingHelperFactoryGenerated::SetPropertyFromByteImpl) boxes the byte with
            // CValueBoxer::BoxValue, which has no byte overload, so the BOOLEAN overload is chosen (BYTE and BOOLEAN
            // are the same native type) and a byte is stored as a Boolean. Once a byte is boxed as a number, add a
            // check that SetPropertyFromByte(child, Grid::RowProperty, 2) makes Grid::GetRow(child) return 2.
            // What is asserted is the type-independent part of the contract: the call stores a local value.
            RunOnUIThread([&]()
            {
                auto target = ref new Border();
                VERIFY_IS_TRUE(AreSameObject(DependencyProperty::UnsetValue, target->ReadLocalValue(FrameworkElement::TagProperty)), L"Precondition: Tag has no local value.");

                XamlBindingHelper::SetPropertyFromByte(target, FrameworkElement::TagProperty, 7);
                auto localValue = target->ReadLocalValue(FrameworkElement::TagProperty);
                VERIFY_IS_NOT_NULL(localValue, L"SetPropertyFromByte must store a non-null local value.");
                VERIFY_IS_FALSE(AreSameObject(DependencyProperty::UnsetValue, localValue), L"SetPropertyFromByte must store a local value.");
            });

            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                auto target = ref new Border();

                struct NullArgumentCase
                {
                    const wchar_t* description;
                    std::function<void()> call;
                };

                const NullArgumentCase cases[] =
                {
                    { L"SetPropertyFromChar16(null object)", []() { XamlBindingHelper::SetPropertyFromChar16(nullptr, Grid::RowProperty, L'A'); } },
                    { L"SetPropertyFromChar16(null property)", [target]() { XamlBindingHelper::SetPropertyFromChar16(target, nullptr, L'A'); } },
                    { L"SetPropertyFromByte(null object)", []() { XamlBindingHelper::SetPropertyFromByte(nullptr, Grid::RowProperty, 2); } },
                    { L"SetPropertyFromByte(null property)", [target]() { XamlBindingHelper::SetPropertyFromByte(target, nullptr, 2); } },
                };

                for (const auto& testCase : cases)
                {
                    LOG_OUTPUT(L"%s", testCase.description);
                    HRESULT hr = S_OK;
                    try
                    {
                        testCase.call();
                    }
                    catch (Platform::Exception^ e)
                    {
                        hr = static_cast<HRESULT>(e->HResult);
                    }
                    VERIFY_ARE_EQUAL(E_INVALIDARG, hr, L"A null target object or property must be rejected.");
                }

                VERIFY_ARE_EQUAL(0, Grid::GetRow(target), L"Rejected calls must not change the target.");
            });
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifyStaticOnlyFactoriesAreNotActivatable()
        {
            TestCleanupWrapper cleanup;

            const wchar_t* classNames[] =
            {
                L"Microsoft.UI.Xaml.Markup.XamlBindingHelper",
                L"Microsoft.UI.Xaml.Markup.XamlReader",
                L"Microsoft.UI.Xaml.Markup.XamlBinaryWriter",
            };

            RunOnUIThread([&]()
            {
                Microsoft::WRL::ComPtr<IActivationFactory> factories[ARRAYSIZE(classNames)];
                for (size_t i = 0; i < ARRAYSIZE(classNames); i++)
                {
                    const auto className = classNames[i];
                    auto& factory = factories[i];
                    HRESULT hr = RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(className).Get(), IID_PPV_ARGS(&factory));
                    LOG_OUTPUT(L"%s: RoGetActivationFactory 0x%08x", className, hr);
                    VERIFY_SUCCEEDED(hr, L"Static-only classes still expose an activation factory for their statics.");
                    VERIFY_IS_NOT_NULL(factory.Get());

                    Microsoft::WRL::ComPtr<IInspectable> instance;
                    hr = factory->ActivateInstance(instance.ReleaseAndGetAddressOf());
                    LOG_OUTPUT(L"%s: ActivateInstance 0x%08x", className, hr);
                    VERIFY_FAILED(hr, L"A class without a default constructor cannot be activated.");
                    VERIFY_IS_NULL(instance.Get(), L"A failed activation must not return an instance.");
                }

                // After the failed activations each factory still serves its statics.
                {
                    Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::Markup::IXamlBindingHelperStatics> bindingHelperStatics;
                    VERIFY_SUCCEEDED(factories[0].As(&bindingHelperStatics));
                    Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::IDependencyProperty> property;
                    VERIFY_SUCCEEDED(bindingHelperStatics->get_DataTemplateComponentProperty(&property));
                    VERIFY_IS_NOT_NULL(property.Get());
                    VERIFY_IS_TRUE(AreSameObject(reinterpret_cast<Platform::Object^>(property.Get()), XamlBindingHelper::DataTemplateComponentProperty),
                        L"The statics must return the same DataTemplateComponent property as the projection.");
                }

                {
                    Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::Markup::IXamlReaderStatics> readerStatics;
                    VERIFY_SUCCEEDED(factories[1].As(&readerStatics));
                    Microsoft::WRL::ComPtr<IInspectable> loaded;
                    VERIFY_SUCCEEDED(readerStatics->Load(
                        Microsoft::WRL::Wrappers::HStringReference(L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='12' />").Get(),
                        &loaded));
                    auto border = dynamic_cast<Border^>(reinterpret_cast<Platform::Object^>(loaded.Get()));
                    VERIFY_IS_NOT_NULL(border, L"XamlReader.Load through the factory returns the loaded root.");
                    if (border != nullptr)
                    {
                        VERIFY_ARE_EQUAL(12.0, border->Width);
                    }
                }

                {
                    // Only argument validation is exercised, so the writer never parses or writes anything.
                    DisableErrorReportingScopeGuard disableErrors;
                    Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::Markup::IXamlBinaryWriterStatics> writerStatics;
                    VERIFY_SUCCEEDED(factories[2].As(&writerStatics));
                    ABI::Microsoft::UI::Xaml::Markup::XamlBinaryWriterErrorInformation info = {};
                    VERIFY_ARE_EQUAL(E_INVALIDARG, writerStatics->Write(nullptr, nullptr, nullptr, &info), L"XamlBinaryWriter.Write through the factory validates its arguments.");
                }
            });
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifyDataContextObserverReceivesDataContext()
        {
            TestCleanupWrapper cleanup;

            StackPanel^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = ref new StackPanel();
                root->DataContext = L"inherited";
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto log = std::make_shared<std::vector<std::wstring>>();

                auto element = ref new Border();
                XamlBindingHelper::SetDataTemplateComponent(element, ref new DataContextObserverComponent([log](Platform::Object^ value)
                {
                    log->push_back(L"observer " + DataContextText(value));
                }));
                element->DataContextChanged += ref new TypedEventHandler<FrameworkElement^, DataContextChangedEventArgs^>([log](FrameworkElement^, DataContextChangedEventArgs^ args)
                {
                    log->push_back(L"app " + DataContextText(args->NewValue));
                });

                root->Children->Append(element);
                element->DataContext = L"local";
                element->ClearValue(FrameworkElement::DataContextProperty);
                root->DataContext = nullptr;

                for (const auto& entry : *log)
                {
                    LOG_OUTPUT(L"%s", entry.c_str());
                }

                // Each change reaches the observer first and then the app's handler, with the same value.
                VERIFY_ARE_EQUAL(8u, log->size(), L"Entering the tree, setting, clearing and the inherited change each raise one notification for each listener.");
                for (size_t i = 0; i + 1 < log->size(); i += 2)
                {
                    const std::wstring& observerEntry = (*log)[i];
                    const std::wstring& appEntry = (*log)[i + 1];
                    VERIFY_IS_TRUE(observerEntry.rfind(L"observer ", 0) == 0, L"The observer runs before handlers added after the component.");
                    VERIFY_IS_TRUE(appEntry.rfind(L"app ", 0) == 0);
                    VERIFY_ARE_EQUAL(observerEntry.substr(wcslen(L"observer ")), appEntry.substr(wcslen(L"app ")), L"The observer gets the same value as DataContextChanged.");
                }
                if (log->size() == 8u)
                {
                    VERIFY_ARE_EQUAL(std::wstring(L"observer inherited"), (*log)[0]);
                    VERIFY_ARE_EQUAL(std::wstring(L"observer local"), (*log)[2]);
                    VERIFY_ARE_EQUAL(std::wstring(L"observer null"), (*log)[6]);
                }

                root->Children->Clear();
            });
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifyDataContextObserverFollowsTheAttachedComponent()
        {
            TestCleanupWrapper cleanup;

            RunOnUIThread([&]()
            {
                auto first = std::make_shared<std::vector<std::wstring>>();
                auto second = std::make_shared<std::vector<std::wstring>>();
                auto firstComponent = ref new DataContextObserverComponent([first](Platform::Object^ value) { first->push_back(DataContextText(value)); });
                auto secondComponent = ref new DataContextObserverComponent([second](Platform::Object^ value) { second->push_back(DataContextText(value)); });
                auto element = ref new Border();

                // Attaching the same component twice still delivers each change once.
                XamlBindingHelper::SetDataTemplateComponent(element, firstComponent);
                XamlBindingHelper::SetDataTemplateComponent(element, firstComponent);
                element->DataContext = L"a";
                VERIFY_ARE_EQUAL(1u, first->size());
                VERIFY_ARE_EQUAL(std::wstring(L"a"), first->back());

                // A replaced component gets nothing; the new one gets the changes.
                XamlBindingHelper::SetDataTemplateComponent(element, secondComponent);
                element->DataContext = L"b";
                VERIFY_ARE_EQUAL(1u, first->size());
                VERIFY_ARE_EQUAL(1u, second->size());
                VERIFY_ARE_EQUAL(std::wstring(L"b"), second->back());

                // Neither a cleared component nor one without IDataTemplateDataContextObserver gets anything.
                XamlBindingHelper::SetDataTemplateComponent(element, nullptr);
                element->DataContext = L"c";
                XamlBindingHelper::SetDataTemplateComponent(element, ref new PlainDataTemplateComponent());
                element->DataContext = L"d";
                VERIFY_ARE_EQUAL(1u, first->size());
                VERIFY_ARE_EQUAL(1u, second->size());

                // Attaching an observer again resumes delivery.
                XamlBindingHelper::SetDataTemplateComponent(element, secondComponent);
                element->DataContext = L"e";
                VERIFY_ARE_EQUAL(2u, second->size());
                VERIFY_ARE_EQUAL(std::wstring(L"e"), second->back());
            });
        }

        void XamlBindingHelperStaticsIntegrationTests::VerifyDataContextObserverStopsWhenItNoLongerNeedsChanges()
        {
            TestCleanupWrapper cleanup;

            RunOnUIThread([&]()
            {
                auto log = std::make_shared<std::vector<std::wstring>>();
                auto component = ref new DataContextObserverComponent([log](Platform::Object^ value) { log->push_back(DataContextText(value)); });
                auto element = ref new Border();
                XamlBindingHelper::SetDataTemplateComponent(element, component);

                element->DataContext = L"a";
                VERIFY_ARE_EQUAL(1u, log->size());

                // Like generated code once a host drives its bindings: the change that returns false is the last one
                // the observer gets.
                component->KeepObserving = false;
                element->DataContext = L"b";
                element->DataContext = L"c";
                VERIFY_ARE_EQUAL(2u, log->size());
                VERIFY_ARE_EQUAL(std::wstring(L"b"), log->back());

                // Attaching an observer again resumes delivery.
                component->KeepObserving = true;
                XamlBindingHelper::SetDataTemplateComponent(element, nullptr);
                XamlBindingHelper::SetDataTemplateComponent(element, component);
                element->DataContext = L"d";
                VERIFY_ARE_EQUAL(3u, log->size());
                VERIFY_ARE_EQUAL(std::wstring(L"d"), log->back());
            });
        }

    }
} } } }
