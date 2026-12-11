// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "IntIndexerPathStepCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include "BindingCoverageTestHelpers.h"
#include <TestCleanupWrapper.h>
#include <CustomPropertySupport.h>
#include <DisableErrorReportingScopeGuard.h>
#include <GuardedUIThreadHelpers.h>
#include <collection.h>
#include <wrl.h>
#include <windows.foundation.h>
#include <string>
#include <vector>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace BindingCoverage;

namespace bindable = ::Microsoft::UI::Xaml::Interop;
using InteropTypeName = ::Windows::UI::Xaml::Interop::TypeName;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace DataBinding {

namespace
{
    using Common::Guarded::RunOnUIThread;

    std::vector<Object^> StringItems(std::initializer_list<const wchar_t*> items)
    {
        std::vector<Object^> result;
        for (const wchar_t* item : items)
        {
            result.push_back(BoxString(item));
        }
        return result;
    }

    // The texts that bound text blocks showed, recorded on the UI thread and verified, in order, on the test thread.
    class TextObservations
    {
    public:
        // UI thread.
        void Expect(TextBlock^ block, const wchar_t* expected, const wchar_t* context)
        {
            m_observations.push_back({ context, expected, block->Text != nullptr ? block->Text->Data() : L"" });
        }

        // Test thread.
        void Verify() const
        {
            VERIFY_IS_TRUE(!m_observations.empty());
            for (const auto& observation : m_observations)
            {
                LOG_OUTPUT(L"%s: '%s'", observation.context.c_str(), observation.actual.c_str());
                VERIFY_ARE_EQUAL(observation.expected, observation.actual, observation.context.c_str());
            }
        }

    private:
        struct Observation
        {
            std::wstring context;
            std::wstring expected;
            std::wstring actual;
        };
        std::vector<Observation> m_observations;
    };
}

// Read-only IBindableVector without change notification.
ref class IntIndexerPlainBindableVector sealed : bindable::IBindableVector
{
internal:
    IntIndexerPlainBindableVector(std::vector<Object^> items) : m_items(std::move(items)) {}

    // Changes an item without any notification.
    void Replace(unsigned int index, Object^ value) { m_items[index] = value; }

public:
    virtual Object^ GetAt(unsigned int index)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        return m_items[index];
    }

    property unsigned int Size
    {
        virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
    }

    virtual bindable::IBindableVectorView^ GetView() { throw ref new Platform::NotImplementedException(); }
    virtual bool IndexOf(Object^, unsigned int*) { throw ref new Platform::NotImplementedException(); }
    virtual void SetAt(unsigned int, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void InsertAt(unsigned int, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
    virtual void Append(Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
    virtual void Clear() { throw ref new Platform::NotImplementedException(); }
    virtual bindable::IBindableIterator^ First() { throw ref new Platform::NotImplementedException(); }

private:
    std::vector<Object^> m_items;
};

// IBindableVector that raises INotifyCollectionChanged for every change, like a .NET ObservableCollection.
ref class IntIndexerObservableBindableVector sealed : bindable::IBindableVector, bindable::INotifyCollectionChanged
{
internal:
    IntIndexerObservableBindableVector(std::vector<Object^> items) : m_items(std::move(items)) {}

public:
    event bindable::NotifyCollectionChangedEventHandler^ CollectionChanged
    {
        virtual wf::EventRegistrationToken add(bindable::NotifyCollectionChangedEventHandler^ handler) { return m_collectionChanged += handler; }
        virtual void remove(wf::EventRegistrationToken token) { m_collectionChanged -= token; }
    }

    virtual Object^ GetAt(unsigned int index)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        return m_items[index];
    }

    property unsigned int Size
    {
        virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
    }

    virtual bindable::IBindableVectorView^ GetView() { throw ref new Platform::NotImplementedException(); }
    virtual bool IndexOf(Object^, unsigned int*) { throw ref new Platform::NotImplementedException(); }

    virtual void SetAt(unsigned int index, Object^ value)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        m_items[index] = value;
        Raise(bindable::NotifyCollectionChangedAction::Replace, static_cast<int>(index), static_cast<int>(index));
    }

    virtual void InsertAt(unsigned int index, Object^ value)
    {
        if (index > m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        m_items.insert(m_items.begin() + index, value);
        Raise(bindable::NotifyCollectionChangedAction::Add, static_cast<int>(index), -1);
    }

    virtual void RemoveAt(unsigned int index)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        m_items.erase(m_items.begin() + index);
        Raise(bindable::NotifyCollectionChangedAction::Remove, -1, static_cast<int>(index));
    }

    virtual void Append(Object^ value) { InsertAt(static_cast<unsigned int>(m_items.size()), value); }
    virtual void RemoveAtEnd() { RemoveAt(static_cast<unsigned int>(m_items.size() - 1)); }

    virtual void Clear()
    {
        m_items.clear();
        Raise(bindable::NotifyCollectionChangedAction::Reset, -1, -1);
    }

    virtual bindable::IBindableIterator^ First() { throw ref new Platform::NotImplementedException(); }

private:
    void Raise(bindable::NotifyCollectionChangedAction action, int newIndex, int oldIndex)
    {
        m_collectionChanged(this, ref new bindable::NotifyCollectionChangedEventArgs(action, nullptr, nullptr, newIndex, oldIndex));
    }

    std::vector<Object^> m_items;
    event bindable::NotifyCollectionChangedEventHandler^ m_collectionChanged;
};

// Read-only IVector<Object> that is neither an IBindableVector nor observable: the interfaces of the runtime class are
// IVector<Object> and IIterable<Object> only.
ref class IntIndexerPlainGenericVector sealed : wfc::IVector<Object^>
{
internal:
    IntIndexerPlainGenericVector(std::vector<Object^> items) : m_items(std::move(items)) {}

public:
    virtual Object^ GetAt(unsigned int index)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        return m_items[index];
    }

    property unsigned int Size
    {
        virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
    }

    virtual wfc::IVectorView<Object^>^ GetView() { throw ref new Platform::NotImplementedException(); }
    virtual bool IndexOf(Object^, unsigned int*) { throw ref new Platform::NotImplementedException(); }
    virtual void SetAt(unsigned int, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void InsertAt(unsigned int, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
    virtual void Append(Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
    virtual void Clear() { throw ref new Platform::NotImplementedException(); }
    virtual unsigned int GetMany(unsigned int, Platform::WriteOnlyArray<Object^>^) { throw ref new Platform::NotImplementedException(); }
    virtual void ReplaceAll(const Platform::Array<Object^>^) { throw ref new Platform::NotImplementedException(); }
    virtual wfc::IIterator<Object^>^ First() { throw ref new Platform::NotImplementedException(); }

private:
    std::vector<Object^> m_items;
};

// Read-only IBindableVectorView, which is neither an IVector nor an IVectorView<Object>.
ref class IntIndexerBindableVectorView sealed : bindable::IBindableVectorView
{
internal:
    IntIndexerBindableVectorView(std::vector<Object^> items) : m_items(std::move(items)) {}

public:
    virtual Object^ GetAt(unsigned int index)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        return m_items[index];
    }

    property unsigned int Size
    {
        virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
    }

    virtual bool IndexOf(Object^, unsigned int*) { throw ref new Platform::NotImplementedException(); }
    virtual bindable::IBindableIterator^ First() { throw ref new Platform::NotImplementedException(); }

private:
    std::vector<Object^> m_items;
};

namespace
{
    namespace abiwf = ::ABI::Windows::Foundation;
    namespace abidata = ::ABI::Microsoft::UI::Xaml::Data;

    // An ICollectionView whose runtime class is not an IVector, IVectorView or IBindableVector: it answers only for
    // ICollectionView. This deliberately breaks the interface's requirement of IObservableVector/IVector/IIterable, so that the
    // binding has to treat the object as a collection view and not as a vector. Its current item is whatever the test sets, and CurrentChanged is raised on request.
    class IntIndexerNonVectorCollectionView final : public ::Microsoft::WRL::RuntimeClass<abidata::ICollectionView>
    {
        InspectableClass(L"IntIndexerCoverage.NonVectorCollectionView", BaseTrust);
    public:
        void SetCurrentItem(::IInspectable* item) { m_currentItem = item; }

        void RaiseCurrentChanged()
        {
            ::IInspectable* sender = static_cast<abidata::ICollectionView*>(this);
            m_currentChanged.InvokeAll(sender, static_cast<::IInspectable*>(nullptr));
        }

        IFACEMETHODIMP get_CurrentItem(::IInspectable** value) override
        {
            return m_currentItem.CopyTo(value);
        }
        IFACEMETHODIMP get_CurrentPosition(INT32* value) override { *value = 0; return S_OK; }
        IFACEMETHODIMP get_IsCurrentAfterLast(boolean* value) override { *value = false; return S_OK; }
        IFACEMETHODIMP get_IsCurrentBeforeFirst(boolean* value) override { *value = false; return S_OK; }
        IFACEMETHODIMP get_CollectionGroups(abiwf::Collections::IObservableVector<::IInspectable*>** value) override { *value = nullptr; return S_OK; }
        IFACEMETHODIMP get_HasMoreItems(boolean* value) override { *value = false; return S_OK; }
        IFACEMETHODIMP add_CurrentChanged(abiwf::IEventHandler<::IInspectable*>* handler, EventRegistrationToken* token) override
        {
            return m_currentChanged.Add(handler, token);
        }
        IFACEMETHODIMP remove_CurrentChanged(EventRegistrationToken token) override { return m_currentChanged.Remove(token); }
        IFACEMETHODIMP add_CurrentChanging(abidata::ICurrentChangingEventHandler*, EventRegistrationToken* token) override { *token = {}; return S_OK; }
        IFACEMETHODIMP remove_CurrentChanging(EventRegistrationToken) override { return S_OK; }
        IFACEMETHODIMP MoveCurrentTo(::IInspectable*, boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP MoveCurrentToPosition(INT32, boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP MoveCurrentToFirst(boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP MoveCurrentToLast(boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP MoveCurrentToNext(boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP MoveCurrentToPrevious(boolean*) override { return E_NOTIMPL; }
        IFACEMETHODIMP LoadMoreItemsAsync(UINT32, abiwf::IAsyncOperation<abidata::LoadMoreItemsResult>**) override { return E_NOTIMPL; }

    private:
        ::Microsoft::WRL::ComPtr<::IInspectable> m_currentItem;
        ::Microsoft::WRL::EventSource<abiwf::IEventHandler<::IInspectable*>> m_currentChanged;
    };

    // The handle holds its own reference to the view.
    Object^ AsObject(const ::Microsoft::WRL::ComPtr<IntIndexerNonVectorCollectionView>& view)
    {
        ::IInspectable* inspectable = static_cast<abidata::ICollectionView*>(view.Get());
        return reinterpret_cast<Object^>(inspectable);
    }

    ::IInspectable* AsInspectable(Object^ object)
    {
        return reinterpret_cast<::IInspectable*>(object);
    }

    // Compares the identities of two runtime objects through IUnknown.
    bool SameIdentity(Object^ first, Object^ second)
    {
        ::Microsoft::WRL::ComPtr<::IUnknown> firstIdentity;
        ::Microsoft::WRL::ComPtr<::IUnknown> secondIdentity;
        if (first == nullptr || second == nullptr
            || FAILED(reinterpret_cast<::IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)))
            || FAILED(reinterpret_cast<::IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))))
        {
            return false;
        }
        return firstIdentity.Get() == secondIdentity.Get();
    }
}

// Value converter that keeps the last value it converted.
ref class IntIndexerRecordingConverter sealed : IValueConverter
{
public:
    property Object^ Seen;

    virtual Object^ Convert(Object^ value, InteropTypeName, Object^, String^)
    {
        Seen = value;
        return BoxString(L"converted");
    }

    virtual Object^ ConvertBack(Object^, InteropTypeName, Object^, String^)
    {
        throw ref new Platform::NotImplementedException();
    }
};

// Observable vector whose subscription to VectorChanged fails with E_FAIL. A binding source that rejects the subscription is
// expected to surface that failure to the caller of SetBinding (the binding cannot track the source).
ref class IntIndexerFailingObservableVector sealed : wfc::IObservableVector<Object^>
{
internal:
    IntIndexerFailingObservableVector(std::vector<Object^> items) : m_items(std::move(items)) {}

public:
    event wfc::VectorChangedEventHandler<Object^>^ VectorChanged
    {
        virtual wf::EventRegistrationToken add(wfc::VectorChangedEventHandler<Object^>^) { throw ref new Platform::FailureException(); }
        virtual void remove(wf::EventRegistrationToken) {}
    }

    virtual Object^ GetAt(unsigned int index)
    {
        if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
        return m_items[index];
    }

    property unsigned int Size
    {
        virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
    }

    virtual wfc::IVectorView<Object^>^ GetView() { throw ref new Platform::NotImplementedException(); }
    virtual bool IndexOf(Object^, unsigned int*) { throw ref new Platform::NotImplementedException(); }
    virtual void SetAt(unsigned int, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void InsertAt(unsigned int, Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void RemoveAt(unsigned int) { throw ref new Platform::NotImplementedException(); }
    virtual void Append(Object^) { throw ref new Platform::NotImplementedException(); }
    virtual void RemoveAtEnd() { throw ref new Platform::NotImplementedException(); }
    virtual void Clear() { throw ref new Platform::NotImplementedException(); }
    virtual unsigned int GetMany(unsigned int, Platform::WriteOnlyArray<Object^>^) { throw ref new Platform::NotImplementedException(); }
    virtual void ReplaceAll(const Platform::Array<Object^>^) { throw ref new Platform::NotImplementedException(); }
    virtual wfc::IIterator<Object^>^ First() { throw ref new Platform::NotImplementedException(); }

private:
    std::vector<Object^> m_items;
};

// Custom property provider whose Int32 indexer returns the item set for the index and throws while ThrowOnGet is set.
ref class IntIndexerCoverageProvider sealed : ICustomPropertyProvider, INotifyPropertyChanged
{
public:
    IntIndexerCoverageProvider()
    {
        m_items = ref new Platform::Collections::Map<int, Object^>();
    }

    property bool ThrowOnGet;

    void SetItem(int index, Object^ value) { m_items->Insert(index, value); }
    void Raise(String^ name) { PropertyChanged(this, ref new PropertyChangedEventArgs(name)); }

    virtual ICustomProperty^ GetCustomProperty(String^) { return nullptr; }

    virtual ICustomProperty^ GetIndexedProperty(String^ name, InteropTypeName type)
    {
        Common::PropertySetIndexedValue^ noSetter = nullptr;
        if (String::CompareOrdinal(name, L"Item") != 0 || String::CompareOrdinal(type.Name, L"Int32") != 0)
        {
            return nullptr;
        }
        return ref new Common::CustomProperty(ref new Common::PropertyInfo(name, MakeTypeName(L"String"),
            ref new Common::PropertyGetIndexedValue([](Object^ target, Object^ index) -> Object^ { return safe_cast<IntIndexerCoverageProvider^>(target)->ReadItem(safe_cast<int>(index)); }),
            noSetter));
    }

    virtual String^ GetStringRepresentation() { return L"IntIndexerCoverageProvider"; }

    virtual property InteropTypeName Type
    {
        InteropTypeName get() { return MakeTypeName(L"IntIndexerCoverageProvider"); }
    }

    virtual event PropertyChangedEventHandler^ PropertyChanged;

private:
    Object^ ReadItem(int index)
    {
        if (ThrowOnGet)
        {
            throw ref new Platform::FailureException(L"Int indexer getter failure");
        }
        return m_items->Lookup(index);
    }

    Platform::Collections::Map<int, Object^>^ m_items;
};

bool IntIndexerPathStepCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool IntIndexerPathStepCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool IntIndexerPathStepCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void IntIndexerPathStepCoverageIntegrationTests::VerifyIntegerIndexerBindsEveryVectorInterfaceOfTheSource()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    // The UI thread block changes the sources and records what the bound text blocks show; the test thread verifies it.
    TextObservations observed;
    RunOnUIThread([&]()
    {
        // IBindableVector with INotifyCollectionChanged: the binding follows the changes of the item at the index and of the items before it.
        auto observable = ref new IntIndexerObservableBindableVector(StringItems({ L"zero", L"one", L"two" }));
        auto first = BindText(L"[1]", observable, L"fb");
        auto beyond = BindText(L"[5]", observable, L"fb");
        auto negative = BindText(L"[-1]", observable, L"fb");
        observed.Expect(first, L"one", L"Observable vector: item at the index");
        observed.Expect(beyond, L"fb", L"Observable vector: an index beyond the end uses FallbackValue");
        observed.Expect(negative, L"fb", L"Observable vector: a negative index uses FallbackValue");

        observable->SetAt(1, BoxString(L"uno"));
        observed.Expect(first, L"uno", L"Observable vector: replaced item");
        observable->InsertAt(0, BoxString(L"new"));
        observed.Expect(first, L"zero", L"Observable vector: an insertion before the index shifts the item");
        observable->RemoveAt(0);
        observed.Expect(first, L"uno", L"Observable vector: a removal before the index shifts the item");

        observable->Append(BoxString(L"a"));
        observable->Append(BoxString(L"b"));
        observed.Expect(beyond, L"fb", L"Observable vector: still short of the index");
        observable->Append(BoxString(L"c"));
        observed.Expect(beyond, L"c", L"Observable vector: the appended item reaches the index");
        observed.Expect(first, L"uno", L"Observable vector: appending after the index leaves the item");
        observed.Expect(negative, L"fb", L"Observable vector: a negative index never finds an item");

        observable->Clear();
        observed.Expect(first, L"fb", L"Observable vector: reset to empty uses FallbackValue");
        observed.Expect(beyond, L"fb", L"Observable vector: reset to empty uses FallbackValue for the far index");
        observable->Append(BoxString(L"x"));
        observed.Expect(first, L"fb", L"Observable vector: one item is not enough");
        observable->Append(BoxString(L"y"));
        observed.Expect(first, L"y", L"Observable vector: the second item connects the binding");

        // Plain IBindableVector: read through the IVector layout, without change notification.
        auto plain = ref new IntIndexerPlainBindableVector(StringItems({ L"zero", L"one", L"two" }));
        auto plainFirst = BindText(L"[1]", plain, L"fb");
        observed.Expect(plainFirst, L"one", L"Plain vector: item at the index");
        observed.Expect(BindText(L"[5]", plain, L"fb"), L"fb", L"Plain vector: an index beyond the end uses FallbackValue");
        plain->Replace(1, BoxString(L"uno"));
        observed.Expect(plainFirst, L"one", L"Plain vector: a change is not observed");
        observed.Expect(BindText(L"[1]", plain, L"fb"), L"uno", L"Plain vector: a new binding reads the current item");

        // IVector<Object> only, not IBindableVector.
        auto genericVector = ref new IntIndexerPlainGenericVector(StringItems({ L"g0", L"g1", L"g2" }));
        observed.Expect(BindText(L"[1]", genericVector, L"fb"), L"g1", L"IVector: item at the index");
        observed.Expect(BindText(L"[2]", genericVector, L"fb"), L"g2", L"IVector: last item");
        observed.Expect(BindText(L"[3]", genericVector, L"fb"), L"fb", L"IVector: an index beyond the end uses FallbackValue");

        // IVectorView<Object>.
        auto vectorView = ref new Platform::Collections::VectorView<Object^>(StringItems({ L"a", L"b", L"c" }));
        observed.Expect(BindText(L"[2]", vectorView, L"fb"), L"c", L"IVectorView: item at the index");
        observed.Expect(BindText(L"[3]", vectorView, L"fb"), L"fb", L"IVectorView: an index beyond the end uses FallbackValue");

        // IBindableVectorView.
        auto bindableView = ref new IntIndexerBindableVectorView(StringItems({ L"p", L"q" }));
        observed.Expect(BindText(L"[0]", bindableView, L"fb"), L"p", L"IBindableVectorView: item at the index");
        observed.Expect(BindText(L"[1]", bindableView, L"fb"), L"q", L"IBindableVectorView: last item");
        observed.Expect(BindText(L"[2]", bindableView, L"fb"), L"fb", L"IBindableVectorView: an index beyond the end uses FallbackValue");

        // A binding to the data context moves between the sources, and no longer follows the ones it left.
        auto moving = ref new TextBlock();
        moving->SetBinding(TextBlock::TextProperty, MakeBinding(L"[1]", nullptr, L"fb"));
        observed.Expect(moving, L"fb", L"Moving binding: no data context");

        auto observedVector = ref new IntIndexerObservableBindableVector(StringItems({ L"o0", L"o1", L"o2" }));
        moving->DataContext = observedVector;
        observed.Expect(moving, L"o1", L"Moving binding: observable vector");
        moving->DataContext = ref new IntIndexerPlainBindableVector(StringItems({ L"p0", L"p1", L"p2" }));
        observed.Expect(moving, L"p1", L"Moving binding: plain vector");
        observedVector->SetAt(1, BoxString(L"late"));
        observed.Expect(moving, L"p1", L"Moving binding: the vector it left is no longer followed");
        moving->DataContext = vectorView;
        observed.Expect(moving, L"b", L"Moving binding: IVectorView");
        moving->DataContext = bindableView;
        observed.Expect(moving, L"q", L"Moving binding: IBindableVectorView");
        moving->DataContext = nullptr;
        observed.Expect(moving, L"fb", L"Moving binding: no source again uses FallbackValue");
        moving->DataContext = observedVector;
        observed.Expect(moving, L"late", L"Moving binding: back to the first vector");
        observedVector->SetAt(1, BoxString(L"later"));
        observed.Expect(moving, L"later", L"Moving binding: the vector it came back to is followed again");
    });
    observed.Verify();
}

void IntIndexerPathStepCoverageIntegrationTests::VerifyIntegerIndexerFollowedByAPropertyRequiresAnItemAtTheIndex()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    TextObservations observed;
    RunOnUIThread([&]()
    {
        auto makeBlock = [](const wchar_t* text)
        {
            auto block = ref new TextBlock();
            block->Text = ref new String(text);
            return block;
        };
        auto a = makeBlock(L"a-text");
        auto b = makeBlock(L"b-text");
        auto vector = ref new IntIndexerObservableBindableVector(std::vector<Object^>{ a, b });

        auto present = BindText(L"[1].Text", vector, L"fb");
        auto absent = BindText(L"[3].Text", vector, L"fb");
        observed.Expect(present, L"b-text", L"Item with a property");
        observed.Expect(absent, L"fb", L"No item at the index: the path does not connect");

        // The property of the item at the index is followed.
        b->Text = L"b2";
        observed.Expect(present, L"b2", L"Property of the item changes");

        // The item appears at the index, and the path connects through it.
        vector->Append(makeBlock(L"c-text"));
        observed.Expect(absent, L"fb", L"Still no item at the index");
        vector->Append(makeBlock(L"d-text"));
        observed.Expect(absent, L"d-text", L"The path connects once the item appears");

        // It disappears again.
        vector->RemoveAt(3);
        observed.Expect(absent, L"fb", L"The path disconnects once the item is removed");
        observed.Expect(present, L"b2", L"The other path is unaffected");

        // The item at the index is replaced.
        vector->SetAt(1, makeBlock(L"replacement"));
        observed.Expect(present, L"replacement", L"Replacing the item rebinds the property");
        b->Text = L"orphan";
        observed.Expect(present, L"replacement", L"The replaced item is no longer followed");
    });
    observed.Verify();
}

void IntIndexerPathStepCoverageIntegrationTests::VerifyIntegerIndexerOfCustomPropertyProviderReportsGetterFailureOnlyWhenTracing()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    TextObservations observed;
    // What the notifications surfaced, and what the recorder saw, are snapshots for the test thread.
    bool failingNotificationSurfacedFailure = false;
    bool failingTracedNotificationSurfacedFailure = false;
    bool recoveredNotificationSurfacedFailure = true;
    unsigned int messagesWhileTracingIsOff = 0;
    bool reportedWithTypeAndIndex = false;
    unsigned int indexOccurrences = 0;
    unsigned int typeOccurrences = 0;
    unsigned int messagesWhileTracing = 0;
    RunOnUIThread([&]()
    {
        BindingFailedRecorder recorder;

        auto source = ref new IntIndexerCoverageProvider();
        source->SetItem(1, BoxString(L"v1"));
        auto target = BindText(L"[1]", source, L"fb");
        observed.Expect(target, L"v1", L"Int indexer of a custom property provider");

        auto raise = [&](IntIndexerCoverageProvider^ provider)
        {
            try
            {
                provider->Raise(L"Item[1]");
                return false;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Change notification surfaced 0x%08X", static_cast<unsigned int>(e->HResult));
                return true;
            }
        };

        // A failing getter keeps the last good value, and nothing is reported while tracing is off.
        source->ThrowOnGet = true;
        failingNotificationSurfacedFailure = raise(source);
        observed.Expect(target, L"v1", L"Failed getter keeps the last good value");
        messagesWhileTracingIsOff = recorder.Count();

        // With tracing on, the failure names the index and the source type.
        recorder.ForceTracing();
        const unsigned int start = recorder.Count();
        failingTracedNotificationSurfacedFailure = raise(source);
        reportedWithTypeAndIndex = recorder.HasMessageSince(start, L"Cannot get index [1]", L"IntIndexerCoverageProvider");
        // The index and the source type appear in the failure itself and again in the binding path / data item.
        indexOccurrences = recorder.MaxOccurrencesSince(start, L"[1]");
        typeOccurrences = recorder.MaxOccurrencesSince(start, L"IntIndexerCoverageProvider");
        messagesWhileTracing = recorder.Count() - start;
        observed.Expect(target, L"v1", L"Traced failed getter keeps the last good value");

        // The binding recovers.
        source->ThrowOnGet = false;
        source->SetItem(1, BoxString(L"v2"));
        recoveredNotificationSurfacedFailure = raise(source);
        observed.Expect(target, L"v2", L"Binding recovers once the getter succeeds");
    });

    LOG_OUTPUT(L"Notification with a failing getter surfaced a failure: %d, traced: %d", failingNotificationSurfacedFailure ? 1 : 0, failingTracedNotificationSurfacedFailure ? 1 : 0);
    // The failure of the getter surfaces to whoever raised the change notification, with and without tracing: the handler
    // that IndexerPropertyAccess attaches to INotifyPropertyChanged (IndexerPropertyAccess.cpp:189-193) returns the HRESULT of
    // PropertyChanged -> IntIndexerPathStep::SourceChanged -> RaiseSourceChanged (IndexerPropertyAccess.cpp:224-228,
    // PropertyPathStep.cpp:79-95), which carries the failing GetValue, and the event raise turns it into an exception.
    VERIFY_IS_TRUE(failingNotificationSurfacedFailure);
    VERIFY_IS_TRUE(failingTracedNotificationSurfacedFailure);
    observed.Verify();
    // With a debugger attached the product enables binding logging when it starts (DebugOutput::InitializeDebugSettings),
    // so the absence of reports can only be checked without one.
    if (!IsDebuggerPresent())
    {
        VERIFY_ARE_EQUAL(0u, messagesWhileTracingIsOff, L"No BindingFailed while tracing is not enabled");
    }
    VERIFY_IS_TRUE(messagesWhileTracing >= 1u);
    VERIFY_IS_TRUE(reportedWithTypeAndIndex, L"Int indexer getter failure is reported with the source type and index");
    VERIFY_IS_GREATER_THAN_OR_EQUAL(indexOccurrences, 2u, L"Failure names the index in addition to the binding path");
    VERIFY_IS_GREATER_THAN_OR_EQUAL(typeOccurrences, 2u, L"Failure names the source type in addition to the data item");
    VERIFY_IS_FALSE(recoveredNotificationSurfacedFailure);
}

void IntIndexerPathStepCoverageIntegrationTests::VerifyIntegerIndexerFollowsCurrentItemOfCollectionViewThatIsNotAVector()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    TextObservations observed;
    RunOnUIThread([&]()
    {
        auto view = ::Microsoft::WRL::Make<IntIndexerNonVectorCollectionView>();
        Object^ viewObject = AsObject(view);

        auto vectorA = ref new Platform::Collections::Vector<Object^>(StringItems({ L"a0", L"a1", L"a2" }));
        auto vectorB = ref new Platform::Collections::Vector<Object^>(StringItems({ L"b0", L"b1", L"b2" }));
        auto shortVector = ref new Platform::Collections::Vector<Object^>(StringItems({ L"s0" }));
        view->SetCurrentItem(AsInspectable(vectorA));

        // The index applies to the vector that is the current item of the collection view.
        auto first = BindText(L"[1]", viewObject, L"fb");
        auto beyond = BindText(L"[5]", viewObject, L"fb");
        observed.Expect(first, L"a1", L"Collection view: item at the index of the current item");
        observed.Expect(beyond, L"fb", L"Collection view: an index beyond the end uses FallbackValue");

        vectorA->SetAt(1, BoxString(L"A1"));
        observed.Expect(first, L"A1", L"Collection view: a change of the current vector is followed");

        // A new current item replaces the vector the binding reads.
        view->SetCurrentItem(AsInspectable(vectorB));
        view->RaiseCurrentChanged();
        observed.Expect(first, L"b1", L"Collection view: the binding follows a new current item");
        observed.Expect(beyond, L"fb", L"Collection view: still beyond the end of the new current item");
        vectorA->SetAt(1, BoxString(L"A1 again"));
        observed.Expect(first, L"b1", L"Collection view: the previous current vector is no longer followed");
        vectorB->SetAt(1, BoxString(L"B1"));
        observed.Expect(first, L"B1", L"Collection view: the new current vector is followed");

        view->SetCurrentItem(AsInspectable(shortVector));
        view->RaiseCurrentChanged();
        observed.Expect(first, L"fb", L"Collection view: a current item without an item at the index uses FallbackValue");
        view->SetCurrentItem(AsInspectable(vectorA));
        view->RaiseCurrentChanged();
        observed.Expect(first, L"A1 again", L"Collection view: back to the first current item");

        // A binding that is given the collection view later reads the current item, and lets go of it when the source is cleared.
        auto moving = ref new TextBlock();
        moving->SetBinding(TextBlock::TextProperty, MakeBinding(L"[0]", nullptr, L"fb"));
        observed.Expect(moving, L"fb", L"Collection view: no data context");
        moving->DataContext = viewObject;
        observed.Expect(moving, L"a0", L"Collection view: data context set to the view");
        moving->DataContext = nullptr;
        observed.Expect(moving, L"fb", L"Collection view: data context cleared");
        view->SetCurrentItem(AsInspectable(vectorB));
        view->RaiseCurrentChanged();
        observed.Expect(moving, L"fb", L"Collection view: a view the binding left is no longer followed");
        moving->DataContext = viewObject;
        observed.Expect(moving, L"b0", L"Collection view: data context set to the view again");
    });
    observed.Verify();
}

void IntIndexerPathStepCoverageIntegrationTests::VerifyIntegerIndexerReportsFailedVectorChangedSubscriptionAndRecovers()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    unsigned int failingBindHResult = S_OK;
    TextObservations observed;
    RunOnUIThread([&]()
    {
        // The source reports E_FAIL when the binding subscribes to its VectorChanged event.
        auto failing = ref new IntIndexerFailingObservableVector(StringItems({ L"x0", L"x1" }));
        auto block = ref new TextBlock();
        try
        {
            block->SetBinding(TextBlock::TextProperty, MakeBinding(L"[1]", failing, L"fb"));
        }
        catch (Platform::Exception^ e)
        {
            failingBindHResult = static_cast<unsigned int>(e->HResult);
        }

        // The text block is still usable: a binding to a healthy source works.
        auto healthy = ref new IntIndexerPlainGenericVector(StringItems({ L"h0", L"h1" }));
        block->SetBinding(TextBlock::TextProperty, MakeBinding(L"[1]", healthy, L"fb"));
        observed.Expect(block, L"h1", L"A binding to a healthy source after the failed one");
    });
    VERIFY_ARE_EQUAL(static_cast<unsigned int>(E_FAIL), failingBindHResult, L"The failure of the subscription is reported to the caller of SetBinding");
    observed.Verify();
}

void IntIndexerPathStepCoverageIntegrationTests::VerifyIntegerIndexerOfEmptyValidationErrorsUsesFallbackValue()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    TextObservations observed;
    unsigned int errorCount = 1;
    bool converterSawTheErrorsCollection = false;
    RunOnUIThread([&]()
    {
        auto textBox = ref new TextBox();
        auto validation = safe_cast<IInputValidationControl^>(textBox);
        errorCount = validation->ValidationErrors->Size;

        // The path step in front of the index delivers the collection of the control as the source of the index.
        auto converter = ref new IntIndexerRecordingConverter();
        auto binding = MakeBinding(L"ValidationErrors", textBox, nullptr);
        binding->Converter = converter;
        auto collectionBlock = ref new TextBlock();
        collectionBlock->SetBinding(TextBlock::TextProperty, binding);
        converterSawTheErrorsCollection = converter->Seen != nullptr && SameIdentity(converter->Seen, validation->ValidationErrors);

        observed.Expect(BindText(L"ValidationErrors[0].ErrorMessage", textBox, L"fb"), L"fb", L"Empty ValidationErrors: no error at index 0");
        observed.Expect(BindText(L"ValidationErrors[3]", textBox, L"fb"), L"fb", L"Empty ValidationErrors: no error at index 3");
    });
    VERIFY_ARE_EQUAL(0u, errorCount);
    VERIFY_IS_TRUE(converterSawTheErrorsCollection);
    observed.Verify();
}

} } } } } }
