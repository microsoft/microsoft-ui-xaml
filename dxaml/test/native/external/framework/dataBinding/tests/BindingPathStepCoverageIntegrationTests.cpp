// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "BindingPathStepCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <CustomPropertySupport.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>
#include <wil/resource.h>
#include <wrl.h>
#include <windows.foundation.h>
#include <memory>
#include <string>
#include <vector>

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

using InteropTypeName = ::Windows::UI::Xaml::Interop::TypeName;
using InteropTypeKind = ::Windows::UI::Xaml::Interop::TypeKind;
using ::Windows::Foundation::Collections::PropertySet;

namespace
{
    namespace abiwf = ::ABI::Windows::Foundation;

#define PSC_NOTIMPL(name, type) \
    IFACEMETHODIMP Get##name(type*) override { return E_NOTIMPL; } \
    IFACEMETHODIMP Get##name##Array(UINT32*, type**) override { return E_NOTIMPL; }

    // IPropertyValue of type Empty, which binding treats like a null value.
    class EmptyPropertyValue final : public ::Microsoft::WRL::RuntimeClass<abiwf::IPropertyValue>
    {
        InspectableClass(L"BindingPathStepCoverage.EmptyPropertyValue", BaseTrust);
    public:
        IFACEMETHODIMP get_Type(abiwf::PropertyType* value) override { *value = abiwf::PropertyType_Empty; return S_OK; }
        IFACEMETHODIMP get_IsNumericScalar(boolean* value) override { *value = false; return S_OK; }
        PSC_NOTIMPL(UInt8, BYTE)
        PSC_NOTIMPL(Int16, INT16)
        PSC_NOTIMPL(UInt16, UINT16)
        PSC_NOTIMPL(Int32, INT32)
        PSC_NOTIMPL(UInt32, UINT32)
        PSC_NOTIMPL(Int64, INT64)
        PSC_NOTIMPL(UInt64, UINT64)
        PSC_NOTIMPL(Single, FLOAT)
        PSC_NOTIMPL(Double, DOUBLE)
        PSC_NOTIMPL(Char16, WCHAR)
        PSC_NOTIMPL(Boolean, boolean)
        PSC_NOTIMPL(String, HSTRING)
        PSC_NOTIMPL(Guid, GUID)
        PSC_NOTIMPL(DateTime, abiwf::DateTime)
        PSC_NOTIMPL(TimeSpan, abiwf::TimeSpan)
        PSC_NOTIMPL(Point, abiwf::Point)
        PSC_NOTIMPL(Size, abiwf::Size)
        PSC_NOTIMPL(Rect, abiwf::Rect)
        IFACEMETHODIMP GetInspectableArray(UINT32*, ::IInspectable***) override { return E_NOTIMPL; }
    };

#undef PSC_NOTIMPL

    Object^ MakeEmptyPropertyValue()
    {
        auto value = ::Microsoft::WRL::Make<EmptyPropertyValue>();
        ::IInspectable* inspectable = static_cast<abiwf::IPropertyValue*>(value.Get());
        return reinterpret_cast<Object^>(inspectable);
    }

    InteropTypeName MakeTypeName(String^ name)
    {
        InteropTypeName typeName;
        typeName.Name = name;
        typeName.Kind = InteropTypeKind::Primitive;
        return typeName;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace DataBinding {

// Custom property provider with a string property "Foo", an object property "Inner" and a string indexer,
// whose getters throw while ThrowOnGet is set.
ref class PathStepCoverageSource sealed : public ICustomPropertyProvider, public INotifyPropertyChanged
{
public:
    PathStepCoverageSource()
    {
        m_items = ref new Platform::Collections::Map<String^, Object^>();
    }

    property bool ThrowOnGet;
    property String^ Foo;
    property Object^ Inner;

    void SetItem(String^ key, Object^ value) { m_items->Insert(key, value); }
    void Raise(String^ name) { PropertyChanged(this, ref new PropertyChangedEventArgs(name)); }

    virtual ICustomProperty^ GetCustomProperty(String^ name)
    {
        Common::PropertySetValue^ noSetter = nullptr;
        if (String::CompareOrdinal(name, L"Foo") == 0)
        {
            return ref new Common::CustomProperty(ref new Common::PropertyInfo(name, MakeTypeName(L"String"),
                ref new Common::PropertyGetValue([](Object^ target) -> Object^ { return safe_cast<PathStepCoverageSource^>(target)->ReadFoo(); }),
                noSetter));
        }
        if (String::CompareOrdinal(name, L"Inner") == 0)
        {
            return ref new Common::CustomProperty(ref new Common::PropertyInfo(name, MakeTypeName(L"Object"),
                ref new Common::PropertyGetValue([](Object^ target) -> Object^ { return safe_cast<PathStepCoverageSource^>(target)->Inner; }),
                noSetter));
        }
        return nullptr;
    }

    virtual ICustomProperty^ GetIndexedProperty(String^ name, InteropTypeName /* type */)
    {
        Common::PropertySetIndexedValue^ noSetter = nullptr;
        if (String::CompareOrdinal(name, L"Item") != 0)
        {
            return nullptr;
        }
        return ref new Common::CustomProperty(ref new Common::PropertyInfo(name, MakeTypeName(L"String"),
            ref new Common::PropertyGetIndexedValue([](Object^ target, Object^ index) -> Object^ { return safe_cast<PathStepCoverageSource^>(target)->ReadItem(index); }),
            noSetter));
    }

    virtual String^ GetStringRepresentation() { return L"PathStepCoverageSource"; }

    virtual property InteropTypeName Type
    {
        InteropTypeName get() { return MakeTypeName(L"PathStepCoverageSource"); }
    }

    virtual event PropertyChangedEventHandler^ PropertyChanged;

private:
    Object^ ReadFoo()
    {
        if (ThrowOnGet)
        {
            throw ref new Platform::FailureException(L"Foo getter failure");
        }
        return Foo;
    }

    Object^ ReadItem(Object^ index)
    {
        if (ThrowOnGet)
        {
            throw ref new Platform::FailureException(L"Indexer getter failure");
        }
        return m_items->Lookup(safe_cast<String^>(index));
    }

    Platform::Collections::Map<String^, Object^>^ m_items;
};

// Custom property provider without any property or indexer.
ref class PathStepNoIndexerSource sealed : public ICustomPropertyProvider
{
public:
    virtual ICustomProperty^ GetCustomProperty(String^) { return nullptr; }
    virtual ICustomProperty^ GetIndexedProperty(String^, InteropTypeName) { return nullptr; }
    virtual String^ GetStringRepresentation() { return L"PathStepNoIndexerSource"; }
    virtual property InteropTypeName Type
    {
        InteropTypeName get() { return MakeTypeName(L"PathStepNoIndexerSource"); }
    }
};

// String-keyed map that reports the key "k" but fails every Lookup.
ref class PathStepLookupFailingMap sealed : public ::Windows::Foundation::Collections::IMap<String^, Object^>
{
public:
    virtual Object^ Lookup(String^) { throw ref new Platform::FailureException(L"Lookup failure"); }
    virtual property unsigned int Size { unsigned int get() { return 1; } }
    virtual bool HasKey(String^ key) { return String::CompareOrdinal(key, L"k") == 0; }
    virtual ::Windows::Foundation::Collections::IMapView<String^, Object^>^ GetView() { throw ref new Platform::NotImplementedException(); }
    virtual bool Insert(String^, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void Remove(String^) { throw ref new Platform::NotImplementedException(); }
    virtual void Clear() { throw ref new Platform::NotImplementedException(); }
    virtual ::Windows::Foundation::Collections::IIterator<::Windows::Foundation::Collections::IKeyValuePair<String^, Object^>^>^ First()
    {
        throw ref new Platform::NotImplementedException();
    }
};

// Direct activation of InputValidationError passes a null inner pointer, which InputValidationErrorFactory::CreateInstanceImpl
// writes the new object through (as for InputValidationContext). A derived class is activated through the aggregated path.
ref class PathStepValidationError sealed : public InputValidationError
{
internal:
    PathStepValidationError(String^ message) : InputValidationError(message) {}
};

namespace
{
    Object^ BoxString(const wchar_t* value)
    {
        return ref new String(value);
    }

    Binding^ MakeBinding(const wchar_t* path, Object^ source, const wchar_t* fallback)
    {
        auto binding = ref new Binding();
        binding->Path = ref new PropertyPath(ref new String(path));
        if (source != nullptr)
        {
            binding->Source = source;
        }
        if (fallback != nullptr)
        {
            binding->FallbackValue = BoxString(fallback);
        }
        return binding;
    }

    TextBlock^ BindText(const wchar_t* path, Object^ source, const wchar_t* fallback)
    {
        auto textBlock = ref new TextBlock();
        textBlock->SetBinding(TextBlock::TextProperty, MakeBinding(path, source, fallback));
        return textBlock;
    }

    void VerifyText(TextBlock^ textBlock, const wchar_t* expected, const wchar_t* context)
    {
        VERIFY_ARE_EQUAL(ref new String(expected), textBlock->Text, context);
    }

    // Raises PropertyChanged; returns whether the notification surfaced a failure to the caller.
    bool RaiseCatchingFailure(PathStepCoverageSource^ source, const wchar_t* name)
    {
        try
        {
            source->Raise(ref new String(name));
            return false;
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"Change notification for '%s' surfaced 0x%08X", name, static_cast<unsigned int>(e->HResult));
            return true;
        }
    }

    // Records BindingFailed messages. Restores the tracing state on destruction (UI thread only).
    class BindingFailedRecorder
    {
    public:
        BindingFailedRecorder()
            : m_messages(std::make_shared<std::vector<std::wstring>>())
            , m_debugSettings(Application::Current->DebugSettings)
        {
            m_originalTracing = m_debugSettings->IsBindingTracingEnabled;
            auto messages = m_messages;
            m_token = m_debugSettings->BindingFailed += ref new BindingFailedEventHandler(
                [messages](Object^, BindingFailedEventArgs^ args)
                {
                    messages->push_back(args->Message ? args->Message->Data() : L"");
                });
        }

        ~BindingFailedRecorder()
        {
            try
            {
                m_debugSettings->BindingFailed -= m_token;
                m_debugSettings->IsBindingTracingEnabled = m_originalTracing;
                TestServices::Utilities->SetForceDebugSettingsTracingEvents(FALSE);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Failed to restore binding tracing: 0x%08X", static_cast<unsigned int>(e->HResult));
            }
        }

        BindingFailedRecorder(const BindingFailedRecorder&) = delete;
        BindingFailedRecorder& operator=(const BindingFailedRecorder&) = delete;

        void ForceTracing()
        {
            m_debugSettings->IsBindingTracingEnabled = true;
            TestServices::Utilities->SetForceDebugSettingsTracingEvents(TRUE);
        }

        unsigned int Count() const { return static_cast<unsigned int>(m_messages->size()); }

        bool HasMessageSince(unsigned int start, const wchar_t* part1, const wchar_t* part2) const
        {
            bool found = false;
            for (size_t i = start; i < m_messages->size(); ++i)
            {
                const auto& message = (*m_messages)[i];
                LOG_OUTPUT(L"BindingFailed: %s", message.c_str());
                found = found || (message.find(part1) != std::wstring::npos && message.find(part2) != std::wstring::npos);
            }
            return found;
        }

        // Highest number of occurrences of part within a single message recorded since start.
        unsigned int MaxOccurrencesSince(unsigned int start, const wchar_t* part) const
        {
            unsigned int best = 0;
            const size_t length = wcslen(part);
            for (size_t i = start; i < m_messages->size(); ++i)
            {
                const auto& message = (*m_messages)[i];
                unsigned int count = 0;
                for (size_t pos = message.find(part); pos != std::wstring::npos; pos = message.find(part, pos + length))
                {
                    ++count;
                }
                best = count > best ? count : best;
            }
            return best;
        }

    private:
        std::shared_ptr<std::vector<std::wstring>> m_messages;
        DebugSettings^ m_debugSettings;
        bool m_originalTracing = false;
        ::Windows::Foundation::EventRegistrationToken m_token{};
    };

    // Getter failures of a custom property step and a string indexer step, with tracing off and forced.
    void RunGetterFailureScenario()
    {
        RunOnUIThread([]()
        {
            BindingFailedRecorder recorder;

            auto propSource = ref new PathStepCoverageSource();
            propSource->Foo = L"ok";
            auto indexSource = ref new PathStepCoverageSource();
            indexSource->SetItem(L"k", BoxString(L"v"));

            auto propTarget = BindText(L"Foo", propSource, L"fbP");
            auto indexTarget = BindText(L"[k]", indexSource, L"fbI");
            VerifyText(propTarget, L"ok", L"Property step value");
            VerifyText(indexTarget, L"v", L"String indexer step value");

            // A string index on an object that is neither a map nor a property provider cannot connect.
            auto missingTarget = ref new TextBlock();
            missingTarget->Tag = ref new Border();
            auto missingBinding = MakeBinding(L"Tag[missing]", nullptr, L"fbM");
            auto self = ref new RelativeSource();
            self->Mode = RelativeSourceMode::Self;
            missingBinding->RelativeSource = self;
            missingTarget->SetBinding(TextBlock::TextProperty, missingBinding);
            VerifyText(missingTarget, L"fbM", L"Unresolvable index uses FallbackValue");

            propSource->ThrowOnGet = true;
            indexSource->ThrowOnGet = true;
            RaiseCatchingFailure(propSource, L"Foo");
            RaiseCatchingFailure(indexSource, L"Item[k]");
            VerifyText(propTarget, L"ok", L"Failed property getter keeps the last good value");
            VerifyText(indexTarget, L"v", L"Failed indexer getter keeps the last good value");
            if (!IsDebuggerPresent())
            {
                VERIFY_ARE_EQUAL(0u, recorder.Count(), L"No BindingFailed while tracing is not enabled");
            }

            recorder.ForceTracing();
            unsigned int start = recorder.Count();
            RaiseCatchingFailure(propSource, L"Foo");
            VERIFY_IS_TRUE(recorder.HasMessageSince(start, L"'Foo'", L"PathStepCoverageSource"), L"Property getter failure is reported");
            // The source type is reported both as the property owner and as the binding's data item.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(recorder.MaxOccurrencesSince(start, L"PathStepCoverageSource"), 2u,
                L"Property getter failure names the owning type in addition to the binding data item");

            start = recorder.Count();
            RaiseCatchingFailure(indexSource, L"Item[k]");
            VERIFY_IS_TRUE(recorder.HasMessageSince(start, L"[k]", L"PathStepCoverageSource"), L"Indexer getter failure is reported");
            // The index and the source type appear in the indexer failure itself and again in the binding path / data item.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(recorder.MaxOccurrencesSince(start, L"[k]"), 2u,
                L"Indexer getter failure names the failing index in addition to the binding path");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(recorder.MaxOccurrencesSince(start, L"PathStepCoverageSource"), 2u,
                L"Indexer getter failure names the owning type in addition to the binding data item");

            start = recorder.Count();
            auto missingTraced = ref new TextBlock();
            missingTraced->Tag = ref new Border();
            missingTraced->SetBinding(TextBlock::TextProperty, missingBinding);
            VerifyText(missingTraced, L"fbM", L"Unresolvable index uses FallbackValue with tracing");
            VERIFY_IS_TRUE(recorder.HasMessageSince(start, L"missing", L"Border"), L"Index connection failure is reported");

            VerifyText(propTarget, L"ok", L"Traced property getter failure keeps the last good value");
            VerifyText(indexTarget, L"v", L"Traced indexer getter failure keeps the last good value");

            propSource->ThrowOnGet = false;
            propSource->Foo = L"ok2";
            VERIFY_IS_FALSE(RaiseCatchingFailure(propSource, L"Foo"));
            VerifyText(propTarget, L"ok2", L"Property binding recovers");

            indexSource->ThrowOnGet = false;
            indexSource->SetItem(L"k", BoxString(L"v2"));
            VERIFY_IS_FALSE(RaiseCatchingFailure(indexSource, L"Item[k]"));
            VerifyText(indexTarget, L"v2", L"Indexer binding recovers");
        });
    }
}

bool BindingPathStepCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool BindingPathStepCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool BindingPathStepCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void BindingPathStepCoverageIntegrationTests::VerifyBindingGetterFailuresReportBindingFailed()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    RunGetterFailureScenario();
}

void BindingPathStepCoverageIntegrationTests::VerifyBindingPathStepNonInlineAndEmptyNameBranches()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    RunOnUIThread([]()
    {
        // Attached property path step bound to a DependencyObject source.
        auto rowSource = ref new Border();
        Grid::SetRow(rowSource, 2);
        auto rowTarget = ref new Border();
        rowTarget->SetBinding(Grid::RowProperty, MakeBinding(L"(Grid.Row)", rowSource, nullptr));
        VERIFY_ARE_EQUAL(2, Grid::GetRow(rowTarget));
        Grid::SetRow(rowSource, 3);
        VERIFY_ARE_EQUAL(3, Grid::GetRow(rowTarget));
        Grid::SetRow(rowSource, 0);
        VERIFY_ARE_EQUAL(0, Grid::GetRow(rowTarget));

        Object^ empty = MakeEmptyPropertyValue();
        VERIFY_IS_NOT_NULL(empty);
        if (empty == nullptr)
        {
            return;
        }

        // The intermediate value becomes an empty IPropertyValue after the next step was connected.
        auto first = ref new PropertySet();
        first->Insert(L"Foo", BoxString(L"x"));
        auto source = ref new PathStepCoverageSource();
        source->Inner = first;
        auto target = BindText(L"Inner.Foo", source, L"fb");
        VerifyText(target, L"x", L"Value through intermediate map");

        source->Inner = empty;
        VERIFY_IS_FALSE(RaiseCatchingFailure(source, L"Inner"));
        VerifyText(target, L"fb", L"Empty intermediate value uses FallbackValue");

        auto second = ref new PropertySet();
        second->Insert(L"Foo", BoxString(L"y"));
        source->Inner = second;
        VERIFY_IS_FALSE(RaiseCatchingFailure(source, L"Inner"));
        VerifyText(target, L"y", L"Binding reconnects after the empty value");

        // The intermediate value is already empty on the first connect.
        auto emptySource = ref new PathStepCoverageSource();
        emptySource->Inner = empty;
        auto emptyTarget = BindText(L"Inner.Foo", emptySource, L"fb");
        VerifyText(emptyTarget, L"fb", L"Empty intermediate value on first connect uses FallbackValue");

        // A string index that cannot connect in the middle of the path leaves nothing for the next step.
        auto unresolvedTarget = ref new TextBlock();
        unresolvedTarget->Tag = ref new Border();
        auto unresolvedBinding = MakeBinding(L"Tag[missing].Foo", nullptr, L"fbU");
        auto self = ref new RelativeSource();
        self->Mode = RelativeSourceMode::Self;
        unresolvedBinding->RelativeSource = self;
        unresolvedTarget->SetBinding(TextBlock::TextProperty, unresolvedBinding);
        VerifyText(unresolvedTarget, L"fbU", L"Unresolvable intermediate index uses FallbackValue");
        auto resolvedTag = ref new PropertySet();
        auto inner = ref new PathStepCoverageSource();
        inner->Foo = L"z";
        resolvedTag->Insert(L"missing", inner);
        unresolvedTarget->Tag = resolvedTag;
        VerifyText(unresolvedTarget, L"z", L"The path resolves once the indexed value exists");
    });
}

void BindingPathStepCoverageIntegrationTests::VerifyBindingToMapAndCollectionViewCurrentItem()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto map = ref new PropertySet();
        map->Insert(L"Foo", BoxString(L"bar"));
        auto mapTarget = BindText(L"Foo", map, L"fb");
        VerifyText(mapTarget, L"bar", L"Initial map value");
        map->Insert(L"Foo", BoxString(L"baz"));
        VerifyText(mapTarget, L"baz", L"Replaced map value");
        map->Remove(L"Foo");
        VerifyText(mapTarget, L"fb", L"Removed key uses FallbackValue");
        map->Insert(L"Foo", BoxString(L"qux"));
        VerifyText(mapTarget, L"qux", L"Re-added key");
        map->Insert(L"Other", BoxString(L"other"));
        VerifyText(mapTarget, L"qux", L"Other keys do not affect the binding");

        auto items = ref new Platform::Collections::Vector<Object^>();
        auto item0 = ref new PropertySet();
        item0->Insert(L"Name", BoxString(L"item0"));
        auto item1 = ref new PropertySet();
        item1->Insert(L"Name", BoxString(L"item1"));
        items->Append(item0);
        items->Append(item1);

        auto cvs = ref new CollectionViewSource();
        cvs->Source = items;
        auto view = cvs->View;
        VERIFY_IS_NOT_NULL(view);
        if (view == nullptr)
        {
            return;
        }
        VERIFY_ARE_EQUAL(0, view->CurrentPosition);

        auto cvTarget = BindText(L"Name", cvs, L"fb");
        VerifyText(cvTarget, L"item0", L"Current item of the view");

        VERIFY_IS_TRUE(view->MoveCurrentToPosition(1));
        VerifyText(cvTarget, L"item1", L"Last item is current");

        VERIFY_IS_FALSE(view->MoveCurrentToPosition(-1));
        VERIFY_ARE_EQUAL(-1, view->CurrentPosition);
        VERIFY_IS_TRUE(view->IsCurrentBeforeFirst);
        VERIFY_IS_NULL(view->CurrentItem);
        VerifyText(cvTarget, L"fb", L"No current item uses FallbackValue");

        VERIFY_IS_TRUE(view->MoveCurrentToPosition(0));
        VerifyText(cvTarget, L"item0", L"First item is current again");
        item0->Insert(L"Name", BoxString(L"item0b"));
        VerifyText(cvTarget, L"item0b", L"Change in the current item");

        auto emptyCvs = ref new CollectionViewSource();
        emptyCvs->Source = ref new Platform::Collections::Vector<Object^>();
        VERIFY_IS_NOT_NULL(emptyCvs->View);
        if (emptyCvs->View == nullptr)
        {
            return;
        }
        VERIFY_IS_NULL(emptyCvs->View->CurrentItem);
        auto emptyTarget = BindText(L"Name", emptyCvs, L"fb");
        VerifyText(emptyTarget, L"fb", L"Empty collection uses FallbackValue");
    });
}

void BindingPathStepCoverageIntegrationTests::VerifyIndexerBindingsWithoutIndexerAndWholeIndexerNotification()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    RunOnUIThread([]()
    {
        LOG_OUTPUT(L"String and integer indexes on a property provider that has no indexer cannot connect.");
        auto noIndexer = ref new PathStepNoIndexerSource();
        auto stringIndexTarget = BindText(L"[k]", noIndexer, L"fbS");
        auto intIndexTarget = BindText(L"[0]", noIndexer, L"fbI");
        VerifyText(stringIndexTarget, L"fbS", L"String index without an indexer uses FallbackValue");
        VerifyText(intIndexTarget, L"fbI", L"Integer index without an indexer uses FallbackValue");

        LOG_OUTPUT(L"Control: the same string index on a provider with an indexer resolves.");
        auto source = ref new PathStepCoverageSource();
        source->SetItem(L"k", BoxString(L"v"));
        auto target = BindText(L"[k]", source, L"fb");
        VerifyText(target, L"v", L"String indexer value");

        source->SetItem(L"k", BoxString(L"v2"));
        VERIFY_IS_FALSE(RaiseCatchingFailure(source, L"Item[x]"));
        VerifyText(target, L"v", L"A change notification for another index does not refresh the binding");
        VERIFY_IS_FALSE(RaiseCatchingFailure(source, L"Item"));
        VerifyText(target, L"v", L"A change notification without an index does not refresh the binding");

        VERIFY_IS_FALSE(RaiseCatchingFailure(source, L"Item[]"));
        VerifyText(target, L"v2", L"A change notification for all indexes refreshes the binding");

        source->SetItem(L"k", BoxString(L"v3"));
        VERIFY_IS_FALSE(RaiseCatchingFailure(source, L"Item[k]"));
        VerifyText(target, L"v3", L"A change notification for the bound index refreshes the binding");
    });
}

void BindingPathStepCoverageIntegrationTests::VerifyMapLookupFailureReportsBindingFailed()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    RunOnUIThread([]()
    {
        BindingFailedRecorder recorder;

        auto setDataContext = [](TextBlock^ target, Object^ dataContext)
        {
            try
            {
                target->DataContext = dataContext;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Setting DataContext surfaced 0x%08X", static_cast<unsigned int>(e->HResult));
            }
        };

        auto goodMap = ref new PropertySet();
        goodMap->Insert(L"k", BoxString(L"v"));
        auto target = BindText(L"[k]", nullptr, L"fb");
        setDataContext(target, goodMap);
        VerifyText(target, L"v", L"Value from a map");

        LOG_OUTPUT(L"A map that has the key but fails to look it up: no BindingFailed while tracing is off.");
        auto failingMap = ref new PathStepLookupFailingMap();
        setDataContext(target, failingMap);
        VerifyText(target, L"v", L"A failed lookup keeps the last good value");
        if (!IsDebuggerPresent())
        {
            VERIFY_ARE_EQUAL(0u, recorder.Count(), L"No BindingFailed while tracing is not enabled");
        }

        recorder.ForceTracing();
        setDataContext(target, goodMap);
        VerifyText(target, L"v", L"Binding recovers with a working map");
        unsigned int start = recorder.Count();
        setDataContext(target, failingMap);
        VerifyText(target, L"v", L"A traced failed lookup keeps the last good value");
        VERIFY_IS_TRUE(recorder.HasMessageSince(start, L"[k]", L"PathStepLookupFailingMap"), L"Lookup failure is reported");
        // The failing map is reported as the source of the failed index and again as the binding's data item.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(recorder.MaxOccurrencesSince(start, L"PathStepLookupFailingMap"), 2u,
            L"Lookup failure names the failing map in addition to the binding data item");

        auto newMap = ref new PropertySet();
        newMap->Insert(L"k", BoxString(L"v3"));
        setDataContext(target, newMap);
        VerifyText(target, L"v3", L"Binding recovers once a working map is the DataContext again");
    });
}

void BindingPathStepCoverageIntegrationTests::VerifyIntIndexerBindingTracksValidationErrors()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto textBox = ref new TextBox();
        auto errors = safe_cast<IInputValidationControl^>(textBox)->ValidationErrors;
        VERIFY_IS_NOT_NULL(errors);
        auto e0 = ref new PathStepValidationError(L"e0");
        auto e1 = ref new PathStepValidationError(L"e1");
        auto e2 = ref new PathStepValidationError(L"e2");
        errors->Append(e1);

        // The integer index binds the target's Tag to the error object at index 0, or to the FallbackValue when there is none.
        auto target = ref new Border();
        target->SetBinding(FrameworkElement::TagProperty, MakeBinding(L"[0]", errors, L"none"));
        auto verifyBoundError = [target](Object^ expectedError, const wchar_t* context)
        {
            LOG_OUTPUT(L"%s", context);
            VERIFY_IS_NOT_NULL(target->Tag);
            VERIFY_IS_NULL(dynamic_cast<String^>(target->Tag));
            ::Microsoft::WRL::ComPtr<IUnknown> expectedIdentity;
            ::Microsoft::WRL::ComPtr<IUnknown> actualIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(expectedError)->QueryInterface(IID_PPV_ARGS(&expectedIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(target->Tag)->QueryInterface(IID_PPV_ARGS(&actualIdentity)));
            VERIFY_ARE_EQUAL(expectedIdentity.Get(), actualIdentity.Get());
        };
        auto verifyFallback = [target](const wchar_t* context)
        {
            LOG_OUTPUT(L"%s", context);
            VERIFY_ARE_EQUAL(ref new String(L"none"), dynamic_cast<String^>(target->Tag));
        };

        verifyBoundError(e1, L"The binding resolves the first validation error.");
        errors->InsertAt(0, e0);
        verifyBoundError(e0, L"An error inserted before the first becomes the bound item.");
        errors->Append(ref new PathStepValidationError(L"e9"));
        verifyBoundError(e0, L"An error appended after the first does not change the bound item.");
        errors->RemoveAt(0);
        verifyBoundError(e1, L"Removing the first error moves the binding to the next one.");
        errors->Clear();
        verifyFallback(L"With no errors the binding uses its FallbackValue.");
        errors->Append(e2);
        verifyBoundError(e2, L"An appended error becomes the first error.");
        VERIFY_ARE_EQUAL(ref new String(L"e2"), safe_cast<InputValidationError^>(target->Tag)->ErrorMessage);

        LOG_OUTPUT(L"After the binding is cleared, later changes no longer reach the target.");
        target->ClearValue(FrameworkElement::TagProperty);
        VERIFY_IS_NULL(target->Tag);
        errors->InsertAt(0, e0);
        errors->Clear();
        errors->Append(e1);
        VERIFY_IS_NULL(target->Tag);
        VERIFY_ARE_EQUAL(1u, errors->Size);
        VERIFY_ARE_EQUAL(ref new String(L"e1"), errors->GetAt(0)->ErrorMessage);
    });
    TestServices::WindowHelper->WaitForIdle();
}
} } } } } }
