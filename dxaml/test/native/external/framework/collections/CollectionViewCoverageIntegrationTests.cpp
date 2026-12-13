// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CollectionViewCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    // Non-observable IBindableVector (so the view keeps the source itself) that also supports incremental loading.
    ref class IncrementalLoadingSource sealed : xaml_interop::IBindableVector, xaml_data::ISupportIncrementalLoading
    {
    internal:
        IncrementalLoadingSource(Platform::Collections::Vector<Platform::Object^>^ items) : m_items(items), m_hasMore(true) {}
        void SetHasMore(bool value) { m_hasMore = value; }

    public:
        virtual Platform::Object^ GetAt(unsigned int index) { return m_items->GetAt(index); }
        property unsigned int Size { virtual unsigned int get() { return m_items->Size; } }
        virtual xaml_interop::IBindableVectorView^ GetView() { throw ref new Platform::NotImplementedException(); }
        virtual bool IndexOf(Platform::Object^ value, unsigned int* index) { return m_items->IndexOf(value, index); }
        virtual void SetAt(unsigned int index, Platform::Object^ value) { m_items->SetAt(index, value); }
        virtual void InsertAt(unsigned int index, Platform::Object^ value) { m_items->InsertAt(index, value); }
        virtual void RemoveAt(unsigned int index) { m_items->RemoveAt(index); }
        virtual void Append(Platform::Object^ value) { m_items->Append(value); }
        virtual void RemoveAtEnd() { m_items->RemoveAtEnd(); }
        virtual void Clear() { m_items->Clear(); }
        virtual xaml_interop::IBindableIterator^ First() { throw ref new Platform::NotImplementedException(); }

        property bool HasMoreItems { virtual bool get() { return m_hasMore; } }
        virtual wf::IAsyncOperation<xaml_data::LoadMoreItemsResult>^ LoadMoreItemsAsync(unsigned int) { throw ref new Platform::NotImplementedException(); }

    private:
        Platform::Collections::Vector<Platform::Object^>^ m_items;
        bool m_hasMore;
    };

    // Exposes only IIterable<Object^>, so CollectionViewSource builds an iterable (snapshot) view over it.
    ref class IterableOnlySource sealed : wfc::IIterable<Platform::Object^>
    {
    internal:
        IterableOnlySource(wfc::IIterable<Platform::Object^>^ items) : m_items(items) {}

    public:
        virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }

    private:
        wfc::IIterable<Platform::Object^>^ m_items;
    };

    namespace
    {
        typedef Platform::Collections::Vector<Platform::Object^> ObjectVector;
        typedef std::pair<wfc::CollectionChange, unsigned int> Change;
        typedef std::vector<Change> ChangeList;

        Platform::Object^ Str(const wchar_t* value)
        {
            return ref new Platform::String(value);
        }

        ObjectVector^ MakeVector(std::initializer_list<const wchar_t*> items)
        {
            auto vector = ref new ObjectVector();
            for (auto item : items)
            {
                vector->Append(Str(item));
            }
            return vector;
        }

        // Two groups: {x, y} and {z}.
        ObjectVector^ MakeGroups()
        {
            auto groups = ref new ObjectVector();
            groups->Append(MakeVector({ L"x", L"y" }));
            groups->Append(MakeVector({ L"z" }));
            return groups;
        }

        xaml_data::CollectionViewSource^ MakeSource(Platform::Object^ source, bool grouped)
        {
            auto viewSource = ref new xaml_data::CollectionViewSource();
            viewSource->IsSourceGrouped = grouped;
            viewSource->Source = source;
            return viewSource;
        }

        xaml_data::ICollectionView^ MakeView(Platform::Object^ source, bool grouped = false)
        {
            auto view = MakeSource(source, grouped)->View;
            VERIFY_IS_NOT_NULL(view);
            return view;
        }

        template <typename TCollection>
        Platform::String^ Join(TCollection^ collection)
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

        wfc::VectorChangedEventHandler<Platform::Object^>^ MakeChangeRecorder(std::shared_ptr<ChangeList> changes)
        {
            return ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [changes](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^ args)
            {
                changes->emplace_back(args->CollectionChange, args->Index);
            });
        }

        // Verifies the exact recorded change sequence, then clears it.
        void VerifyChanges(const std::shared_ptr<ChangeList>& changes, std::initializer_list<Change> expected)
        {
            VERIFY_ARE_EQUAL(expected.size(), changes->size());
            auto actual = changes->begin();
            for (auto it = expected.begin(); it != expected.end() && actual != changes->end(); ++it, ++actual)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(it->first), static_cast<int>(actual->first));
                VERIFY_ARE_EQUAL(it->second, actual->second);
            }
            changes->clear();
        }

        void VerifyCurrent(xaml_data::ICollectionView^ view, int position, Platform::Object^ item)
        {
            VERIFY_ARE_EQUAL(position, view->CurrentPosition);
            VERIFY_IS_TRUE(IsSameObject(item, view->CurrentItem));
        }

        void VerifyTypeName(xaml_data::ICustomPropertyProvider^ provider, Platform::String^ expectedName)
        {
            auto type = provider->Type;
            VerifyText(expectedName, type.Name);
            VERIFY_ARE_EQUAL(static_cast<int>(wxaml_interop::TypeKind::Metadata), static_cast<int>(type.Kind));
        }

        void VerifyNoIndexedProperty(xaml_data::ICustomPropertyProvider^ provider)
        {
            wxaml_interop::TypeName intType = int::typeid;
            wxaml_interop::TypeName stringType = Platform::String::typeid;
            VERIFY_IS_NULL(provider->GetIndexedProperty(L"Item", intType));
            VERIFY_IS_NULL(provider->GetIndexedProperty(L"Item", stringType));
        }

        void LoadEmptyContent()
        {
            RunOnUIThread([]()
            {
                TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool CollectionViewCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CollectionViewCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CollectionViewCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CollectionViewCoverageIntegrationTests::ViewCustomPropertyProviderContract()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto view = MakeView(MakeVector({ L"a", L"b", L"c" }));
            auto groupedView = MakeView(MakeGroups(), true);
            auto incrementalSource = ref new IncrementalLoadingSource(MakeVector({ L"p" }));
            auto incrementalView = MakeView(incrementalSource);
            if (!view || !groupedView || !incrementalView)
            {
                return;
            }

            auto provider = safe_cast<xaml_data::ICustomPropertyProvider^>(view);
            VerifyTypeName(provider, L"Microsoft.UI.Xaml.Data.ICollectionView");
            VerifyText(L"Microsoft.UI.Xaml.Data.CollectionView", provider->GetStringRepresentation());
            VerifyNoIndexedProperty(provider);
            VERIFY_IS_NULL(provider->GetCustomProperty(L"NoSuchProperty"));

            auto hasMoreItems = provider->GetCustomProperty(L"HasMoreItems");
            auto collectionGroups = provider->GetCustomProperty(L"CollectionGroups");
            VERIFY_IS_NOT_NULL(hasMoreItems);
            VERIFY_IS_NOT_NULL(collectionGroups);
            if (!hasMoreItems || !collectionGroups)
            {
                return;
            }
            VerifyText(L"HasMoreItems", hasMoreItems->Name);
            VerifyText(L"CollectionGroups", collectionGroups->Name);
            VERIFY_IS_TRUE(hasMoreItems->CanRead);
            VERIFY_IS_TRUE(collectionGroups->CanRead);

            LOG_OUTPUT(L"An ungrouped view has no groups and no more items.");
            VERIFY_IS_FALSE(safe_cast<bool>(hasMoreItems->GetValue(view)));
            VERIFY_IS_NULL(collectionGroups->GetValue(view));

            LOG_OUTPUT(L"The properties read the target view: a grouped view returns its own CollectionGroups.");
            VERIFY_IS_NOT_NULL(groupedView->CollectionGroups);
            VERIFY_ARE_EQUAL(2u, groupedView->CollectionGroups->Size);
            VERIFY_IS_TRUE(IsSameObject(groupedView->CollectionGroups, collectionGroups->GetValue(groupedView)));
            VERIFY_IS_FALSE(safe_cast<bool>(hasMoreItems->GetValue(groupedView)));

            LOG_OUTPUT(L"HasMoreItems follows an incremental-loading source on every read.");
            VERIFY_IS_TRUE(safe_cast<bool>(hasMoreItems->GetValue(incrementalView)));
            incrementalSource->SetHasMore(false);
            VERIFY_IS_FALSE(safe_cast<bool>(hasMoreItems->GetValue(incrementalView)));
            VERIFY_IS_NULL(collectionGroups->GetValue(incrementalView));

            VerifyText(L"a,b,c", Join(view));
            VerifyText(L"x,y,z", Join(groupedView));
        });
    }

    void CollectionViewCoverageIntegrationTests::ViewCustomPropertiesResolveThroughBindings()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::CheckBox^ hasMoreBox = nullptr;
        xaml_controls::ItemsControl^ groupsList = nullptr;
        xaml_controls::TextBlock^ text = nullptr;
        xaml_data::CollectionViewSource^ groupedSource = nullptr;

        RunOnUIThread([&]()
        {
            auto bindPath = [](xaml::FrameworkElement^ target, xaml::DependencyProperty^ property, Platform::String^ path)
            {
                auto binding = ref new xaml_data::Binding();
                binding->Path = ref new xaml::PropertyPath(path);
                target->SetBinding(property, binding);
            };

            hasMoreBox = ref new xaml_controls::CheckBox();
            groupsList = ref new xaml_controls::ItemsControl();
            text = ref new xaml_controls::TextBlock();
            groupedSource = MakeSource(MakeGroups(), true);
            hasMoreBox->DataContext = MakeSource(ref new IncrementalLoadingSource(MakeVector({ L"p" })), false);
            groupsList->DataContext = groupedSource;
            text->DataContext = MakeSource(MakeVector({ L"a" }), false);

            bindPath(hasMoreBox, xaml_primitives::ToggleButton::IsCheckedProperty, L"HasMoreItems");
            bindPath(groupsList, xaml_controls::ItemsControl::ItemsSourceProperty, L"CollectionGroups");
            text->SetBinding(xaml_controls::TextBlock::TextProperty, ref new xaml_data::Binding());

            auto panel = ref new xaml_controls::StackPanel();
            panel->Children->Append(hasMoreBox);
            panel->Children->Append(groupsList);
            panel->Children->Append(text);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"HasMoreItems resolves on the view of an incremental-loading source.");
            VERIFY_IS_NOT_NULL(hasMoreBox->IsChecked);
            if (hasMoreBox->IsChecked != nullptr)
            {
                VERIFY_IS_TRUE(hasMoreBox->IsChecked->Value);
            }

            LOG_OUTPUT(L"CollectionGroups resolves to the grouped view's groups.");
            auto groups = groupedSource->View->CollectionGroups;
            VERIFY_ARE_EQUAL(2u, groupsList->Items->Size);
            for (unsigned int i = 0; i < groupsList->Items->Size && i < groups->Size; ++i)
            {
                VERIFY_IS_TRUE(IsSameObject(groups->GetAt(i), groupsList->Items->GetAt(i)));
            }

            LOG_OUTPUT(L"An empty path binds the view itself, shown through its string representation.");
            VerifyText(L"Microsoft.UI.Xaml.Data.CollectionView", text->Text);
        });
    }

    void CollectionViewCoverageIntegrationTests::CurrentChangingCancelsEveryMoveCurrentOperation()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto items = MakeVector({ L"a", L"b", L"c", L"d" });
            auto view = MakeView(items);
            if (!view)
            {
                return;
            }
            auto b = items->GetAt(1);
            auto c = items->GetAt(2);
            auto d = items->GetAt(3);
            VERIFY_IS_TRUE(view->MoveCurrentToPosition(1));
            VerifyCurrent(view, 1, b);

            struct State { int changing = 0; int cancelable = 0; int changed = 0; };
            auto state = std::make_shared<State>();
            auto changedToken = view->CurrentChanged += ref new wf::EventHandler<Platform::Object^>(
                [state](Platform::Object^, Platform::Object^) { ++state->changed; });
            auto cancelHandler = ref new xaml_data::CurrentChangingEventHandler(
                [state](Platform::Object^, xaml_data::CurrentChangingEventArgs^ e)
            {
                ++state->changing;
                if (e->IsCancelable)
                {
                    ++state->cancelable;
                    e->Cancel = true;
                }
            });
            auto changingToken = view->CurrentChanging += cancelHandler;

            const std::vector<std::pair<const wchar_t*, std::function<bool()>>> moves =
            {
                { L"MoveCurrentTo", [view, c]() { return view->MoveCurrentTo(c); } },
                { L"MoveCurrentToPosition", [view]() { return view->MoveCurrentToPosition(3); } },
                { L"MoveCurrentToFirst", [view]() { return view->MoveCurrentToFirst(); } },
                { L"MoveCurrentToLast", [view]() { return view->MoveCurrentToLast(); } },
                { L"MoveCurrentToNext", [view]() { return view->MoveCurrentToNext(); } },
                { L"MoveCurrentToPrevious", [view]() { return view->MoveCurrentToPrevious(); } },
            };
            for (const auto& move : moves)
            {
                LOG_OUTPUT(L"%s is cancelled and leaves the current item unchanged.", move.first);
                VERIFY_IS_FALSE(move.second());
                VerifyCurrent(view, 1, b);
            }
            VERIFY_ARE_EQUAL(6, state->changing);
            VERIFY_ARE_EQUAL(6, state->cancelable);
            VERIFY_ARE_EQUAL(0, state->changed);

            LOG_OUTPUT(L"After the handler is removed, moves are no longer cancelled.");
            view->CurrentChanging -= changingToken;
            VERIFY_IS_TRUE(view->MoveCurrentToNext());
            VerifyCurrent(view, 2, c);
            VERIFY_ARE_EQUAL(6, state->changing);
            VERIFY_ARE_EQUAL(1, state->changed);

            LOG_OUTPUT(L"Removing the current item from the source raises a CurrentChanging that cannot be cancelled.");
            changingToken = view->CurrentChanging += cancelHandler;
            items->RemoveAt(2);
            view->CurrentChanging -= changingToken;
            view->CurrentChanged -= changedToken;
            VERIFY_ARE_EQUAL(7, state->changing);
            VERIFY_ARE_EQUAL(6, state->cancelable);
            VERIFY_ARE_EQUAL(2, state->changed);
            VerifyCurrent(view, 2, d);
            VerifyText(L"a,b,d", Join(view));
        });
    }

    void CollectionViewCoverageIntegrationTests::CurrentChangingEventArgsConstructorSetsIsCancelable()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto cancelable = ref new xaml_data::CurrentChangingEventArgs(true);
            VERIFY_IS_TRUE(cancelable->IsCancelable);
            VERIFY_IS_FALSE(cancelable->Cancel);
            cancelable->Cancel = true;
            VERIFY_IS_TRUE(cancelable->Cancel);
            cancelable->Cancel = false;
            VERIFY_IS_FALSE(cancelable->Cancel);

            LOG_OUTPUT(L"Non-cancelable args reject Cancel and stay uncancelled.");
            auto nonCancelable = ref new xaml_data::CurrentChangingEventArgs(false);
            VERIFY_IS_FALSE(nonCancelable->IsCancelable);
            VERIFY_IS_FALSE(nonCancelable->Cancel);
            VERIFY_THROWS_SPECIFIC_WINRT(
                nonCancelable->Cancel = true,
                Platform::Exception^,
                [](Platform::Exception^ e) { return e->HResult == E_UNEXPECTED; });
            VERIFY_IS_FALSE(nonCancelable->Cancel);
            VERIFY_IS_FALSE(nonCancelable->IsCancelable);

            LOG_OUTPUT(L"The default constructor creates cancelable args.");
            auto defaultArgs = ref new xaml_data::CurrentChangingEventArgs();
            VERIFY_IS_TRUE(defaultArgs->IsCancelable);
            VERIFY_IS_FALSE(defaultArgs->Cancel);
        });
    }

    void CollectionViewCoverageIntegrationTests::RemovingItemBeforeCurrentShiftsCurrentPosition()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto items = MakeVector({ L"a", L"b", L"c", L"d", L"e" });
            auto view = MakeView(items);
            if (!view)
            {
                return;
            }
            auto c = items->GetAt(2);
            auto d = items->GetAt(3);
            VERIFY_IS_TRUE(view->MoveCurrentToPosition(2));

            struct State { std::vector<std::wstring> names; int changed = 0; };
            auto state = std::make_shared<State>();
            auto notifier = safe_cast<xaml_data::INotifyPropertyChanged^>(view);
            auto propertyToken = notifier->PropertyChanged += ref new xaml_data::PropertyChangedEventHandler(
                [state](Platform::Object^, xaml_data::PropertyChangedEventArgs^ e) { state->names.push_back(e->PropertyName->Data()); });
            auto changedToken = view->CurrentChanged += ref new wf::EventHandler<Platform::Object^>(
                [state](Platform::Object^, Platform::Object^) { ++state->changed; });
            auto hasName = [state](const wchar_t* name)
            {
                return std::find(state->names.begin(), state->names.end(), name) != state->names.end();
            };

            LOG_OUTPUT(L"Removing the first item keeps the current item and only decrements CurrentPosition.");
            items->RemoveAt(0);
            VerifyCurrent(view, 1, c);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(state->names.size()));
            VERIFY_IS_TRUE(hasName(L"CurrentPosition"));
            VERIFY_ARE_EQUAL(0, state->changed);
            state->names.clear();

            LOG_OUTPUT(L"Removing an item after the current item changes nothing.");
            items->RemoveAt(3);
            VerifyCurrent(view, 1, c);
            VERIFY_IS_TRUE(state->names.empty());
            VERIFY_ARE_EQUAL(0, state->changed);

            LOG_OUTPUT(L"Removing the current item keeps CurrentPosition and makes the next item current.");
            items->RemoveAt(1);
            VerifyCurrent(view, 1, d);
            VERIFY_IS_TRUE(hasName(L"CurrentItem"));
            VERIFY_IS_FALSE(hasName(L"CurrentPosition"));
            VERIFY_ARE_EQUAL(1, state->changed);

            notifier->PropertyChanged -= propertyToken;
            view->CurrentChanged -= changedToken;
            VerifyText(L"b,d", Join(view));
        });
    }

    void CollectionViewCoverageIntegrationTests::ReadOnlyAndIterableViewsRejectLoadMoreItems()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto items = MakeVector({ L"a", L"b", L"c" });
            struct Case { const wchar_t* name; xaml_data::ICollectionView^ view; Platform::String^ expected; };
            const std::vector<Case> cases =
            {
                { L"read-only vector view source", MakeView(items->GetView()), L"a,b,c" },
                { L"iterable-only source", MakeView(ref new IterableOnlySource(items)), L"a,b,c" },
                { L"grouped source", MakeView(MakeGroups(), true), L"x,y,z" },
            };
            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"%s", testCase.name);
                if (!testCase.view)
                {
                    continue;
                }
                auto view = testCase.view;
                VerifyText(testCase.expected, Join(view));
                VERIFY_IS_FALSE(view->HasMoreItems);
                for (unsigned int count : { 0u, 3u })
                {
                    VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([view, count]() { view->LoadMoreItemsAsync(count); }));
                }
                VERIFY_IS_FALSE(view->HasMoreItems);
                VerifyText(testCase.expected, Join(view));
            }
        });
    }

    void CollectionViewCoverageIntegrationTests::CollectionViewGroupCustomPropertyProviderContract()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto firstGroup = MakeVector({ L"x", L"y" });
            auto groups = ref new ObjectVector();
            groups->Append(firstGroup);
            groups->Append(nullptr);
            auto view = MakeView(groups, true);
            if (!view)
            {
                return;
            }
            auto collectionGroups = view->CollectionGroups;
            VERIFY_IS_NOT_NULL(collectionGroups);
            if (!collectionGroups || collectionGroups->Size != 2)
            {
                VERIFY_FAIL(L"Expected two groups.");
                return;
            }
            VerifyText(L"x,y", Join(view));

            for (unsigned int i = 0; i < 2; ++i)
            {
                auto provider = safe_cast<xaml_data::ICustomPropertyProvider^>(collectionGroups->GetAt(i));
                VerifyTypeName(provider, L"Microsoft.UI.Xaml.Data.ICollectionViewGroup");
                VerifyNoIndexedProperty(provider);
            }

            auto liveGroup = safe_cast<xaml_data::ICollectionViewGroup^>(collectionGroups->GetAt(0));
            auto nullGroup = safe_cast<xaml_data::ICollectionViewGroup^>(collectionGroups->GetAt(1));
            VERIFY_IS_TRUE(IsSameObject(firstGroup, liveGroup->Group));
            VerifyText(L"x,y", Join(liveGroup->GroupItems));
            LOG_OUTPUT(L"A group with a key is not represented by the class-name fallback.");
            VERIFY_IS_FALSE(safe_cast<xaml_data::ICustomPropertyProvider^>(liveGroup)->GetStringRepresentation() == L"Microsoft.UI.Xaml.Data.CollectionViewGroup");

            LOG_OUTPUT(L"A null group key gives an empty group represented by the CollectionViewGroup class name.");
            VERIFY_IS_NULL(nullGroup->Group);
            VERIFY_IS_NOT_NULL(nullGroup->GroupItems);
            if (nullGroup->GroupItems != nullptr)
            {
                VERIFY_ARE_EQUAL(0u, nullGroup->GroupItems->Size);
            }
            auto nullProvider = safe_cast<xaml_data::ICustomPropertyProvider^>(nullGroup);
            VerifyText(L"Microsoft.UI.Xaml.Data.CollectionViewGroup", nullProvider->GetStringRepresentation());

            auto groupProperty = nullProvider->GetCustomProperty(L"Group");
            VERIFY_IS_NOT_NULL(groupProperty);
            if (groupProperty != nullptr)
            {
                VERIFY_IS_NULL(groupProperty->GetValue(nullGroup));
                VERIFY_IS_TRUE(IsSameObject(firstGroup, groupProperty->GetValue(liveGroup)));
            }
        });
    }

    void CollectionViewCoverageIntegrationTests::DetachedGroupItemChangesDoNotReachView()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();
        xaml_data::CollectionViewSource^ viewSource = nullptr;
        ObjectVector^ secondGroupItems = nullptr;
        xaml_data::ICollectionViewGroup^ heldGroup = nullptr;
        xaml_data::ICollectionView^ newView = nullptr;
        Platform::WeakReference oldView;

        RunOnUIThread([&]()
        {
            auto firstGroupItems = MakeVector({ L"a", L"b" });
            secondGroupItems = MakeVector({ L"c" });
            auto groups = ref new ObjectVector();
            groups->Append(firstGroupItems);
            groups->Append(secondGroupItems);
            viewSource = MakeSource(groups, true);
            auto view = viewSource->View;
            VERIFY_IS_NOT_NULL(view);
            if (!view)
            {
                return;
            }
            auto changes = std::make_shared<ChangeList>();
            auto token = view->VectorChanged += MakeChangeRecorder(changes);

            LOG_OUTPUT(L"An item appended to the second group is reported at its flattened index.");
            secondGroupItems->Append(Str(L"d"));
            VerifyChanges(changes, { { wfc::CollectionChange::ItemInserted, 3u } });
            VerifyText(L"a,b,c,d", Join(view));

            LOG_OUTPUT(L"Removing the first group reports its two items as removed.");
            auto removedGroup = safe_cast<xaml_data::ICollectionViewGroup^>(view->CollectionGroups->GetAt(0));
            groups->RemoveAt(0);
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(changes->size()));
            for (const auto& change : *changes)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(wfc::CollectionChange::ItemRemoved), static_cast<int>(change.first));
                VERIFY_IS_LESS_THAN(change.second, 2u);
            }
            changes->clear();
            VerifyText(L"c,d", Join(view));
            VERIFY_ARE_EQUAL(1u, view->CollectionGroups->Size);

            LOG_OUTPUT(L"Items added to the removed group update that group but no longer reach the view.");
            firstGroupItems->Append(Str(L"e"));
            VerifyChanges(changes, {});
            VerifyText(L"c,d", Join(view));
            VerifyText(L"a,b,e", Join(removedGroup->GroupItems));

            heldGroup = safe_cast<xaml_data::ICollectionViewGroup^>(view->CollectionGroups->GetAt(0));
            VERIFY_IS_TRUE(IsSameObject(secondGroupItems, heldGroup->Group));
            view->VectorChanged -= token;
            try
            {
                oldView = Platform::WeakReference(view);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Creating a weak reference to the view failed: 0x%08x", e->HResult);
                VERIFY_FAIL(L"The collection view does not support weak references.");
                return;
            }

            LOG_OUTPUT(L"Replace the source so the view that owns the second group can be released.");
            auto newGroups = ref new ObjectVector();
            newGroups->Append(MakeVector({ L"z" }));
            viewSource->Source = newGroups;
            newView = viewSource->View;
            VERIFY_IS_NOT_NULL(newView);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (heldGroup && newView)
            {
                // Whether the old view is already gone depends on reference release timing, so it is only logged.
                LOG_OUTPUT(L"Old view still resolvable: %d", oldView.Resolve<xaml_data::ICollectionView>() != nullptr ? 1 : 0);
                LOG_OUTPUT(L"A group that outlives its view still tracks its source items.");
                secondGroupItems->Append(Str(L"f"));
                VerifyText(L"c,d,f", Join(heldGroup->GroupItems));
                VERIFY_ARE_EQUAL(3u, heldGroup->GroupItems->Size);
                VerifyText(L"z", Join(newView));
            }
            newView = nullptr;
            heldGroup = nullptr;
            secondGroupItems = nullptr;
            viewSource = nullptr;
        });
    }

    void CollectionViewCoverageIntegrationTests::ViewCustomPropertiesAreReadOnly()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto items = MakeVector({ L"a", L"b", L"c" });
            auto view = MakeView(items);
            auto groupedView = MakeView(MakeGroups(), true);
            VERIFY_IS_TRUE(view->MoveCurrentToPosition(1));
            VerifyCurrent(view, 1, items->GetAt(1));

            auto provider = safe_cast<xaml_data::ICustomPropertyProvider^>(view);
            struct Expected { const wchar_t* name; const wchar_t* typeName; };
            const Expected expectedProperties[] = {
                { L"CurrentItem", L"Object" },
                { L"CurrentPosition", L"Int32" },
                { L"IsCurrentAfterLast", L"Boolean" },
                { L"IsCurrentBeforeFirst", L"Boolean" },
            };

            for (const auto& expected : expectedProperties)
            {
                LOG_OUTPUT(L"View property %s is a read-only %s property whose writers and indexers are not implemented.", expected.name, expected.typeName);
                auto property = provider->GetCustomProperty(ref new Platform::String(expected.name));
                VERIFY_IS_NOT_NULL(property);
                VerifyText(ref new Platform::String(expected.name), property->Name);
                VerifyText(ref new Platform::String(expected.typeName), property->Type.Name);
                VERIFY_ARE_EQUAL(static_cast<int>(wxaml_interop::TypeKind::Primitive), static_cast<int>(property->Type.Kind));
                VERIFY_IS_TRUE(property->CanRead);
                VERIFY_IS_FALSE(property->CanWrite);

                Platform::Object^ indexedValue = Str(L"unset");
                Platform::Object^ newPosition = ref new Platform::Box<int>(2);
                Platform::Object^ index = ref new Platform::Box<int>(0);
                VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([property, view, newPosition]() { property->SetValue(view, newPosition); }));
                VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([property, view, index, &indexedValue]() { indexedValue = property->GetIndexedValue(view, index); }));
                VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([property, view, newPosition, index]() { property->SetIndexedValue(view, newPosition, index); }));
                VerifyText(L"unset", safe_cast<Platform::String^>(indexedValue));

                LOG_OUTPUT(L"The rejected writes leave the view's currency unchanged.");
                VerifyCurrent(view, 1, items->GetAt(1));
                VERIFY_IS_FALSE(view->IsCurrentAfterLast);
                VERIFY_IS_FALSE(view->IsCurrentBeforeFirst);
                VerifyText(L"a,b,c", Join(view));
            }

            LOG_OUTPUT(L"The readable values still report the view's currency.");
            VERIFY_IS_TRUE(IsSameObject(items->GetAt(1), provider->GetCustomProperty(L"CurrentItem")->GetValue(view)));
            VERIFY_ARE_EQUAL(1, safe_cast<int>(provider->GetCustomProperty(L"CurrentPosition")->GetValue(view)));

            LOG_OUTPUT(L"A collection view group's Group property is read-only as well.");
            auto group = groupedView->CollectionGroups->GetAt(0);
            auto groupProperty = safe_cast<xaml_data::ICustomPropertyProvider^>(group)->GetCustomProperty(L"Group");
            VERIFY_IS_NOT_NULL(groupProperty);
            auto groupKey = groupProperty->GetValue(group);
            VERIFY_IS_NOT_NULL(groupKey);
            VERIFY_IS_FALSE(groupProperty->CanWrite);
            VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([groupProperty, group]() { groupProperty->SetValue(group, Str(L"other")); }));
            VERIFY_IS_TRUE(IsSameObject(groupKey, groupProperty->GetValue(group)));
            VerifyText(L"x,y", Join(safe_cast<xaml_data::ICollectionViewGroup^>(group)->GroupItems));

            LOG_OUTPUT(L"The property object is a COM object that answers QueryInterface for ICustomProperty and for every IID it reports.");
            Platform::Object^ propertyObject = provider->GetCustomProperty(L"CurrentItem");
            auto propertyInspectable = reinterpret_cast<IInspectable*>(propertyObject);
            const GUID iidCustomProperty = __uuidof(xaml_data::ICustomProperty^);
            Microsoft::WRL::ComPtr<IUnknown> customPropertyInterface;
            VERIFY_SUCCEEDED(propertyInspectable->QueryInterface(iidCustomProperty, reinterpret_cast<void**>(customPropertyInterface.GetAddressOf())));
            VERIFY_IS_NOT_NULL(customPropertyInterface.Get());
            Microsoft::WRL::ComPtr<IUnknown> identity;
            Microsoft::WRL::ComPtr<IUnknown> identityFromInterface;
            VERIFY_SUCCEEDED(propertyInspectable->QueryInterface(IID_PPV_ARGS(&identity)));
            VERIFY_SUCCEEDED(customPropertyInterface.As(&identityFromInterface));
            VERIFY_ARE_EQUAL(identity.Get(), identityFromInterface.Get());

            ULONG iidCount = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(propertyInspectable->GetIids(&iidCount, &iids));
            auto freeIids = wil::scope_exit([&iids]() { ::CoTaskMemFree(iids); });
            bool listsCustomProperty = false;
            for (ULONG i = 0; i < iidCount; ++i)
            {
                listsCustomProperty = listsCustomProperty || (iids[i] == iidCustomProperty);
                Microsoft::WRL::ComPtr<IUnknown> reported;
                VERIFY_SUCCEEDED(propertyInspectable->QueryInterface(iids[i], reinterpret_cast<void**>(reported.GetAddressOf())));
            }
            VERIFY_IS_TRUE(listsCustomProperty);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Collections
