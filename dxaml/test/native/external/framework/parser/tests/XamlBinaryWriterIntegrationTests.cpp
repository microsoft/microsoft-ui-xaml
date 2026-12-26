// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <CustomTypeMetadataProvider.h>
#include <ParserTests.CustomButton.h>
#include <collection.h>
#include <ppltasks.h>
#include <algorithm>
#include <climits>
#include <memory>
#include <string>
#include <vector>
#include "XamlBinaryWriterIntegrationTests.h"

using namespace Platform;
using namespace Platform::Collections;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

using ::Windows::Foundation::AsyncStatus;
using ::Windows::Foundation::Collections::IVector;
using ::Windows::Storage::Streams::DataReader;
using ::Windows::Storage::Streams::DataWriter;
using ::Windows::Storage::Streams::IBuffer;
using ::Windows::Storage::Streams::IInputStream;
using ::Windows::Storage::Streams::InMemoryRandomAccessStream;
using ::Windows::Storage::Streams::IOutputStream;
using ::Windows::Storage::Streams::IRandomAccessStream;
using ::Windows::Storage::Streams::InputStreamOptions;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    typedef ::Windows::Foundation::IAsyncOperationWithProgress<IBuffer^, unsigned int> XbwReadOperation;
    typedef ::Windows::Foundation::AsyncOperationWithProgressCompletedHandler<IBuffer^, unsigned int> XbwReadCompletedHandler;
    typedef ::Windows::Foundation::AsyncOperationProgressHandler<IBuffer^, unsigned int> XbwReadProgressHandler;

    // Calls made by the writer on the stream doubles. The log lives outside the doubles so it can still be
    // read after a consumer closed a double (closing runs the C++/CX destructor).
    struct XbwStreamCallLog
    {
        int sizeReads = 0;
        int sizeWrites = 0;
        int inputStreamRequests = 0;
        int outputStreamRequests = 0;
        int reads = 0;
    };

    // Metadata provider that knows no types and counts how often it is asked. Write only requires a non-null provider.
    ref class XbwEmptyMetadataProvider sealed : public IXamlMetadataProvider
    {
    public:
        virtual IXamlType^ GetXamlType(::Windows::UI::Xaml::Interop::TypeName type)
        {
            ++m_lookups;
            return nullptr;
        }

        virtual IXamlType^ GetXamlType(String^ fullName)
        {
            ++m_lookups;
            return nullptr;
        }

        virtual Array<XmlnsDefinition>^ GetXmlnsDefinitions()
        {
            ++m_lookups;
            return ref new Array<XmlnsDefinition>(0);
        }

    internal:
        int GetLookupCount() const
        {
            return m_lookups;
        }

    private:
        int m_lookups = 0;
    };

    // An asynchronous read that has already failed with the given error. Completion is reported
    // synchronously from the Completed setter (the WinRT contract for an operation that is already in a
    // terminal state), so a consumer that blocks the calling UI thread until the read completes never
    // waits for that thread to be pumped. An operation that completed on the thread pool could instead
    // try to marshal its completion back to the blocked UI thread.
    ref class XbwFailedReadOperation sealed : public ::Windows::Foundation::IAsyncOperationWithProgress<IBuffer^, unsigned int>
    {
    internal:
        XbwFailedReadOperation(HRESULT error)
            : m_error(error)
        {
        }

    public:
        virtual property unsigned int Id
        {
            unsigned int get() { return 1; }
        }

        virtual property AsyncStatus Status
        {
            AsyncStatus get() { return AsyncStatus::Error; }
        }

        virtual property ::Windows::Foundation::HResult ErrorCode
        {
            ::Windows::Foundation::HResult get()
            {
                ::Windows::Foundation::HResult result;
                result.Value = m_error;
                return result;
            }
        }

        virtual void Cancel()
        {
        }

        virtual void Close()
        {
        }

        virtual property XbwReadProgressHandler^ Progress
        {
            XbwReadProgressHandler^ get() { return m_progress; }
            void set(XbwReadProgressHandler^ value) { m_progress = value; }
        }

        virtual property XbwReadCompletedHandler^ Completed
        {
            XbwReadCompletedHandler^ get() { return m_completed; }
            void set(XbwReadCompletedHandler^ value)
            {
                m_completed = value;
                if (value != nullptr)
                {
                    value->Invoke(this, AsyncStatus::Error);
                }
            }
        }

        virtual IBuffer^ GetResults()
        {
            throw Exception::CreateException(m_error);
        }

    private:
        HRESULT m_error;
        XbwReadProgressHandler^ m_progress;
        XbwReadCompletedHandler^ m_completed;
    };

    // Input stream whose every read fails with the given error.
    ref class XbwFailingInputStream sealed : public IInputStream
    {
    internal:
        XbwFailingInputStream(HRESULT readError, const std::shared_ptr<XbwStreamCallLog>& log)
            : m_readError(readError)
            , m_log(log)
        {
        }

    public:
        virtual ~XbwFailingInputStream()
        {
        }

        virtual XbwReadOperation^ ReadAsync(IBuffer^ buffer, unsigned int count, InputStreamOptions options)
        {
            ++m_log->reads;
            return ref new XbwFailedReadOperation(m_readError);
        }

    private:
        HRESULT m_readError;
        std::shared_ptr<XbwStreamCallLog> m_log;
    };

    // Random access stream that reports a fixed size and hands out the given input stream (which may be
    // null, meaning the stream has no input). It never provides an output stream and does not support
    // direct reads or writes.
    ref class XbwRandomAccessStreamDouble sealed : public IRandomAccessStream
    {
    internal:
        XbwRandomAccessStreamDouble(IInputStream^ inputStream, unsigned long long size, const std::shared_ptr<XbwStreamCallLog>& log)
            : m_inputStream(inputStream)
            , m_size(size)
            , m_log(log)
        {
        }

    public:
        virtual ~XbwRandomAccessStreamDouble()
        {
        }

        virtual property bool CanRead
        {
            bool get() { return true; }
        }

        virtual property bool CanWrite
        {
            bool get() { return true; }
        }

        virtual property unsigned long long Position
        {
            unsigned long long get() { return 0; }
        }

        virtual property unsigned long long Size
        {
            unsigned long long get()
            {
                ++m_log->sizeReads;
                return m_size;
            }
            void set(unsigned long long value)
            {
                ++m_log->sizeWrites;
                m_size = value;
            }
        }

        virtual IInputStream^ GetInputStreamAt(unsigned long long position)
        {
            ++m_log->inputStreamRequests;
            return m_inputStream;
        }

        virtual IOutputStream^ GetOutputStreamAt(unsigned long long position)
        {
            ++m_log->outputStreamRequests;
            return nullptr;
        }

        virtual void Seek(unsigned long long position)
        {
        }

        virtual IRandomAccessStream^ CloneStream()
        {
            throw ref new NotImplementedException();
        }

        virtual XbwReadOperation^ ReadAsync(IBuffer^ buffer, unsigned int count, InputStreamOptions options)
        {
            throw ref new NotImplementedException();
        }

        virtual ::Windows::Foundation::IAsyncOperationWithProgress<unsigned int, unsigned int>^ WriteAsync(IBuffer^ buffer)
        {
            throw ref new NotImplementedException();
        }

        virtual ::Windows::Foundation::IAsyncOperation<bool>^ FlushAsync()
        {
            throw ref new NotImplementedException();
        }

    private:
        IInputStream^ m_inputStream;
        unsigned long long m_size;
        std::shared_ptr<XbwStreamCallLog> m_log;
    };

    namespace
    {
        const unsigned long long c_reportedStreamSize = 16;

        struct WriteOutcome
        {
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
            XamlBinaryWriterErrorInformation info;
        };

        // Must be called on the UI thread, which already has a XAML core.
        WriteOutcome InvokeWrite(
            IVector<IRandomAccessStream^>^ inputs,
            IVector<IRandomAccessStream^>^ outputs,
            IXamlMetadataProvider^ provider)
        {
            WriteOutcome outcome;
            // Sentinels, so a returned all-zero error information is distinguishable from an untouched one.
            outcome.info.InputStreamIndex = UINT_MAX;
            outcome.info.LineNumber = UINT_MAX;
            outcome.info.LinePosition = UINT_MAX;

            try
            {
                outcome.info = XamlBinaryWriter::Write(inputs, outputs, provider);
            }
            catch (Exception^ e)
            {
                outcome.threw = true;
                outcome.hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    outcome.message = e->Message->Data();
                }
            }

            return outcome;
        }

        void LogFailure(const wchar_t* caseName, const WriteOutcome& outcome)
        {
            LOG_OUTPUT(L"%s: hr=0x%08X, message: %s", caseName, static_cast<unsigned int>(outcome.hr), outcome.message.c_str());
        }

        void VerifySucceededWithNoError(const wchar_t* caseName, const WriteOutcome& outcome)
        {
            LOG_OUTPUT(L"%s: Write must succeed and report no error.", caseName);
            if (outcome.threw)
            {
                LogFailure(caseName, outcome);
            }
            VERIFY_IS_FALSE(outcome.threw);
            VERIFY_ARE_EQUAL(0u, outcome.info.InputStreamIndex);
            VERIFY_ARE_EQUAL(0u, outcome.info.LineNumber);
            VERIFY_ARE_EQUAL(0u, outcome.info.LinePosition);
        }

        void VerifyOutputUntouched(const XbwStreamCallLog& outputLog)
        {
            VERIFY_ARE_EQUAL(0, outputLog.outputStreamRequests, L"No output stream may be requested.");
            VERIFY_ARE_EQUAL(0, outputLog.sizeWrites, L"The output size must not be changed.");
        }

        IVector<IRandomAccessStream^>^ MakeStreams(std::initializer_list<IRandomAccessStream^> streams)
        {
            auto vector = ref new Vector<IRandomAccessStream^>();
            for (auto stream : streams)
            {
                vector->Append(stream);
            }
            return vector;
        }

        const wchar_t c_page[] = L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Hello'/></Grid>";

        // Waits for the stream, so it must not be called on the UI thread.
        IRandomAccessStream^ MakeTextStream(const std::wstring& text)
        {
            auto stream = ref new InMemoryRandomAccessStream();
            auto writer = ref new DataWriter(stream);
            writer->WriteString(ref new String(text.c_str()));
            concurrency::create_task(writer->StoreAsync()).wait();
            writer->DetachStream();
            return stream;
        }

        // Checks the start of the binary form ("XBF" and a zero, the sizes of the two parts that follow, the version of the
        // format) and returns all of it. Waits for the stream, so it must not be called on the UI thread.
        std::vector<unsigned char> VerifyBinaryXaml(IRandomAccessStream^ stream)
        {
            VERIFY_IS_GREATER_THAN(stream->Size, 20ull);
            auto reader = ref new DataReader(stream->GetInputStreamAt(0));
            concurrency::create_task(reader->LoadAsync(static_cast<unsigned int>(stream->Size))).wait();
            auto bytes = ref new Array<unsigned char>(reader->UnconsumedBufferLength);
            reader->ReadBytes(bytes);

            const auto header = reinterpret_cast<const unsigned int*>(bytes->Data);
            VERIFY_ARE_EQUAL(0x00464258u, header[0]);
            VERIFY_ARE_EQUAL(stream->Size, 12ull + header[1] + header[2]);
            VERIFY_ARE_EQUAL(2u, header[3]);
            return std::vector<unsigned char>(bytes->begin(), bytes->end());
        }

        typedef void (WINAPI *PfnOverrideXamlMetadataProvider)(_In_opt_ IXamlMetadataProvider^);

        // Write installs the given provider as the process-wide metadata provider override for the duration of
        // the call and clears the override when it finishes. That also removes the controls metadata provider the
        // test infrastructure installs in InitializeXaml, so reinstall it after every Write. Never throws; it runs
        // from a scope guard.
        void RestoreTestMetadataProvider()
        {
            try
            {
                HMODULE xamlModule = GetModuleHandleW(L"Microsoft.UI.Xaml.dll");
                if (xamlModule == nullptr)
                {
                    WEX::Logging::Log::Error(L"Microsoft.UI.Xaml.dll is not loaded; cannot restore the metadata provider.");
                    return;
                }

                auto pfnOverride = reinterpret_cast<PfnOverrideXamlMetadataProvider>(GetProcAddress(xamlModule, "OverrideXamlMetadataProvider"));
                if (pfnOverride == nullptr)
                {
                    WEX::Logging::Log::Error(L"OverrideXamlMetadataProvider is not exported; cannot restore the metadata provider.");
                    return;
                }

                pfnOverride(ref new ::Microsoft::UI::Xaml::XamlTypeInfo::XamlControlsXamlMetaDataProvider());
            }
            catch (Exception^ e)
            {
                std::wstring message(L"Restoring the controls metadata provider failed: ");
                if (e->Message != nullptr)
                {
                    message += e->Message->Data();
                }
                WEX::Logging::Log::Error(message.c_str());
            }
        }
    }

    bool XamlBinaryWriterIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlBinaryWriterIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlBinaryWriterIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlBinaryWriterIntegrationTests::VerifyWriteValidatesArgumentsAndStreamCounts()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // Write runs on the UI thread, which already has a XAML core: on a thread without one, Write creates and
        // tears down a temporary core, which resets process-wide metadata shared with the running test host.
        RunOnUIThread([&]()
        {
            auto restoreProvider = wil::scope_exit([]() { RestoreTestMetadataProvider(); });
            auto provider = ref new XbwEmptyMetadataProvider();

            struct NullArgumentCase
            {
                const wchar_t* name;
                bool nullInputs;
                bool nullOutputs;
                bool nullProvider;
            };

            const NullArgumentCase nullCases[] =
            {
                { L"null inputStreams", true, false, false },
                { L"null outputStreams", false, true, false },
                { L"null xamlMetadataProvider", false, false, true },
            };

            for (const auto& nullCase : nullCases)
            {
                LOG_OUTPUT(L"%s must be rejected as an invalid argument.", nullCase.name);
                IVector<IRandomAccessStream^>^ inputs = nullptr;
                IVector<IRandomAccessStream^>^ outputs = nullptr;
                IXamlMetadataProvider^ caseProvider = nullptr;
                if (!nullCase.nullInputs)
                {
                    inputs = MakeStreams({});
                }
                if (!nullCase.nullOutputs)
                {
                    outputs = MakeStreams({});
                }
                if (!nullCase.nullProvider)
                {
                    caseProvider = provider;
                }

                auto outcome = InvokeWrite(inputs, outputs, caseProvider);
                LogFailure(nullCase.name, outcome);
                VERIFY_IS_TRUE(outcome.threw);
                VERIFY_ARE_EQUAL(E_INVALIDARG, outcome.hr);
            }

            VerifySucceededWithNoError(L"no streams", InvokeWrite(MakeStreams({}), MakeStreams({}), provider));

            {
                // Write uses the supplied provider only for the duration of the call: once it returns, resolving a
                // type that no installed provider knows must not consult it.
                const int lookupsAfterWrite = provider->GetLookupCount();
                bool threw = false;
                try
                {
                    XamlReader::Load(L"<local:Unit23UnknownType xmlns:local='using:Unit23.Bogus.Types' />");
                }
                catch (Exception^)
                {
                    threw = true;
                }
                LOG_OUTPUT(L"Provider lookups after Write: %d, after a later unknown-type load: %d", lookupsAfterWrite, provider->GetLookupCount());
                VERIFY_IS_TRUE(threw, L"Precondition: the unknown type cannot be resolved.");
                VERIFY_ARE_EQUAL(lookupsAfterWrite, provider->GetLookupCount(), L"The provider passed to Write must not be consulted after Write returns.");
            }

            {
                LOG_OUTPUT(L"One input stream with no output stream: the counts differ, so Write fails before reading the input.");
                auto inputLog = std::make_shared<XbwStreamCallLog>();
                auto input = ref new XbwRandomAccessStreamDouble(nullptr, c_reportedStreamSize, inputLog);
                auto outcome = InvokeWrite(MakeStreams({ input }), MakeStreams({}), provider);
                LogFailure(L"1 input / 0 outputs", outcome);
                VERIFY_IS_TRUE(outcome.threw);
                VERIFY_IS_TRUE(FAILED(outcome.hr));
                VERIFY_ARE_EQUAL(0, inputLog->inputStreamRequests, L"The input stream must not be read.");
            }

            {
                LOG_OUTPUT(L"No input stream with one output stream: the counts differ, so Write fails without touching the output.");
                auto outputLog = std::make_shared<XbwStreamCallLog>();
                auto output = ref new XbwRandomAccessStreamDouble(nullptr, 0, outputLog);
                auto outcome = InvokeWrite(MakeStreams({}), MakeStreams({ output }), provider);
                LogFailure(L"0 inputs / 1 output", outcome);
                VERIFY_IS_TRUE(outcome.threw);
                VERIFY_IS_TRUE(FAILED(outcome.hr));
                VerifyOutputUntouched(*outputLog);
            }

            {
                LOG_OUTPUT(L"A null input stream entry is rejected and the paired output stream is not touched.");
                auto outputLog = std::make_shared<XbwStreamCallLog>();
                auto output = ref new XbwRandomAccessStreamDouble(nullptr, 0, outputLog);
                auto outcome = InvokeWrite(MakeStreams({ nullptr }), MakeStreams({ output }), provider);
                LogFailure(L"null input entry", outcome);
                VERIFY_IS_TRUE(outcome.threw);
                VERIFY_IS_TRUE(FAILED(outcome.hr));
                VerifyOutputUntouched(*outputLog);
            }
        });
    }

    void XamlBinaryWriterIntegrationTests::VerifyWriteSkipsStreamsWithoutInputAndPropagatesReadFailures()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // A distinctive error, so the failure Write reports can only have come from the stream's read.
        const HRESULT readError = HRESULT_FROM_WIN32(ERROR_READ_FAULT);

        RunOnUIThread([&]()
        {
            auto restoreProvider = wil::scope_exit([]() { RestoreTestMetadataProvider(); });
            auto provider = ref new XbwEmptyMetadataProvider();

            {
                LOG_OUTPUT(L"Two input streams that provide no input stream are skipped: Write succeeds and never writes the outputs.");
                auto firstInputLog = std::make_shared<XbwStreamCallLog>();
                auto secondInputLog = std::make_shared<XbwStreamCallLog>();
                auto firstOutputLog = std::make_shared<XbwStreamCallLog>();
                auto secondOutputLog = std::make_shared<XbwStreamCallLog>();
                auto outcome = InvokeWrite(
                    MakeStreams({
                        ref new XbwRandomAccessStreamDouble(nullptr, c_reportedStreamSize, firstInputLog),
                        ref new XbwRandomAccessStreamDouble(nullptr, c_reportedStreamSize, secondInputLog) }),
                    MakeStreams({
                        ref new XbwRandomAccessStreamDouble(nullptr, 0, firstOutputLog),
                        ref new XbwRandomAccessStreamDouble(nullptr, 0, secondOutputLog) }),
                    provider);

                VerifySucceededWithNoError(L"inputs without input stream", outcome);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(firstInputLog->inputStreamRequests, 1, L"The first input must be asked for its input stream.");
                VERIFY_IS_GREATER_THAN_OR_EQUAL(secondInputLog->inputStreamRequests, 1, L"Skipping the first input must not stop processing of the second.");
                VerifyOutputUntouched(*firstOutputLog);
                VerifyOutputUntouched(*secondOutputLog);
            }

            {
                LOG_OUTPUT(L"An input stream whose read fails makes Write fail with that error; the output is not touched.");
                auto inputLog = std::make_shared<XbwStreamCallLog>();
                auto readLog = std::make_shared<XbwStreamCallLog>();
                auto outputLog = std::make_shared<XbwStreamCallLog>();
                auto failingInput = ref new XbwFailingInputStream(readError, readLog);
                auto outcome = InvokeWrite(
                    MakeStreams({ ref new XbwRandomAccessStreamDouble(failingInput, c_reportedStreamSize, inputLog) }),
                    MakeStreams({ ref new XbwRandomAccessStreamDouble(nullptr, 0, outputLog) }),
                    provider);

                LogFailure(L"failing read", outcome);
                VERIFY_IS_TRUE(outcome.threw);
                VERIFY_ARE_EQUAL(readError, outcome.hr);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(inputLog->inputStreamRequests, 1);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(readLog->reads, 1, L"The failure must come from reading the input stream.");
                VerifyOutputUntouched(*outputLog);
            }
        });
    }

    void XamlBinaryWriterIntegrationTests::VerifyWriteGivesBinaryXaml()
    {
        TestCleanupWrapper cleanup;

        // A dictionary, a style, a template and visual states each have an encoding of their own.
        const wchar_t pageWithResources[] =
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <Grid.Resources>"
            L"    <SolidColorBrush x:Key='Fill' Color='Red'/>"
            L"    <Style x:Key='Big' TargetType='Button'>"
            L"      <Setter Property='Template'>"
            L"        <Setter.Value>"
            L"          <ControlTemplate TargetType='Button'>"
            L"            <Border x:Name='Root' Background='{StaticResource Fill}'>"
            L"              <VisualStateManager.VisualStateGroups>"
            L"                <VisualStateGroup x:Name='CommonStates'>"
            L"                  <VisualState x:Name='Normal'/>"
            L"                  <VisualState x:Name='Disabled'>"
            L"                    <VisualState.Setters><Setter Target='Root.Opacity' Value='0.5'/></VisualState.Setters>"
            L"                  </VisualState>"
            L"                </VisualStateGroup>"
            L"              </VisualStateManager.VisualStateGroups>"
            L"              <ContentPresenter Content='{TemplateBinding Content}'/>"
            L"            </Border>"
            L"          </ControlTemplate>"
            L"        </Setter.Value>"
            L"      </Setter>"
            L"    </Style>"
            L"  </Grid.Resources>"
            L"  <Button x:Name='First' Style='{StaticResource Big}' Content='{Binding Name}'/>"
            L"</Grid>";

        auto firstInput = MakeTextStream(c_page);
        auto secondInput = MakeTextStream(pageWithResources);
        auto firstOutput = ref new InMemoryRandomAccessStream();
        auto secondOutput = ref new InMemoryRandomAccessStream();

        RunOnUIThread([&]()
        {
            auto restoreProvider = wil::scope_exit([]() { RestoreTestMetadataProvider(); });
            VerifySucceededWithNoError(L"two pages",
                InvokeWrite(MakeStreams({ firstInput, secondInput }), MakeStreams({ firstOutput, secondOutput }), ref new XbwEmptyMetadataProvider()));
        });

        const auto first = VerifyBinaryXaml(firstOutput);
        const std::wstring text = L"Hello";
        const auto textBytes = reinterpret_cast<const unsigned char*>(text.data());
        VERIFY_IS_TRUE(std::search(first.begin(), first.end(), textBytes, textBytes + text.size() * sizeof(wchar_t)) != first.end());
        VERIFY_IS_GREATER_THAN(VerifyBinaryXaml(secondOutput).size(), first.size());
    }

    void XamlBinaryWriterIntegrationTests::VerifyWriteReportsWhereXamlIsWrong()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        struct WrongXaml
        {
            std::wstring text;
            unsigned int line;
            unsigned int position;
        };

        auto inGrid = [](const wchar_t* secondLine)
        {
            return std::wstring(L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>\n  ") + secondLine + L"\n</Grid>";
        };
        const WrongXaml cases[] =
        {
            { inGrid(L"<Nowhere/>"), 2, 4 },
            { inGrid(L"<local:Nowhere xmlns:local='using:Nowhere'/>"), 2, 18 },
            { inGrid(L"<TextBlock Txt='Hello'/>"), 2, 14 },
            { inGrid(L"<TextBlock Text='{Foo}'/>"), 2, 14 },
            { inGrid(L"<TextBlock Text='Hello'><TextBlock.Text>Hello</TextBlock.Text></TextBlock>"), 2, 28 },
            { inGrid(L"<TextBlock>"), 3, 3 },
            { L"Hello", 1, 1 },
            { L"", 1, 1 },
        };

        for (const auto& wrong : cases)
        {
            LOG_OUTPUT(L"A right page and then this one: %s", wrong.text.c_str());
            auto rightInput = MakeTextStream(c_page);
            auto wrongInput = MakeTextStream(wrong.text);
            auto rightOutput = ref new InMemoryRandomAccessStream();
            auto wrongOutput = ref new InMemoryRandomAccessStream();
            WriteOutcome outcome;

            RunOnUIThread([&]()
            {
                auto restoreProvider = wil::scope_exit([]() { RestoreTestMetadataProvider(); });
                outcome = InvokeWrite(MakeStreams({ rightInput, wrongInput }), MakeStreams({ rightOutput, wrongOutput }), ref new XbwEmptyMetadataProvider());
            });

            VERIFY_IS_FALSE(outcome.threw);
            VERIFY_ARE_EQUAL(1u, outcome.info.InputStreamIndex);
            VERIFY_ARE_EQUAL(wrong.line, outcome.info.LineNumber);
            VERIFY_ARE_EQUAL(wrong.position, outcome.info.LinePosition);
            VerifyBinaryXaml(rightOutput);
            VERIFY_ARE_EQUAL(0ull, wrongOutput->Size);
        }
    }

    void XamlBinaryWriterIntegrationTests::VerifyAppTypesStayUsableAfterWrite()
    {
        TestCleanupWrapper cleanup;

        const wchar_t xaml[] = L"<local:AwesomeParserButton xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
            L" xmlns:local='using:Tests.Native.External.Framework.Parser.Control' Content='Hello'/>";
        auto input = MakeTextStream(xaml);
        auto output = ref new InMemoryRandomAccessStream();

        RunOnUIThread([&]()
        {
            auto restoreProvider = wil::scope_exit([]() { RestoreTestMetadataProvider(); });
            // Write is the first one that looks for this type, and the framework keeps what it found.
            VerifySucceededWithNoError(L"app type", InvokeWrite(MakeStreams({ input }), MakeStreams({ output }), ref new MetadataProvider()));

            auto button = dynamic_cast<::Tests::Native::External::Framework::Parser::Control::AwesomeParserButton^>(XamlReader::Load(ref new String(xaml)));
            VERIFY_IS_NOT_NULL(button);
            VERIFY_ARE_EQUAL(StringReference(L"Hello"), safe_cast<String^>(button->Content));
        });

        VerifyBinaryXaml(output);
    }

} } } } } }
