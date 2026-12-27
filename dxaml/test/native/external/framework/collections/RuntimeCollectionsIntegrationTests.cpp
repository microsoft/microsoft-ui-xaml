// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RuntimeCollectionsIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    // Leading slots of the ABI IVector<IInspectable*> vtable, used to call GetView with a null out pointer,
    // which the projection cannot express.
    struct __declspec(novtable) IObjectVectorAbiPrefix : public IInspectable
    {
        virtual HRESULT STDMETHODCALLTYPE GetAt(unsigned int index, IInspectable** item) = 0;
        virtual HRESULT STDMETHODCALLTYPE get_Size(unsigned int* size) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetView(IInspectable** view) = 0;
    };
}

namespace RuntimeCollectionsTestTypes
{
    namespace mux_interop = ::Microsoft::UI::Xaml::Interop;

    inline Platform::String^ AsString(Platform::Object^ value)
    {
        try
        {
            return safe_cast<Platform::String^>(value);
        }
        catch (Platform::InvalidCastException^)
        {
            return nullptr;
        }
    }

    inline bool FindStringItem(const std::vector<Platform::Object^>& items, Platform::Object^ value, unsigned int* index)
    {
        *index = 0;
        auto text = AsString(value);
        for (unsigned int i = 0; i < items.size(); ++i)
        {
            if (text != nullptr && text == AsString(items[i]))
            {
                *index = i;
                return true;
            }
        }
        return false;
    }

    ref class BindableTestIterator sealed : mux_interop::IBindableIterator
    {
    internal:
        BindableTestIterator(const std::vector<Platform::Object^>& items) : m_items(items), m_index(0) {}

    public:
        property Platform::Object^ Current
        {
            virtual Platform::Object^ get()
            {
                if (m_index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
                return m_items[m_index];
            }
        }

        property bool HasCurrent
        {
            virtual bool get() { return m_index < m_items.size(); }
        }

        virtual bool MoveNext()
        {
            if (m_index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
            return ++m_index < m_items.size();
        }

    private:
        std::vector<Platform::Object^> m_items;
        size_t m_index;
    };

    // Snapshot view returned by the test source's IBindableVector::GetView.
    ref class BindableTestView sealed : mux_interop::IBindableVectorView
    {
    internal:
        BindableTestView(const std::vector<Platform::Object^>& items) : m_items(items) {}

    public:
        virtual Platform::Object^ GetAt(unsigned int index)
        {
            if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
            return m_items[index];
        }

        property unsigned int Size
        {
            virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
        }

        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return FindStringItem(m_items, value, index); }

        virtual mux_interop::IBindableIterator^ First() { return ref new BindableTestIterator(m_items); }

    private:
        std::vector<Platform::Object^> m_items;
    };

    // Non-generic bindable source that raises INotifyCollectionChanged for every mutation, like a .NET ObservableCollection.
    ref class BindableTestSource : mux_interop::IBindableVector, mux_interop::INotifyCollectionChanged
    {
    internal:
        BindableTestSource(std::initializer_list<const wchar_t*> items)
        {
            for (auto item : items)
            {
                m_items.push_back(ref new Platform::String(item));
            }
        }

        Platform::String^ Joined()
        {
            std::wstring result;
            for (auto& item : m_items)
            {
                if (!result.empty()) { result += L','; }
                result += safe_cast<Platform::String^>(item)->Data();
            }
            return ref new Platform::String(result.c_str());
        }

        // Moves one item and raises a single Move notification after the source is updated.
        void Move(unsigned int oldIndex, unsigned int newIndex)
        {
            auto item = m_items[oldIndex];
            m_items.erase(m_items.begin() + oldIndex);
            m_items.insert(m_items.begin() + newIndex, item);
            auto movedItems = ref new BindableTestSource({});
            movedItems->m_items.push_back(item);
            Raise(mux_interop::NotifyCollectionChangedAction::Move, movedItems, static_cast<int>(newIndex), static_cast<int>(oldIndex));
        }

        // Inserts several items and raises a single multi-item Add notification after the source is updated.
        void InsertRange(unsigned int index, std::initializer_list<const wchar_t*> items)
        {
            auto newItems = ref new BindableTestSource({});
            unsigned int position = index;
            for (auto item : items)
            {
                auto value = ref new Platform::String(item);
                m_items.insert(m_items.begin() + position++, value);
                newItems->m_items.push_back(value);
            }
            m_collectionChanged(this, ref new mux_interop::NotifyCollectionChangedEventArgs(
                mux_interop::NotifyCollectionChangedAction::Add, newItems, nullptr, static_cast<int>(index), -1));
        }

    public:
        event mux_interop::NotifyCollectionChangedEventHandler^ CollectionChanged
        {
            virtual wf::EventRegistrationToken add(mux_interop::NotifyCollectionChangedEventHandler^ handler) { return m_collectionChanged += handler; }
            virtual void remove(wf::EventRegistrationToken token) { m_collectionChanged -= token; }
        }

        virtual Platform::Object^ GetAt(unsigned int index)
        {
            if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
            return m_items[index];
        }

        property unsigned int Size
        {
            virtual unsigned int get() { return static_cast<unsigned int>(m_items.size()); }
        }

        virtual mux_interop::IBindableVectorView^ GetView() { return ref new BindableTestView(m_items); }

        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return FindStringItem(m_items, value, index); }

        virtual void SetAt(unsigned int index, Platform::Object^ value)
        {
            if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
            m_items[index] = value;
            Raise(mux_interop::NotifyCollectionChangedAction::Replace, nullptr, static_cast<int>(index), static_cast<int>(index));
        }

        virtual void InsertAt(unsigned int index, Platform::Object^ value)
        {
            if (index > m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
            m_items.insert(m_items.begin() + index, value);
            Raise(mux_interop::NotifyCollectionChangedAction::Add, nullptr, static_cast<int>(index), -1);
        }

        virtual void RemoveAt(unsigned int index)
        {
            if (index >= m_items.size()) { throw ref new Platform::OutOfBoundsException(); }
            m_items.erase(m_items.begin() + index);
            Raise(mux_interop::NotifyCollectionChangedAction::Remove, nullptr, -1, static_cast<int>(index));
        }

        virtual void Append(Platform::Object^ value) { InsertAt(static_cast<unsigned int>(m_items.size()), value); }

        virtual void RemoveAtEnd()
        {
            if (m_items.empty()) { throw ref new Platform::OutOfBoundsException(); }
            RemoveAt(static_cast<unsigned int>(m_items.size() - 1));
        }

        virtual void Clear()
        {
            m_items.clear();
            Raise(mux_interop::NotifyCollectionChangedAction::Reset, nullptr, -1, -1);
        }

        virtual mux_interop::IBindableIterator^ First() { return ref new BindableTestIterator(m_items); }

    private:
        void Raise(mux_interop::NotifyCollectionChangedAction action, mux_interop::IBindableVector^ items, int newIndex, int oldIndex)
        {
            m_collectionChanged(this, ref new mux_interop::NotifyCollectionChangedEventArgs(action, items, items, newIndex, oldIndex));
        }

        std::vector<Platform::Object^> m_items;
        event mux_interop::NotifyCollectionChangedEventHandler^ m_collectionChanged;
    };

    ref class IncrementalBindableTestSource sealed : BindableTestSource, xaml_data::ISupportIncrementalLoading
    {
    internal:
        IncrementalBindableTestSource(std::initializer_list<const wchar_t*> items)
            : BindableTestSource(items), m_hasMore(true), m_lastRequestedCount(0) {}

        void SetHasMore(bool value) { m_hasMore = value; }
        unsigned int LastRequestedCount() { return m_lastRequestedCount; }

    public:
        property bool HasMoreItems
        {
            virtual bool get() { return m_hasMore; }
        }

        virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int count)
        {
            m_lastRequestedCount = count;
            return concurrency::create_async([count]()
            {
                xaml_data::LoadMoreItemsResult result;
                result.Count = count;
                return result;
            });
        }

    private:
        bool m_hasMore;
        unsigned int m_lastRequestedCount;
    };
}

namespace
{
    using namespace RuntimeCollectionsTestTypes;

    typedef std::vector<std::pair<wfc::CollectionChange, unsigned int>> ChangeList;

    template <typename TFunc>
    HRESULT CaptureHResult(TFunc&& func)
    {
        try
        {
            func();
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }

    Platform::Object^ Str(const wchar_t* value)
    {
        return ref new Platform::String(value);
    }

    // Joins the string items of any collection that exposes Size and GetAt.
    template <typename TCollection>
    Platform::String^ JoinItems(TCollection^ collection)
    {
        std::wstring result;
        for (unsigned int i = 0; i < collection->Size; ++i)
        {
            if (i > 0) { result += L','; }
            result += safe_cast<Platform::String^>(collection->GetAt(i))->Data();
        }
        return ref new Platform::String(result.c_str());
    }

    void VerifyText(Platform::String^ expected, Platform::String^ actual)
    {
        VERIFY_ARE_EQUAL(expected, actual);
    }

    bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        if (first == nullptr || second == nullptr)
        {
            return first == nullptr && second == nullptr;
        }
        Microsoft::WRL::ComPtr<IUnknown> firstUnknown;
        Microsoft::WRL::ComPtr<IUnknown> secondUnknown;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown)));
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown)));
        return firstUnknown.Get() == secondUnknown.Get();
    }

    wfc::VectorChangedEventHandler<Platform::Object^>^ MakeChangeRecorder(std::shared_ptr<ChangeList> changes)
    {
        return ref new wfc::VectorChangedEventHandler<Platform::Object^>(
            [changes](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^ args)
        {
            changes->emplace_back(args->CollectionChange, args->Index);
        });
    }

    // Verifies that exactly one change of the given kind and index was recorded, then resets the list.
    void VerifySingleChange(const std::shared_ptr<ChangeList>& changes, wfc::CollectionChange kind, unsigned int index)
    {
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
        if (changes->size() == 1)
        {
            VERIFY_ARE_EQUAL(static_cast<int>(kind), static_cast<int>(changes->front().first));
            VERIFY_ARE_EQUAL(index, changes->front().second);
        }
        changes->clear();
    }

    std::vector<GUID> GetIids(Platform::Object^ object)
    {
        ULONG count = 0;
        IID* iids = nullptr;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetIids(&count, &iids));
        auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(iids); });
        return std::vector<GUID>(iids, iids + count);
    }

    bool SupportsIid(Platform::Object^ object, const GUID& iid)
    {
        Microsoft::WRL::ComPtr<IUnknown> unknown;
        return SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(iid, reinterpret_cast<void**>(unknown.GetAddressOf())));
    }

    // Returns the IIDs reported by IInspectable::GetIids and verifies the object implements each of them.
    std::vector<GUID> GetVerifiedIids(Platform::Object^ object)
    {
        auto iids = GetIids(object);
        VERIFY_IS_FALSE(iids.empty());
        for (const auto& iid : iids)
        {
            VERIFY_IS_TRUE(SupportsIid(object, iid));
        }
        return iids;
    }

    bool ContainsIid(const std::vector<GUID>& iids, const GUID& iid)
    {
        return std::find(iids.begin(), iids.end(), iid) != iids.end();
    }

    wfc::IVectorView<Platform::String^>^ TakeLinguisticAlternatives(xaml_controls::TextBox^ textBox)
    {
        wf::IAsyncOperation<wfc::IVectorView<Platform::String^>^>^ operation = nullptr;
        VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { operation = textBox->GetLinguisticAlternativesAsync(); }));
        VERIFY_IS_NOT_NULL(operation);
        if (operation == nullptr)
        {
            return nullptr;
        }

        // Without an IME composition there is nothing to predict, so the operation completes synchronously.
        VERIFY_IS_TRUE(operation->Status == wf::AsyncStatus::Completed);
        VERIFY_ARE_EQUAL(S_OK, static_cast<HRESULT>(operation->ErrorCode.Value));
        if (operation->Status != wf::AsyncStatus::Completed)
        {
            return nullptr;
        }

        // The operation hands its only reference to the result view to the GetResults caller, so it is called once.
        auto view = operation->GetResults();
        VERIFY_IS_NOT_NULL(view);
        return view;
    }

    Platform::String^ GetRuntimeClassName(Platform::Object^ object)
    {
        Microsoft::WRL::Wrappers::HString name;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(name.GetAddressOf()));
        return ref new Platform::String(name.GetRawBuffer(nullptr));
    }

    xaml_controls::Hub^ CreateHubWithTwoSections()
    {
        auto hub = ref new xaml_controls::Hub();
        hub->Width = 250;
        hub->Height = 200;
        for (auto header : { L"H0", L"H1" })
        {
            auto section = ref new xaml_controls::HubSection();
            section->Header = Str(header);
            section->Width = 100;
            hub->Sections->Append(section);
        }
        return hub;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    bool RuntimeCollectionsIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RuntimeCollectionsIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RuntimeCollectionsIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RuntimeCollectionsIntegrationTests::LinguisticAlternativesEmptyViewContract()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;

        RunOnUIThread([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            textBox->Text = L"alpha";
            TestServices::WindowHelper->WindowContent = textBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto view = TakeLinguisticAlternatives(textBox);
            if (view == nullptr)
            {
                return;
            }

            LOG_OUTPUT(L"The empty view reports no items and rejects every index.");
            VERIFY_ARE_EQUAL(0u, view->Size);
            VERIFY_ARE_EQUAL(E_BOUNDS, CaptureHResult([&]() { view->GetAt(0); }));
            unsigned int index = 7;
            VERIFY_IS_FALSE(view->IndexOf(L"x", &index));
            VERIFY_ARE_EQUAL(0u, index);

            LOG_OUTPUT(L"GetMany at the end returns nothing; starting past the end fails.");
            auto buffer = ref new Platform::Array<Platform::String^>(4);
            VERIFY_ARE_EQUAL(0u, view->GetMany(0, buffer));
            for (unsigned int i = 0; i < buffer->Length; ++i)
            {
                VERIFY_IS_NULL(buffer[i]);
            }
            VERIFY_ARE_EQUAL(E_BOUNDS, CaptureHResult([&]() { view->GetMany(1, buffer); }));
            VERIFY_IS_FALSE(GetRuntimeClassName(view)->IsEmpty());

            LOG_OUTPUT(L"An iterator over the empty view has no current item and cannot advance.");
            auto iterator = view->First();
            VERIFY_IS_NOT_NULL(iterator);
            if (iterator == nullptr)
            {
                return;
            }
            VERIFY_IS_FALSE(iterator->HasCurrent);
            VERIFY_ARE_EQUAL(E_BOUNDS, CaptureHResult([&]() { auto current = iterator->Current; (void)current; }));
            VERIFY_ARE_EQUAL(0u, iterator->GetMany(ref new Platform::Array<Platform::String^>(3)));
            VERIFY_ARE_EQUAL(E_BOUNDS, CaptureHResult([&]() { iterator->MoveNext(); }));
            VERIFY_IS_FALSE(iterator->HasCurrent);
            VERIFY_IS_FALSE(GetRuntimeClassName(iterator)->IsEmpty());
            VERIFY_ARE_EQUAL(0u, view->Size);
        });
    }

    void RuntimeCollectionsIntegrationTests::LinguisticAlternativesViewIteratesFromMtaThread()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        wfc::IVectorView<Platform::String^>^ view = nullptr;

        struct MtaResults
        {
            HRESULT apartmentHr = E_PENDING;
            APTTYPE apartmentType = APTTYPE_CURRENT;
            HRESULT firstHr = E_PENDING;
            bool hasCurrent = true;
            unsigned int fetched = 99;
            HRESULT moveNextHr = S_OK;
            bool hasCurrentAfterMove = true;
            unsigned int size = 99;
        };
        auto results = std::make_shared<MtaResults>();
        auto done = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            TestServices::WindowHelper->WindowContent = textBox;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            view = TakeLinguisticAlternatives(textBox);
            if (view != nullptr)
            {
                // Collections handed out by WinRT APIs are agile, so using them from another apartment is legal.
                VERIFY_IS_TRUE(SupportsIid(view, __uuidof(IAgileObject)));
            }
        });
        if (view == nullptr)
        {
            return;
        }

        auto work = ref new ::Windows::System::Threading::WorkItemHandler([view, results, done](wf::IAsyncAction^)
        {
            auto signal = wil::scope_exit([done]() { done->Set(); });
            APTTYPEQUALIFIER qualifier = APTTYPEQUALIFIER_NONE;
            results->apartmentHr = ::CoGetApartmentType(&results->apartmentType, &qualifier);
            try
            {
                auto iterator = view->First();
                results->firstHr = S_OK;
                results->hasCurrent = iterator->HasCurrent;
                results->fetched = iterator->GetMany(ref new Platform::Array<Platform::String^>(2));
                try
                {
                    iterator->MoveNext();
                }
                catch (Platform::Exception^ e)
                {
                    results->moveNextHr = e->HResult;
                }
                results->hasCurrentAfterMove = iterator->HasCurrent;
                results->size = view->Size;
            }
            catch (Platform::Exception^ e)
            {
                results->firstHr = e->HResult;
            }
        });
        ::Windows::System::Threading::ThreadPool::RunAsync(work);
        done->WaitForDefault();

        LOG_OUTPUT(L"The work item ran in the MTA and saw the same empty-view contract as the UI thread.");
        VERIFY_SUCCEEDED(results->apartmentHr);
        VERIFY_ARE_EQUAL(static_cast<int>(APTTYPE_MTA), static_cast<int>(results->apartmentType));
        VERIFY_ARE_EQUAL(S_OK, results->firstHr);
        VERIFY_IS_FALSE(results->hasCurrent);
        VERIFY_ARE_EQUAL(0u, results->fetched);
        VERIFY_ARE_EQUAL(E_BOUNDS, results->moveNextHr);
        VERIFY_IS_FALSE(results->hasCurrentAfterMove);
        VERIFY_ARE_EQUAL(0u, results->size);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, view->Size);
            view = nullptr;
        });
    }

    void RuntimeCollectionsIntegrationTests::SelectedItemsRemoveAtEndAndViewIndexOf()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ListView^ listView = nullptr;

        RunOnUIThread([&]()
        {
            listView = ref new xaml_controls::ListView();
            listView->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
            for (auto item : { L"a", L"b", L"c" })
            {
                listView->Items->Append(Str(item));
            }
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto selected = listView->SelectedItems;
            auto observable = dynamic_cast<wfc::IObservableVector<Platform::Object^>^>(selected);
            VERIFY_IS_NOT_NULL(observable);
            if (observable == nullptr)
            {
                return;
            }
            auto changes = std::make_shared<ChangeList>();
            auto token = observable->VectorChanged += MakeChangeRecorder(changes);

            selected->Append(Str(L"a"));
            selected->Append(Str(L"c"));
            VerifyText(L"a,c", JoinItems(selected));
            VERIFY_IS_FALSE(changes->empty());
            VERIFY_ARE_EQUAL(0, listView->SelectedIndex);
            VerifyText(L"a", safe_cast<Platform::String^>(listView->SelectedItem));

            LOG_OUTPUT(L"The SelectedItems view finds selected items by value only.");
            auto view = selected->GetView();
            VERIFY_ARE_EQUAL(2u, view->Size);
            unsigned int index = 99;
            VERIFY_IS_TRUE(view->IndexOf(Str(L"c"), &index));
            VERIFY_ARE_EQUAL(1u, index);
            index = 99;
            VERIFY_IS_FALSE(view->IndexOf(Str(L"b"), &index));
            VERIFY_ARE_EQUAL(0u, index);

            auto containerA = dynamic_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(0));
            auto containerC = dynamic_cast<xaml_controls::ListViewItem^>(listView->ContainerFromIndex(2));
            VERIFY_IS_NOT_NULL(containerA);
            VERIFY_IS_NOT_NULL(containerC);
            if (containerA == nullptr || containerC == nullptr)
            {
                return;
            }
            VERIFY_IS_TRUE(containerC->IsSelected);

            LOG_OUTPUT(L"RemoveAtEnd removes the last selected item and unselects its container.");
            changes->clear();
            selected->RemoveAtEnd();
            VerifyText(L"a", JoinItems(selected));
            VERIFY_IS_TRUE(std::any_of(changes->begin(), changes->end(), [](const std::pair<wfc::CollectionChange, unsigned int>& change)
            {
                return change.first == wfc::CollectionChange::ItemRemoved && change.second == 1;
            }));
            VERIFY_IS_FALSE(containerC->IsSelected);
            VERIFY_IS_TRUE(containerA->IsSelected);
            VERIFY_ARE_EQUAL(0, listView->SelectedIndex);

            changes->clear();
            selected->RemoveAtEnd();
            VERIFY_ARE_EQUAL(0u, selected->Size);
            VERIFY_IS_FALSE(changes->empty());
            VERIFY_IS_FALSE(containerA->IsSelected);
            VERIFY_ARE_EQUAL(-1, listView->SelectedIndex);
            VERIFY_IS_NULL(listView->SelectedItem);

            LOG_OUTPUT(L"RemoveAtEnd on the empty collection fails without a notification.");
            changes->clear();
            VERIFY_ARE_EQUAL(E_BOUNDS, CaptureHResult([&]() { selected->RemoveAtEnd(); }));
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(changes->size()));
            VERIFY_ARE_EQUAL(0u, selected->Size);
            VERIFY_ARE_EQUAL(3u, listView->Items->Size);

            observable->VectorChanged -= token;
        });
    }

    void RuntimeCollectionsIntegrationTests::CollectionObjectsReportIidsFromGetIids()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            const GUID iidObjectVector = __uuidof(wfc::IVector<Platform::Object^>^);
            const GUID iidObjectIterable = __uuidof(wfc::IIterable<Platform::Object^>^);
            const GUID iidObjectObservable = __uuidof(wfc::IObservableVector<Platform::Object^>^);
            const GUID iidObjectIterator = __uuidof(wfc::IIterator<Platform::Object^>^);

            auto listView = ref new xaml_controls::ListView();
            listView->SelectionMode = xaml_controls::ListViewSelectionMode::Multiple;
            auto selected = listView->SelectedItems;

            LOG_OUTPUT(L"ListView.SelectedItems reports the object vector interfaces.");
            auto selectedIids = GetVerifiedIids(selected);
            VERIFY_IS_TRUE(ContainsIid(selectedIids, iidObjectVector));
            VERIFY_IS_TRUE(ContainsIid(selectedIids, iidObjectIterable));

            LOG_OUTPUT(L"Its iterator reports IIterator<Object>.");
            auto iteratorIids = GetVerifiedIids(selected->First());
            VERIFY_IS_TRUE(ContainsIid(iteratorIids, iidObjectIterator));

            // Only the IIterable entry of the view's list is checked: the TrackerView interface map (BEGIN_INTERFACE_MAP of
            // TrackerView in TrackerCollections.h) lists IVector<T> rather than IVectorView<T>, so that entry is neither asserted nor relied on.
            LOG_OUTPUT(L"Its view reports IIterable<Object>.");
            auto view = selected->GetView();
            auto viewIids = GetIids(view);
            VERIFY_IS_TRUE(ContainsIid(viewIids, iidObjectIterable));
            VERIFY_IS_TRUE(SupportsIid(view, iidObjectIterable));

            LOG_OUTPUT(L"Hub.SectionHeaders and Hub.SectionsInView report their collection interfaces.");
            auto hub = CreateHubWithTwoSections();
            auto headerIids = GetVerifiedIids(hub->SectionHeaders);
            VERIFY_IS_TRUE(ContainsIid(headerIids, iidObjectObservable));
            VERIFY_IS_TRUE(ContainsIid(headerIids, iidObjectVector));
            VERIFY_IS_TRUE(ContainsIid(headerIids, iidObjectIterable));
            auto inViewIids = GetVerifiedIids(hub->SectionsInView);
            VERIFY_IS_TRUE(ContainsIid(inViewIids, __uuidof(wfc::IVector<xaml_controls::HubSection^>^)));
            VERIFY_IS_TRUE(ContainsIid(inViewIids, __uuidof(wfc::IIterable<xaml_controls::HubSection^>^)));

            LOG_OUTPUT(L"GroupItems of a group backed by a bindable INCC collection report the observable and incremental-loading interfaces.");
            auto group = ref new BindableTestSource({ L"g1", L"g2" });
            auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
            groups->Append(group);
            auto source = ref new xaml_data::CollectionViewSource();
            source->IsSourceGrouped = true;
            source->Source = groups;
            auto collectionGroups = source->View->CollectionGroups;
            VERIFY_ARE_EQUAL(1u, collectionGroups->Size);
            if (collectionGroups->Size != 1)
            {
                return;
            }
            auto groupItems = safe_cast<xaml_data::ICollectionViewGroup^>(collectionGroups->GetAt(0))->GroupItems;
            VerifyText(L"g1,g2", JoinItems(groupItems));
            auto groupItemIids = GetVerifiedIids(groupItems);
            VERIFY_IS_TRUE(ContainsIid(groupItemIids, iidObjectObservable));
            VERIFY_IS_TRUE(ContainsIid(groupItemIids, iidObjectVector));
            VERIFY_IS_TRUE(ContainsIid(groupItemIids, iidObjectIterable));
            VERIFY_IS_TRUE(ContainsIid(groupItemIids, __uuidof(xaml_data::ISupportIncrementalLoading^)));
        });
    }

    void RuntimeCollectionsIntegrationTests::HubReadOnlyCollectionsRejectMutation()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Hub^ hub = nullptr;

        RunOnUIThread([&]()
        {
            hub = CreateHubWithTwoSections();
            TestServices::WindowHelper->WindowContent = hub;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto headers = hub->SectionHeaders;
            auto inView = hub->SectionsInView;
            VerifyText(L"H0,H1", JoinItems(headers));
            const unsigned int inViewSize = inView->Size;
            VERIFY_IS_GREATER_THAN(inViewSize, 0u);
            if (inViewSize == 0)
            {
                return;
            }
            auto firstInView = inView->GetAt(0);
            auto changes = std::make_shared<ChangeList>();
            auto token = headers->VectorChanged += MakeChangeRecorder(changes);

            LOG_OUTPUT(L"Every SectionHeaders write is rejected with E_NOTIMPL.");
            std::vector<std::function<void()>> headerWrites =
            {
                [&]() { headers->Append(Str(L"x")); },
                [&]() { headers->InsertAt(0, Str(L"x")); },
                [&]() { headers->SetAt(0, Str(L"x")); },
                [&]() { headers->RemoveAt(0); },
                [&]() { headers->RemoveAtEnd(); },
                [&]() { headers->Clear(); },
            };
            for (auto& write : headerWrites)
            {
                VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult(write));
                VerifyText(L"H0,H1", JoinItems(headers));
            }
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(changes->size()));
            headers->VectorChanged -= token;

            LOG_OUTPUT(L"Every SectionsInView write is rejected with E_NOTIMPL.");
            auto extra = ref new xaml_controls::HubSection();
            std::vector<std::function<void()>> inViewWrites =
            {
                [&]() { inView->Append(extra); },
                [&]() { inView->InsertAt(0, extra); },
                [&]() { inView->SetAt(0, extra); },
                [&]() { inView->RemoveAt(0); },
                [&]() { inView->RemoveAtEnd(); },
                [&]() { inView->Clear(); },
            };
            for (auto& write : inViewWrites)
            {
                VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult(write));
                VERIFY_ARE_EQUAL(inViewSize, inView->Size);
                VERIFY_IS_TRUE(IsSameObject(firstInView, inView->GetAt(0)));
            }
            VERIFY_ARE_EQUAL(2u, hub->Sections->Size);
        });
    }

    void RuntimeCollectionsIntegrationTests::CollectionViewOverBindableSourceForwardsVectorOperations()
    {
        TestCleanupWrapper cleanup;
        wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ loadOperation = nullptr;

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto source = ref new BindableTestSource({ L"a", L"b", L"c" });
            auto viewSource = ref new xaml_data::CollectionViewSource();
            viewSource->Source = source;
            auto view = viewSource->View;
            VERIFY_IS_NOT_NULL(view);
            if (view == nullptr)
            {
                return;
            }
            VerifyText(L"a,b,c", JoinItems(view));
            auto changes = std::make_shared<ChangeList>();
            auto token = view->VectorChanged += MakeChangeRecorder(changes);

            LOG_OUTPUT(L"Writes through the view reach the source, and the source notifications come back as VectorChanged.");
            view->Append(Str(L"d"));
            VerifyText(L"a,b,c,d", source->Joined());
            VerifySingleChange(changes, wfc::CollectionChange::ItemInserted, 3);

            view->InsertAt(0, Str(L"z"));
            VerifyText(L"z,a,b,c,d", source->Joined());
            VerifySingleChange(changes, wfc::CollectionChange::ItemInserted, 0);

            view->RemoveAt(1);
            VerifyText(L"z,b,c,d", source->Joined());
            VerifySingleChange(changes, wfc::CollectionChange::ItemRemoved, 1);

            view->RemoveAtEnd();
            VerifyText(L"z,b,c", source->Joined());
            VerifySingleChange(changes, wfc::CollectionChange::ItemRemoved, 3);

            view->SetAt(1, Str(L"y"));
            VerifyText(L"z,y,c", source->Joined());
            VerifySingleChange(changes, wfc::CollectionChange::ItemChanged, 1);

            LOG_OUTPUT(L"GetView returns the source's view of the current items.");
            auto snapshot = view->GetView();
            VERIFY_IS_NOT_NULL(snapshot);
            if (snapshot != nullptr)
            {
                VerifyText(L"z,y,c", JoinItems(snapshot));
                unsigned int index = 99;
                VERIFY_IS_TRUE(snapshot->IndexOf(Str(L"c"), &index));
                VERIFY_ARE_EQUAL(2u, index);
            }

            LOG_OUTPUT(L"A source without ISupportIncrementalLoading has no more items and does not load more.");
            VERIFY_IS_FALSE(view->HasMoreItems);
            VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([&]() { view->LoadMoreItemsAsync(5); }));
            VERIFY_ARE_EQUAL(3u, view->Size);

            view->Clear();
            VerifyText(L"", source->Joined());
            VERIFY_ARE_EQUAL(0u, view->Size);
            VerifySingleChange(changes, wfc::CollectionChange::Reset, 0);
            view->VectorChanged -= token;

            LOG_OUTPUT(L"A source with ISupportIncrementalLoading gets HasMoreItems and LoadMoreItemsAsync forwarded.");
            auto incrementalSource = ref new IncrementalBindableTestSource({ L"p" });
            auto incrementalViewSource = ref new xaml_data::CollectionViewSource();
            incrementalViewSource->Source = incrementalSource;
            auto incrementalView = incrementalViewSource->View;
            VERIFY_IS_TRUE(incrementalView->HasMoreItems);
            loadOperation = incrementalView->LoadMoreItemsAsync(5);
            VERIFY_IS_NOT_NULL(loadOperation);
            VERIFY_ARE_EQUAL(5u, incrementalSource->LastRequestedCount());
            incrementalSource->SetHasMore(false);
            VERIFY_IS_FALSE(incrementalView->HasMoreItems);
            VerifyText(L"p", JoinItems(incrementalView));
        });

        if (loadOperation == nullptr)
        {
            return;
        }

        LOG_OUTPUT(L"The forwarded LoadMoreItemsAsync operation completes with the source's result.");
        struct LoadResult
        {
            wf::AsyncStatus status = wf::AsyncStatus::Started;
            unsigned int count = 0;
        };
        auto loadResult = std::make_shared<LoadResult>();
        auto loadCompleted = std::make_shared<Event>();
        loadOperation->Completed = ref new wf::AsyncOperationCompletedHandler<xaml_data::LoadMoreItemsResult>(
            [loadResult, loadCompleted](wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ operation, wf::AsyncStatus status)
        {
            auto signal = wil::scope_exit([loadCompleted]() { loadCompleted->Set(); });
            loadResult->status = status;
            if (status == wf::AsyncStatus::Completed)
            {
                try
                {
                    loadResult->count = operation->GetResults().Count;
                }
                catch (Platform::Exception^)
                {
                    loadResult->status = wf::AsyncStatus::Error;
                }
            }
        });
        loadCompleted->WaitForDefault();
        VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(loadResult->status));
        VERIFY_ARE_EQUAL(5u, loadResult->count);
        loadOperation = nullptr;
    }

    void RuntimeCollectionsIntegrationTests::CollectionViewOverBindableSourceGetViewWithMoveNotifications()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto source = ref new BindableTestSource({ L"a", L"b", L"c" });
            auto viewSource = ref new xaml_data::CollectionViewSource();
            viewSource->Source = source;
            auto view = viewSource->View;
            VERIFY_IS_NOT_NULL(view);
            if (view == nullptr)
            {
                return;
            }

            LOG_OUTPUT(L"GetView exposes the items in source order.");
            auto snapshot = view->GetView();
            VERIFY_IS_NOT_NULL(snapshot);
            if (snapshot == nullptr)
            {
                return;
            }
            VerifyText(L"a,b,c", JoinItems(snapshot));
            unsigned int index = 99;
            VERIFY_IS_TRUE(snapshot->IndexOf(Str(L"b"), &index));
            VERIFY_ARE_EQUAL(1u, index);
            index = 99;
            VERIFY_IS_FALSE(snapshot->IndexOf(Str(L"q"), &index));
            VERIFY_ARE_EQUAL(0u, index);

            struct MoveObservation
            {
                wfc::CollectionChange kind;
                unsigned int index;
                std::wstring items;
                std::wstring viewItems;
                HRESULT itemsHr;
                HRESULT viewHr;
                HRESULT outOfRangeHr;
                HRESULT appendHr;
                HRESULT missingIndexOfHr;
                bool missingFound;
            };
            auto observations = std::make_shared<std::vector<MoveObservation>>();
            // Every call in the handler is captured, so an unexpected failure is reported by the assertions below
            // instead of escaping into the source's notification.
            auto token = view->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [observations](wfc::IObservableVector<Platform::Object^>^ sender, wfc::IVectorChangedEventArgs^ args)
            {
                MoveObservation observation = { args->CollectionChange, args->Index, L"", L"", S_OK, S_OK, S_OK, S_OK, S_OK, true };
                observation.itemsHr = CaptureHResult([&]() { observation.items = JoinItems(sender)->Data(); });
                observation.viewHr = CaptureHResult([&]() { observation.viewItems = JoinItems(sender->GetView())->Data(); });
                observation.outOfRangeHr = CaptureHResult([&]() { sender->GetAt(sender->Size); });
                observation.appendHr = CaptureHResult([&]() { sender->Append(Str(L"w")); });
                observation.missingIndexOfHr = CaptureHResult([&]()
                {
                    unsigned int missingIndex = 0;
                    observation.missingFound = sender->IndexOf(Str(L"q"), &missingIndex);
                });
                observations->push_back(observation);
            });

            LOG_OUTPUT(L"A Move from 0 to 2 is projected as a removal followed by an insertion.");
            const HRESULT moveHr = CaptureHResult([&]() { source->Move(0, 2); });
            view->VectorChanged -= token;
            VERIFY_ARE_EQUAL(S_OK, moveHr);
            VerifyText(L"b,c,a", source->Joined());
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(observations->size()));
            if (observations->size() != 2)
            {
                return;
            }
            LOG_OUTPUT(L"During each notification the vector and a view obtained from it report the same projected state.");
            const auto& removed = (*observations)[0];
            VERIFY_ARE_EQUAL(static_cast<int>(wfc::CollectionChange::ItemRemoved), static_cast<int>(removed.kind));
            VERIFY_ARE_EQUAL(0u, removed.index);
            VERIFY_ARE_EQUAL(S_OK, removed.itemsHr);
            VERIFY_ARE_EQUAL(S_OK, removed.viewHr);
            VerifyText(L"b,c", ref new Platform::String(removed.items.c_str()));
            VerifyText(L"b,c", ref new Platform::String(removed.viewItems.c_str()));
            VERIFY_ARE_EQUAL(E_BOUNDS, removed.outOfRangeHr);
            VERIFY_ARE_EQUAL(E_ILLEGAL_METHOD_CALL, removed.appendHr);
            VERIFY_ARE_EQUAL(S_OK, removed.missingIndexOfHr);
            VERIFY_IS_FALSE(removed.missingFound);

            const auto& inserted = (*observations)[1];
            VERIFY_ARE_EQUAL(static_cast<int>(wfc::CollectionChange::ItemInserted), static_cast<int>(inserted.kind));
            VERIFY_ARE_EQUAL(2u, inserted.index);
            VERIFY_ARE_EQUAL(S_OK, inserted.itemsHr);
            VERIFY_ARE_EQUAL(S_OK, inserted.viewHr);
            VerifyText(L"b,c,a", ref new Platform::String(inserted.items.c_str()));
            VerifyText(L"b,c,a", ref new Platform::String(inserted.viewItems.c_str()));
            VERIFY_ARE_EQUAL(E_BOUNDS, inserted.outOfRangeHr);
            VERIFY_ARE_EQUAL(E_ILLEGAL_METHOD_CALL, inserted.appendHr);
            VERIFY_ARE_EQUAL(S_OK, inserted.missingIndexOfHr);
            VERIFY_IS_FALSE(inserted.missingFound);

            LOG_OUTPUT(L"After the notification the view and a new GetView match the moved source, and writes work again.");
            VerifyText(L"b,c,a", JoinItems(view));
            VerifyText(L"b,c,a", JoinItems(view->GetView()));
            view->Append(Str(L"d"));
            VerifyText(L"b,c,a,d", source->Joined());

            LOG_OUTPUT(L"A two-item Add is projected as two insertions, during which an item in neither the source nor the change is not found.");
            auto rangeObservations = std::make_shared<std::vector<std::pair<HRESULT, bool>>>();
            auto rangeToken = view->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [rangeObservations](wfc::IObservableVector<Platform::Object^>^ sender, wfc::IVectorChangedEventArgs^)
            {
                bool missingFound = true;
                const HRESULT indexOfHr = CaptureHResult([&]()
                {
                    unsigned int missingIndex = 0;
                    missingFound = sender->IndexOf(Str(L"q"), &missingIndex);
                });
                rangeObservations->emplace_back(indexOfHr, missingFound);
            });
            const HRESULT rangeHr = CaptureHResult([&]() { source->InsertRange(1, { L"x", L"y" }); });
            view->VectorChanged -= rangeToken;
            VERIFY_ARE_EQUAL(S_OK, rangeHr);
            VerifyText(L"b,x,y,c,a,d", source->Joined());
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(rangeObservations->size()));
            for (const auto& observation : *rangeObservations)
            {
                VERIFY_ARE_EQUAL(S_OK, observation.first);
                VERIFY_IS_FALSE(observation.second);
            }
        });
    }

    void RuntimeCollectionsIntegrationTests::ItemCollectionViewIteratorAndReentrancyContract()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto itemsControl = ref new xaml_controls::ItemsControl();
            auto items = itemsControl->Items;
            for (int value = 1; value <= 3; ++value)
            {
                Platform::Object^ boxed = value;
                items->Append(boxed);
            }

            LOG_OUTPUT(L"Iterating direct items yields them in order and then ends.");
            std::vector<int> seen;
            auto iterator = items->First();
            while (iterator->HasCurrent && seen.size() < 10)
            {
                seen.push_back(safe_cast<int>(iterator->Current));
                iterator->MoveNext();
            }
            VERIFY_IS_TRUE(seen == std::vector<int>({ 1, 2, 3 }));
            VERIFY_IS_FALSE(iterator->HasCurrent);

            auto directView = items->GetView();
            VERIFY_ARE_EQUAL(3u, directView->Size);
            for (unsigned int i = 0; i < directView->Size; ++i)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(i + 1), safe_cast<int>(directView->GetAt(i)));
            }

            LOG_OUTPUT(L"Changing Items from its own VectorChanged handler is rejected as reentrancy.");
            struct ReentrancyState
            {
                unsigned int calls = 0;
                unsigned int sizeInHandler = 0;
                HRESULT appendHr = S_OK;
            };
            auto state = std::make_shared<ReentrancyState>();
            auto token = items->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [state](wfc::IObservableVector<Platform::Object^>^ sender, wfc::IVectorChangedEventArgs^)
            {
                ++state->calls;
                state->sizeInHandler = sender->Size;
                Platform::Object^ reentrantItem = 99;
                state->appendHr = CaptureHResult([&]() { sender->Append(reentrantItem); });
            });
            Platform::Object^ four = 4;
            items->Append(four);
            items->VectorChanged -= token;
            VERIFY_ARE_EQUAL(1u, state->calls);
            VERIFY_ARE_EQUAL(4u, state->sizeInHandler);
            VERIFY_ARE_EQUAL(E_UNEXPECTED, state->appendHr);
            VERIFY_ARE_EQUAL(4u, items->Size);
            VERIFY_ARE_EQUAL(4, safe_cast<int>(items->GetAt(3)));

            LOG_OUTPUT(L"With an ItemsSource, Items and its view mirror the source.");
            auto boundControl = ref new xaml_controls::ItemsControl();
            auto itemsSource = ref new Platform::Collections::Vector<Platform::Object^>();
            itemsSource->Append(Str(L"x"));
            itemsSource->Append(Str(L"y"));
            boundControl->ItemsSource = itemsSource;
            auto boundItems = boundControl->Items;
            VERIFY_ARE_EQUAL(2u, boundItems->Size);
            VerifyText(L"x,y", JoinItems(boundItems->GetView()));

            wfc::IVector<Platform::Object^>^ boundVector = boundItems;
            auto abiVector = reinterpret_cast<IObjectVectorAbiPrefix*>(boundVector);
            VERIFY_IS_TRUE(FAILED(abiVector->GetView(nullptr)));

            itemsSource->Append(Str(L"z"));
            VERIFY_ARE_EQUAL(3u, boundItems->Size);
            VerifyText(L"x,y,z", JoinItems(boundItems->GetView()));
        });
    }

    void RuntimeCollectionsIntegrationTests::DisconnectChildrenRecursiveClearsDirectItemsOnly()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::ItemsControl^ directControl = nullptr;
        xaml_controls::ItemsControl^ boundControl = nullptr;
        xaml_controls::ItemsControl^ emptyControl = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::Border^ border = nullptr;
        Platform::Collections::Vector<Platform::Object^>^ itemsSource = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();

            directControl = ref new xaml_controls::ItemsControl();
            button = ref new xaml_controls::Button();
            button->Content = Str(L"b");
            button->Tag = Str(L"button tag");
            border = ref new xaml_controls::Border();
            border->Tag = Str(L"border tag");
            directControl->Items->Append(button);
            directControl->Items->Append(Str(L"s"));
            directControl->Items->Append(border);
            directControl->Tag = Str(L"direct tag");

            boundControl = ref new xaml_controls::ItemsControl();
            itemsSource = ref new Platform::Collections::Vector<Platform::Object^>();
            itemsSource->Append(Str(L"a"));
            itemsSource->Append(Str(L"b"));
            boundControl->ItemsSource = itemsSource;
            boundControl->Tag = Str(L"bound tag");

            emptyControl = ref new xaml_controls::ItemsControl();

            root->Children->Append(directControl);
            root->Children->Append(boundControl);
            root->Children->Append(emptyControl);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3u, directControl->Items->Size);
            VERIFY_ARE_EQUAL(2u, boundControl->Items->Size);

            xaml_media::VisualTreeHelper::DisconnectChildrenRecursive(root);

            LOG_OUTPUT(L"Directly added items are disconnected and removed.");
            VERIFY_ARE_EQUAL(0u, directControl->Items->Size);
            VERIFY_IS_NULL(button->Content);
            VERIFY_IS_NULL(button->Tag);
            VERIFY_IS_NULL(border->Tag);
            VERIFY_IS_NULL(directControl->Tag);

            LOG_OUTPUT(L"Items generated from ItemsSource are left alone.");
            VERIFY_ARE_EQUAL(2u, boundControl->Items->Size);
            VERIFY_IS_TRUE(IsSameObject(itemsSource, boundControl->ItemsSource));
            VerifyText(L"a,b", JoinItems(itemsSource));
            VerifyText(L"a,b", JoinItems(boundControl->Items));
            VERIFY_IS_NULL(boundControl->Tag);

            VERIFY_ARE_EQUAL(0u, emptyControl->Items->Size);
        });
    }

} } } } } }
